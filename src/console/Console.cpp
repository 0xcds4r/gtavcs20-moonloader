#include "Console.hpp"

#include "ConsoleCommands.hpp"
#include "lua/LuaScript.hpp"
#include "lua/ScriptEngine.hpp"
#include "ui/ImGuiLayer.hpp"

#include "imgui.h"

extern "C" {
#include "lua.h"
#include "lauxlib.h"
#include "lualib.h"
#include "luajit.h"
}

#include <windows.h>

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <sstream>

namespace moonloader {

namespace {

bool IsSpaceChar(char c)
{
    return c == ' ' || c == '\t' || c == '\r' || c == '\n';
}

std::string TrimText(const std::string& value)
{
    size_t start = value.find_first_not_of(" \t\r\n");
    if (start == std::string::npos) return {};
    size_t end = value.find_last_not_of(" \t\r\n");
    return value.substr(start, end - start + 1);
}

ImVec4 LevelColor(ConsoleLevel level, float alpha = 1.0f)
{
    switch (level) {
    case ConsoleLevel::Input: return ImVec4(0.45f, 0.78f, 1.0f, alpha);
    case ConsoleLevel::Info: return ImVec4(0.62f, 0.69f, 0.78f, alpha);
    case ConsoleLevel::Success: return ImVec4(0.44f, 0.86f, 0.56f, alpha);
    case ConsoleLevel::Warning: return ImVec4(1.0f, 0.78f, 0.35f, alpha);
    case ConsoleLevel::Error: return ImVec4(1.0f, 0.42f, 0.42f, alpha);
    case ConsoleLevel::Debug: return ImVec4(0.52f, 0.56f, 0.63f, alpha);
    default: return ImVec4(0.88f, 0.91f, 0.95f, alpha);
    }
}

bool TokenizeCommand(const std::string& line, std::vector<std::string>& tokens, std::string& error)
{
    tokens.clear();
    std::string current;
    bool tokenStarted = false;
    bool inQuote = false;
    char quote = 0;
    for (size_t i = 0; i < line.size(); ++i) {
        char c = line[i];
        if (inQuote) {
            if (c == quote) {
                inQuote = false;
            } else if (c == '\\' && i + 1 < line.size()) {
                char next = line[++i];
                switch (next) {
                case 'n': current.push_back('\n'); break;
                case 't': current.push_back('\t'); break;
                case 'r': current.push_back('\r'); break;
                default: current.push_back(next); break;
                }
            } else {
                current.push_back(c);
            }
        } else if (IsSpaceChar(c)) {
            if (tokenStarted) {
                tokens.push_back(current);
                current.clear();
                tokenStarted = false;
            }
        } else if (c == '"' || c == '\'') {
            inQuote = true;
            quote = c;
            tokenStarted = true;
        } else if (c == '\\' && i + 1 < line.size()) {
            current.push_back(line[++i]);
            tokenStarted = true;
        } else {
            current.push_back(c);
            tokenStarted = true;
        }
    }
    if (inQuote) {
        error = "unterminated quoted string";
        return false;
    }
    if (tokenStarted) tokens.push_back(current);
    return true;
}

std::string ToLowerAscii(std::string value)
{
    for (char& c : value) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return value;
}

std::string FormatLuaValue(lua_State* state, int index)
{
    switch (lua_type(state, index)) {
    case LUA_TNIL: return "nil";
    case LUA_TBOOLEAN: return lua_toboolean(state, index) ? "true" : "false";
    case LUA_TSTRING:
    case LUA_TNUMBER: {
        const char* text = lua_tostring(state, index);
        return text ? text : "";
    }
    default: {
        char buffer[64];
        std::snprintf(buffer, sizeof(buffer), "%s: %p",
                      lua_typename(state, lua_type(state, index)),
                      lua_topointer(state, index));
        return buffer;
    }
    }
}

} // namespace

Console::Console(Logger& logger, ScriptEngine& engine, const GamePaths& paths, GameMemory& game)
    : logger_(logger), engine_(engine), paths_(paths), game_(game)
{
    InitializeCriticalSection(&logLock_);
}

Console::~Console()
{
    Shutdown();
    DeleteCriticalSection(&logLock_);
}

void Console::Initialize()
{
    RegisterBuiltInConsoleCommands(*this);
    luaState_ = std::make_unique<LuaState>();
    if (luaState_->Open()) {
        lua_State* state = luaState_->Raw();
        lua_pushlightuserdata(state, this);
        lua_pushcclosure(state, &Console::LuaPrintCallback, 1);
        lua_setglobal(state, "print");
    } else {
        logger_.Warning("Console Lua evaluator could not be initialized");
    }
    Print("MoonLoader Console ready. Type 'help' for commands, 'script files' for files.", ConsoleLevel::Info);
    Print("Press F1 to open/close this console.", ConsoleLevel::Debug);
    logger_.Info("Console initialized (toggle with F1)");
}

void Console::Shutdown()
{
    if (luaState_) {
        luaState_->Close();
        luaState_.reset();
    }
}

lua_State* Console::LuaStateHandle() const
{
    return luaState_ ? luaState_->Raw() : nullptr;
}

int Console::LuaPrintCallback(lua_State* state)
{
    Console* console = static_cast<Console*>(lua_touserdata(state, lua_upvalueindex(1)));
    int count = lua_gettop(state);
    std::string message;
    for (int i = 1; i <= count; ++i) {
        if (i > 1) message += "\t";
        message += FormatLuaValue(state, i);
    }
    if (console) console->Print(message, ConsoleLevel::Output);
    return 0;
}

void Console::RegisterCommand(const std::string& name, const std::string& usage,
                              const std::string& description, const std::string& category,
                              Handler handler, std::vector<std::string> aliases)
{
    std::string key = ToLowerAscii(name);
    size_t index = 0;
    auto existing = commandIndex_.find(key);
    if (existing != commandIndex_.end()) {
        index = existing->second;
        commands_[index] = ConsoleCommandInfo{name, usage, description, category, aliases, std::move(handler)};
    } else {
        index = commands_.size();
        commands_.push_back(ConsoleCommandInfo{name, usage, description, category, aliases, std::move(handler)});
    }
    commandIndex_[key] = index;
    for (const auto& alias : commands_[index].aliases) {
        commandIndex_[ToLowerAscii(alias)] = index;
    }
}

const ConsoleCommandInfo* Console::FindCommand(const std::string& name) const
{
    auto it = commandIndex_.find(ToLowerAscii(name));
    if (it == commandIndex_.end()) return nullptr;
    return &commands_[it->second];
}

void Console::Print(const std::string& text, ConsoleLevel level)
{
    std::vector<std::string> lines;
    size_t start = 0;
    while (start <= text.size()) {
        size_t newline = text.find('\n', start);
        std::string line = newline == std::string::npos ? text.substr(start)
                                                        : text.substr(start, newline - start);
        if (!line.empty() && line.back() == '\r') line.pop_back();
        lines.push_back(std::move(line));
        if (newline == std::string::npos) break;
        start = newline + 1;
    }
    if (lines.empty()) lines.push_back("");

    EnterCriticalSection(&logLock_);
    for (auto& line : lines) {
        ConsoleEntry entry;
        entry.seq = nextSeq_++;
        entry.level = level;
        entry.text = std::move(line);
        entries_.push_back(std::move(entry));
    }
    while (entries_.size() > kMaxEntries) entries_.pop_front();
    scrollToBottom_ = true;
    LeaveCriticalSection(&logLock_);

    if (level == ConsoleLevel::Error) logger_.Error("Console: " + text);
    else if (level == ConsoleLevel::Warning) logger_.Warning("Console: " + text);
}

void Console::Clear()
{
    EnterCriticalSection(&logLock_);
    entries_.clear();
    LeaveCriticalSection(&logLock_);
}

bool Console::Execute(const std::string& line)
{
    std::string trimmed = TrimText(line);
    lastRawLine_ = trimmed;
    if (trimmed.empty()) return true;
    Print("> " + trimmed, ConsoleLevel::Input);

    std::vector<std::string> tokens;
    std::string error;
    if (!TokenizeCommand(trimmed, tokens, error)) {
        Print(error, ConsoleLevel::Error);
        return false;
    }
    if (tokens.empty()) return true;
    const ConsoleCommandInfo* command = FindCommand(tokens[0]);
    if (!command) {
        Print("Unknown command '" + tokens[0] + "'. Type 'help' for the command list.", ConsoleLevel::Error);
        return false;
    }
    Args args(tokens.begin() + 1, tokens.end());
    try {
        command->handler(*this, args);
    } catch (const std::exception& ex) {
        Print("Command failed: " + std::string(ex.what()), ConsoleLevel::Error);
        return false;
    } catch (...) {
        Print("Command failed with an unknown error", ConsoleLevel::Error);
        return false;
    }
    return true;
}

std::string Console::ExecuteAndCapture(const std::string& line, bool& ok)
{
    uint64_t startSeq = 0;
    {
        EnterCriticalSection(&logLock_);
        startSeq = nextSeq_;
        LeaveCriticalSection(&logLock_);
    }
    ok = Execute(line);
    std::ostringstream out;
    EnterCriticalSection(&logLock_);
    bool first = true;
    for (const auto& entry : entries_) {
        if (entry.seq < startSeq) continue;
        if (!first) out << '\n';
        first = false;
        out << entry.text;
    }
    LeaveCriticalSection(&logLock_);
    return out.str();
}

void Console::Open()
{
    if (open_) return;
    open_ = true;
    focusInput_ = true;
    scrollToBottom_ = true;
    filesDirty_ = true;
}

void Console::Close()
{
    open_ = false;
    focusInput_ = false;
}

void Console::Toggle()
{
    if (open_) Close();
    else Open();
}

void Console::SelectTab(int tab)
{
    activeTab_ = tab;
    tabRequest_ = tab;
    if (tab == 0) focusInput_ = true;
    if (tab == 1) filesDirty_ = true;
}

void Console::PollToggleKey()
{
    bool down = (GetAsyncKeyState(VK_F1) & 0x8000) != 0;
    if (down && !prevF1Down_) Toggle();
    prevF1Down_ = down;
}

void Console::Render()
{
    PollToggleKey();
    if (!open_) {
        ImGuiLayer::SetOverlayCapture(false);
        return;
    }
    ImGuiLayer::SetOverlayCapture(true);
    lastFps_ = ImGui::GetIO().Framerate;
    RenderWindow();
}

void Console::RenderWindow()
{
    ImGuiViewport* viewport = ImGui::GetMainViewport();
    ImVec2 viewPos = viewport->Pos;
    ImVec2 viewSize = viewport->Size;

    ImDrawList* background = ImGui::GetBackgroundDrawList();
    background->AddRectFilled(viewPos, ImVec2(viewPos.x + viewSize.x, viewPos.y + viewSize.y),
                              IM_COL32(4, 7, 12, 165));

    float width = std::min(std::max(viewSize.x * 0.88f, 720.0f), 1120.0f);
    float height = std::min(std::max(viewSize.y * 0.86f, 460.0f), 720.0f);
    ImVec2 center(viewPos.x + viewSize.x * 0.5f, viewPos.y + viewSize.y * 0.5f);

    ImGui::SetNextWindowSizeConstraints(ImVec2(640.0f, 420.0f), ImVec2(FLT_MAX, FLT_MAX));
    ImGui::SetNextWindowSize(ImVec2(width, height), ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowPos(center, ImGuiCond_FirstUseEver, ImVec2(0.5f, 0.5f));

    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 10.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 1.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(12.0f, 10.0f));
    ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(0.065f, 0.078f, 0.105f, 0.985f));
    ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(0.24f, 0.36f, 0.52f, 0.65f));
    ImGui::PushStyleColor(ImGuiCol_TitleBg, ImVec4(0.09f, 0.12f, 0.17f, 1.0f));
    ImGui::PushStyleColor(ImGuiCol_TitleBgActive, ImVec4(0.11f, 0.16f, 0.24f, 1.0f));
    ImGui::PushStyleColor(ImGuiCol_Tab, ImVec4(0.10f, 0.13f, 0.18f, 1.0f));
    ImGui::PushStyleColor(ImGuiCol_TabHovered, ImVec4(0.18f, 0.27f, 0.39f, 1.0f));
    ImGui::PushStyleColor(ImGuiCol_TabSelected, ImVec4(0.16f, 0.31f, 0.48f, 1.0f));
    ImGui::PushStyleColor(ImGuiCol_FrameBg, ImVec4(0.10f, 0.125f, 0.165f, 1.0f));
    ImGui::PushStyleColor(ImGuiCol_FrameBgHovered, ImVec4(0.15f, 0.19f, 0.25f, 1.0f));
    ImGui::PushStyleColor(ImGuiCol_FrameBgActive, ImVec4(0.18f, 0.24f, 0.32f, 1.0f));
    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.15f, 0.22f, 0.32f, 1.0f));
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.21f, 0.33f, 0.47f, 1.0f));
    ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(0.25f, 0.42f, 0.60f, 1.0f));
    ImGui::PushStyleColor(ImGuiCol_Header, ImVec4(0.17f, 0.28f, 0.42f, 0.85f));
    ImGui::PushStyleColor(ImGuiCol_HeaderHovered, ImVec4(0.22f, 0.36f, 0.53f, 0.90f));
    ImGui::PushStyleColor(ImGuiCol_HeaderActive, ImVec4(0.25f, 0.43f, 0.64f, 0.95f));
    ImGui::PushStyleColor(ImGuiCol_CheckMark, ImVec4(0.35f, 0.80f, 1.0f, 1.0f));
    ImGui::PushStyleColor(ImGuiCol_SliderGrab, ImVec4(0.35f, 0.72f, 0.95f, 1.0f));

    ImGui::Begin("MoonLoader Console##moonloader_console", nullptr, ImGuiWindowFlags_NoCollapse);

    if (ImGui::BeginTabBar("##console_tabs", ImGuiTabBarFlags_None)) {
        auto flagsFor = [&](int index) -> ImGuiTabItemFlags {
            return tabRequest_ == index ? ImGuiTabItemFlags_SetSelected : 0;
        };
        if (ImGui::BeginTabItem("Console", nullptr, flagsFor(0))) {
            activeTab_ = 0;
            RenderConsoleTab();
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem("Scripts", nullptr, flagsFor(1))) {
            activeTab_ = 1;
            RenderScriptsTab();
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem("Editor", nullptr, flagsFor(2))) {
            activeTab_ = 2;
            RenderEditorTab();
            ImGui::EndTabItem();
        }
        if (tabRequest_ >= 0) tabRequest_ = -1;
        ImGui::EndTabBar();
    }
    if (activeTab_ != previousTab_) {
        if (activeTab_ == 0) focusInput_ = true;
        if (activeTab_ == 2 && !editorPath_.empty()) editorFocus_ = true;
        previousTab_ = activeTab_;
    }

    RenderNewScriptModal();
    RenderStatusBar();
    ImGui::End();

    ImGui::PopStyleColor(18);
    ImGui::PopStyleVar(3);
}

void Console::RenderConsoleTab()
{
    if (ImGui::SmallButton("Clear")) Clear();
    ImGui::SameLine();
    if (ImGui::SmallButton("Copy output")) {
        std::string text;
        EnterCriticalSection(&logLock_);
        for (const auto& entry : entries_) {
            text += entry.text;
            text += "\n";
        }
        LeaveCriticalSection(&logLock_);
        ImGui::SetClipboardText(text.c_str());
    }
    ImGui::SameLine();
    if (ImGui::SmallButton("Help")) Execute("help");
    ImGui::SameLine();
    ImGui::TextDisabled("Tab: complete   Up/Down: history   F1: toggle");

    float inputHeight = ImGui::GetFrameHeightWithSpacing() + 6.0f;
    float outputHeight = ImGui::GetContentRegionAvail().y - inputHeight;
    if (outputHeight < 60.0f) outputHeight = 60.0f;
    if (ImGui::BeginChild("##console_output", ImVec2(0.0f, outputHeight), ImGuiChildFlags_Borders,
                          ImGuiWindowFlags_NoSavedSettings)) {
        EnterCriticalSection(&logLock_);
        for (const auto& entry : entries_) {
            ImGui::PushStyleColor(ImGuiCol_Text, LevelColor(entry.level));
            ImGui::PushID(static_cast<int>(entry.seq & 0x7FFFFFFF));
            ImGui::PushTextWrapPos(0.0f);
            ImGui::TextUnformatted(entry.text.c_str());
            ImGui::PopTextWrapPos();
            if (ImGui::BeginPopupContextItem("##console_log_ctx")) {
                if (ImGui::MenuItem("Copy line")) ImGui::SetClipboardText(entry.text.c_str());
                ImGui::EndPopup();
            }
            ImGui::PopID();
            ImGui::PopStyleColor();
        }
        LeaveCriticalSection(&logLock_);
        if (scrollToBottom_) {
            ImGui::SetScrollHereY(1.0f);
            scrollToBottom_ = false;
        }
    }
    ImGui::EndChild();

    ImGui::Separator();
    if (focusInput_) {
        ImGui::SetKeyboardFocusHere();
        focusInput_ = false;
    }
    ImGui::SetNextItemWidth(-FLT_MIN);
    ImGuiInputTextFlags inputFlags = ImGuiInputTextFlags_EnterReturnsTrue |
                                     ImGuiInputTextFlags_CallbackHistory |
                                     ImGuiInputTextFlags_CallbackCompletion;
    bool submitted = ImGui::InputTextWithHint("##console_input",
        "Enter command... (Tab complete, Up/Down history)", commandInput_,
        sizeof(commandInput_), inputFlags, &Console::InputCallback, this);
    if (submitted) {
        SubmitInput();
    }
    if (!ImGui::IsAnyItemActive() && ImGui::IsWindowFocused(ImGuiFocusedFlags_ChildWindows) &&
        !ImGui::IsMouseClicked(0) && activeTab_ == 0 && !focusInput_) {
        // Keep focus available when clicking the console window background.
    }
}

void Console::SubmitInput()
{
    std::string line = TrimText(commandInput_);
    commandInput_[0] = '\0';
    completionCandidates_.clear();
    completionIndex_ = -1;
    completionToken_.clear();
    if (!line.empty()) {
        if (history_.empty() || history_.back() != line) history_.push_back(line);
        historyIndex_ = history_.size();
        historyDraft_.clear();
        Execute(line);
    }
    focusInput_ = true;
    scrollToBottom_ = true;
}

int Console::InputCallback(ImGuiInputTextCallbackData* data)
{
    Console* self = static_cast<Console*>(data->UserData);
    if (!self) return 0;
    if (data->EventFlag == ImGuiInputTextFlags_CallbackHistory) {
        if (data->EventKey == ImGuiKey_UpArrow) self->HistoryStep(-1, data);
        else if (data->EventKey == ImGuiKey_DownArrow) self->HistoryStep(1, data);
    } else if (data->EventFlag == ImGuiInputTextFlags_CallbackCompletion) {
        self->CompleteInput(data);
    }
    return 0;
}

void Console::HistoryStep(int direction, ImGuiInputTextCallbackData* data)
{
    if (history_.empty()) return;
    if (historyIndex_ > history_.size()) historyIndex_ = history_.size();
    std::string replacement;
    if (direction < 0) {
        if (historyIndex_ == history_.size()) {
            historyDraft_.assign(data->Buf, static_cast<size_t>(data->BufTextLen));
        }
        if (historyIndex_ == 0) return;
        --historyIndex_;
        replacement = history_[historyIndex_];
    } else {
        if (historyIndex_ >= history_.size()) return;
        ++historyIndex_;
        if (historyIndex_ == history_.size()) replacement = historyDraft_;
        else replacement = history_[historyIndex_];
    }
    data->DeleteChars(0, data->BufTextLen);
    data->InsertChars(0, replacement.c_str());
}

std::vector<std::string> Console::BuildCompletions(const std::string& prefix, bool commandToken,
                                                   const std::string& commandName)
{
    std::vector<std::string> candidates;
    std::string lowered = ToLowerAscii(prefix);
    auto startsWith = [&](const std::string& value) {
        return ToLowerAscii(value).compare(0, lowered.size(), lowered) == 0;
    };
    if (commandToken) {
        for (const auto& command : commands_) {
            if (startsWith(command.name)) candidates.push_back(command.name);
            for (const auto& alias : command.aliases) {
                if (startsWith(alias)) candidates.push_back(alias);
            }
        }
    } else if (commandName == "script") {
        static const char* kSubcommands[] = {
            "list", "info", "load", "reload", "unload", "pause", "resume",
            "edit", "files", "new", "dir", "save"
        };
        for (const char* sub : kSubcommands) {
            if (startsWith(sub)) candidates.push_back(sub);
        }
        for (LuaScript* script : engine_.GetScripts()) {
            if (!script) continue;
            if (startsWith(script->Name())) candidates.push_back(script->Name());
            if (startsWith(script->Filename())) candidates.push_back(script->Filename());
        }
    } else if (commandName == "edit" || commandName == "reload" ||
               commandName == "unload" || commandName == "pause" || commandName == "resume") {
        if (filesDirty_ || files_.empty()) RefreshFiles();
        for (const auto& file : files_) {
            if (startsWith(file.relativePath)) candidates.push_back(file.relativePath);
        }
        for (LuaScript* script : engine_.GetScripts()) {
            if (!script) continue;
            if (startsWith(script->Name())) candidates.push_back(script->Name());
            if (startsWith(script->Filename())) candidates.push_back(script->Filename());
        }
    } else if (commandName == "help") {
        for (const auto& command : commands_) {
            if (startsWith(command.name)) candidates.push_back(command.name);
        }
    }
    std::sort(candidates.begin(), candidates.end(), [](const std::string& a, const std::string& b) {
        return ToLowerAscii(a) < ToLowerAscii(b);
    });
    candidates.erase(std::unique(candidates.begin(), candidates.end(),
        [](const std::string& a, const std::string& b) { return _stricmp(a.c_str(), b.c_str()) == 0; }),
        candidates.end());
    return candidates;
}

void Console::CompleteInput(ImGuiInputTextCallbackData* data)
{
    std::string text(data->Buf, static_cast<size_t>(data->BufTextLen));
    int cursor = data->CursorPos;
    if (cursor < 0) cursor = 0;
    if (cursor > static_cast<int>(text.size())) cursor = static_cast<int>(text.size());
    size_t tokenStart = static_cast<size_t>(cursor);
    while (tokenStart > 0 && !IsSpaceChar(text[tokenStart - 1])) --tokenStart;
    std::string prefix = text.substr(tokenStart, static_cast<size_t>(cursor) - tokenStart);
    std::string before = text.substr(0, tokenStart);
    size_t firstNonSpace = before.find_first_not_of(" \t");
    bool commandToken = firstNonSpace == std::string::npos;
    std::string commandName;
    if (!commandToken) {
        size_t end = before.find_first_of(" \t", firstNonSpace);
        commandName = ToLowerAscii(before.substr(firstNonSpace, end == std::string::npos
            ? std::string::npos : end - firstNonSpace));
    }
    if (!completionCandidates_.empty() && completionTokenStart_ == tokenStart &&
        prefix == completionToken_) {
        completionIndex_ = (completionIndex_ + 1) % static_cast<int>(completionCandidates_.size());
    } else {
        completionCandidates_ = BuildCompletions(prefix, commandToken, commandName);
        completionIndex_ = 0;
        completionTokenStart_ = tokenStart;
    }
    if (completionCandidates_.empty()) {
        completionToken_.clear();
        return;
    }
    std::string candidate = completionCandidates_[static_cast<size_t>(completionIndex_)];
    completionToken_ = candidate;
    data->DeleteChars(static_cast<int>(tokenStart), cursor - static_cast<int>(tokenStart));
    data->InsertChars(static_cast<int>(tokenStart), candidate.c_str());
}

bool Console::MatchesFilter(const std::string& text, const std::string& filter) const
{
    if (filter.empty()) return true;
    std::string haystack = ToLowerAscii(text);
    std::string needle = ToLowerAscii(filter);
    if (haystack.find(needle) != std::string::npos) return true;
    // Simple wildcard matching using '*' and '?'
    size_t h = 0, n = 0, star = std::string::npos, match = 0;
    while (h < haystack.size()) {
        if (n < needle.size() && (needle[n] == '?' || needle[n] == haystack[h])) {
            ++h; ++n;
        } else if (n < needle.size() && needle[n] == '*') {
            star = n++;
            match = h;
        } else if (star != std::string::npos) {
            n = star + 1;
            h = ++match;
        } else {
            return false;
        }
    }
    while (n < needle.size() && needle[n] == '*') ++n;
    return n == needle.size();
}

std::string Console::ResolveScriptPath(const std::string& input) const
{
    if (input.empty()) return paths_.ScriptsDir();
    if (input.size() > 1 && input[1] == ':') return input;
    if (input.front() == '\\' || input.front() == '/') return input;
    return paths_.ScriptsDir() + "\\" + input;
}

std::string Console::RelativePathFor(const std::string& fullPath) const
{
    return fs::MakeRelative(paths_.ScriptsDir(), fullPath);
}

void Console::RefreshFiles()
{
    files_.clear();
    std::vector<fs::FileEntry> scanned;
    fs::ScanFiles(paths_.ScriptsDir(), scanned);
    for (const auto& entry : scanned) {
        if (_stricmp(entry.relativePath.c_str(), "moonloader.log") == 0) continue;
        ConsoleFileEntry file;
        file.fullPath = entry.fullPath;
        file.relativePath = entry.relativePath;
        file.size = entry.size;
        file.modified = entry.modified;
        files_.push_back(std::move(file));
    }
    std::sort(files_.begin(), files_.end(), [](const ConsoleFileEntry& a, const ConsoleFileEntry& b) {
        return ToLowerAscii(a.relativePath) < ToLowerAscii(b.relativePath);
    });
    filesDirty_ = false;
}

LuaScript* Console::FindScriptByQuery(const std::string& query) const
{
    if (query.empty()) return nullptr;
    bool numeric = true;
    for (char c : query) {
        if (!std::isdigit(static_cast<unsigned char>(c))) { numeric = false; break; }
    }
    if (numeric) {
        uint32_t id = static_cast<uint32_t>(std::strtoul(query.c_str(), nullptr, 10));
        if (LuaScript* script = engine_.FindScriptById(id)) return script;
    }
    if (LuaScript* script = engine_.FindScriptByName(query)) return script;
    for (LuaScript* script : engine_.GetScripts()) {
        if (!script) continue;
        if (fs::EqualsIgnoreCase(script->Path(), query) ||
            fs::EqualsIgnoreCase(script->Path(), ResolveScriptPath(query))) {
            return script;
        }
    }
    return nullptr;
}

void Console::SetEditorStatus(const std::string& status, ConsoleLevel level)
{
    editorStatus_ = status;
    editorStatusLevel_ = level;
}

bool Console::OpenEditorInternal(const std::string& fullPath)
{
    std::string content;
    std::string error;
    if (!fs::ReadTextFile(fullPath, content, error)) {
        Print("edit: " + error, ConsoleLevel::Error);
        SetEditorStatus(error, ConsoleLevel::Error);
        return false;
    }
    editorCrlf_ = content.find("\r\n") != std::string::npos;
    std::string normalized;
    normalized.reserve(content.size());
    for (size_t i = 0; i < content.size(); ++i) {
        if (content[i] == '\r' && i + 1 < content.size() && content[i + 1] == '\n') continue;
        normalized.push_back(content[i]);
    }
    editorPath_ = fullPath;
    editorRelative_ = RelativePathFor(fullPath);
    editorSaved_ = normalized;
    size_t capacity = std::max<size_t>(normalized.size() + 131072, 131072);
    editorBuffer_.assign(capacity, '\0');
    std::memcpy(editorBuffer_.data(), normalized.data(), normalized.size());
    editorBuffer_[normalized.size()] = '\0';
    editorDirty_ = false;
    editorFocus_ = false;
    SetEditorStatus("Loaded " + editorRelative_, ConsoleLevel::Info);
    filesDirty_ = true;
    SelectTab(2);
    Print("Editing " + editorRelative_, ConsoleLevel::Info);
    return true;
}

void Console::OpenEditor(const std::string& pathOrQuery)
{
    if (pathOrQuery.empty()) {
        SelectTab(2);
        if (editorPath_.empty()) Print("No file open. Use 'script edit <name>' or pick a file in Scripts.", ConsoleLevel::Warning);
        return;
    }
    std::string candidate = ResolveScriptPath(pathOrQuery);
    if (fs::Exists(candidate) && !fs::IsDirectory(candidate)) {
        OpenEditorInternal(candidate);
        return;
    }
    if (LuaScript* script = FindScriptByQuery(pathOrQuery)) {
        OpenEditorInternal(script->Path());
        return;
    }
    if (fs::Exists(pathOrQuery) && !fs::IsDirectory(pathOrQuery)) {
        OpenEditorInternal(pathOrQuery);
        return;
    }
    Print("edit: script/file not found: " + pathOrQuery, ConsoleLevel::Error);
}

bool Console::SaveEditor(bool reloadScript, bool silent)
{
    if (editorPath_.empty()) {
        if (!silent) Print("editor: no file open", ConsoleLevel::Warning);
        return false;
    }
    std::string content(editorBuffer_.data());
    if (editorCrlf_) {
        std::string converted;
        converted.reserve(content.size() + content.size() / 16);
        for (char c : content) {
            if (c == '\n') converted.push_back('\r');
            converted.push_back(c);
        }
        content.swap(converted);
    }
    std::string error;
    if (!fs::WriteTextFile(editorPath_, content, error)) {
        if (!silent) Print("save failed: " + error, ConsoleLevel::Error);
        SetEditorStatus("Save failed: " + error, ConsoleLevel::Error);
        return false;
    }
    std::string normalized(editorBuffer_.data());
    editorSaved_ = normalized;
    editorDirty_ = false;
    filesDirty_ = true;
    if (!silent) Print("Saved " + editorRelative_ + " (" + std::to_string(content.size()) + " bytes)",
                       ConsoleLevel::Success);
    SetEditorStatus("Saved " + editorRelative_, ConsoleLevel::Success);
    if (reloadScript) {
        LuaScript* existing = nullptr;
        for (LuaScript* script : engine_.GetScripts()) {
            if (script && fs::EqualsIgnoreCase(script->Path(), editorPath_)) {
                existing = script;
                break;
            }
        }
        if (existing) {
            std::string reloadError;
            if (engine_.ReloadScript(editorPath_, reloadError)) {
                if (!silent) Print("Reloaded script " + editorRelative_, ConsoleLevel::Success);
                SetEditorStatus("Saved and reloaded " + editorRelative_, ConsoleLevel::Success);
            } else {
                if (!silent) Print("reload failed: " + reloadError, ConsoleLevel::Error);
                SetEditorStatus("Reload failed: " + reloadError, ConsoleLevel::Error);
                return false;
            }
        } else {
            LuaScript* loaded = engine_.LoadScript(editorPath_);
            if (loaded) {
                if (!silent) Print("Loaded new script " + loaded->Name(), ConsoleLevel::Success);
                SetEditorStatus("Saved and loaded " + editorRelative_, ConsoleLevel::Success);
            } else {
                if (!silent) Print("load failed: " + editorRelative_, ConsoleLevel::Error);
                SetEditorStatus("Load failed: " + editorRelative_, ConsoleLevel::Error);
                return false;
            }
        }
    }
    return true;
}

void Console::RenderScriptsTab()
{
    if (filesDirty_) RefreshFiles();

    if (ImGui::Button("Refresh")) {
        filesDirty_ = true;
        RefreshFiles();
        Print("Refreshed script file list", ConsoleLevel::Debug);
    }
    ImGui::SameLine();
    if (ImGui::Button("Reload all scripts")) {
        engine_.ReloadAll();
        Print("Reloaded all scripts", ConsoleLevel::Success);
        selectedScriptId_ = 0;
    }
    ImGui::SameLine();
    if (ImGui::Button("New script")) {
        newScriptName_[0] = '\0';
        newScriptModal_ = true;
    }
    ImGui::SameLine();
    ImGui::TextDisabled("Loaded: %d   Files: %d", static_cast<int>(engine_.GetScripts().size()),
                        static_cast<int>(files_.size()));

    float splitHeight = std::max(ImGui::GetContentRegionAvail().y - 4.0f, 120.0f);
    if (ImGui::BeginTable("##scripts_split", 2,
                          ImGuiTableFlags_Resizable | ImGuiTableFlags_NoSavedSettings |
                          ImGuiTableFlags_BordersInnerV, ImVec2(0.0f, splitHeight))) {
        ImGui::TableSetupColumn("Loaded##col", ImGuiTableColumnFlags_WidthStretch, 0.56f);
        ImGui::TableSetupColumn("Files##col", ImGuiTableColumnFlags_WidthStretch, 0.44f);
        ImGui::TableNextRow();
        ImGui::TableNextColumn();

        std::vector<LuaScript*> scripts = engine_.GetScripts();
        ImGui::SetNextItemWidth(-FLT_MIN);
        ImGui::InputTextWithHint("##script_filter", "Filter loaded scripts...", scriptFilter_, sizeof(scriptFilter_));
        float buttonRow = ImGui::GetFrameHeightWithSpacing() + ImGui::GetTextLineHeightWithSpacing() + 8.0f;
        float tableHeight = std::max(ImGui::GetContentRegionAvail().y - buttonRow, 100.0f);
        if (ImGui::BeginTable("##loaded_scripts", 4,
                              ImGuiTableFlags_BordersInnerH | ImGuiTableFlags_RowBg |
                              ImGuiTableFlags_ScrollY | ImGuiTableFlags_NoSavedSettings |
                              ImGuiTableFlags_SizingStretchProp,
                              ImVec2(0.0f, tableHeight))) {
            ImGui::TableSetupColumn("ID", ImGuiTableColumnFlags_WidthFixed, 42.0f);
            ImGui::TableSetupColumn("Name", ImGuiTableColumnFlags_WidthStretch, 0.9f);
            ImGui::TableSetupColumn("Status", ImGuiTableColumnFlags_WidthFixed, 74.0f);
            ImGui::TableSetupColumn("File", ImGuiTableColumnFlags_WidthStretch, 1.0f);
            ImGui::TableHeadersRow();
            for (LuaScript* script : scripts) {
                if (!script) continue;
                if (!MatchesFilter(script->Name() + " " + script->Filename() + " " + script->Path(), scriptFilter_))
                    continue;
                ImGui::TableNextRow();
                ImGui::PushID(static_cast<int>(script->Id()));
                ImGui::TableSetColumnIndex(0);
                ImGui::Text("%u", script->Id());
                ImGui::TableSetColumnIndex(1);
                bool selected = selectedScriptId_ == script->Id();
                if (ImGui::Selectable(script->Name().c_str(), selected,
                                      ImGuiSelectableFlags_SpanAllColumns |
                                      ImGuiSelectableFlags_AllowDoubleClick)) {
                    selectedScriptId_ = script->Id();
                    if (ImGui::IsMouseDoubleClicked(0)) OpenEditorInternal(script->Path());
                }
                ImGui::TableSetColumnIndex(2);
                const char* status = script->IsFinished() ? "dead" : (script->IsPaused() ? "paused" : "running");
                ImVec4 color = script->IsFinished() ? LevelColor(ConsoleLevel::Error)
                    : (script->IsPaused() ? LevelColor(ConsoleLevel::Warning) : LevelColor(ConsoleLevel::Success));
                ImGui::PushStyleColor(ImGuiCol_Text, color);
                ImGui::TextUnformatted(status);
                ImGui::PopStyleColor();
                ImGui::TableSetColumnIndex(3);
                ImGui::TextUnformatted(script->Filename().c_str());
                ImGui::PopID();
            }
            ImGui::EndTable();
        }

        LuaScript* selected = selectedScriptId_ ? engine_.FindScriptById(selectedScriptId_) : nullptr;
        if (selected) {
            ImGui::TextDisabled("%s  |  id %u  |  %s", selected->Filename().c_str(), selected->Id(),
                                selected->IsPaused() ? "paused" : "running");
            if (ImGui::SmallButton("Pause")) {
                selected->Pause();
                Print("Paused script " + selected->Name(), ConsoleLevel::Success);
            }
            ImGui::SameLine();
            if (ImGui::SmallButton("Resume")) {
                selected->Resume();
                Print("Resumed script " + selected->Name(), ConsoleLevel::Success);
            }
            ImGui::SameLine();
            if (ImGui::SmallButton("Reload")) {
                std::string error;
                if (engine_.ReloadScript(selected->Path(), error)) {
                    Print("Reloaded script " + selected->Name(), ConsoleLevel::Success);
                    selectedScriptId_ = 0;
                } else {
                    Print("reload failed: " + error, ConsoleLevel::Error);
                }
            }
            ImGui::SameLine();
            if (ImGui::SmallButton("Unload")) {
                std::string name = selected->Name();
                if (engine_.UnloadScript(selected->Path())) {
                    Print("Unloaded script " + name, ConsoleLevel::Success);
                    selectedScriptId_ = 0;
                }
            }
            ImGui::SameLine();
            if (ImGui::SmallButton("Edit")) {
                OpenEditorInternal(selected->Path());
            }
        } else {
            ImGui::TextDisabled("Select a loaded script to manage it; double-click to edit.");
        }

        ImGui::TableNextColumn();
        ImGui::SetNextItemWidth(-FLT_MIN);
        ImGui::InputTextWithHint("##file_filter", "Filter files...", fileFilter_, sizeof(fileFilter_));
        float fileButtonRow = ImGui::GetFrameHeightWithSpacing() + ImGui::GetTextLineHeightWithSpacing() + 8.0f;
        float fileTableHeight = std::max(ImGui::GetContentRegionAvail().y - fileButtonRow, 100.0f);
        bool loadRequested = false;
        bool editRequested = false;
        if (ImGui::BeginTable("##script_files", 2,
                              ImGuiTableFlags_BordersInnerH | ImGuiTableFlags_RowBg |
                              ImGuiTableFlags_ScrollY | ImGuiTableFlags_NoSavedSettings |
                              ImGuiTableFlags_SizingStretchProp,
                              ImVec2(0.0f, fileTableHeight))) {
            ImGui::TableSetupColumn("File", ImGuiTableColumnFlags_WidthStretch, 1.0f);
            ImGui::TableSetupColumn("Size", ImGuiTableColumnFlags_WidthFixed, 68.0f);
            ImGui::TableHeadersRow();
            for (const auto& file : files_) {
                if (!MatchesFilter(file.relativePath, fileFilter_)) continue;
                ImGui::TableNextRow();
                ImGui::PushID(file.relativePath.c_str());
                ImGui::TableSetColumnIndex(0);
                bool selected = fs::EqualsIgnoreCase(selectedFile_, file.fullPath);
                if (ImGui::Selectable(file.relativePath.c_str(), selected,
                                      ImGuiSelectableFlags_SpanAllColumns |
                                      ImGuiSelectableFlags_AllowDoubleClick)) {
                    selectedFile_ = file.fullPath;
                    if (ImGui::IsMouseDoubleClicked(0)) editRequested = true;
                }
                ImGui::TableSetColumnIndex(1);
                ImGui::TextDisabled("%llu B", static_cast<unsigned long long>(file.size));
                ImGui::PopID();
            }
            ImGui::EndTable();
        }
        bool hasFile = !selectedFile_.empty() && fs::Exists(selectedFile_);
        if (!hasFile) ImGui::BeginDisabled();
        if (ImGui::SmallButton("Edit")) editRequested = true;
        ImGui::SameLine();
        if (ImGui::SmallButton("Load / Reload")) loadRequested = true;
        if (!hasFile) ImGui::EndDisabled();
        ImGui::SameLine();
        ImGui::TextDisabled("%s", hasFile ? fs::BaseName(selectedFile_).c_str() : "No file selected");

        if (editRequested && hasFile) OpenEditorInternal(selectedFile_);
        if (loadRequested && hasFile) {
            LuaScript* existing = nullptr;
            for (LuaScript* script : engine_.GetScripts()) {
                if (script && fs::EqualsIgnoreCase(script->Path(), selectedFile_)) {
                    existing = script;
                    break;
                }
            }
            if (existing) {
                std::string error;
                if (engine_.ReloadScript(selectedFile_, error))
                    Print("Reloaded script " + existing->Name(), ConsoleLevel::Success);
                else
                    Print("reload failed: " + error, ConsoleLevel::Error);
            } else {
                LuaScript* loaded = engine_.LoadScript(selectedFile_);
                if (loaded) Print("Loaded script " + loaded->Name(), ConsoleLevel::Success);
                else Print("load failed: " + selectedFile_, ConsoleLevel::Error);
            }
        }
        ImGui::EndTable();
    }
}

void Console::RenderNewScriptModal()
{
    if (newScriptModal_) {
        ImGui::OpenPopup("New Script##new_script_modal");
        newScriptModal_ = false;
    }
    bool open = true;
    ImGui::SetNextWindowSize(ImVec2(430.0f, 0.0f), ImGuiCond_Always);
    if (ImGui::BeginPopupModal("New Script##new_script_modal", &open, ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::TextUnformatted("Create a new Lua script in the scripts directory.");
        ImGui::Spacing();
        ImGui::SetNextItemWidth(-FLT_MIN);
        ImGui::InputTextWithHint("##new_script_name", "example.lua or subdir/example.lua",
                                 newScriptName_, sizeof(newScriptName_));
        ImGui::Spacing();
        if (ImGui::Button("Create", ImVec2(120.0f, 0.0f))) {
            std::string name = TrimText(newScriptName_);
            if (name.empty()) {
                Print("script new: file name is required", ConsoleLevel::Error);
            } else {
                if (name.find('.') == std::string::npos) name += ".lua";
                std::string fullPath = ResolveScriptPath(name);
                if (fs::Exists(fullPath)) {
                    Print("script new: file already exists: " + name, ConsoleLevel::Warning);
                } else {
                    std::string scriptName = fs::StripExtension(fs::BaseName(name));
                    std::string content =
                        "script_name(\"" + scriptName + "\")\n"
                        "script_author(\"\")\n"
                        "script_version(\"1.0\")\n\n"
                        "function main()\n"
                        "    while true do\n"
                        "        wait(1000)\n"
                        "    end\n"
                        "end\n";
                    std::string error;
                    if (fs::WriteTextFile(fullPath, content, error)) {
                        Print("Created " + RelativePathFor(fullPath), ConsoleLevel::Success);
                        filesDirty_ = true;
                        RefreshFiles();
                        selectedFile_ = fullPath;
                        ImGui::CloseCurrentPopup();
                        OpenEditorInternal(fullPath);
                    } else {
                        Print("script new: " + error, ConsoleLevel::Error);
                    }
                }
            }
        }
        ImGui::SameLine();
        if (ImGui::Button("Cancel", ImVec2(120.0f, 0.0f))) {
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }
    (void)open;
}

void Console::RenderEditorTab()
{
    if (editorPath_.empty()) {
        ImGui::Spacing();
        ImGui::TextDisabled("No file open.");
        ImGui::Spacing();
        ImGui::TextWrapped("Open a script from the Scripts tab (double-click), or use 'edit <file>' / 'script edit <name>'.");
        ImGui::Spacing();
        if (ImGui::Button("Browse scripts")) SelectTab(1);
        return;
    }

    ImGui::TextUnformatted(editorRelative_.c_str());
    ImGui::SameLine();
    if (editorDirty_) {
        ImGui::PushStyleColor(ImGuiCol_Text, LevelColor(ConsoleLevel::Warning));
        ImGui::TextUnformatted("* modified");
        ImGui::PopStyleColor();
    } else {
        ImGui::TextDisabled("saved");
    }
    ImGui::SameLine();
    ImGui::TextDisabled("(%s)", editorPath_.c_str());

    bool saveEnabled = editorDirty_;
    if (!saveEnabled) ImGui::BeginDisabled();
    if (ImGui::Button("Save")) SaveEditor(false);
    if (!saveEnabled) ImGui::EndDisabled();
    ImGui::SameLine();
    if (ImGui::Button("Save & Reload")) SaveEditor(true);
    ImGui::SameLine();
    if (ImGui::Button("Reload from disk")) {
        std::string path = editorPath_;
        if (OpenEditorInternal(path)) Print("Reloaded " + editorRelative_ + " from disk", ConsoleLevel::Info);
    }
    ImGui::SameLine();
    if (ImGui::Button("Close")) {
        if (editorDirty_) Print("Editor closed with unsaved changes (not saved): " + editorRelative_, ConsoleLevel::Warning);
        editorPath_.clear();
        editorRelative_.clear();
        editorSaved_.clear();
        editorBuffer_.clear();
        editorDirty_ = false;
        editorStatus_.clear();
    }
    ImGui::SameLine();
    ImGui::TextDisabled("Ctrl+S save | Ctrl+Enter save & reload");

    if (!editorStatus_.empty()) {
        ImGui::PushStyleColor(ImGuiCol_Text, LevelColor(editorStatusLevel_));
        ImGui::TextUnformatted(editorStatus_.c_str());
        ImGui::PopStyleColor();
    }

    if (ImGui::IsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows)) {
        if (ImGui::GetIO().KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_S, false)) SaveEditor(false);
        if (ImGui::GetIO().KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_Enter, false)) SaveEditor(true);
    }

    if (editorFocus_) {
        ImGui::SetKeyboardFocusHere();
        editorFocus_ = false;
    }
    ImGui::PushFont(nullptr, 15.0f);
    bool edited = ImGui::InputTextMultiline("##script_editor", editorBuffer_.data(),
                                            editorBuffer_.size(),
                                            ImVec2(-FLT_MIN, -FLT_MIN),
                                            ImGuiInputTextFlags_AllowTabInput);
    ImGui::PopFont();
    if (edited) {
        editorDirty_ = std::strcmp(editorBuffer_.data(), editorSaved_.c_str()) != 0;
    }
}

void Console::RenderStatusBar()
{
    ImGui::Separator();
    std::vector<LuaScript*> scripts = engine_.GetScripts();
    int paused = 0;
    for (LuaScript* script : scripts) if (script && script->IsPaused()) ++paused;
    const bool playerAvailable = game_.IsPlayerAvailable();
    ImGui::TextDisabled("LuaJIT %s", LUAJIT_VERSION);
    ImGui::SameLine();
    ImGui::TextDisabled("|");
    ImGui::SameLine();
    ImGui::TextDisabled("Scripts: %d", static_cast<int>(scripts.size()));
    if (paused > 0) {
        ImGui::SameLine();
        ImGui::TextDisabled("(paused: %d)", paused);
    }
    ImGui::SameLine();
    ImGui::TextDisabled("|");
    ImGui::SameLine();
    ImGui::PushStyleColor(ImGuiCol_Text, playerAvailable ? LevelColor(ConsoleLevel::Success)
                                                          : LevelColor(ConsoleLevel::Debug));
    ImGui::TextUnformatted(playerAvailable ? "Player: active" : "Player: menu");
    ImGui::PopStyleColor();
    ImGui::SameLine();
    ImGui::TextDisabled("|");
    ImGui::SameLine();
    ImGui::TextDisabled("FPS: %.0f", lastFps_);
    ImGui::SameLine();
    float hintWidth = ImGui::CalcTextSize("F1 close").x;
    ImGui::SameLine(std::max(ImGui::GetCursorPosX(), ImGui::GetWindowWidth() - hintWidth - 18.0f));
    ImGui::TextDisabled("F1 close");
}

bool Console::EvalLua(const std::string& code)
{
    lua_State* state = LuaStateHandle();
    if (!state) {
        Print("Lua evaluator is unavailable", ConsoleLevel::Error);
        return false;
    }
    std::string source = TrimText(code);
    if (source.empty()) {
        Print("lua: empty code", ConsoleLevel::Warning);
        return false;
    }
    if (source[0] == '=') source = "return " + source.substr(1);
    int top = lua_gettop(state);
    int status = luaL_loadbuffer(state, source.data(), source.size(), "=console");
    if (status != 0) {
        const char* message = lua_tostring(state, -1);
        Print(std::string("lua: ") + (message ? message : "load error"), ConsoleLevel::Error);
        lua_settop(state, top);
        return false;
    }
    std::string error;
    if (!luaState_->PCall(0, LUA_MULTRET, error)) {
        Print("lua: " + error, ConsoleLevel::Error);
        lua_settop(state, top);
        return false;
    }
    int resultCount = lua_gettop(state) - top;
    if (resultCount > 0) {
        std::string line;
        for (int i = 1; i <= resultCount; ++i) {
            if (i > 1) line += "\t";
            line += FormatLuaValue(state, top + i);
        }
        Print(line, ConsoleLevel::Output);
    }
    lua_settop(state, top);
    return true;
}

ConsoleLevel Console::ParseLevel(const std::string& level) const
{
    std::string value = ToLowerAscii(level);
    if (value == "input") return ConsoleLevel::Input;
    if (value == "info") return ConsoleLevel::Info;
    if (value == "success") return ConsoleLevel::Success;
    if (value == "warn" || value == "warning") return ConsoleLevel::Warning;
    if (value == "error" || value == "err") return ConsoleLevel::Error;
    if (value == "debug") return ConsoleLevel::Debug;
    return ConsoleLevel::Output;
}

} // namespace moonloader
