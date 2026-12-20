#include "common.h"
#include "ConsoleCommands.hpp"
#include "Console.hpp"

#include "lua/LuaScript.hpp"
#include "lua/ScriptEngine.hpp"
#include "scm/ScmBridge.hpp"
#include "ui/ImGuiLayer.hpp"

#include "imgui.h"

extern "C" {
#include "luajit.h"
}

#include <windows.h>

#include <algorithm>
#include <cctype>
#include <cerrno>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <iomanip>
#include <set>
#include <sstream>

namespace moonloader {

namespace {

std::string Lower(std::string value)
{
    for (char& c : value) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return value;
}

std::string Trim(const std::string& value)
{
    size_t start = value.find_first_not_of(" \t\r\n");
    if (start == std::string::npos) return {};
    size_t end = value.find_last_not_of(" \t\r\n");
    return value.substr(start, end - start + 1);
}

bool ParseUInt64(const std::string& text, uint64_t& value)
{
    if (text.empty()) return false;
    errno = 0;
    char* end = nullptr;
    unsigned long long parsed = std::strtoull(text.c_str(), &end, 0);
    if (errno != 0 || end == text.c_str() || *end != '\0') return false;
    value = static_cast<uint64_t>(parsed);
    return true;
}

bool ParseInt64(const std::string& text, int64_t& value)
{
    if (text.empty()) return false;
    errno = 0;
    char* end = nullptr;
    long long parsed = std::strtoll(text.c_str(), &end, 0);
    if (errno != 0 || end == text.c_str() || *end != '\0') return false;
    value = static_cast<int64_t>(parsed);
    return true;
}

bool ReadBytes(uintptr_t address, void* buffer, size_t size)
{
    if (!address || !buffer || !size) return false;
    SIZE_T read = 0;
    return ReadProcessMemory(GetCurrentProcess(), reinterpret_cast<LPCVOID>(address), buffer,
                             size, &read) && read == size;
}

bool WriteBytes(uintptr_t address, const void* buffer, size_t size)
{
    if (!address || !buffer || !size) return false;
    SIZE_T written = 0;
    if (WriteProcessMemory(GetCurrentProcess(), reinterpret_cast<LPVOID>(address), buffer,
                           size, &written) && written == size) {
        return true;
    }
    DWORD oldProtect = 0;
    if (!VirtualProtect(reinterpret_cast<LPVOID>(address), size, PAGE_EXECUTE_READWRITE, &oldProtect))
        return false;
    std::memcpy(reinterpret_cast<void*>(address), buffer, size);
    DWORD ignored = 0;
    VirtualProtect(reinterpret_cast<LPVOID>(address), size, oldProtect, &ignored);
    FlushInstructionCache(GetCurrentProcess(), reinterpret_cast<LPCVOID>(address), size);
    return true;
}

std::string FormatAddress(uintptr_t address)
{
    char buffer[32];
    std::snprintf(buffer, sizeof(buffer), "0x%llX",
                  static_cast<unsigned long long>(address));
    return buffer;
}

LuaScript* FindScript(Console& console, const std::string& query)
{
    if (query.empty()) return nullptr;
    bool numeric = true;
    for (char c : query) {
        if (!std::isdigit(static_cast<unsigned char>(c))) { numeric = false; break; }
    }
    if (numeric) {
        uint32_t id = static_cast<uint32_t>(std::strtoul(query.c_str(), nullptr, 10));
        if (LuaScript* script = console.Engine().FindScriptById(id)) return script;
    }
    if (LuaScript* script = console.Engine().FindScriptByName(query)) return script;
    std::string resolved = console.Paths().ResolveUnderScripts(query);
    for (LuaScript* script : console.Engine().GetScripts()) {
        if (!script) continue;
        if (_stricmp(script->Path().c_str(), query.c_str()) == 0 ||
            _stricmp(script->Path().c_str(), resolved.c_str()) == 0) {
            return script;
        }
    }
    return nullptr;
}

void PrintScriptList(Console& console)
{
    std::vector<LuaScript*> scripts = console.Engine().GetScripts();
    if (scripts.empty()) {
        console.Print("No scripts loaded.", ConsoleLevel::Info);
        return;
    }
    std::sort(scripts.begin(), scripts.end(), [](LuaScript* a, LuaScript* b) {
        return a && b ? a->Id() < b->Id() : a != nullptr;
    });
    console.Print("Loaded scripts: " + std::to_string(scripts.size()), ConsoleLevel::Info);
    for (LuaScript* script : scripts) {
        if (!script) continue;
        const char* status = script->IsFinished() ? "dead" : (script->IsPaused() ? "paused" : "running");
        std::ostringstream line;
        line << "  #" << script->Id() << "  [" << status << "]  " << script->Name()
             << "  (" << script->Filename() << ")";
        ConsoleLevel level = ConsoleLevel::Output;
        if (script->IsFinished()) level = ConsoleLevel::Error;
        else if (script->IsPaused()) level = ConsoleLevel::Warning;
        else level = ConsoleLevel::Success;
        console.Print(line.str(), level);
    }
}

void PrintScriptInfo(Console& console, const std::string& query)
{
    LuaScript* script = FindScript(console, query);
    if (!script) {
        console.Print("script not found: " + query, ConsoleLevel::Error);
        return;
    }
    const ScriptMetadata& meta = script->Metadata();
    console.Print("Script #" + std::to_string(script->Id()) + ": " + script->Name(), ConsoleLevel::Info);
    console.Print("  state: " + std::string(script->IsFinished() ? "dead" : (script->IsPaused() ? "paused" : "running")));
    console.Print("  file: " + script->Path());
    if (!meta.author.empty()) console.Print("  author: " + meta.author);
    if (!meta.version.empty()) console.Print("  version: " + meta.version + " (" + std::to_string(meta.versionNumber) + ")");
    if (!meta.description.empty()) console.Print("  description: " + meta.description);
    if (!meta.url.empty()) console.Print("  url: " + meta.url);
    if (!meta.dependencies.empty()) {
        std::string deps;
        for (const auto& dep : meta.dependencies) {
            if (!deps.empty()) deps += ", ";
            deps += dep;
        }
        console.Print("  dependencies: " + deps);
    }
    if (!meta.properties.empty()) {
        std::string props;
        for (const auto& prop : meta.properties) {
            if (!props.empty()) props += ", ";
            props += prop;
        }
        console.Print("  properties: " + props);
    }
}

void ListScriptFiles(Console& console, const std::string& filter)
{
    std::vector<fs::FileEntry> entries;
    fs::ScanFiles(console.Paths().ScriptsDir(), entries);
    std::sort(entries.begin(), entries.end(), [](const fs::FileEntry& a, const fs::FileEntry& b) {
        return Lower(a.relativePath) < Lower(b.relativePath);
    });
    int count = 0;
    std::string lowerFilter = Lower(filter);
    for (const auto& entry : entries) {
        if (_stricmp(entry.relativePath.c_str(), "moonloader.log") == 0) continue;
        if (!lowerFilter.empty() && Lower(entry.relativePath).find(lowerFilter) == std::string::npos)
            continue;
        std::ostringstream line;
        line << "  " << entry.relativePath << "  (" << entry.size << " bytes)";
        console.Print(line.str());
        ++count;
    }
    if (count == 0) console.Print("No files found.", ConsoleLevel::Info);
    else console.Print(std::to_string(count) + " file(s).", ConsoleLevel::Debug);
}

void CreateNewScript(Console& console, const std::string& name)
{
    std::string fileName = Trim(name);
    if (fileName.empty()) {
        console.Print("script new: file name is required", ConsoleLevel::Error);
        return;
    }
    if (fileName.find('.') == std::string::npos) fileName += ".lua";
    std::string fullPath = console.Paths().ResolveUnderScripts(fileName);
    if (fs::Exists(fullPath)) {
        console.Print("script new: file already exists: " + fileName, ConsoleLevel::Warning);
        return;
    }
    std::string scriptName = fs::StripExtension(fs::BaseName(fileName));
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
    if (!fs::WriteTextFile(fullPath, content, error)) {
        console.Print("script new: " + error, ConsoleLevel::Error);
        return;
    }
    console.Print("Created " + fileName, ConsoleLevel::Success);
    console.RefreshFileList();
    console.OpenEditor(fullPath);
}

void ScriptCommand(Console& console, const Console::Args& args)
{
    if (args.empty()) {
        PrintScriptList(console);
        return;
    }
    std::string sub = Lower(args[0]);
    auto queryAt = [&](size_t index) -> std::string {
        return index < args.size() ? args[index] : std::string();
    };
    if (sub == "list" || sub == "ls") {
        PrintScriptList(console);
    } else if (sub == "info") {
        std::string query = queryAt(1);
        if (query.empty()) console.Print("usage: script info <name|id>", ConsoleLevel::Warning);
        else PrintScriptInfo(console, query);
    } else if (sub == "load") {
        std::string file = queryAt(1);
        if (file.empty()) {
            console.Print("usage: script load <file>", ConsoleLevel::Warning);
            return;
        }
        std::string fullPath = console.Paths().ResolveUnderScripts(file);
        if (!fs::Exists(fullPath)) {
            console.Print("script load: file not found: " + file, ConsoleLevel::Error);
            return;
        }
        LuaScript* existing = nullptr;
        for (LuaScript* script : console.Engine().GetScripts()) {
            if (script && _stricmp(script->Path().c_str(), fullPath.c_str()) == 0) {
                existing = script;
                break;
            }
        }
        if (existing) {
            std::string error;
            if (console.Engine().ReloadScript(fullPath, error))
                console.Print("Reloaded script " + existing->Name(), ConsoleLevel::Success);
            else
                console.Print("script load: " + error, ConsoleLevel::Error);
        } else {
            LuaScript* loaded = console.Engine().LoadScript(fullPath);
            if (loaded) console.Print("Loaded script " + loaded->Name(), ConsoleLevel::Success);
            else console.Print("script load: failed to load " + fullPath, ConsoleLevel::Error);
        }
    } else if (sub == "reload") {
        std::string target = queryAt(1);
        if (target.empty() || Lower(target) == "all") {
            console.Engine().ReloadAll();
            console.Print("Reloaded all scripts", ConsoleLevel::Success);
        } else {
            std::string error;
            LuaScript* script = console.Engine().ReloadScript(target, error);
            if (script) console.Print("Reloaded script " + script->Name(), ConsoleLevel::Success);
            else console.Print("script reload: " + error, ConsoleLevel::Error);
        }
    } else if (sub == "unload") {
        std::string query = queryAt(1);
        if (query.empty()) {
            console.Print("usage: script unload <name|id>", ConsoleLevel::Warning);
            return;
        }
        LuaScript* script = FindScript(console, query);
        std::string name = script ? script->Name() : query;
        if (console.Engine().UnloadScript(query))
            console.Print("Unloaded script " + name, ConsoleLevel::Success);
        else
            console.Print("script not found: " + query, ConsoleLevel::Error);
    } else if (sub == "pause" || sub == "resume") {
        std::string query = queryAt(1);
        if (query.empty()) {
            console.Print("usage: script " + sub + " <name|id>", ConsoleLevel::Warning);
            return;
        }
        LuaScript* script = FindScript(console, query);
        if (!script) {
            console.Print("script not found: " + query, ConsoleLevel::Error);
            return;
        }
        if (sub == "pause") script->Pause();
        else script->Resume();
        console.Print((sub == "pause" ? "Paused script " : "Resumed script ") + script->Name(),
                      ConsoleLevel::Success);
    } else if (sub == "edit") {
        std::string target = queryAt(1);
        console.OpenEditor(target);
    } else if (sub == "files") {
        ListScriptFiles(console, queryAt(1));
    } else if (sub == "new") {
        CreateNewScript(console, queryAt(1));
    } else if (sub == "dir") {
        console.Print("Scripts directory: " + console.Paths().ScriptsDir(), ConsoleLevel::Info);
    } else if (sub == "save") {
        console.SaveEditor(false);
    } else if (sub == "delete") {
        std::string target = queryAt(1);
        if (target.empty()) {
            console.Print("usage: script delete <file>", ConsoleLevel::Warning);
            return;
        }
        std::string fullPath = console.Paths().ResolveUnderScripts(target);
        if (!fs::Exists(fullPath) || fs::IsDirectory(fullPath)) {
            console.Print("script delete: file not found: " + target, ConsoleLevel::Error);
            return;
        }
        for (LuaScript* script : console.Engine().GetScripts()) {
            if (script && _stricmp(script->Path().c_str(), fullPath.c_str()) == 0) {
                console.Engine().UnloadScript(fullPath);
                break;
            }
        }
        if (DeleteFileA(fullPath.c_str())) {
            console.Print("Deleted " + target, ConsoleLevel::Success);
            console.RefreshFileList();
        } else {
            console.Print("script delete: failed to delete " + target, ConsoleLevel::Error);
        }
    } else {
        console.Print("Unknown script subcommand '" + args[0] + "'. Usage: script <list|info|load|reload|unload|pause|resume|edit|files|new|dir|save|delete>",
                      ConsoleLevel::Error);
    }
}

void HelpCommand(Console& console, const Console::Args& args)
{
    if (!args.empty()) {
        const ConsoleCommandInfo* command = console.FindCommand(args[0]);
        if (!command) {
            console.Print("Unknown command: " + args[0], ConsoleLevel::Error);
            return;
        }
        console.Print(command->name + "  " + command->usage, ConsoleLevel::Info);
        console.Print("  " + command->description);
        console.Print("  category: " + command->category, ConsoleLevel::Debug);
        if (!command->aliases.empty()) {
            std::string aliases;
            for (const auto& alias : command->aliases) {
                if (!aliases.empty()) aliases += ", ";
                aliases += alias;
            }
            console.Print("  aliases: " + aliases, ConsoleLevel::Debug);
        }
        return;
    }
    static const char* kCategories[] = {"General", "Scripts", "Editor", "Debug"};
    std::set<std::string> knownCategories(kCategories, kCategories + 4);
    for (const char* category : kCategories) {
        console.Print("[" + std::string(category) + "]", ConsoleLevel::Info);
        size_t nameWidth = 0;
        for (const auto& command : console.Commands()) {
            if (command.category == category)
                nameWidth = std::max(nameWidth, command.name.size());
        }
        for (const auto& command : console.Commands()) {
            if (command.category != category) continue;
            std::ostringstream line;
            line << "  " << std::left << std::setw(static_cast<int>(nameWidth)) << command.name
                 << "  " << command.usage << "  - " << command.description;
            console.Print(line.str());
        }
    }
}

void MemCommand(Console& console, const Console::Args& args)
{
    if (args.empty()) {
        console.Print("usage: mem <read|write|i8|i16|i32|u32|f32|f64> ...", ConsoleLevel::Warning);
        return;
    }
    std::string sub = Lower(args[0]);
    auto requireArgs = [&](size_t count, const char* usage) -> bool {
        if (args.size() < count) {
            console.Print(std::string("usage: mem ") + usage, ConsoleLevel::Warning);
            return false;
        }
        return true;
    };
    auto parseAddress = [&](const std::string& text, uintptr_t& value) -> bool {
        uint64_t parsed = 0;
        if (!ParseUInt64(text, parsed)) {
            console.Print("invalid address: " + text, ConsoleLevel::Error);
            return false;
        }
        value = static_cast<uintptr_t>(parsed);
        return true;
    };
    if (sub == "read") {
        if (!requireArgs(2, "read <address> [size=4] [count=1]")) return;
        uintptr_t address = 0;
        if (!parseAddress(args[1], address)) return;
        uint64_t size64 = 4;
        uint64_t count64 = 1;
        if (args.size() >= 3 && !ParseUInt64(args[2], size64)) {
            console.Print("invalid size: " + args[2], ConsoleLevel::Error);
            return;
        }
        if (args.size() >= 4 && !ParseUInt64(args[3], count64)) {
            console.Print("invalid count: " + args[3], ConsoleLevel::Error);
            return;
        }
        if (size64 < 1 || size64 > 64 || count64 < 1 || count64 > 16) {
            console.Print("size must be 1..64, count 1..16", ConsoleLevel::Error);
            return;
        }
        size_t size = static_cast<size_t>(size64);
        for (uint64_t i = 0; i < count64; ++i) {
            uint8_t buffer[64] = {};
            uintptr_t current = address + static_cast<uintptr_t>(i * size);
            if (!ReadBytes(current, buffer, size)) {
                console.Print("cannot read " + FormatAddress(current), ConsoleLevel::Error);
                return;
            }
            std::ostringstream line;
            line << FormatAddress(current) << ":";
            for (size_t b = 0; b < size; ++b) {
                char byteText[8];
                std::snprintf(byteText, sizeof(byteText), " %02X", buffer[b]);
                line << byteText;
            }
            if (size == 1) {
                line << "  | i8=" << static_cast<int>(static_cast<int8_t>(buffer[0]))
                     << " u8=" << static_cast<unsigned>(buffer[0]);
            } else if (size == 2) {
                int16_t v = 0; std::memcpy(&v, buffer, 2);
                uint16_t u = 0; std::memcpy(&u, buffer, 2);
                line << "  | i16=" << v << " u16=" << u;
            } else if (size == 4) {
                int32_t iv = 0; std::memcpy(&iv, buffer, 4);
                uint32_t uv = 0; std::memcpy(&uv, buffer, 4);
                float fv = 0.0f; std::memcpy(&fv, buffer, 4);
                line << "  | i32=" << iv << " u32=" << uv << " f32=" << fv;
            } else if (size == 8) {
                int64_t iv = 0; std::memcpy(&iv, buffer, 8);
                uint64_t uv = 0; std::memcpy(&uv, buffer, 8);
                double dv = 0.0; std::memcpy(&dv, buffer, 8);
                line << "  | i64=" << iv << " u64=" << uv << " f64=" << dv;
            }
            console.Print(line.str());
        }
    } else if (sub == "write") {
        if (!requireArgs(3, "write <address> <value> [size=4]")) return;
        uintptr_t address = 0;
        if (!parseAddress(args[1], address)) return;
        uint64_t size64 = 4;
        if (args.size() >= 4 && !ParseUInt64(args[3], size64)) {
            console.Print("invalid size: " + args[3], ConsoleLevel::Error);
            return;
        }
        if (size64 != 1 && size64 != 2 && size64 != 4 && size64 != 8) {
            console.Print("size must be 1, 2, 4 or 8", ConsoleLevel::Error);
            return;
        }
        size_t size = static_cast<size_t>(size64);
        uint64_t bits = 0;
        bool hasDot = args[2].find('.') != std::string::npos ||
                      args[2].find('e') != std::string::npos ||
                      args[2].find('E') != std::string::npos;
        if (size == 4 && hasDot) {
            char* end = nullptr;
            double parsed = std::strtod(args[2].c_str(), &end);
            if (end == args[2].c_str() || *end != '\0') {
                console.Print("invalid float: " + args[2], ConsoleLevel::Error);
                return;
            }
            float f = static_cast<float>(parsed);
            uint32_t u = 0; std::memcpy(&u, &f, 4);
            bits = u;
        } else if (size == 8 && hasDot) {
            char* end = nullptr;
            double parsed = std::strtod(args[2].c_str(), &end);
            if (end == args[2].c_str() || *end != '\0') {
                console.Print("invalid double: " + args[2], ConsoleLevel::Error);
                return;
            }
            std::memcpy(&bits, &parsed, 8);
        } else {
            int64_t parsed = 0;
            if (!ParseInt64(args[2], parsed)) {
                console.Print("invalid value: " + args[2], ConsoleLevel::Error);
                return;
            }
            bits = static_cast<uint64_t>(parsed);
        }
        if (!WriteBytes(address, &bits, size)) {
            console.Print("cannot write " + FormatAddress(address), ConsoleLevel::Error);
            return;
        }
        console.Print("Wrote " + std::to_string(size) + " byte(s) at " + FormatAddress(address),
                      ConsoleLevel::Success);
    } else if (sub == "i8" || sub == "i16" || sub == "i32" || sub == "u32" || sub == "f32" || sub == "f64") {
        if (!requireArgs(2, (sub + " <address> [value]").c_str())) return;
        uintptr_t address = 0;
        if (!parseAddress(args[1], address)) return;
        size_t size = sub == "i8" ? 1 : (sub == "i16" ? 2 : (sub == "f32" ? 4 : (sub == "f64" ? 8 : 4)));
        if (args.size() >= 3) {
            uint64_t bits = 0;
            if (sub == "f32") {
                float f = static_cast<float>(std::strtod(args[2].c_str(), nullptr));
                std::memcpy(&bits, &f, 4);
            } else if (sub == "f64") {
                double d = std::strtod(args[2].c_str(), nullptr);
                std::memcpy(&bits, &d, 8);
            } else {
                int64_t parsed = 0;
                if (!ParseInt64(args[2], parsed)) {
                    console.Print("invalid value: " + args[2], ConsoleLevel::Error);
                    return;
                }
                bits = static_cast<uint64_t>(parsed);
            }
            if (!WriteBytes(address, &bits, size)) {
                console.Print("cannot write " + FormatAddress(address), ConsoleLevel::Error);
                return;
            }
            console.Print("Wrote " + sub + " at " + FormatAddress(address), ConsoleLevel::Success);
        } else {
            uint64_t bits = 0;
            if (!ReadBytes(address, &bits, size)) {
                console.Print("cannot read " + FormatAddress(address), ConsoleLevel::Error);
                return;
            }
            std::ostringstream line;
            if (sub == "i8") line << static_cast<int>(static_cast<int8_t>(bits & 0xFF));
            else if (sub == "i16") { int16_t v; std::memcpy(&v, &bits, 2); line << v; }
            else if (sub == "i32") { int32_t v; std::memcpy(&v, &bits, 4); line << v; }
            else if (sub == "u32") { uint32_t v; std::memcpy(&v, &bits, 4); line << v; }
            else if (sub == "f32") { float v; std::memcpy(&v, &bits, 4); line << v; }
            else { double v; std::memcpy(&v, &bits, 8); line << v; }
            console.Print(FormatAddress(address) + " = " + line.str());
        }
    } else {
        console.Print("Unknown mem subcommand: " + args[0], ConsoleLevel::Error);
    }
}

void LogCommand(Console& console, const Console::Args& args)
{
    std::string sub = args.empty() ? "tail" : Lower(args[0]);
    if (sub == "path") {
        console.Print(console.Paths().LogPath(), ConsoleLevel::Info);
        return;
    }
    if (sub == "clear") {
        HANDLE file = CreateFileA(console.Paths().LogPath().c_str(), GENERIC_WRITE,
                                  FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr,
                                  CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (file == INVALID_HANDLE_VALUE) {
            console.Print("log clear: failed to truncate log file", ConsoleLevel::Error);
        } else {
            CloseHandle(file);
            console.Print("Log file cleared.", ConsoleLevel::Success);
        }
        return;
    }
    uint64_t count = 20;
    if (sub == "tail" && args.size() >= 2 && !ParseUInt64(args[1], count)) {
        console.Print("invalid line count: " + args[1], ConsoleLevel::Error);
        return;
    }
    count = std::min<uint64_t>(count, 500);
    std::string content;
    std::string error;
    if (!fs::ReadTextFile(console.Paths().LogPath(), content, error, 16 * 1024 * 1024)) {
        console.Print("log: " + error, ConsoleLevel::Error);
        return;
    }
    std::vector<std::string> lines;
    size_t start = 0;
    while (start < content.size()) {
        size_t newline = content.find('\n', start);
        std::string line = newline == std::string::npos ? content.substr(start)
                                                        : content.substr(start, newline - start);
        if (!line.empty() && line.back() == '\r') line.pop_back();
        lines.push_back(std::move(line));
        if (newline == std::string::npos) break;
        start = newline + 1;
    }
    size_t first = lines.size() > count ? lines.size() - static_cast<size_t>(count) : 0;
    for (size_t i = first; i < lines.size(); ++i) console.Print(lines[i], ConsoleLevel::Debug);
}

void LuaCommand(Console& console, const Console::Args&)
{
    std::string raw = console.RawLine();
    size_t space = raw.find_first_of(" \t");
    std::string code = space == std::string::npos ? std::string() : Trim(raw.substr(space + 1));
    if (code.empty()) {
        console.Print("Lua console evaluator: LuaJIT " + std::string(LUAJIT_VERSION), ConsoleLevel::Info);
        console.Print("Usage: lua <code>   (e.g. lua print(1+2), lua =1+2)", ConsoleLevel::Info);
        return;
    }
    console.EvalLua(code);
}

void CatCommand(Console& console, const Console::Args& args)
{
    if (args.empty()) {
        console.Print("usage: cat <file>", ConsoleLevel::Warning);
        return;
    }
    std::string fullPath = console.Paths().ResolveUnderScripts(args[0]);
    std::string content;
    std::string error;
    if (!fs::ReadTextFile(fullPath, content, error, 2 * 1024 * 1024)) {
        console.Print("cat: " + error, ConsoleLevel::Error);
        return;
    }
    size_t start = 0;
    int lineNo = 1;
    while (start <= content.size()) {
        size_t newline = content.find('\n', start);
        std::string line = newline == std::string::npos ? content.substr(start)
                                                        : content.substr(start, newline - start);
        if (!line.empty() && line.back() == '\r') line.pop_back();
        char prefix[16];
        std::snprintf(prefix, sizeof(prefix), "%4d | ", lineNo++);
        console.Print(std::string(prefix) + line);
        if (newline == std::string::npos) break;
        start = newline + 1;
    }
}

void RegisterGeneralCommands(Console& console)
{
    console.RegisterCommand("help", "[command]", "Show all commands or detailed help for one command",
        "General",
        [](Console& c, const Console::Args& args) { HelpCommand(c, args); },
        {"?"});
    console.RegisterCommand("commands", "[filter]", "List command names, optionally filtered",
        "General",
        [](Console& c, const Console::Args& args) {
            std::string filter = args.empty() ? "" : Lower(args[0]);
            std::string line;
            int count = 0;
            for (const auto& command : c.Commands()) {
                if (!filter.empty() && Lower(command.name).find(filter) == std::string::npos) continue;
                if (!line.empty()) line += "  ";
                line += command.name;
                ++count;
            }
            c.Print(count > 0 ? line : "No commands matched.", count > 0 ? ConsoleLevel::Output : ConsoleLevel::Info);
        });
    console.RegisterCommand("clear", "", "Clear the console output", "General",
        [](Console& c, const Console::Args&) { c.Clear(); }, {"cls"});
    console.RegisterCommand("echo", "<text...>", "Print text to the console", "General",
        [](Console& c, const Console::Args& args) {
            std::string text;
            for (const auto& arg : args) {
                if (!text.empty()) text += ' ';
                text += arg;
            }
            c.Print(text);
        });
    console.RegisterCommand("close", "", "Close the console (same as F1)", "General",
        [](Console& c, const Console::Args&) { c.RequestCloseConsole(); });
    console.RegisterCommand("version", "", "Show MoonLoader, LuaJIT and ImGui versions", "General",
        [](Console& c, const Console::Args&) {
            c.Print("MoonLoader for GTA Vice City Stories 20th Anniversary Edition");
            c.Print(std::string("  MoonLoader: ") + common::PluginVersion);
            c.Print("  LuaJIT: " + std::string(LUAJIT_VERSION) + " (JIT + FFI)");
            c.Print("  Dear ImGui: " + std::string(IMGUI_VERSION));
            c.Print("  Loader API: v3");
            c.Print("  Scripts dir: " + c.Paths().ScriptsDir(), ConsoleLevel::Info);
        });
    console.RegisterCommand("status", "", "Show a summary of scripts, player and SCM state", "General",
        [](Console& c, const Console::Args&) {
            std::vector<LuaScript*> scripts = c.Engine().GetScripts();
            int paused = 0, running = 0;
            for (LuaScript* script : scripts) {
                if (!script) continue;
                if (script->IsFinished()) continue;
                if (script->IsPaused()) ++paused; else ++running;
            }
            c.Print("Scripts: " + std::to_string(scripts.size()) + " loaded (" +
                    std::to_string(running) + " running, " + std::to_string(paused) + " paused)");
            c.Print(std::string("Player: ") + (c.Game().IsPlayerAvailable() ? "active" : "not in gameplay"));
            c.Print(std::string("SCM runtime: ") + (ScmBridge::IsAvailable() ? "ready" : "not initialized"));
            uintptr_t base = ScmBridge::ScriptSpaceBase();
            if (base) c.Print("SCM script space: " + FormatAddress(base) + " (" +
                              std::to_string(ScmBridge::ScriptSpaceSize()) + " bytes)");
            else c.Print("SCM script space: unavailable (in menu / loading?)", ConsoleLevel::Debug);
            c.Print(std::string("ImGui: ") + (ImGuiLayer::IsAvailable() ? "ready" : "not ready"));
        });
    console.RegisterCommand("tab", "<console|scripts|editor|live>", "Switch the console tab", "General",
        [](Console& c, const Console::Args& args) {
            if (args.empty()) { c.Print("usage: tab <console|scripts|editor|live>", ConsoleLevel::Warning); return; }
            std::string tab = Lower(args[0]);
            if (tab == "console" || tab == "0") c.SelectTab(0);
            else if (tab == "scripts" || tab == "1") c.SelectTab(1);
            else if (tab == "editor" || tab == "2") c.SelectTab(2);
            else if (tab == "live" || tab == "liveedit" || tab == "ai" || tab == "3") c.SelectTab(3);
            else c.Print("Unknown tab '" + args[0] + "'. Use console, scripts, editor or live.", ConsoleLevel::Error);
        });
    console.RegisterCommand("fps", "", "Show current FPS and frame time", "General",
        [](Console& c, const Console::Args&) {
            c.Print("FPS: " + std::to_string(ImGui::GetIO().Framerate) + " (frame " +
                    std::to_string(ImGui::GetIO().DeltaTime * 1000.0f) + " ms)");
        });
}

void RegisterScriptCommands(Console& console)
{
    console.RegisterCommand("script", "<list|info|load|reload|unload|pause|resume|edit|files|new|dir|save|delete>",
        "Manage Lua scripts", "Scripts",
        [](Console& c, const Console::Args& args) { ScriptCommand(c, args); },
        {"scripts"});
    console.RegisterCommand("edit", "[file|name]", "Open a script in the built-in editor", "Editor",
        [](Console& c, const Console::Args& args) {
            c.OpenEditor(args.empty() ? std::string() : args[0]);
        });
    console.RegisterCommand("reload", "[name|id|all]", "Reload all scripts or one script", "Scripts",
        [](Console& c, const Console::Args& args) {
            if (args.empty() || Lower(args[0]) == "all") {
                c.Engine().ReloadAll();
                c.Print("Reloaded all scripts", ConsoleLevel::Success);
                return;
            }
            std::string error;
            LuaScript* script = c.Engine().ReloadScript(args[0], error);
            if (script) c.Print("Reloaded script " + script->Name(), ConsoleLevel::Success);
            else c.Print("reload: " + error, ConsoleLevel::Error);
        });
    console.RegisterCommand("unload", "<name|id>", "Unload a running script", "Scripts",
        [](Console& c, const Console::Args& args) {
            if (args.empty()) { c.Print("usage: unload <name|id>", ConsoleLevel::Warning); return; }
            LuaScript* script = FindScript(c, args[0]);
            std::string name = script ? script->Name() : args[0];
            if (c.Engine().UnloadScript(args[0])) c.Print("Unloaded script " + name, ConsoleLevel::Success);
            else c.Print("script not found: " + args[0], ConsoleLevel::Error);
        });
    console.RegisterCommand("pause", "<name|id>", "Pause a running script", "Scripts",
        [](Console& c, const Console::Args& args) {
            if (args.empty()) { c.Print("usage: pause <name|id>", ConsoleLevel::Warning); return; }
            LuaScript* script = FindScript(c, args[0]);
            if (!script) { c.Print("script not found: " + args[0], ConsoleLevel::Error); return; }
            script->Pause();
            c.Print("Paused script " + script->Name(), ConsoleLevel::Success);
        });
    console.RegisterCommand("resume", "<name|id>", "Resume a paused script", "Scripts",
        [](Console& c, const Console::Args& args) {
            if (args.empty()) { c.Print("usage: resume <name|id>", ConsoleLevel::Warning); return; }
            LuaScript* script = FindScript(c, args[0]);
            if (!script) { c.Print("script not found: " + args[0], ConsoleLevel::Error); return; }
            script->Resume();
            c.Print("Resumed script " + script->Name(), ConsoleLevel::Success);
        });
    console.RegisterCommand("cat", "<file>", "Print a script/text file with line numbers", "Editor",
        [](Console& c, const Console::Args& args) { CatCommand(c, args); });
}

void RegisterDebugCommands(Console& console)
{
    console.RegisterCommand("player", "", "Show player status, ped address and coordinates", "Debug",
        [](Console& c, const Console::Args&) {
            if (!c.Game().GetPlayerPed()) {
                c.Print("Player is not available (load a save / enter gameplay).", ConsoleLevel::Warning);
                return;
            }
            c.Print("Player ped: " + FormatAddress(c.Game().GetPlayerPed()));
            uint32_t handle = 0;
            if (c.Game().GetPlayerHandle(handle)) {
                char handleText[64];
                std::snprintf(handleText, sizeof(handleText), "Script handle: 0x%X", handle);
                c.Print(handleText);
            } else {
                c.Print("Script handle: unresolved", ConsoleLevel::Debug);
            }
            float x = 0, y = 0, z = 0;
            if (c.Game().GetPlayerPosition(x, y, z)) {
                char buffer[160];
                std::snprintf(buffer, sizeof(buffer), "Position: %.3f  %.3f  %.3f", x, y, z);
                c.Print(buffer);
            }
        });
    console.RegisterCommand("mem", "<read|write|i8|i16|i32|u32|f32|f64> ...",
        "Read/write process memory (addresses accept 0x hex)", "Debug",
        [](Console& c, const Console::Args& args) { MemCommand(c, args); }, {"memory"});
    console.RegisterCommand("scm", "", "Show SCM script runtime status", "Debug",
        [](Console& c, const Console::Args&) {
            c.Print(std::string("SCM runtime: ") + (ScmBridge::IsAvailable() ? "initialized" : "unavailable"));
            uintptr_t base = ScmBridge::ScriptSpaceBase();
            if (base) {
                c.Print("Script space: " + FormatAddress(base) + " size=" +
                        std::to_string(ScmBridge::ScriptSpaceSize()));
            } else {
                c.Print("Script space is not available right now.", ConsoleLevel::Debug);
            }
        });
    console.RegisterCommand("lua", "<code>", "Execute Lua code in a persistent console Lua state", "Debug",
        [](Console& c, const Console::Args& args) { LuaCommand(c, args); });
    console.RegisterCommand("log", "tail [n] | path | clear", "Inspect the MoonLoader log file", "Debug",
        [](Console& c, const Console::Args& args) { LogCommand(c, args); });
}

} // namespace

void RegisterBuiltInConsoleCommands(Console& console)
{
    RegisterGeneralCommands(console);
    RegisterScriptCommands(console);
    RegisterDebugCommands(console);
}

} // namespace moonloader
