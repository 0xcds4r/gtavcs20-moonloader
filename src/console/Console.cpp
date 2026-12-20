#include "core/SafePatch.hpp"
#include "core/WindowFocus.hpp"
#include "Console.hpp"
#include "ai/AiBridge.hpp"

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
#include <cfloat>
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

namespace {

class ConsoleStateGuard {
public:
    explicit ConsoleStateGuard(CRITICAL_SECTION& cs) : cs_(cs) { EnterCriticalSection(&cs_); }
    ~ConsoleStateGuard() { LeaveCriticalSection(&cs_); }
    ConsoleStateGuard(const ConsoleStateGuard&) = delete;
    ConsoleStateGuard& operator=(const ConsoleStateGuard&) = delete;
private:
    CRITICAL_SECTION& cs_;
};

} // namespace

Console::Console(Logger& logger, ScriptEngine& engine, const GamePaths& paths, GameMemory& game)
    : logger_(logger), engine_(engine), paths_(paths), game_(game)
{
    InitializeCriticalSection(&logLock_);
    InitializeCriticalSection(&stateLock_);
}

Console::~Console()
{
    Shutdown();
    DeleteCriticalSection(&stateLock_);
    DeleteCriticalSection(&logLock_);
}

void Console::Initialize()
{
    draftsDir_ = paths_.ConfigDir() + "\\drafts";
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
    SaveAllDrafts();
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
    ConsoleStateGuard stateGuard(stateLock_);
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

    SYSTEMTIME now{};
    GetLocalTime(&now);
    char timestamp[16];
    std::snprintf(timestamp, sizeof(timestamp), "%02u:%02u:%02u",
                  static_cast<unsigned>(now.wHour), static_cast<unsigned>(now.wMinute),
                  static_cast<unsigned>(now.wSecond));
    EnterCriticalSection(&logLock_);
    for (auto& line : lines) {
        ConsoleEntry entry;
        entry.seq = nextSeq_++;
        entry.level = level;
        entry.timestamp = timestamp;
        entry.text = std::move(line);
        entries_.push_back(std::move(entry));
    }
    while (entries_.size() > kMaxEntries) entries_.pop_front();
    scrollToBottom_ = true;
    LeaveCriticalSection(&logLock_);

    if (level == ConsoleLevel::Error) logger_.Error("Console: " + text);
    else if (level == ConsoleLevel::Warning) logger_.Warning("Console: " + text);
}

void Console::AppendExternal(const std::string& text, ConsoleLevel level)
{
    SYSTEMTIME now{};
    GetLocalTime(&now);
    char timestamp[16];
    std::snprintf(timestamp, sizeof(timestamp), "%02u:%02u:%02u",
                  static_cast<unsigned>(now.wHour), static_cast<unsigned>(now.wMinute),
                  static_cast<unsigned>(now.wSecond));
    EnterCriticalSection(&logLock_);
    ConsoleEntry entry;
    entry.seq = nextSeq_++;
    entry.level = level;
    entry.timestamp = timestamp;
    entry.text = text;
    entries_.push_back(std::move(entry));
    while (entries_.size() > kMaxEntries) entries_.pop_front();
    scrollToBottom_ = true;
    LeaveCriticalSection(&logLock_);
}

void Console::Clear()
{
    ConsoleStateGuard stateGuard(stateLock_);
    EnterCriticalSection(&logLock_);
    entries_.clear();
    LeaveCriticalSection(&logLock_);
}

bool Console::Execute(const std::string& line)
{
    ConsoleStateGuard stateGuard(stateLock_);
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
    ConsoleStateGuard stateGuard(stateLock_);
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
    ConsoleStateGuard stateGuard(stateLock_);
    if (open_) return;
    open_ = true;
    focusInput_ = true;
    scrollToBottom_ = true;
    filesDirty_ = true;
}

void Console::Close()
{
    ConsoleStateGuard stateGuard(stateLock_);
    SaveAllDrafts();
    open_ = false;
    focusInput_ = false;
}

void Console::Toggle()
{
    ConsoleStateGuard stateGuard(stateLock_);
    if (open_) RequestCloseConsole();
    else Open();
}

void Console::RequestCloseConsole()
{
    ConsoleStateGuard stateGuard(stateLock_);
    if (HasDirtyEditors()) {
        confirmAction_ = ConfirmAction::CloseConsole;
        confirmEditorIndex_ = -1;
        confirmPopupRequested_ = true;
        return;
    }
    Close();
}

bool Console::HasDirtyEditors() const
{
    ConsoleStateGuard stateGuard(stateLock_);
    for (const auto& editor : editors_) if (editor && editor->IsDirty()) return true;
    return false;
}

void Console::SelectTab(int tab)
{
    ConsoleStateGuard stateGuard(stateLock_);
    activeTab_ = tab;
    tabRequest_ = tab;
    if (tab == 0) focusInput_ = true;
    if (tab == 1) filesDirty_ = true;
}

void Console::PollToggleKey()
{
    bool down = IsOwnWindowFocused() && (GetAsyncKeyState(VK_F1) & 0x8000) != 0;
    if (down && !prevF1Down_) Toggle();
    prevF1Down_ = down;
}

void Console::Render()
{
    ConsoleStateGuard stateGuard(stateLock_);
    if (!open_) {
        ImGuiLayer::SetOverlayCapture(false);
        return;
    }
    ImGuiLayer::SetOverlayCapture(true);
    lastFps_ = ImGui::GetIO().Framerate;
    RenderWindow();
}

void Console::RenderDisabled()
{
    renderDisabled_ = true;
    Render();
    renderDisabled_ = false;
}

namespace {

constexpr uint32_t kColBg = 0x0c0916;
constexpr uint32_t kColPane = 0x130f20;
constexpr uint32_t kColRaise = 0x1c1633;
constexpr uint32_t kColLine = 0x2b2347;
constexpr uint32_t kColText = 0xece8f8;
constexpr uint32_t kColDim = 0x8c82ab;
constexpr uint32_t kColPink = 0xff5c93;
constexpr uint32_t kColTeal = 0x35e0c8;
constexpr uint32_t kColAmber = 0xffb454;
constexpr uint32_t kColRed = 0xff5468;
constexpr uint32_t kColBlue = 0x9aa3c7;
constexpr uint32_t kColMuted = 0x5d5480;
constexpr uint32_t kColGreen = 0x5ee6a0;
constexpr uint32_t kColLineHover = 0x4a3c78;

ImVec4 Col(uint32_t rgb, float alpha = 1.0f)
{
    return ImVec4(((rgb >> 16) & 0xFF) / 255.0f, ((rgb >> 8) & 0xFF) / 255.0f,
                  (rgb & 0xFF) / 255.0f, alpha);
}

ImU32 U32(uint32_t rgb, float alpha = 1.0f)
{
    return IM_COL32((rgb >> 16) & 0xFF, (rgb >> 8) & 0xFF, rgb & 0xFF,
                    static_cast<int>(alpha * 255.0f));
}

struct ThemeColor {
    ImGuiCol index;
    ImVec4 color;
};

const ThemeColor kThemeColors[] = {
    { ImGuiCol_Text, Col(kColText) },
    { ImGuiCol_TextDisabled, Col(kColDim) },
    { ImGuiCol_WindowBg, Col(0x0f0b1b, 0.91f) },
    { ImGuiCol_ChildBg, Col(kColPane, 0.0f) },
    { ImGuiCol_PopupBg, Col(kColPane, 0.98f) },
    { ImGuiCol_Border, Col(kColLine) },
    { ImGuiCol_FrameBg, Col(kColBg) },
    { ImGuiCol_FrameBgHovered, Col(kColRaise) },
    { ImGuiCol_FrameBgActive, Col(kColRaise) },
    { ImGuiCol_Button, Col(kColRaise) },
    { ImGuiCol_ButtonHovered, Col(0x251d45) },
    { ImGuiCol_ButtonActive, Col(0x302659) },
    { ImGuiCol_Tab, Col(0x171226) },
    { ImGuiCol_TabHovered, Col(0x241c3a) },
    { ImGuiCol_TabSelected, Col(kColRaise) },
    { ImGuiCol_Header, Col(kColRaise) },
    { ImGuiCol_HeaderHovered, Col(0x251d45) },
    { ImGuiCol_HeaderActive, Col(0x302659) },
    { ImGuiCol_Separator, Col(kColLine) },
    { ImGuiCol_ScrollbarBg, Col(kColBg, 0.0f) },
    { ImGuiCol_ScrollbarGrab, Col(kColLine) },
    { ImGuiCol_ScrollbarGrabHovered, Col(kColLineHover) },
    { ImGuiCol_ScrollbarGrabActive, Col(kColPink) },
    { ImGuiCol_CheckMark, Col(kColPink) },
    { ImGuiCol_SliderGrab, Col(kColPink) },
    { ImGuiCol_TableHeaderBg, Col(kColPane, 0.0f) },
    { ImGuiCol_TableBorderLight, Col(kColLine) },
    { ImGuiCol_TableBorderStrong, Col(kColLine) },
    { ImGuiCol_TableRowBg, Col(0x000000, 0.0f) },
    { ImGuiCol_TableRowBgAlt, Col(0x000000, 0.0f) },
    { ImGuiCol_ModalWindowDimBg, Col(0x04020a, 0.60f) },
};

void PushConsoleTheme()
{
    for (const auto& entry : kThemeColors) ImGui::PushStyleColor(entry.index, entry.color);
}

void PopConsoleTheme()
{
    for (size_t i = 0; i < sizeof(kThemeColors) / sizeof(kThemeColors[0]); ++i) ImGui::PopStyleColor();
}

bool AccentButton(const char* label, bool primary = false)
{
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(12.0f, 6.0f));
    ImGui::PushStyleColor(ImGuiCol_Button, primary ? Col(kColPink) : Col(kColRaise));
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, primary ? Col(0xff77a6) : Col(0x251d45));
    ImGui::PushStyleColor(ImGuiCol_ButtonActive, primary ? Col(0xe64a82) : Col(0x302659));
    ImGui::PushStyleColor(ImGuiCol_Border, primary ? Col(kColPink) : Col(kColLine));
    ImGui::PushStyleColor(ImGuiCol_Text, primary ? Col(0x1a0612) : Col(kColText));
    bool pressed = ImGui::Button(label);
    ImGui::PopStyleColor(5);
    ImGui::PopStyleVar();
    return pressed;
}

bool DangerButton(const char* label)
{
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(12.0f, 6.0f));
    ImGui::PushStyleColor(ImGuiCol_Button, Col(kColRed, 0.08f));
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, Col(kColRed, 0.22f));
    ImGui::PushStyleColor(ImGuiCol_ButtonActive, Col(kColRed, 0.32f));
    ImGui::PushStyleColor(ImGuiCol_Border, Col(kColRed, 0.60f));
    ImGui::PushStyleColor(ImGuiCol_Text, Col(kColRed));
    bool pressed = ImGui::Button(label);
    ImGui::PopStyleColor(5);
    ImGui::PopStyleVar();
    return pressed;
}

void DrawFileStatePill(ImDrawList* dl, ImVec2 pos, bool dirty, float& outWidth)
{
    const char* text = dirty ? "modified" : "saved";
    ImVec2 ts = ImGui::CalcTextSize(text);
    float w = 10.0f + 6.0f + 6.0f + ts.x + 10.0f;
    float h = ts.y + 7.0f;
    uint32_t accent = dirty ? kColAmber : kColBlue;
    ImU32 fill = dirty ? U32(kColAmber, 0.16f) : U32(kColRaise, 0.75f);
    ImU32 border = dirty ? U32(kColAmber, 0.60f) : U32(kColLine);
    dl->AddRectFilled(pos, ImVec2(pos.x + w, pos.y + h), fill, h * 0.5f);
    dl->AddRect(pos, ImVec2(pos.x + w, pos.y + h), border, h * 0.5f, 0, 1.0f);
    dl->AddCircleFilled(ImVec2(pos.x + 13.0f, pos.y + h * 0.5f), 3.0f, U32(accent), 12);
    dl->AddText(ImVec2(pos.x + 21.0f, pos.y + (h - ts.y) * 0.5f), U32(accent), text);
    outWidth = w;
}

std::string NormalizeEditorText(const std::string& input)
{
    std::string normalized;
    normalized.reserve(input.size() + 16);
    int column = 0;
    for (size_t i = 0; i < input.size(); ++i) {
        char c = input[i];
        if (c == '\r') {
            if (i + 1 < input.size() && input[i + 1] == '\n') continue;
            c = '\n';
        }
        if (c == '\n') { normalized.push_back(c); column = 0; }
        else if (c == '\t') {
            int spaces = 4 - (column % 4);
            normalized.append(static_cast<size_t>(spaces), ' ');
            column += spaces;
        } else { normalized.push_back(c); ++column; }
    }
    return normalized;
}

bool ChipButton(const char* label, bool active, int count = -1)
{
    std::string id = std::string("##chip_") + label;
    ImVec2 textSize = ImGui::CalcTextSize(label);
    char countText[24] = {};
    float countWidth = 0.0f;
    if (count >= 0) {
        std::snprintf(countText, sizeof(countText), "%d", count);
        countWidth = ImGui::CalcTextSize(countText).x + 6.0f;
    }
    ImVec2 size(textSize.x + 22.0f + countWidth, textSize.y + 12.0f);
    ImVec2 p = ImGui::GetCursorScreenPos();
    ImGui::InvisibleButton(id.c_str(), size);
    bool hovered = ImGui::IsItemHovered();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImU32 bg = active ? U32(kColRaise) : (hovered ? U32(kColRaise, 0.5f) : U32(kColBg, 0.0f));
    dl->AddRectFilled(p, ImVec2(p.x + size.x, p.y + size.y), bg, size.y * 0.5f);
    dl->AddRect(p, ImVec2(p.x + size.x, p.y + size.y),
                active ? U32(kColLineHover) : U32(kColLine), size.y * 0.5f, 0, 1.0f);
    ImVec2 tp(p.x + 11.0f, p.y + (size.y - textSize.y) * 0.5f);
    dl->AddText(tp, U32(active ? kColText : kColDim), label);
    if (count >= 0) {
        dl->AddText(ImVec2(tp.x + textSize.x + 6.0f, tp.y), U32(active ? kColText : kColDim, 0.65f), countText);
    }
    return ImGui::IsItemClicked();
}

float KbdWidth(const char* text)
{
    return ImGui::CalcTextSize(text).x + 14.0f;
}

void DrawKbdAt(ImDrawList* dl, ImVec2 pos, const char* text)
{
    ImVec2 ts = ImGui::CalcTextSize(text);
    float w = ts.x + 14.0f;
    float h = ts.y + 4.0f;
    dl->AddRect(pos, ImVec2(pos.x + w, pos.y + h), U32(kColLine), 5.0f, 0, 1.0f);
    dl->AddText(ImVec2(pos.x + 7.0f, pos.y + 1.0f), U32(kColDim), text);
}

void DrawMoon(ImDrawList* dl, ImVec2 center, float radius, ImU32 fg, ImU32 bg)
{
    dl->AddCircleFilled(center, radius, fg, 24);
    dl->AddCircleFilled(ImVec2(center.x + radius * 0.56f, center.y), radius, bg, 24);
}

void DrawCloseIcon(ImDrawList* dl, ImVec2 center, float size, ImU32 color)
{
    float h = size * 0.5f;
    dl->AddLine(ImVec2(center.x - h, center.y - h), ImVec2(center.x + h, center.y + h), color, 1.6f);
    dl->AddLine(ImVec2(center.x + h, center.y - h), ImVec2(center.x - h, center.y + h), color, 1.6f);
}

void DrawFullscreenIcon(ImDrawList* dl, ImVec2 center, float size, ImU32 color, bool fullscreen)
{
    if (!fullscreen) {
        float e = size * 0.34f;
        float l = size * 0.24f;
        const float sx[2] = { -1.0f, 1.0f };
        const float sy[2] = { -1.0f, 1.0f };
        for (float x : sx) {
            for (float y : sy) {
                ImVec2 p(center.x + x * e, center.y + y * e);
                dl->AddLine(p, ImVec2(p.x - x * l, p.y), color, 1.6f);
                dl->AddLine(p, ImVec2(p.x, p.y - y * l), color, 1.6f);
            }
        }
    } else {
        dl->AddRect(ImVec2(center.x - 7.0f, center.y - 4.0f),
                    ImVec2(center.x + 3.0f, center.y + 6.0f), color, 1.5f, 0, 1.5f);
        dl->AddRect(ImVec2(center.x - 3.0f, center.y - 6.0f),
                    ImVec2(center.x + 7.0f, center.y + 4.0f), color, 1.5f, 0, 1.5f);
    }
}

void DrawNavIcon(ImDrawList* dl, int icon, ImVec2 center, float size, ImU32 color)
{
    float s = size / 24.0f;
    ImVec2 o(center.x - size * 0.5f, center.y - size * 0.5f);
    auto pt = [&](float x, float y) { return ImVec2(o.x + x * s, o.y + y * s); };
    if (icon == 0) {
        dl->AddLine(pt(4, 6), pt(10, 12), color, 1.8f);
        dl->AddLine(pt(10, 12), pt(4, 18), color, 1.8f);
        dl->AddLine(pt(12, 18), pt(20, 18), color, 1.8f);
    } else if (icon == 1) {
        dl->AddLine(pt(4, 6), pt(20, 6), color, 1.8f);
        dl->AddLine(pt(4, 12), pt(20, 12), color, 1.8f);
        dl->AddLine(pt(4, 18), pt(14, 18), color, 1.8f);
    } else if (icon == 2) {
        dl->AddLine(pt(8, 7), pt(3, 12), color, 1.8f);
        dl->AddLine(pt(3, 12), pt(8, 17), color, 1.8f);
        dl->AddLine(pt(16, 7), pt(21, 12), color, 1.8f);
        dl->AddLine(pt(21, 12), pt(16, 17), color, 1.8f);
    } else {
        dl->AddCircle(pt(6, 12), 2.6f * s, color, 12, 1.7f);
        dl->AddCircle(pt(18, 12), 2.6f * s, color, 12, 1.7f);
        dl->AddLine(pt(8.6f, 12), pt(15.4f, 12), color, 1.7f);
        dl->AddLine(pt(12, 9.4f), pt(12, 6.5f), color, 1.7f);
        dl->AddLine(pt(12, 14.6f), pt(12, 17.5f), color, 1.7f);
    }
}

bool NavButton(const char* id, const char* label, int icon, bool active,
               const char* badge, bool showDot)
{
    float w = ImGui::GetContentRegionAvail().x;
    float h = 36.0f;
    ImVec2 p = ImGui::GetCursorScreenPos();
    ImGui::InvisibleButton(id, ImVec2(w, h));
    bool hovered = ImGui::IsItemHovered();
    bool clicked = ImGui::IsItemClicked();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    if (active) dl->AddRectFilled(p, ImVec2(p.x + w, p.y + h), U32(kColRaise), 10.0f);
    else if (hovered) dl->AddRectFilled(p, ImVec2(p.x + w, p.y + h), U32(kColRaise, 0.45f), 10.0f);
    if (active) {
        dl->AddRectFilled(ImVec2(p.x, p.y + 8.0f), ImVec2(p.x + 3.0f, p.y + h - 8.0f), U32(kColPink), 2.0f);
    }
    ImU32 color = U32(active ? kColText : (hovered ? kColText : kColDim));
    DrawNavIcon(dl, icon, ImVec2(p.x + 22.0f, p.y + h * 0.5f), 16.0f, color);
    ImVec2 ts = ImGui::CalcTextSize(label);
    dl->AddText(ImVec2(p.x + 40.0f, p.y + (h - ts.y) * 0.5f), color, label);
    if (badge && badge[0]) {
        ImVec2 bs = ImGui::CalcTextSize(badge);
        float bw = std::max(22.0f, bs.x + 14.0f);
        float bx = p.x + w - 10.0f - bw;
        float by = p.y + (h - 18.0f) * 0.5f;
        dl->AddRectFilled(ImVec2(bx, by), ImVec2(bx + bw, by + 18.0f), U32(kColLine), 9.0f);
        dl->AddText(ImVec2(bx + (bw - bs.x) * 0.5f, by + (18.0f - bs.y) * 0.5f), U32(kColText), badge);
    }
    if (showDot) {
        dl->AddCircleFilled(ImVec2(p.x + w - 16.0f, p.y + h * 0.5f), 3.5f, U32(kColAmber), 16);
    }
    return clicked;
}

void DrawRowText(ImDrawList* dl, ImVec2 pos, uint32_t color, const char* text,
                 float maxWidth)
{
    if (!text || !text[0]) return;
    ImVec2 ts = ImGui::CalcTextSize(text);
    if (ts.x <= maxWidth) {
        dl->AddText(pos, U32(color), text);
    } else {
        std::string clipped = text;
        while (!clipped.empty() && ImGui::CalcTextSize((clipped + "...").c_str()).x > maxWidth)
            clipped.pop_back();
        clipped += "...";
        dl->AddText(pos, U32(color), clipped.c_str());
    }
}

float ButtonTextWidth(const char* label)
{
    return ImGui::CalcTextSize(label).x + 24.0f;
}

void CopyTextToClipboard(const std::string& text)
{
    if (!OpenClipboard(nullptr)) return;
    EmptyClipboard();
    size_t size = text.size() + 1;
    HGLOBAL memory = GlobalAlloc(GMEM_MOVEABLE, size);
    if (memory) {
        void* data = GlobalLock(memory);
        if (data) {
            std::memcpy(data, text.c_str(), size);
            GlobalUnlock(memory);
            if (!SetClipboardData(CF_TEXT, memory)) GlobalFree(memory);
        } else {
            GlobalFree(memory);
        }
    }
    CloseClipboard();
}

} // namespace

void Console::RenderWindow()
{
    ImGuiViewport* viewport = ImGui::GetMainViewport();
    ImVec2 viewPos = viewport->Pos;
    ImVec2 viewSize = viewport->Size;

    ImDrawList* backdrop = ImGui::GetBackgroundDrawList();
    backdrop->AddRectFilled(viewPos, ImVec2(viewPos.x + viewSize.x, viewPos.y + viewSize.y),
                            IM_COL32(4, 7, 12, 140));

    float width = fullscreen_ ? viewSize.x : std::min(std::max(viewSize.x * 0.94f, 760.0f), 1120.0f);
    float height = fullscreen_ ? viewSize.y : std::min(std::max(viewSize.y * 0.90f, 480.0f), 720.0f);
    ImVec2 center(viewPos.x + viewSize.x * 0.5f, viewPos.y + viewSize.y * 0.5f);
    ImGui::SetNextWindowSize(ImVec2(width, height), ImGuiCond_Always);
    if (fullscreen_) ImGui::SetNextWindowPos(viewPos, ImGuiCond_Always, ImVec2(0.0f, 0.0f));
    else ImGui::SetNextWindowPos(center, ImGuiCond_Always, ImVec2(0.5f, 0.5f));

    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, fullscreen_ ? 0.0f : 16.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, fullscreen_ ? 0.0f : 1.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 8.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_PopupRounding, 14.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_ScrollbarRounding, 6.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_GrabRounding, 5.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(10.0f, 6.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(8.0f, 8.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_ItemInnerSpacing, ImVec2(6.0f, 6.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_CellPadding, ImVec2(0.0f, 0.0f));
    PushConsoleTheme();

    ImGui::Begin("##moonloader_console", nullptr,
                 ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoCollapse |
                 ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoSavedSettings |
                 ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
    if (renderDisabled_) {
        ImGui::PushStyleVar(ImGuiStyleVar_DisabledAlpha, 1.0f);
        ImGui::PushStyleColor(ImGuiCol_TextDisabled, Col(kColText));
        ImGui::BeginDisabled(true);
    }

    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImVec2 winPos = ImGui::GetWindowPos();
    ImVec2 winSize = ImGui::GetWindowSize();

    // Top accent bar: pink -> amber -> teal.
    dl->AddRectFilledMultiColor(ImVec2(winPos.x, winPos.y), ImVec2(winPos.x + winSize.x * 0.55f, winPos.y + 3.0f),
                                U32(kColPink), U32(kColAmber), U32(kColAmber), U32(kColPink));
    dl->AddRectFilledMultiColor(ImVec2(winPos.x + winSize.x * 0.55f, winPos.y), ImVec2(winPos.x + winSize.x, winPos.y + 3.0f),
                                U32(kColAmber), U32(kColTeal), U32(kColTeal), U32(kColAmber));

    const float headerHeight = 46.0f;
    const float statusHeight = 30.0f;
    const float bodyY = 3.0f + headerHeight;

    ImGui::SetCursorPos(ImVec2(0.0f, 3.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(0.0f, 0.0f));
    ImGui::PushStyleColor(ImGuiCol_ChildBg, Col(kColPane, 0.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_ChildBorderSize, 0.0f);
    if (ImGui::BeginChild("##console_header", ImVec2(0.0f, headerHeight), ImGuiChildFlags_None,
                          ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse)) {
        float centerY = winPos.y + 3.0f + headerHeight * 0.5f;
        float textX = winPos.x + 18.0f;
        DrawMoon(dl, ImVec2(textX + 8.0f, centerY), 8.0f, U32(kColAmber), U32(0x0f0b1b));
        textX += 16.0f + 10.0f;

        ImGui::PushFont(nullptr, 14.0f);
        float titleH = ImGui::GetFontSize();
        ImGui::SetCursorScreenPos(ImVec2(textX, centerY - titleH * 0.5f - 1.0f));
        ImGui::TextUnformatted("MoonLoader");
        float titleW = ImGui::CalcTextSize("MoonLoader").x;
        ImGui::PopFont();

        std::string crumb = activeTab_ == 0 ? "Console"
            : (activeTab_ == 1 ? "Scripts"
            : (activeTab_ == 2 ? "Editor" : "Live Edit"));
        if (activeTab_ == 2) {
            if (const CodeEditor* active = ActiveEditor()) crumb += " / " + active->FileName();
        }
        float crumbX = textX + titleW + 10.0f;
        float crumbH = ImGui::GetFontSize();
        ImGui::SetCursorScreenPos(ImVec2(crumbX, centerY - crumbH * 0.5f - 1.0f));
        ImGui::TextDisabled("%s", crumb.c_str());

        float rightEdge = winPos.x + winSize.x - 12.0f;
        ImVec2 closePos(rightEdge - 28.0f, centerY - 14.0f);
        ImVec2 fullscreenPos(closePos.x - 6.0f - 28.0f, centerY - 14.0f);

        ImGui::SetCursorScreenPos(fullscreenPos);
        ImGui::InvisibleButton("##console_fullscreen", ImVec2(28.0f, 28.0f));
        bool fullscreenHovered = ImGui::IsItemHovered();
        if (fullscreenHovered) {
            dl->AddRectFilled(fullscreenPos,
                              ImVec2(fullscreenPos.x + 28.0f, fullscreenPos.y + 28.0f),
                              U32(kColRaise), 8.0f);
        }
        DrawFullscreenIcon(dl, ImVec2(fullscreenPos.x + 14.0f, fullscreenPos.y + 14.0f), 16.0f,
                           U32(fullscreenHovered ? kColText : kColDim), fullscreen_);
        if (ImGui::IsItemClicked()) fullscreen_ = !fullscreen_;
        if (fullscreenHovered) ImGui::SetTooltip(fullscreen_ ? "Exit fullscreen" : "Fullscreen");

        ImGui::SetCursorScreenPos(closePos);
        ImGui::InvisibleButton("##console_close", ImVec2(28.0f, 28.0f));
        bool closeHovered = ImGui::IsItemHovered();
        if (closeHovered) {
            dl->AddRectFilled(closePos, ImVec2(closePos.x + 28.0f, closePos.y + 28.0f), U32(kColRaise), 8.0f);
        }
        DrawCloseIcon(dl, ImVec2(closePos.x + 14.0f, closePos.y + 14.0f), 12.0f,
                      U32(closeHovered ? kColText : kColDim));
        if (ImGui::IsItemClicked()) RequestCloseConsole();
        if (closeHovered) ImGui::SetTooltip("Close");

        float f1Width = KbdWidth("F1");
        float f1Height = ImGui::CalcTextSize("F1").y + 4.0f;
        ImVec2 f1Pos(fullscreenPos.x - 10.0f - f1Width, centerY - f1Height * 0.5f);
        DrawKbdAt(dl, f1Pos, "F1");
    }
    ImGui::EndChild();
    ImGui::PopStyleVar(3);
    ImGui::PopStyleColor();

    float headerBottom = winPos.y + bodyY;
    dl->AddLine(ImVec2(winPos.x, headerBottom), ImVec2(winPos.x + winSize.x, headerBottom), U32(kColLine), 1.0f);

    float bodyHeight = winSize.y - bodyY - statusHeight;
    if (bodyHeight < 100.0f) bodyHeight = 100.0f;
    const float navWidth = 208.0f;

    ImGui::SetCursorPos(ImVec2(0.0f, bodyY));
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(0.0f, 0.0f));

    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(12.0f, 16.0f));
    ImGui::PushStyleColor(ImGuiCol_ChildBg, Col(kColPane, 0.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_ChildBorderSize, 0.0f);
    if (ImGui::BeginChild("##console_nav", ImVec2(navWidth, bodyHeight), ImGuiChildFlags_AlwaysUseWindowPadding,
                          ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse)) {
        ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(0.0f, 4.0f));
        char scriptCount[24];
        std::snprintf(scriptCount, sizeof(scriptCount), "%d",
                      static_cast<int>(engine_.GetScripts().size()));
        if (NavButton("##nav_console", "Console", 0, activeTab_ == 0, nullptr, false)) SelectTab(0);
        if (NavButton("##nav_scripts", "Scripts", 1, activeTab_ == 1, scriptCount, false)) SelectTab(1);
        if (NavButton("##nav_editor", "Editor", 2, activeTab_ == 2, nullptr, HasDirtyEditors())) SelectTab(2);
        const char* liveBadge = ai_ ? (ai_->IsRunning() ? "ON" : "OFF") : "N/A";
        if (NavButton("##nav_live", "Live Edit", 3, activeTab_ == 3, liveBadge, false)) SelectTab(3);
        ImGui::PopStyleVar();

        struct HintLine { const char* key; const char* desc; };
        std::vector<HintLine> hints;
        hints.reserve(6);
        auto addHint = [&hints](const char* key, const char* desc) {
            hints.push_back(HintLine{key, desc});
        };
        if (activeTab_ == 0) {
            addHint("Tab", "complete");
            addHint("Up/Dn", "history");
            addHint("F1", "close");
        } else if (activeTab_ == 1) {
            addHint("Dbl click", "edit");
            addHint("F1", "close");
        } else if (activeTab_ == 2) {
            addHint("Tab", "indent");
            addHint("Ctrl+S", "save");
            addHint("Ctrl+Enter", "save & reload");
            addHint("Ctrl+F", "find");
            addHint("Ctrl+H", "replace");
            addHint("Ctrl+G", "goto line");
        } else {
            addHint("HTTP", "127.0.0.1");
            addHint("Loopback", "only");
            addHint("F1", "close");
        }
        float rowH = 20.0f;
        float hintHeight = hints.size() * rowH + 2.0f;
        float avail = ImGui::GetContentRegionAvail().y;
        if (avail > hintHeight) ImGui::Dummy(ImVec2(0.0f, avail - hintHeight));
        ImVec2 hp = ImGui::GetCursorScreenPos();
        float maxKeyWidth = 0.0f;
        for (const auto& hint : hints) maxKeyWidth = std::max(maxKeyWidth, KbdWidth(hint.key));
        float navContentWidth = ImGui::GetContentRegionAvail().x;
        for (size_t i = 0; i < hints.size(); ++i) {
            float y = hp.y + static_cast<float>(i) * rowH;
            DrawKbdAt(dl, ImVec2(hp.x, y), hints[i].key);
            float descX = maxKeyWidth + 8.0f;
            DrawRowText(dl, ImVec2(hp.x + descX, y + 2.0f), kColDim, hints[i].desc,
                        std::max(navContentWidth - descX, 30.0f));
        }
    }
    ImGui::EndChild();
    ImGui::PopStyleVar(2);
    ImGui::PopStyleColor();

    ImGui::SameLine(0.0f, 0.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(24.0f, 18.0f));
    ImGui::PushStyleColor(ImGuiCol_ChildBg, Col(kColPane, 0.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_ChildBorderSize, 0.0f);
    if (ImGui::BeginChild("##console_main", ImVec2(0.0f, bodyHeight), ImGuiChildFlags_AlwaysUseWindowPadding,
                          ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse)) {
        if (activeTab_ == 0) RenderConsoleTab();
        else if (activeTab_ == 1) RenderScriptsTab();
        else if (activeTab_ == 2) RenderEditorTab();
        else RenderLiveEditTab();
    }
    ImGui::EndChild();
    ImGui::PopStyleVar(2);
    ImGui::PopStyleColor();
    ImGui::PopStyleVar();

    dl->AddLine(ImVec2(winPos.x + navWidth, headerBottom),
                ImVec2(winPos.x + navWidth, headerBottom + bodyHeight), U32(kColLine), 1.0f);

    ImGui::SetCursorPos(ImVec2(0.0f, bodyY + bodyHeight));
    RenderNewScriptModal();
    RenderGotoModal();
    RenderConfirmModal();
    RenderStatusBar();
    if (renderDisabled_) {
        ImGui::EndDisabled();
        ImGui::PopStyleColor();
        ImGui::PopStyleVar();
    }

    ImGui::End();
    PopConsoleTheme();
    ImGui::PopStyleVar(11);
}

void Console::RenderConsoleTab()
{
    ImGui::Dummy(ImVec2(0.0f, 6.0f));
    int warningCount = 0;
    int errorCount = 0;
    {
        EnterCriticalSection(&logLock_);
        for (const auto& entry : entries_) {
            if (entry.level == ConsoleLevel::Warning) ++warningCount;
            else if (entry.level == ConsoleLevel::Error) ++errorCount;
        }
        LeaveCriticalSection(&logLock_);
    }

    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(8.0f, 0.0f));
    if (ChipButton("All", consoleFilter_ == 0)) consoleFilter_ = 0;
    ImGui::SameLine();
    if (ChipButton("Info", consoleFilter_ == 1)) consoleFilter_ = 1;
    ImGui::SameLine();
    if (ChipButton("Warnings", consoleFilter_ == 2, warningCount)) consoleFilter_ = 2;
    ImGui::SameLine();
    if (ChipButton("Errors", consoleFilter_ == 3, errorCount)) consoleFilter_ = 3;

    float buttonsWidth = ButtonTextWidth("Clear") + 8.0f + ButtonTextWidth("Copy output") +
                         8.0f + ButtonTextWidth("Help");
    float targetX = ImGui::GetWindowWidth() - 24.0f - buttonsWidth;
    ImGui::SameLine(std::max(ImGui::GetCursorPosX(), targetX));
    if (AccentButton("Clear")) Clear();
    ImGui::SameLine();
    if (AccentButton("Copy output")) {
        std::string text;
        EnterCriticalSection(&logLock_);
        for (const auto& entry : entries_) {
            text += entry.timestamp;
            text += "  ";
            text += entry.text;
            text += "\n";
        }
        LeaveCriticalSection(&logLock_);
        ImGui::SetClipboardText(text.c_str());
    }
    ImGui::SameLine();
    if (AccentButton("Help")) Execute("help");
    ImGui::PopStyleVar();

    ImGui::Dummy(ImVec2(0.0f, 10.0f));

    const float inputFrameHeight = 38.0f;
    const float gap = 10.0f;
    float logHeight = ImGui::GetContentRegionAvail().y - inputFrameHeight - gap;
    if (logHeight < 60.0f) logHeight = 60.0f;

    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(14.0f, 8.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, 12.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_ChildBorderSize, 1.0f);
    ImGui::PushStyleColor(ImGuiCol_ChildBg, Col(kColBg));
    ImGui::PushStyleColor(ImGuiCol_Border, Col(kColLine));
    if (ImGui::BeginChild("##console_output", ImVec2(0.0f, logHeight), ImGuiChildFlags_Borders,
                          ImGuiWindowFlags_NoScrollWithMouse)) {
        ImDrawList* dl = ImGui::GetWindowDrawList();
        ImVec2 windowPos = ImGui::GetWindowPos();
        float windowWidth = ImGui::GetWindowSize().x;
        float lineH = ImGui::GetTextLineHeight();
        float tsWidth = ImGui::CalcTextSize("00:00:00").x;
        int rendered = 0;

        EnterCriticalSection(&logLock_);
        for (const auto& entry : entries_) {
            bool visible = entry.level == ConsoleLevel::Input || consoleFilter_ == 0;
            if (!visible && consoleFilter_ == 1) {
                visible = entry.level != ConsoleLevel::Warning && entry.level != ConsoleLevel::Error;
            } else if (!visible && consoleFilter_ == 2) {
                visible = entry.level == ConsoleLevel::Warning;
            } else if (!visible && consoleFilter_ == 3) {
                visible = entry.level == ConsoleLevel::Error;
            }
            if (!visible) continue;
            ++rendered;

            float availW = ImGui::GetContentRegionAvail().x;
            ImVec2 p = ImGui::GetCursorScreenPos();
            float wrapWidth = std::max(availW - tsWidth - 12.0f, 80.0f);
            float textH = ImGui::CalcTextSize(entry.text.c_str(), nullptr, false, wrapWidth).y;
            float rowH = std::max(textH, lineH) + 4.0f;
            bool isError = entry.level == ConsoleLevel::Error;
            bool isWarning = entry.level == ConsoleLevel::Warning;
            ImVec2 bgMin(windowPos.x + 1.0f, p.y - 2.0f);
            ImVec2 bgMax(windowPos.x + windowWidth - 1.0f, p.y + rowH - 1.0f);

            if (isError || isWarning) {
                if (isError) dl->AddRectFilled(bgMin, bgMax, U32(kColRed, 0.07f));
                dl->AddRectFilled(ImVec2(windowPos.x + 1.0f, p.y),
                                  ImVec2(windowPos.x + 3.0f, p.y + rowH - 3.0f),
                                  U32(isError ? kColRed : kColAmber));
            } else if (ImGui::IsWindowHovered() &&
                       ImGui::IsMouseHoveringRect(bgMin, bgMax)) {
                dl->AddRectFilled(bgMin, bgMax, U32(0xffffff, 0.028f));
            }

            ImGui::PushStyleColor(ImGuiCol_Text, Col(kColMuted));
            ImGui::TextUnformatted(entry.timestamp.c_str());
            ImGui::PopStyleColor();
            ImGui::SameLine(0.0f, 12.0f);
            ImGui::PushStyleColor(ImGuiCol_Text, LevelColor(entry.level));
            ImGui::PushTextWrapPos(p.x + availW);
            ImGui::TextUnformatted(entry.text.c_str());
            ImGui::PopTextWrapPos();
            ImGui::PopStyleColor();
        }
        if (rendered == 0) {
            ImGui::TextDisabled("No output for this filter.");
        }
        LeaveCriticalSection(&logLock_);

        if (scrollToBottom_) {
            ImGui::SetScrollHereY(1.0f);
            scrollToBottom_ = false;
        }
    }
    ImGui::EndChild();
    ImGui::PopStyleColor(2);
    ImGui::PopStyleVar(3);

    ImVec2 framePos = ImGui::GetCursorScreenPos();
    framePos.y += 2.0f;
    float w = ImGui::GetContentRegionAvail().x;
    float h = inputFrameHeight;
    ImGui::Dummy(ImVec2(0.0f, h + 2.0f));
    ImVec2 afterFrame = ImGui::GetCursorScreenPos();
    ImGui::SetCursorScreenPos(framePos);

    ImDrawList* dl = ImGui::GetWindowDrawList();
    bool focus = inputActive_ || focusInput_;
    dl->AddRectFilled(framePos, ImVec2(framePos.x + w, framePos.y + h), U32(kColBg), 12.0f);
    dl->AddRect(framePos, ImVec2(framePos.x + w, framePos.y + h), U32(focus ? kColPink : kColLine), 12.0f, 0, focus ? 1.5f : 1.0f);

    float lineH = ImGui::GetTextLineHeight();
    const char* prompt = "\xE2\x80\xBA";
    float promptWidth = ImGui::CalcTextSize(prompt).x;
    if (promptWidth <= 0.0f) {
        prompt = ">";
        promptWidth = ImGui::CalcTextSize(prompt).x;
    }
    ImGui::SetCursorScreenPos(ImVec2(framePos.x + 12.0f, framePos.y + (h - lineH) * 0.5f + 1.0f));
    ImGui::PushStyleColor(ImGuiCol_Text, Col(kColPink));
    ImGui::TextUnformatted(prompt);
    ImGui::PopStyleColor();

    float kbdW = KbdWidth("Tab");
    float kbdH = lineH + 4.0f;
    DrawKbdAt(dl, ImVec2(framePos.x + w - 12.0f - kbdW, framePos.y + (h - kbdH) * 0.5f), "Tab");

    float inputX = framePos.x + 12.0f + promptWidth + 8.0f;
    float inputWidth = std::max(framePos.x + w - 12.0f - kbdW - 10.0f - inputX, 80.0f);
    ImGui::SetCursorScreenPos(ImVec2(inputX, framePos.y + (h - lineH) * 0.5f));
    if (focusInput_) {
        ImGui::SetKeyboardFocusHere();
        focusInput_ = false;
    }
    ImGui::SetNextItemWidth(inputWidth);
    ImGuiInputTextFlags inputFlags = ImGuiInputTextFlags_EnterReturnsTrue |
                                     ImGuiInputTextFlags_CallbackHistory |
                                     ImGuiInputTextFlags_CallbackCompletion;
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(0.0f, 0.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 0.0f);
    ImGui::PushStyleColor(ImGuiCol_FrameBg, Col(kColBg, 0.0f));
    ImGui::PushStyleColor(ImGuiCol_FrameBgHovered, Col(kColBg, 0.0f));
    ImGui::PushStyleColor(ImGuiCol_FrameBgActive, Col(kColBg, 0.0f));
    bool submitted = ImGui::InputTextWithHint("##console_input", "Enter command...", commandInput_,
                                              sizeof(commandInput_), inputFlags,
                                              &Console::InputCallback, this);
    inputActive_ = ImGui::IsItemActive();
    ImGui::PopStyleColor(3);
    ImGui::PopStyleVar(2);
    if (submitted) SubmitInput();
    ImGui::SetCursorScreenPos(afterFrame);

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

CodeEditor* Console::ActiveEditor()
{
    if (activeEditor_ < 0 || activeEditor_ >= static_cast<int>(editors_.size())) return nullptr;
    return editors_[static_cast<size_t>(activeEditor_)].get();
}

const CodeEditor* Console::ActiveEditor() const
{
    if (activeEditor_ < 0 || activeEditor_ >= static_cast<int>(editors_.size())) return nullptr;
    return editors_[static_cast<size_t>(activeEditor_)].get();
}

std::string Console::DraftPathFor(const std::string& fullPath) const
{
    std::string relative = RelativePathFor(fullPath);
    std::string safe;
    for (char c : relative) {
        if (c == '\\' || c == '/' || c == ':' || c == '*' || c == '?' || c == '"' ||
            c == '<' || c == '>' || c == '|') safe.push_back('_');
        else safe.push_back(c);
    }
    if (safe.empty()) safe = fs::BaseName(fullPath);
    return draftsDir_ + "\\" + safe + ".draft";
}

void Console::SaveAllDrafts()
{
    for (auto& editor : editors_) {
        if (editor && editor->IsDirty()) editor->SaveDraft();
    }
    lastDraftSaveTick_ = GetTickCount64();
}

bool Console::OpenEditorInternal(const std::string& fullPath)
{
    for (int i = 0; i < static_cast<int>(editors_.size()); ++i) {
        if (editors_[i] && fs::EqualsIgnoreCase(editors_[i]->Path(), fullPath)) {
            activeEditor_ = i;
            editorTabRequest_ = i;
            editors_[i]->Focus();
            SelectTab(2);
            return true;
        }
    }
    std::string content;
    std::string error;
    if (!fs::ReadTextFile(fullPath, content, error)) {
        Print("edit: " + error, ConsoleLevel::Error);
        return false;
    }
    bool crlf = content.find("\r\n") != std::string::npos;
    std::string normalizedOriginal = NormalizeEditorText(content);
    std::string draftPath = DraftPathFor(fullPath);
    std::string draftContent;
    std::string draftError;
    bool restored = false;
    if (fs::Exists(draftPath) && fs::ReadTextFile(draftPath, draftContent, draftError)) {
        std::string normalizedDraft = NormalizeEditorText(draftContent);
        if (!normalizedDraft.empty() && normalizedDraft != normalizedOriginal) restored = true;
        else DeleteFileA(draftPath.c_str());
    }
    auto editor = std::make_unique<CodeEditor>(fullPath, RelativePathFor(fullPath),
                                               restored ? draftContent : content, crlf, draftPath);
    if (restored) {
        editor->MarkRestoredFromDraft(content);
        Print("Restored autosaved draft for " + editor->RelativePath(), ConsoleLevel::Warning);
    }
    CodeEditor* raw = editor.get();
    editors_.push_back(std::move(editor));
    activeEditor_ = static_cast<int>(editors_.size()) - 1;
    editorTabRequest_ = activeEditor_;
    raw->Focus();
    filesDirty_ = true;
    SelectTab(2);
    Print("Editing " + raw->RelativePath(), ConsoleLevel::Info);
    return true;
}

void Console::OpenEditor(const std::string& pathOrQuery)
{
    ConsoleStateGuard stateGuard(stateLock_);
    if (pathOrQuery.empty()) {
        SelectTab(2);
        if (editors_.empty()) Print("No file open. Use 'script edit <name>' or pick a file in Scripts.", ConsoleLevel::Warning);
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

bool Console::SaveEditorObject(CodeEditor& editor, bool reloadScript, bool silent)
{
    bool valid = editor.ValidateSyntax();
    if (reloadScript && !valid) {
        Print("Syntax error on line " + std::to_string(editor.ErrorLine()) + ": " + editor.ErrorMessage(),
              ConsoleLevel::Error);
        editor.Focus();
        if (editor.ErrorLine() > 0) editor.GoToLine(editor.ErrorLine());
        return false;
    }
    std::string error;
    if (!editor.SaveFile(error)) {
        if (!silent) Print("save failed: " + error, ConsoleLevel::Error);
        editor.SetExternalError(error);
        return false;
    }
    if (!silent) Print("Saved " + editor.RelativePath(), ConsoleLevel::Success);
    filesDirty_ = true;
    if (reloadScript) {
        bool existing = false;
        for (LuaScript* script : engine_.GetScripts()) {
            if (script && fs::EqualsIgnoreCase(script->Path(), editor.Path())) {
                existing = true;
                break;
            }
        }
        if (existing) {
            std::string reloadError;
            if (engine_.ReloadScript(editor.Path(), reloadError)) {
                if (!silent) Print("Reloaded script " + editor.RelativePath(), ConsoleLevel::Success);
                editor.ClearError();
            } else {
                if (!silent) Print("reload failed: " + reloadError, ConsoleLevel::Error);
                editor.SetExternalError(reloadError);
                return false;
            }
        } else {
            LuaScript* loaded = engine_.LoadScript(editor.Path());
            if (loaded) {
                if (!silent) Print("Loaded script " + loaded->Name(), ConsoleLevel::Success);
                editor.ClearError();
            } else {
                if (!silent) Print("load failed: " + editor.RelativePath(), ConsoleLevel::Error);
                editor.SetExternalError("failed to load script");
                return false;
            }
        }
    }
    return true;
}

bool Console::SaveEditor(bool reloadScript, bool silent)
{
    ConsoleStateGuard stateGuard(stateLock_);
    CodeEditor* editor = ActiveEditor();
    if (!editor) {
        if (!silent) Print("editor: no file open", ConsoleLevel::Warning);
        return false;
    }
    return SaveEditorObject(*editor, reloadScript, silent);
}

void Console::CloseEditorTab(int index)
{
    if (index < 0 || index >= static_cast<int>(editors_.size())) return;
    std::string name = editors_[static_cast<size_t>(index)]->RelativePath();
    editors_[static_cast<size_t>(index)]->RemoveDraft();
    editors_.erase(editors_.begin() + index);
    if (editors_.empty()) activeEditor_ = -1;
    else {
        if (index <= activeEditor_) --activeEditor_;
        activeEditor_ = std::clamp(activeEditor_, 0, static_cast<int>(editors_.size()) - 1);
        editors_[static_cast<size_t>(activeEditor_)]->Focus();
    }
    editorTabRequest_ = activeEditor_;
    Print("Closed editor tab " + name, ConsoleLevel::Info);
}

void Console::RequestCloseEditorTab(int index)
{
    if (index < 0 || index >= static_cast<int>(editors_.size())) return;
    if (editors_[static_cast<size_t>(index)]->IsDirty()) {
        confirmAction_ = ConfirmAction::CloseEditorTab;
        confirmEditorIndex_ = index;
        confirmPopupRequested_ = true;
        return;
    }
    CloseEditorTab(index);
}

void Console::RequestReloadFromDisk(int index)
{
    if (index < 0 || index >= static_cast<int>(editors_.size())) return;
    if (editors_[static_cast<size_t>(index)]->IsDirty()) {
        confirmAction_ = ConfirmAction::ReloadFromDisk;
        confirmEditorIndex_ = index;
        confirmPopupRequested_ = true;
        return;
    }
    DoReloadFromDisk(index);
}

void Console::DoReloadFromDisk(int index)
{
    if (index < 0 || index >= static_cast<int>(editors_.size())) return;
    CodeEditor& editor = *editors_[static_cast<size_t>(index)];
    std::string content;
    std::string error;
    if (!fs::ReadTextFile(editor.Path(), content, error)) {
        Print("reload failed: " + error, ConsoleLevel::Error);
        return;
    }
    bool crlf = content.find("\r\n") != std::string::npos;
    editor.ReloadFromDisk(content, crlf);
    editor.ValidateSyntax();
    Print("Reloaded " + editor.RelativePath() + " from disk", ConsoleLevel::Info);
    if (editor.HasError()) {
        Print("Syntax error on line " + std::to_string(editor.ErrorLine()) + ": " + editor.ErrorMessage(),
              ConsoleLevel::Error);
    }
    filesDirty_ = true;
}

void Console::RequestDeleteFile(const std::string& fullPath)
{
    if (fullPath.empty()) return;
    confirmAction_ = ConfirmAction::DeleteScript;
    confirmFilePath_ = fullPath;
    confirmEditorIndex_ = -1;
    confirmPopupRequested_ = true;
}

void Console::DeleteScriptFile(const std::string& fullPath)
{
    if (fullPath.empty()) return;
    std::string relative = RelativePathFor(fullPath);
    for (LuaScript* script : engine_.GetScripts()) {
        if (script && fs::EqualsIgnoreCase(script->Path(), fullPath)) {
            engine_.UnloadScript(fullPath);
            Print("Unloaded script " + script->Name(), ConsoleLevel::Success);
            selectedScriptId_ = 0;
            break;
        }
    }
    for (int i = static_cast<int>(editors_.size()) - 1; i >= 0; --i) {
        if (editors_[static_cast<size_t>(i)] &&
            fs::EqualsIgnoreCase(editors_[static_cast<size_t>(i)]->Path(), fullPath)) {
            CloseEditorTab(i);
        }
    }
    std::string draftPath = DraftPathFor(fullPath);
    DeleteFileA(draftPath.c_str());
    if (DeleteFileA(fullPath.c_str())) {
        Print("Deleted " + relative, ConsoleLevel::Success);
        filesDirty_ = true;
        if (fs::EqualsIgnoreCase(selectedFile_, fullPath)) selectedFile_.clear();
        RefreshFiles();
    } else {
        Print("delete failed: " + relative, ConsoleLevel::Error);
    }
}

void Console::RenderScriptsTab()
{
    if (filesDirty_) RefreshFiles();
    ImGui::Dummy(ImVec2(0.0f, 6.0f));

    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(8.0f, 0.0f));
    if (AccentButton("Refresh")) {
        filesDirty_ = true;
        RefreshFiles();
        Print("Refreshed script file list", ConsoleLevel::Debug);
    }
    ImGui::SameLine();
    if (AccentButton("Reload all scripts")) {
        engine_.ReloadAll();
        Print("Reloaded all scripts", ConsoleLevel::Success);
        selectedScriptId_ = 0;
    }
    ImGui::SameLine();
    if (AccentButton("New script", true)) {
        newScriptName_[0] = '\0';
        newScriptModal_ = true;
    }
    char counter[64];
    std::snprintf(counter, sizeof(counter), "%d loaded  \xC2\xB7  %d files",
                  static_cast<int>(engine_.GetScripts().size()), static_cast<int>(files_.size()));
    float counterWidth = ImGui::CalcTextSize(counter).x;
    ImGui::SameLine(std::max(ImGui::GetCursorPosX(), ImGui::GetWindowWidth() - 24.0f - counterWidth));
    ImGui::AlignTextToFramePadding();
    ImGui::TextDisabled("%s", counter);
    ImGui::PopStyleVar();

    ImGui::Dummy(ImVec2(0.0f, 10.0f));

    float totalWidth = ImGui::GetContentRegionAvail().x;
    float cardHeight = ImGui::GetContentRegionAvail().y;
    if (cardHeight < 120.0f) cardHeight = 120.0f;
    const float gap = 12.0f;
    float leftWidth = (totalWidth - gap) * (1.6f / 2.6f);
    float rightWidth = totalWidth - gap - leftWidth;

    std::vector<LuaScript*> scripts = engine_.GetScripts();
    std::sort(scripts.begin(), scripts.end(), [](LuaScript* a, LuaScript* b) {
        return a && b ? a->Id() < b->Id() : a != nullptr;
    });

    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(0.0f, 0.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, 12.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_ChildBorderSize, 1.0f);
    ImGui::PushStyleColor(ImGuiCol_ChildBg, Col(kColPane));
    ImGui::PushStyleColor(ImGuiCol_Border, Col(kColLine));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));

    // ---------- Loaded scripts card ----------
    if (ImGui::BeginChild("##loaded_card", ImVec2(leftWidth, cardHeight), ImGuiChildFlags_Borders,
                          ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse)) {
        ImDrawList* dl = ImGui::GetWindowDrawList();
        ImVec2 cardPos = ImGui::GetWindowPos();
        float cardW = ImGui::GetWindowWidth();
        float inputH = ImGui::GetFrameHeight();

        ImGui::Dummy(ImVec2(0.0f, 8.0f));
        ImGui::SetCursorPosX(8.0f);
        ImGui::SetNextItemWidth(cardW - 16.0f);
        ImGui::InputTextWithHint("##script_filter", "Filter loaded scripts...", scriptFilter_, sizeof(scriptFilter_));
        ImGui::Dummy(ImVec2(0.0f, 8.0f));
        float headerH = 8.0f + inputH + 8.0f;
        dl->AddLine(ImVec2(cardPos.x, cardPos.y + headerH), ImVec2(cardPos.x + cardW, cardPos.y + headerH), U32(kColLine), 1.0f);

        float colFileW = std::min(130.0f, std::max(80.0f, cardW * 0.30f));
        float colStatusW = 78.0f;
        float colFileX = cardW - 12.0f - colFileW;
        float colStatusX = colFileX - 12.0f - colStatusW;
        float colNameX = 50.0f;

        float tableHeaderH = 28.0f;
        ImGui::Dummy(ImVec2(0.0f, 6.0f));
        ImVec2 hp = ImGui::GetCursorScreenPos();
        dl->AddText(ImVec2(cardPos.x + 12.0f, hp.y), U32(kColDim), "ID");
        dl->AddText(ImVec2(cardPos.x + colNameX, hp.y), U32(kColDim), "Name");
        dl->AddText(ImVec2(cardPos.x + colStatusX, hp.y), U32(kColDim), "Status");
        dl->AddText(ImVec2(cardPos.x + colFileX, hp.y), U32(kColDim), "File");
        ImGui::Dummy(ImVec2(0.0f, tableHeaderH - 6.0f));

        float footerH = 42.0f;
        float listHeight = cardHeight - headerH - tableHeaderH - footerH;
        if (listHeight < 40.0f) listHeight = 40.0f;
        if (ImGui::BeginChild("##loaded_list", ImVec2(0.0f, listHeight), ImGuiChildFlags_None,
                              ImGuiWindowFlags_NoScrollWithMouse)) {
            float rowW = ImGui::GetContentRegionAvail().x;
            bool any = false;
            for (LuaScript* script : scripts) {
                if (!script) continue;
                if (!MatchesFilter(script->Name() + " " + script->Filename() + " " + script->Path(), scriptFilter_))
                    continue;
                any = true;
                ImVec2 rp = ImGui::GetCursorScreenPos();
                float rowH = 31.0f;
                ImGui::PushID(static_cast<int>(script->Id()));
                ImGui::InvisibleButton("##script_row", ImVec2(rowW, rowH));
                bool hovered = ImGui::IsItemHovered();
                bool clicked = ImGui::IsItemClicked();
                bool dbl = hovered && ImGui::IsMouseDoubleClicked(0);
                bool selected = selectedScriptId_ == script->Id();
                if (selected) {
                    dl->AddRectFilled(rp, ImVec2(rp.x + rowW, rp.y + rowH), U32(kColRaise));
                    dl->AddRectFilled(ImVec2(rp.x, rp.y), ImVec2(rp.x + 2.0f, rp.y + rowH), U32(kColPink));
                } else if (hovered) {
                    dl->AddRectFilled(rp, ImVec2(rp.x + rowW, rp.y + rowH), U32(0xffffff, 0.03f));
                }
                dl->AddLine(ImVec2(rp.x, rp.y + rowH), ImVec2(rp.x + rowW, rp.y + rowH), U32(kColLine, 0.55f), 1.0f);
                char idText[16];
                std::snprintf(idText, sizeof(idText), "%u", script->Id());
                float textY = rp.y + (rowH - ImGui::GetTextLineHeight()) * 0.5f;
                dl->AddText(ImVec2(rp.x + 12.0f, textY), U32(kColDim), idText);
                DrawRowText(dl, ImVec2(rp.x + colNameX, textY), kColText, script->Name().c_str(),
                            colStatusX - colNameX - 8.0f);
                const char* status = script->IsFinished() ? "dead" : (script->IsPaused() ? "paused" : "running");
                uint32_t statusColor = script->IsFinished() ? kColRed : (script->IsPaused() ? kColAmber : kColTeal);
                dl->AddCircleFilled(ImVec2(rp.x + colStatusX + 3.5f, textY + ImGui::GetTextLineHeight() * 0.5f),
                                    3.5f, U32(statusColor), 12);
                dl->AddText(ImVec2(rp.x + colStatusX + 13.0f, textY), U32(statusColor), status);
                DrawRowText(dl, ImVec2(rp.x + colFileX, textY), kColDim, script->Filename().c_str(),
                            colFileW - 4.0f);
                ImGui::PopID();
                if (dbl) {
                    selectedScriptId_ = script->Id();
                    OpenEditorInternal(script->Path());
                    break;
                } else if (clicked) {
                    selectedScriptId_ = script->Id();
                }
            }
            if (!any) {
                ImGui::Dummy(ImVec2(0.0f, 8.0f));
                ImGui::SetCursorPosX(12.0f);
                ImGui::TextDisabled("No scripts matched.");
            }
        }
        ImGui::EndChild();

        float footerY = cardPos.y + cardHeight - footerH;
        dl->AddLine(ImVec2(cardPos.x, footerY), ImVec2(cardPos.x + cardW, footerY), U32(kColLine), 1.0f);
        LuaScript* selected = selectedScriptId_ ? engine_.FindScriptById(selectedScriptId_) : nullptr;
        float footTextY = footerY + (footerH - ImGui::GetTextLineHeight()) * 0.5f;
        if (selected) {
            DrawRowText(dl, ImVec2(cardPos.x + 12.0f, footTextY), kColText, selected->Name().c_str(),
                        cardW * 0.30f);
            const char* pauseLabel = selected->IsPaused() ? "Resume" : "Pause";
            float total = ButtonTextWidth(pauseLabel) + 6.0f + ButtonTextWidth("Reload") +
                          6.0f + ButtonTextWidth("Unload") + 6.0f + ButtonTextWidth("Edit") +
                          6.0f + ButtonTextWidth("Delete");
            ImVec2 bp(cardPos.x + cardW - 8.0f - total, footerY + (footerH - ImGui::GetFrameHeight()) * 0.5f);
            ImGui::SetCursorScreenPos(bp);
            if (AccentButton(pauseLabel)) {
                if (selected->IsPaused()) selected->Resume(); else selected->Pause();
                Print(std::string(selected->IsPaused() ? "Paused script " : "Resumed script ") + selected->Name(),
                      ConsoleLevel::Success);
            }
            ImGui::SameLine(0.0f, 6.0f);
            if (AccentButton("Reload")) {
                std::string error;
                if (engine_.ReloadScript(selected->Path(), error)) {
                    Print("Reloaded script " + selected->Name(), ConsoleLevel::Success);
                    selectedScriptId_ = 0;
                } else {
                    Print("reload failed: " + error, ConsoleLevel::Error);
                }
            }
            ImGui::SameLine(0.0f, 6.0f);
            if (AccentButton("Unload")) {
                std::string name = selected->Name();
                if (engine_.UnloadScript(selected->Path())) {
                    Print("Unloaded script " + name, ConsoleLevel::Success);
                    selectedScriptId_ = 0;
                }
            }
            ImGui::SameLine(0.0f, 6.0f);
            if (AccentButton("Edit")) OpenEditorInternal(selected->Path());
            ImGui::SameLine(0.0f, 6.0f);
            if (DangerButton("Delete")) RequestDeleteFile(selected->Path());
        } else {
            dl->AddText(ImVec2(cardPos.x + 12.0f, footTextY), U32(kColDim), "No script selected");
        }
    }
    ImGui::EndChild();

    ImGui::SameLine(0.0f, gap);

    // ---------- Files card ----------
    if (ImGui::BeginChild("##files_card", ImVec2(rightWidth, cardHeight), ImGuiChildFlags_Borders,
                          ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse)) {
        ImDrawList* dl = ImGui::GetWindowDrawList();
        ImVec2 cardPos = ImGui::GetWindowPos();
        float cardW = ImGui::GetWindowWidth();
        float inputH = ImGui::GetFrameHeight();

        ImGui::Dummy(ImVec2(0.0f, 8.0f));
        ImGui::SetCursorPosX(8.0f);
        ImGui::SetNextItemWidth(cardW - 16.0f);
        ImGui::InputTextWithHint("##file_filter", "Filter files...", fileFilter_, sizeof(fileFilter_));
        ImGui::Dummy(ImVec2(0.0f, 8.0f));
        float headerH = 8.0f + inputH + 8.0f;
        dl->AddLine(ImVec2(cardPos.x, cardPos.y + headerH), ImVec2(cardPos.x + cardW, cardPos.y + headerH), U32(kColLine), 1.0f);

        float sizeColW = 64.0f;
        float sizeX = cardW - 12.0f - sizeColW;

        float tableHeaderH = 28.0f;
        ImGui::Dummy(ImVec2(0.0f, 6.0f));
        ImVec2 hp = ImGui::GetCursorScreenPos();
        dl->AddText(ImVec2(cardPos.x + 12.0f, hp.y), U32(kColDim), "File");
        dl->AddText(ImVec2(cardPos.x + sizeX, hp.y), U32(kColDim), "Size");
        ImGui::Dummy(ImVec2(0.0f, tableHeaderH - 6.0f));

        float footerH = 42.0f;
        float listHeight = cardHeight - headerH - tableHeaderH - footerH;
        if (listHeight < 40.0f) listHeight = 40.0f;
        bool editRequested = false;
        bool loadRequested = false;
        if (ImGui::BeginChild("##file_list", ImVec2(0.0f, listHeight), ImGuiChildFlags_None,
                              ImGuiWindowFlags_NoScrollWithMouse)) {
            float rowW = ImGui::GetContentRegionAvail().x;
            bool any = false;
            for (const auto& file : files_) {
                if (!MatchesFilter(file.relativePath, fileFilter_)) continue;
                any = true;
                ImVec2 rp = ImGui::GetCursorScreenPos();
                float rowH = 31.0f;
                ImGui::PushID(file.relativePath.c_str());
                ImGui::InvisibleButton("##file_row", ImVec2(rowW, rowH));
                bool hovered = ImGui::IsItemHovered();
                bool clicked = ImGui::IsItemClicked();
                bool dbl = hovered && ImGui::IsMouseDoubleClicked(0);
                bool selected = fs::EqualsIgnoreCase(selectedFile_, file.fullPath);
                if (selected) {
                    dl->AddRectFilled(rp, ImVec2(rp.x + rowW, rp.y + rowH), U32(kColRaise));
                    dl->AddRectFilled(ImVec2(rp.x, rp.y), ImVec2(rp.x + 2.0f, rp.y + rowH), U32(kColPink));
                } else if (hovered) {
                    dl->AddRectFilled(rp, ImVec2(rp.x + rowW, rp.y + rowH), U32(0xffffff, 0.03f));
                }
                dl->AddLine(ImVec2(rp.x, rp.y + rowH), ImVec2(rp.x + rowW, rp.y + rowH), U32(kColLine, 0.55f), 1.0f);
                float textY = rp.y + (rowH - ImGui::GetTextLineHeight()) * 0.5f;
                DrawRowText(dl, ImVec2(rp.x + 12.0f, textY), kColText, file.relativePath.c_str(),
                            sizeX - 20.0f);
                char sizeText[32];
                std::snprintf(sizeText, sizeof(sizeText), "%llu B", static_cast<unsigned long long>(file.size));
                dl->AddText(ImVec2(rp.x + sizeX, textY), U32(kColDim), sizeText);
                ImGui::PopID();
                if (dbl) {
                    selectedFile_ = file.fullPath;
                    editRequested = true;
                } else if (clicked) {
                    selectedFile_ = file.fullPath;
                }
            }
            if (!any) {
                ImGui::Dummy(ImVec2(0.0f, 8.0f));
                ImGui::SetCursorPosX(12.0f);
                ImGui::TextDisabled("No files matched.");
            }
        }
        ImGui::EndChild();

        float footerY = cardPos.y + cardHeight - footerH;
        dl->AddLine(ImVec2(cardPos.x, footerY), ImVec2(cardPos.x + cardW, footerY), U32(kColLine), 1.0f);
        bool hasFile = !selectedFile_.empty() && fs::Exists(selectedFile_);
        float footTextY = footerY + (footerH - ImGui::GetTextLineHeight()) * 0.5f;
        float btnTotal = ButtonTextWidth("Edit") + 6.0f + ButtonTextWidth("Load / Reload") +
                         6.0f + ButtonTextWidth("Delete");
        if (hasFile) {
            DrawRowText(dl, ImVec2(cardPos.x + 12.0f, footTextY), kColDim,
                        fs::BaseName(selectedFile_).c_str(),
                        std::max(cardW - 20.0f - btnTotal - 12.0f, 40.0f));
        } else {
            dl->AddText(ImVec2(cardPos.x + 12.0f, footTextY), U32(kColDim), "No file selected");
        }
        ImVec2 bp(cardPos.x + cardW - 8.0f - btnTotal, footerY + (footerH - ImGui::GetFrameHeight()) * 0.5f);
        ImGui::SetCursorScreenPos(bp);
        if (!hasFile) ImGui::BeginDisabled();
        if (AccentButton("Edit")) editRequested = true;
        ImGui::SameLine(0.0f, 6.0f);
        if (AccentButton("Load / Reload", true)) loadRequested = true;
        ImGui::SameLine(0.0f, 6.0f);
        if (DangerButton("Delete")) RequestDeleteFile(selectedFile_);
        if (!hasFile) ImGui::EndDisabled();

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
    }
    ImGui::EndChild();

    ImGui::PopStyleVar(4);
    ImGui::PopStyleColor(2);
}

void Console::RenderNewScriptModal()
{
    if (newScriptModal_) {
        ImGui::OpenPopup("New script##new_script_modal");
        newScriptModal_ = false;
    }
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(18.0f, 18.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 14.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 1.0f);
    ImGui::PushStyleColor(ImGuiCol_PopupBg, Col(kColPane, 0.99f));
    ImGui::PushStyleColor(ImGuiCol_Border, Col(kColLine));
    ImGui::SetNextWindowSizeConstraints(ImVec2(372.0f, 0.0f), ImVec2(372.0f, FLT_MAX));
    bool open = true;
    if (ImGui::BeginPopupModal("New script##new_script_modal", &open,
                               ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize |
                               ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::PushFont(nullptr, 15.0f);
        ImGui::TextUnformatted("New script");
        ImGui::PopFont();
        ImGui::Dummy(ImVec2(0.0f, 8.0f));
        ImGui::SetNextItemWidth(-FLT_MIN);
        bool enter = ImGui::InputTextWithHint("##new_script_name", "my_script.lua", newScriptName_,
                                              sizeof(newScriptName_),
                                              ImGuiInputTextFlags_EnterReturnsTrue);
        ImGui::Dummy(ImVec2(0.0f, 10.0f));

        auto createScript = [&]() {
            std::string name = TrimText(newScriptName_);
            if (name.empty()) {
                Print("script new: file name is required", ConsoleLevel::Error);
                return;
            }
            if (name.find('.') == std::string::npos) name += ".lua";
            std::string fullPath = ResolveScriptPath(name);
            if (fs::Exists(fullPath)) {
                Print("script new: file already exists: " + name, ConsoleLevel::Warning);
                return;
            }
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
        };

        float cancelW = ButtonTextWidth("Cancel");
        float createW = ButtonTextWidth("Create");
        ImGui::SameLine(std::max(ImGui::GetCursorPosX(), ImGui::GetWindowWidth() - 18.0f - cancelW - 8.0f - createW));
        if (AccentButton("Cancel")) ImGui::CloseCurrentPopup();
        ImGui::SameLine();
        if (AccentButton("Create", true) || enter) createScript();
        ImGui::EndPopup();
    }
    ImGui::PopStyleColor(2);
    ImGui::PopStyleVar(3);
    (void)open;
}

void Console::RenderFindBar(CodeEditor& editor)
{
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(6.0f, 6.0f));
    ImGui::SetNextItemWidth(260.0f);
    if (findFocus_) {
        ImGui::SetKeyboardFocusHere();
        findFocus_ = false;
    }
    bool enter = ImGui::InputTextWithHint("##find_query", "Find...", findInput_, sizeof(findInput_),
                                          ImGuiInputTextFlags_EnterReturnsTrue);
    editor.SetSearch(findInput_, findCaseSensitive_);
    ImGui::SameLine();
    ImGui::Checkbox("Aa", &findCaseSensitive_);
    ImGui::SameLine();
    if (AccentButton("Prev")) editor.FindPrev();
    ImGui::SameLine();
    if (AccentButton("Next") || enter) {
        if (enter && ImGui::GetIO().KeyShift) editor.FindPrev();
        else editor.FindNext();
    }
    ImGui::SameLine();
    if (AccentButton("Replace...")) replaceVisible_ = !replaceVisible_;
    ImGui::SameLine();
    if (AccentButton("Close")) {
        findVisible_ = false;
        replaceVisible_ = false;
        findFocus_ = false;
        editor.SetSearch("", false);
    }

    int count = editor.SearchMatchCount();
    int index = editor.SearchIndex();
    char status[64] = {};
    if (findInput_[0] == '\0') std::snprintf(status, sizeof(status), " ");
    else if (count == 0) std::snprintf(status, sizeof(status), "No matches");
    else if (index >= 0) std::snprintf(status, sizeof(status), "%d / %d", index + 1, count);
    else std::snprintf(status, sizeof(status), "%d matches", count);
    ImGui::SameLine();
    ImGui::PushStyleColor(ImGuiCol_Text, Col(count == 0 && findInput_[0] ? kColRed : kColDim));
    ImGui::TextUnformatted(status);
    ImGui::PopStyleColor();

    if (replaceVisible_) {
        ImGui::SetNextItemWidth(260.0f);
        bool replaceEnter = ImGui::InputTextWithHint("##replace_query", "Replace with...", replaceInput_,
                                                     sizeof(replaceInput_), ImGuiInputTextFlags_EnterReturnsTrue);
        ImGui::SameLine();
        if (AccentButton("Replace") || replaceEnter) {
            editor.ReplaceCurrent(replaceInput_);
        }
        ImGui::SameLine();
        if (AccentButton("Replace All")) {
            int replaced = editor.ReplaceAll(replaceInput_);
            Print("Replaced " + std::to_string(replaced) + " occurrence(s)", ConsoleLevel::Info);
        }
    }
    ImGui::PopStyleVar();
}

void Console::RenderEditorDiagnostics(CodeEditor& editor)
{
    if (!editor.HasError()) return;
    std::string message = editor.ErrorMessage();
    int line = editor.ErrorLine();
    std::string full = line > 0
        ? ("Syntax error on line " + std::to_string(line) + ": " + message)
        : ("Error: " + message);
    float availW = ImGui::GetContentRegionAvail().x;
    float textW = std::max(availW - 24.0f, 80.0f);
    float textH = ImGui::CalcTextSize(full.c_str(), nullptr, false, textW).y;
    float boxH = textH + 16.0f;
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(10.0f, 7.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, 8.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_ChildBorderSize, 1.0f);
    ImGui::PushStyleColor(ImGuiCol_ChildBg, Col(kColRed, 0.08f));
    ImGui::PushStyleColor(ImGuiCol_Border, Col(kColRed, 0.60f));
    if (ImGui::BeginChild("##editor_diagnostics", ImVec2(0.0f, boxH),
                          ImGuiChildFlags_Borders | ImGuiChildFlags_AlwaysUseWindowPadding,
                          ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse)) {
        ImGui::PushStyleColor(ImGuiCol_Text, Col(kColRed));
        ImGui::PushTextWrapPos(0.0f);
        ImGui::TextUnformatted(full.c_str());
        ImGui::PopTextWrapPos();
        ImGui::PopStyleColor();
        if (ImGui::IsWindowHovered() && ImGui::IsMouseClicked(ImGuiMouseButton_Left) && line > 0) {
            editor.GoToLine(line);
        }
    }
    ImGui::EndChild();
    ImGui::PopStyleColor(2);
    ImGui::PopStyleVar(3);
    ImGui::Dummy(ImVec2(0.0f, 4.0f));
}

void Console::RenderGotoModal()
{
    if (gotoModalRequested_) {
        ImGui::OpenPopup("Go to line##goto_modal");
        gotoModalRequested_ = false;
        gotoFocus_ = true;
    }
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(18.0f, 18.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 14.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 1.0f);
    ImGui::PushStyleColor(ImGuiCol_PopupBg, Col(kColPane, 0.99f));
    ImGui::PushStyleColor(ImGuiCol_Border, Col(kColLine));
    ImGui::SetNextWindowSizeConstraints(ImVec2(340.0f, 0.0f), ImVec2(340.0f, FLT_MAX));
    bool open = true;
    if (ImGui::BeginPopupModal("Go to line##goto_modal", &open,
                               ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize |
                               ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::PushFont(nullptr, 15.0f);
        ImGui::TextUnformatted("Go to line");
        ImGui::PopFont();
        ImGui::Dummy(ImVec2(0.0f, 8.0f));
        if (gotoFocus_) {
            ImGui::SetKeyboardFocusHere();
            gotoFocus_ = false;
        }
        ImGui::SetNextItemWidth(-FLT_MIN);
        bool enter = ImGui::InputTextWithHint("##goto_input", "Line number", gotoInput_, sizeof(gotoInput_),
                                              ImGuiInputTextFlags_EnterReturnsTrue | ImGuiInputTextFlags_CharsDecimal);
        ImGui::Dummy(ImVec2(0.0f, 10.0f));
        auto go = [&]() {
            int line = std::atoi(gotoInput_);
            if (CodeEditor* editor = ActiveEditor()) {
                if (line >= 1 && line <= editor->LineCount()) {
                    editor->GoToLine(line);
                    ImGui::CloseCurrentPopup();
                } else {
                    Print("goto: line out of range (1.." + std::to_string(editor->LineCount()) + ")",
                          ConsoleLevel::Warning);
                }
            }
        };
        float goW = ButtonTextWidth("Go");
        float cancelW = ButtonTextWidth("Cancel");
        ImGui::SameLine(std::max(ImGui::GetCursorPosX(),
                                 ImGui::GetWindowWidth() - 18.0f - cancelW - 8.0f - goW));
        if (AccentButton("Cancel")) ImGui::CloseCurrentPopup();
        ImGui::SameLine();
        if (AccentButton("Go", true) || enter) go();
        ImGui::EndPopup();
    }
    ImGui::PopStyleColor(2);
    ImGui::PopStyleVar(3);
    (void)open;
}

void Console::RenderConfirmModal()
{
    if (confirmPopupRequested_) {
        ImGui::OpenPopup("Unsaved changes##confirm_modal");
        confirmPopupRequested_ = false;
    }
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(18.0f, 18.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 14.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 1.0f);
    ImGui::PushStyleColor(ImGuiCol_PopupBg, Col(kColPane, 0.99f));
    ImGui::PushStyleColor(ImGuiCol_Border, Col(kColLine));
    ImGui::SetNextWindowSizeConstraints(ImVec2(460.0f, 0.0f), ImVec2(460.0f, FLT_MAX));
    bool open = true;
    if (ImGui::BeginPopupModal("Unsaved changes##confirm_modal", &open,
                               ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize |
                               ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::PushFont(nullptr, 15.0f);
        ImGui::TextUnformatted("Unsaved changes");
        ImGui::PopFont();
        ImGui::Dummy(ImVec2(0.0f, 8.0f));
        auto cancel = [&]() {
            confirmAction_ = ConfirmAction::None;
            confirmEditorIndex_ = -1;
            ImGui::CloseCurrentPopup();
        };
        if (confirmAction_ == ConfirmAction::CloseConsole) {
            ImGui::TextWrapped("You have unsaved changes. Save them before closing the console?");
            ImGui::Spacing();
            for (const auto& editor : editors_) {
                if (editor && editor->IsDirty()) {
                    ImGui::Bullet();
                    ImGui::SameLine();
                    ImGui::TextUnformatted(editor->RelativePath().c_str());
                }
            }
            ImGui::Dummy(ImVec2(0.0f, 10.0f));
            float w1 = ButtonTextWidth("Save all & close");
            float w2 = ButtonTextWidth("Discard & close");
            float w3 = ButtonTextWidth("Cancel");
            ImGui::SameLine(std::max(ImGui::GetCursorPosX(),
                                     ImGui::GetWindowWidth() - 18.0f - w1 - 8.0f - w2 - 8.0f - w3));
            if (AccentButton("Save all & close", true)) {
                bool allOk = true;
                for (auto& editor : editors_) {
                    if (editor && editor->IsDirty()) {
                        if (!SaveEditorObject(*editor, false, true)) { allOk = false; break; }
                    }
                }
                if (allOk) {
                    Close();
                    cancel();
                }
            }
            ImGui::SameLine(0.0f, 8.0f);
            if (DangerButton("Discard & close")) {
                for (auto& editor : editors_) if (editor && editor->IsDirty()) editor->DiscardChanges();
                Close();
                cancel();
            }
            ImGui::SameLine(0.0f, 8.0f);
            if (AccentButton("Cancel")) cancel();
        } else if (confirmAction_ == ConfirmAction::CloseEditorTab &&
                   confirmEditorIndex_ >= 0 &&
                   confirmEditorIndex_ < static_cast<int>(editors_.size())) {
            CodeEditor& editor = *editors_[static_cast<size_t>(confirmEditorIndex_)];
            ImGui::TextWrapped("Save changes to %s before closing?", editor.RelativePath().c_str());
            ImGui::Dummy(ImVec2(0.0f, 10.0f));
            float w1 = ButtonTextWidth("Save & close");
            float w2 = ButtonTextWidth("Discard");
            float w3 = ButtonTextWidth("Cancel");
            ImGui::SameLine(std::max(ImGui::GetCursorPosX(),
                                     ImGui::GetWindowWidth() - 18.0f - w1 - 8.0f - w2 - 8.0f - w3));
            if (AccentButton("Save & close", true)) {
                int index = confirmEditorIndex_;
                if (SaveEditorObject(editor, false, false)) {
                    CloseEditorTab(index);
                    cancel();
                }
            }
            ImGui::SameLine(0.0f, 8.0f);
            if (DangerButton("Discard")) {
                int index = confirmEditorIndex_;
                CloseEditorTab(index);
                cancel();
            }
            ImGui::SameLine(0.0f, 8.0f);
            if (AccentButton("Cancel")) cancel();
        } else if (confirmAction_ == ConfirmAction::ReloadFromDisk &&
                   confirmEditorIndex_ >= 0 &&
                   confirmEditorIndex_ < static_cast<int>(editors_.size())) {
            CodeEditor& editor = *editors_[static_cast<size_t>(confirmEditorIndex_)];
            ImGui::TextWrapped("Discard unsaved changes in %s and reload from disk?",
                               editor.RelativePath().c_str());
            ImGui::Dummy(ImVec2(0.0f, 10.0f));
            float w1 = ButtonTextWidth("Reload");
            float w2 = ButtonTextWidth("Cancel");
            ImGui::SameLine(std::max(ImGui::GetCursorPosX(),
                                     ImGui::GetWindowWidth() - 18.0f - w2 - 8.0f - w1));
            if (AccentButton("Cancel")) cancel();
            ImGui::SameLine(0.0f, 8.0f);
            if (DangerButton("Reload")) {
                int index = confirmEditorIndex_;
                confirmAction_ = ConfirmAction::None;
                confirmEditorIndex_ = -1;
                ImGui::CloseCurrentPopup();
                DoReloadFromDisk(index);
            }
        } else if (confirmAction_ == ConfirmAction::DeleteScript && !confirmFilePath_.empty()) {
            ImGui::TextWrapped("Delete %s? This cannot be undone.", RelativePathFor(confirmFilePath_).c_str());
            ImGui::Dummy(ImVec2(0.0f, 10.0f));
            float w1 = ButtonTextWidth("Delete");
            float w2 = ButtonTextWidth("Cancel");
            ImGui::SameLine(std::max(ImGui::GetCursorPosX(),
                                     ImGui::GetWindowWidth() - 18.0f - w2 - 8.0f - w1));
            if (AccentButton("Cancel")) {
                confirmFilePath_.clear();
                cancel();
            }
            ImGui::SameLine(0.0f, 8.0f);
            if (DangerButton("Delete")) {
                std::string path = confirmFilePath_;
                confirmFilePath_.clear();
                confirmAction_ = ConfirmAction::None;
                confirmEditorIndex_ = -1;
                ImGui::CloseCurrentPopup();
                DeleteScriptFile(path);
            }
        } else {
            cancel();
        }
        ImGui::EndPopup();
    }
    ImGui::PopStyleColor(2);
    ImGui::PopStyleVar(3);
    (void)open;
}

void Console::RenderEditorTab()
{
    uint64_t now = GetTickCount64();
    for (auto& editor : editors_) if (editor) editor->Tick();
    if (now - lastDraftSaveTick_ > 1200) SaveAllDrafts();

    if (editors_.empty()) {
        float availW = ImGui::GetContentRegionAvail().x;
        float availH = ImGui::GetContentRegionAvail().y;
        float blockH = 92.0f;
        ImGui::Dummy(ImVec2(0.0f, std::max((availH - blockH) * 0.42f, 20.0f)));
        const char* text = "No file open. Pick a script to start editing.";
        float tw = ImGui::CalcTextSize(text).x;
        ImGui::SetCursorPosX(std::max((availW - tw) * 0.5f, 0.0f));
        ImGui::TextDisabled("%s", text);
        ImGui::Dummy(ImVec2(0.0f, 12.0f));
        float bw = ButtonTextWidth("Browse scripts");
        ImGui::SetCursorPosX(std::max((availW - bw) * 0.5f, 0.0f));
        if (AccentButton("Browse scripts", true)) SelectTab(1);
        return;
    }

    const bool modalOpen = ImGui::IsPopupOpen("", ImGuiPopupFlags_AnyPopupId | ImGuiPopupFlags_AnyPopupLevel);
    if (!modalOpen) {
        if (ImGui::IsKeyChordPressed(ImGuiMod_Ctrl | ImGuiKey_F)) {
            findVisible_ = true;
            findFocus_ = true;
        }
        if (ImGui::IsKeyChordPressed(ImGuiMod_Ctrl | ImGuiKey_H)) {
            findVisible_ = true;
            replaceVisible_ = true;
            findFocus_ = true;
        }
        if (ImGui::IsKeyChordPressed(ImGuiMod_Ctrl | ImGuiKey_G)) {
            gotoModalRequested_ = true;
            gotoFocus_ = true;
            gotoInput_[0] = '\0';
        }
        if (ImGui::IsKeyChordPressed(ImGuiMod_Ctrl | ImGuiKey_S)) SaveEditor(false);
        if (ImGui::IsKeyChordPressed(ImGuiMod_Ctrl | ImGuiKey_Enter)) SaveEditor(true);
        if (findVisible_ && ImGui::IsKeyPressed(ImGuiKey_Escape, false) &&
            !ImGui::IsAnyItemActive()) {
            findVisible_ = false;
            replaceVisible_ = false;
            if (CodeEditor* editor = ActiveEditor()) editor->SetSearch("", false);
        }
    }

    int pendingClose = -1;
    if (ImGui::BeginTabBar("##editor_file_tabs", ImGuiTabBarFlags_AutoSelectNewTabs |
                          ImGuiTabBarFlags_FittingPolicyScroll |
                          ImGuiTabBarFlags_NoCloseWithMiddleMouseButton)) {
        for (int i = 0; i < static_cast<int>(editors_.size()); ++i) {
            CodeEditor& ed = *editors_[static_cast<size_t>(i)];
            std::string label = ed.FileName();
            if (ed.IsDirty()) label += " *";
            label += "###" + ed.RelativePath();
            bool tabOpen = true;
            ImGuiTabItemFlags flags = (editorTabRequest_ == i) ? ImGuiTabItemFlags_SetSelected : 0;
            if (ImGui::BeginTabItem(label.c_str(), &tabOpen, flags)) {
                activeEditor_ = i;
                ImGui::EndTabItem();
            }
            if (!tabOpen && pendingClose < 0) pendingClose = i;
        }
        ImGui::EndTabBar();
    }
    if (editorTabRequest_ >= 0) editorTabRequest_ = -1;
    if (pendingClose >= 0) RequestCloseEditorTab(pendingClose);
    if (activeEditor_ < 0 || activeEditor_ >= static_cast<int>(editors_.size())) activeEditor_ = 0;
    CodeEditor* editor = ActiveEditor();
    if (!editor) return;

    if (editor->RequestFind()) { findVisible_ = true; findFocus_ = true; }
    if (editor->RequestReplace()) { findVisible_ = true; replaceVisible_ = true; findFocus_ = true; }
    if (editor->RequestGoto()) { gotoModalRequested_ = true; gotoFocus_ = true; gotoInput_[0] = '\0'; }

    ImGui::Dummy(ImVec2(0.0f, 4.0f));
    const float rowStartY = ImGui::GetCursorScreenPos().y;
    const float contentRight = ImGui::GetWindowWidth() - ImGui::GetStyle().WindowPadding.x;
    ImGui::AlignTextToFramePadding();
    std::string pathText = "scripts/" + editor->RelativePath();
    ImGui::TextUnformatted(pathText.c_str());
    ImGui::SameLine(0.0f, 10.0f);
    float pillHeight = ImGui::GetTextLineHeight() + 7.0f;
    ImVec2 pillPos = ImGui::GetCursorScreenPos();
    pillPos.y = rowStartY + (ImGui::GetFrameHeight() - pillHeight) * 0.5f;
    float pillW = 0.0f;
    DrawFileStatePill(ImGui::GetWindowDrawList(), pillPos, editor->IsDirty(), pillW);

    const float wSave = ButtonTextWidth("Save");
    const float wSaveReload = ButtonTextWidth("Save & Reload");
    const float wReload = ButtonTextWidth("Reload from disk");
    const float wClose = ButtonTextWidth("Close");
    const float totalButtons = wSave + 8.0f + wSaveReload + 8.0f + wReload + 8.0f + wClose;
    float targetX = std::max(ImGui::GetCursorPosX() + pillW + 12.0f, contentRight - totalButtons);
    ImGui::SameLine(targetX);
    if (!editor->IsDirty()) ImGui::BeginDisabled();
    if (AccentButton("Save", true)) SaveEditor(false);
    if (!editor->IsDirty()) ImGui::EndDisabled();
    ImGui::SameLine(0.0f, 8.0f);
    if (AccentButton("Save & Reload")) SaveEditor(true);
    ImGui::SameLine(0.0f, 8.0f);
    if (DangerButton("Reload from disk")) RequestReloadFromDisk(activeEditor_);
    int deferredEditorClose = -1;
    ImGui::SameLine(0.0f, 8.0f);
    if (DangerButton("Close")) deferredEditorClose = activeEditor_;

    if (findVisible_) {
        ImGui::Dummy(ImVec2(0.0f, 2.0f));
        RenderFindBar(*editor);
    }
    RenderEditorDiagnostics(*editor);

    float bottomH = ImGui::GetTextLineHeightWithSpacing() + 2.0f;
    float availH = ImGui::GetContentRegionAvail().y;
    ImVec2 editorSize(ImGui::GetContentRegionAvail().x, std::max(availH - bottomH, 100.0f));
    editor->Render(editorSize);

    ImGui::Dummy(ImVec2(0.0f, 2.0f));
    char info[256];
    std::snprintf(info, sizeof(info), "Ln %d, Col %d   Sel %d   Spaces: 4   %s   Lua",
                  editor->CursorLine() + 1, editor->CursorCol() + 1,
                  editor->SelectionLength(), editor->IsCrlf() ? "CRLF" : "LF");
    ImGui::TextDisabled("%s", info);
    const char* syntaxText = editor->HasError() ? "Syntax error" : "Syntax OK";
    float syntaxW = ImGui::CalcTextSize(syntaxText).x;
    ImGui::SameLine(std::max(ImGui::GetCursorPosX(), contentRight - syntaxW));
    ImGui::PushStyleColor(ImGuiCol_Text, Col(editor->HasError() ? kColRed : kColTeal));
    ImGui::TextUnformatted(syntaxText);
    ImGui::PopStyleColor();

    if (deferredEditorClose >= 0) RequestCloseEditorTab(deferredEditorClose);
}

void Console::RenderLiveEditTab()
{
    ImGui::Dummy(ImVec2(0.0f, 6.0f));
    if (!ai_) {
        ImGui::TextDisabled("AI Bridge is not available in this build.");
        return;
    }

    const bool running = ai_->IsRunning();
    const std::string url = "http://127.0.0.1:" + std::to_string(ai_->Port()) + "/";

    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(8.0f, 0.0f));
    if (running) {
        if (DangerButton("Stop live edit")) {
            ai_->Stop();
            Print("AI Bridge stopped", ConsoleLevel::Warning);
        }
    } else {
        if (AccentButton("Start live edit", true)) {
            if (ai_->Start()) Print("AI Bridge started: " + url, ConsoleLevel::Success);
            else Print("AI Bridge failed to start (port busy? see log)", ConsoleLevel::Error);
        }
    }
    ImGui::SameLine();
    if (AccentButton("Restart")) {
        ai_->Stop();
        if (ai_->Start()) Print("AI Bridge restarted: " + url, ConsoleLevel::Success);
        else Print("AI Bridge failed to restart (port busy? see log)", ConsoleLevel::Error);
    }
    ImGui::SameLine();
    if (AccentButton("Copy URL")) {
        CopyTextToClipboard(url);
        bridgeUrlCopiedAt_ = GetTickCount64();
    }
    if (bridgeUrlCopiedAt_ != 0 && GetTickCount64() - bridgeUrlCopiedAt_ < 1600) {
        ImGui::SameLine();
        ImGui::AlignTextToFramePadding();
        ImGui::PushStyleColor(ImGuiCol_Text, Col(kColTeal));
        ImGui::TextUnformatted("Copied");
        ImGui::PopStyleColor();
    }
    ImGui::PopStyleVar();

    ImGui::Dummy(ImVec2(0.0f, 10.0f));

    {
        float sendWidth = ButtonTextWidth("Send");
        float inputWidth = std::max(80.0f, ImGui::GetContentRegionAvail().x - sendWidth - 8.0f);
        ImGui::SetNextItemWidth(inputWidth);
        bool submit = ImGui::InputTextWithHint("##live_text_prompt", "Write to AI by text...",
                                                livePrompt_, sizeof(livePrompt_),
                                                ImGuiInputTextFlags_EnterReturnsTrue);
        ImGui::SameLine(0.0f, 8.0f);
        if (AccentButton("Send", true)) submit = true;
        if (submit) {
            std::string text = TrimText(livePrompt_);
            if (!text.empty()) {
                if (!ai_->SubmitTextMessage(text)) Print("Text message is empty", ConsoleLevel::Warning);
            }
            livePrompt_[0] = '\0';
        }
    }
    ImGui::Dummy(ImVec2(0.0f, 10.0f));

    float totalWidth = ImGui::GetContentRegionAvail().x;
    float cardHeight = ImGui::GetContentRegionAvail().y;
    if (cardHeight < 140.0f) cardHeight = 140.0f;
    const float gap = 12.0f;
    float leftWidth = (totalWidth - gap) * 0.44f;
    float rightWidth = totalWidth - gap - leftWidth;

    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(0.0f, 0.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, 12.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_ChildBorderSize, 1.0f);
    ImGui::PushStyleColor(ImGuiCol_ChildBg, Col(kColPane));
    ImGui::PushStyleColor(ImGuiCol_Border, Col(kColLine));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(16.0f, 14.0f));

    if (ImGui::BeginChild("##live_info_card", ImVec2(leftWidth, cardHeight), ImGuiChildFlags_Borders,
                          ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse)) {
        ImGui::TextDisabled("AI BRIDGE  /  LIVE EDIT");
        ImGui::Dummy(ImVec2(0.0f, 6.0f));
        ImGui::PushStyleColor(ImGuiCol_Text, Col(running ? kColTeal : kColRed));
        ImGui::TextUnformatted(running ? "RUNNING" : "STOPPED");
        ImGui::PopStyleColor();
        ImGui::SameLine();
        char portText[64];
        std::snprintf(portText, sizeof(portText), "  port %u", static_cast<unsigned>(ai_->Port()));
        ImGui::TextDisabled("%s", portText);

        ImGui::Dummy(ImVec2(0.0f, 8.0f));
        Microphone::Status mic = ai_->GetMicrophoneStatus();
        bool micOn = mic.running;
        if (ImGui::Checkbox("Listen microphone (live)", &micOn)) {
            std::string micError;
            if (!ai_->SetMicrophoneEnabled(micOn, &micError)) {
                Print("Microphone: " + micError, ConsoleLevel::Error);
            } else {
                Print(micOn ? "Microphone listening (16 kHz mono)" : "Microphone stopped",
                      micOn ? ConsoleLevel::Success : ConsoleLevel::Info);
            }
            mic = ai_->GetMicrophoneStatus();
        }
        if (mic.running) {
            char micInfo[160];
            std::snprintf(micInfo, sizeof(micInfo), "level %.0f%%  ·  %.1fs buffered  ·  %s",
                          mic.level * 100.0, mic.bufferedSeconds, mic.device.c_str());
            ImGui::TextDisabled("%s", micInfo);
            ImGui::ProgressBar(static_cast<float>(mic.level), ImVec2(-1.0f, 4.0f), "");
        } else if (!mic.error.empty()) {
            ImGui::TextDisabled("MIC: %s", mic.error.c_str());
        }
        std::string lastVoice = ai_->LastVoiceText();
        if (!lastVoice.empty()) ImGui::TextWrapped("Voice: %s", lastVoice.c_str());
        if (ai_->IsSpeakerPlaying()) {
            ImGui::PushStyleColor(ImGuiCol_Text, Col(kColTeal));
            ImGui::TextUnformatted("Speaker: playing AI audio");
            ImGui::PopStyleColor();
        }

        ImGui::Dummy(ImVec2(0.0f, 8.0f));
        ImGui::TextDisabled("Endpoint");
        if (ImFont* mono = ImGuiLayer::MonospaceFont()) ImGui::PushFont(mono, 15.0f);
        ImGui::PushStyleColor(ImGuiCol_Text, Col(kColPink));
        ImGui::TextWrapped("%s", url.c_str());
        ImGui::PopStyleColor();
        if (ImGuiLayer::MonospaceFont()) ImGui::PopFont();

        ImGui::Dummy(ImVec2(0.0f, 8.0f));
        char totalText[96];
        std::snprintf(totalText, sizeof(totalText), "Requests handled: %llu",
                      static_cast<unsigned long long>(ai_->TotalRequests()));
        ImGui::TextDisabled("%s", totalText);
        ImGui::Dummy(ImVec2(0.0f, 8.0f));
        ImGui::Separator();
        ImGui::Dummy(ImVec2(0.0f, 8.0f));
        ImGui::TextWrapped("AI agents can write and reload scripts, execute console/Lua commands, read logs and take screenshots.");
        ImGui::Dummy(ImVec2(0.0f, 6.0f));
        ImGui::TextDisabled("Loopback only. Port override: MOONLOADER_AI_PORT");
        ImGui::Dummy(ImVec2(0.0f, 6.0f));
        ImGui::TextDisabled("PUT /api/scripts/write?path=file.lua&reload=1");
        ImGui::TextDisabled("POST /api/console/exec  ·  POST /api/lua");
        ImGui::TextDisabled("GET /api/log  ·  GET /api/screenshot");
        ImGui::TextDisabled("GET /api/mic/latest.wav  ·  POST /api/voice  ·  POST /api/audio/play");
    }
    ImGui::EndChild();

    ImGui::SameLine(0.0f, gap);
    if (ImGui::BeginChild("##live_activity_card", ImVec2(rightWidth, cardHeight), ImGuiChildFlags_Borders,
                          ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse)) {
        ImGui::TextDisabled("RECENT AI REQUESTS");
        ImGui::Dummy(ImVec2(0.0f, 6.0f));
        std::vector<AiBridge::RequestLogEntry> entries = ai_->RecentRequests();
        if (entries.empty()) {
            ImGui::TextDisabled("No requests yet.");
        } else if (ImGui::BeginTable("##ai_requests_table", 3,
                                     ImGuiTableFlags_ScrollY | ImGuiTableFlags_RowBg |
                                     ImGuiTableFlags_BordersInnerH | ImGuiTableFlags_SizingStretchProp,
                                     ImVec2(0.0f, ImGui::GetContentRegionAvail().y))) {
            ImGui::TableSetupColumn("Time", ImGuiTableColumnFlags_WidthFixed, 72.0f);
            ImGui::TableSetupColumn("Method", ImGuiTableColumnFlags_WidthFixed, 60.0f);
            ImGui::TableSetupColumn("Request", ImGuiTableColumnFlags_WidthStretch);
            ImGui::TableHeadersRow();
            for (auto it = entries.rbegin(); it != entries.rend(); ++it) {
                ImGui::TableNextRow();
                ImGui::TableSetColumnIndex(0);
                ImGui::TextDisabled("%s", it->time.c_str());
                ImGui::TableSetColumnIndex(1);
                ImGui::PushStyleColor(ImGuiCol_Text, Col(it->method == "GET" ? kColBlue : kColAmber));
                ImGui::TextUnformatted(it->method.c_str());
                ImGui::PopStyleColor();
                ImGui::TableSetColumnIndex(2);
                ImGui::TextUnformatted(it->target.c_str());
            }
            ImGui::EndTable();
        }
    }
    ImGui::EndChild();

    ImGui::PopStyleVar(3);
    ImGui::PopStyleColor(2);
    ImGui::PopStyleVar();
}

void Console::RenderStatusBar()
{
    ImVec2 winPos = ImGui::GetWindowPos();
    ImVec2 winSize = ImGui::GetWindowSize();
    float barY = winPos.y + winSize.y - 30.0f;
    ImDrawList* dl = ImGui::GetWindowDrawList();
    dl->AddLine(ImVec2(winPos.x, barY), ImVec2(winPos.x + winSize.x, barY), U32(kColLine), 1.0f);

    ImGui::PushFont(nullptr, 12.0f);
    float textY = barY + (30.0f - ImGui::GetTextLineHeight()) * 0.5f;
    ImVec2 p(winPos.x + 18.0f, textY);
    ImDrawList* draw = ImGui::GetWindowDrawList();
    const ImU32 dim = U32(kColDim);

    char text[128];
    std::snprintf(text, sizeof(text), "%s", LUAJIT_VERSION);
    draw->AddText(p, dim, text);
    p.x += ImGui::CalcTextSize(text).x + 20.0f;

    if (activeTab_ == 2) {
        if (const CodeEditor* active = ActiveEditor()) {
            std::snprintf(text, sizeof(text), "Ln %d, Col %d",
                          active->CursorLine() + 1, active->CursorCol() + 1);
            draw->AddText(p, dim, text);
            p.x += ImGui::CalcTextSize(text).x + 20.0f;
        }
    }

    int paused = 0;
    std::vector<LuaScript*> scripts = engine_.GetScripts();
    for (LuaScript* script : scripts) if (script && script->IsPaused()) ++paused;
    if (paused > 0) std::snprintf(text, sizeof(text), "Scripts: %d (paused: %d)", static_cast<int>(scripts.size()), paused);
    else std::snprintf(text, sizeof(text), "Scripts: %d", static_cast<int>(scripts.size()));
    draw->AddText(p, dim, text);
    p.x += ImGui::CalcTextSize(text).x + 20.0f;

    const bool playerAvailable = game_.IsPlayerAvailable();
    const char* playerText = playerAvailable ? "Player: active" : "Player: menu";
    draw->AddText(p, U32(playerAvailable ? kColTeal : kColDim), playerText);
    p.x += ImGui::CalcTextSize(playerText).x + 20.0f;

    if (ai_) {
        const bool running = ai_->IsRunning();
        const char* bridgeText = running ? "Live Edit: on" : "Live Edit: off";
        draw->AddText(p, U32(running ? kColTeal : kColDim), bridgeText);
        p.x += ImGui::CalcTextSize(bridgeText).x + 20.0f;
    }

    std::snprintf(text, sizeof(text), "FPS: %.0f", lastFps_);
    draw->AddText(p, dim, text);

    const char* hint = "F1 close";
    float hw = ImGui::CalcTextSize(hint).x;
    draw->AddText(ImVec2(winPos.x + winSize.x - 18.0f - hw, textY), dim, hint);
    ImGui::PopFont();
}

bool Console::EvalLua(const std::string& code)
{
    ConsoleStateGuard stateGuard(stateLock_);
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
    bool pcallOk = false;
    bool safe = SafePatch::Run([&]() { pcallOk = luaState_->PCall(0, LUA_MULTRET, error); });
    if (!safe) {
        SafePatch::Report("console lua");
        Print("lua: native exception caught by SAFE_PATCH", ConsoleLevel::Error);
        lua_settop(state, top);
        return false;
    }
    if (!pcallOk) {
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

std::string Console::EvalLuaAndCapture(const std::string& code, bool& ok)
{
    ConsoleStateGuard stateGuard(stateLock_);
    uint64_t startSeq = 0;
    {
        EnterCriticalSection(&logLock_);
        startSeq = nextSeq_;
        LeaveCriticalSection(&logLock_);
    }
    ok = EvalLua(code);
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
