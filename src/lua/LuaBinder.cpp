#include "LuaBinder.hpp"

#include "common.h"
#include "core/FileSystem.hpp"
#include "core/GamePaths.hpp"
#include "core/SafePatch.hpp"
#include "core/NativeHook.hpp"
#include "core/WindowFocus.hpp"
#include "input/InputState.hpp"

#include "LuaScript.hpp"
#include "LuaThread.hpp"
#include "ScriptEngine.hpp"
#include "GameApi.hpp"
#include "EntityWrappers.hpp"
#include "console/Console.hpp"
#include "scm/ScmBridge.hpp"
#include "ui/ImGuiBinder.hpp"
#include "ui/ImGuiLayer.hpp"

#include "vcsplugin.h"

extern "C" {
#include "lua.h"
#include "lauxlib.h"
#include "lualib.h"
}

#include <windows.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

namespace moonloader {

namespace {

struct ScriptReference {
    ScriptEngine* engine;
    uint32_t id;
};

struct ThreadReference {
    LuaScript* script;
    uint64_t threadId;
};

constexpr const char* kScriptMeta = "MoonLoader.Script";
constexpr const char* kThreadMeta = "MoonLoader.Thread";

LuaThread* ResolveThread(lua_State* state)
{
    auto* reference = static_cast<ThreadReference*>(luaL_checkudata(state, 1, kThreadMeta));
    if (!reference || !reference->threadId || !reference->script) return nullptr;
    return reference->script->FindThreadById(reference->threadId);
}

LuaScript* ResolveScript(lua_State* state, int index)
{
    auto* reference = static_cast<ScriptReference*>(luaL_checkudata(state, index, kScriptMeta));
    if (!reference || !reference->engine) return nullptr;
    return reference->engine->FindScriptById(reference->id);
}

std::string Trim(const std::string& value)
{
    size_t start = value.find_first_not_of(" \t\r\n");
    if (start == std::string::npos) return {};
    size_t end = value.find_last_not_of(" \t\r\n");
    return value.substr(start, end - start + 1);
}

bool IsNumberString(const std::string& text)
{
    if (text.empty()) return false;
    char* end = nullptr;
    std::strtod(text.c_str(), &end);
    return end && *end == '\0';
}

void SetIniValue(lua_State* state, const std::string& key, const std::string& raw, int tableIndex)
{
    if (raw == "true") {
        lua_pushboolean(state, 1);
    } else if (raw == "false") {
        lua_pushboolean(state, 0);
    } else if (IsNumberString(raw)) {
        lua_pushnumber(state, std::strtod(raw.c_str(), nullptr));
    } else {
        lua_pushlstring(state, raw.data(), raw.size());
    }
    lua_setfield(state, tableIndex, key.c_str());
}

void ParseIniIntoTable(lua_State* state, const std::string& content, int tableIndex)
{
    std::istringstream input(content);
    std::string line;
    std::string section;
    while (std::getline(input, line)) {
        line = Trim(line);
        if (line.empty() || line[0] == ';' || line[0] == '#') continue;
        if (line.front() == '[' && line.back() == ']') {
            section = Trim(line.substr(1, line.size() - 2));
            if (!section.empty()) {
                lua_getfield(state, tableIndex, section.c_str());
                if (!lua_istable(state, -1)) {
                    lua_pop(state, 1);
                    lua_newtable(state);
                    lua_pushvalue(state, -1);
                    lua_setfield(state, tableIndex, section.c_str());
                }
                lua_pop(state, 1);
            }
            continue;
        }
        size_t eq = line.find('=');
        if (eq == std::string::npos) continue;
        std::string key = Trim(line.substr(0, eq));
        std::string value = Trim(line.substr(eq + 1));
        if (value.size() >= 2 &&
            ((value.front() == '"' && value.back() == '"') ||
             (value.front() == '\'' && value.back() == '\''))) {
            value = value.substr(1, value.size() - 2);
        }
        if (key.empty()) continue;
        if (!section.empty()) {
            lua_getfield(state, tableIndex, section.c_str());
            if (lua_istable(state, -1)) SetIniValue(state, key, value, lua_gettop(state));
            lua_pop(state, 1);
        } else {
            SetIniValue(state, key, value, tableIndex);
        }
    }
}

bool WriteIniScalar(std::ostringstream& out, lua_State* state, int index)
{
    if (lua_isboolean(state, index)) {
        out << (lua_toboolean(state, index) ? "true" : "false");
        return true;
    }
    if (lua_isnumber(state, index)) {
        char buffer[64];
        std::snprintf(buffer, sizeof(buffer), "%.14g", lua_tonumber(state, index));
        out << buffer;
        return true;
    }
    if (lua_isstring(state, index)) {
        size_t length = 0;
        const char* text = lua_tolstring(state, index, &length);
        if (!text) return false;
        bool quote = length > 0 && (text[0] == ' ' || text[0] == '\t' ||
                                    text[length - 1] == ' ' || text[length - 1] == '\t');
        if (quote) out << '"';
        out.write(text, static_cast<std::streamsize>(length));
        if (quote) out << '"';
        return true;
    }
    return false;
}

void WriteIniTable(std::ostringstream& out, lua_State* state, int tableIndex, const std::string& prefix)
{
    lua_pushnil(state);
    while (lua_next(state, tableIndex) != 0) {
        if (lua_isstring(state, -2)) {
            std::string key = lua_tostring(state, -2);
            if (!lua_istable(state, -1) && prefix.empty()) {
                std::ostringstream scalar;
                if (WriteIniScalar(scalar, state, -1)) out << key << "=" << scalar.str() << "\r\n";
            }
        }
        lua_pop(state, 1);
    }
}

void WriteIniSections(std::ostringstream& out, lua_State* state, int tableIndex)
{
    lua_pushnil(state);
    while (lua_next(state, tableIndex) != 0) {
        if (lua_isstring(state, -2) && lua_istable(state, -1)) {
            std::string section = lua_tostring(state, -2);
            out << "[" << section << "]\r\n";
            int sectionIndex = lua_gettop(state);
            lua_pushnil(state);
            while (lua_next(state, sectionIndex) != 0) {
                if (lua_isstring(state, -2)) {
                    std::string key = lua_tostring(state, -2);
                    std::ostringstream scalar;
                    if (WriteIniScalar(scalar, state, -1)) out << key << "=" << scalar.str() << "\r\n";
                }
                lua_pop(state, 1);
            }
            out << "\r\n";
        }
        lua_pop(state, 1);
    }
}

void CopyDefaults(lua_State* state, int defaultsIndex, int targetIndex)
{
    if (!lua_istable(state, defaultsIndex)) return;
    lua_pushnil(state);
    while (lua_next(state, defaultsIndex) != 0) {
        if (lua_isstring(state, -2)) {
            int top = lua_gettop(state);
            lua_pushvalue(state, top - 1); /* key */
            lua_pushvalue(state, top);     /* value */
            lua_settable(state, targetIndex);
        }
        lua_pop(state, 1);
    }
}

} // namespace

LuaScript* LuaBinder::UpvalueScript(lua_State* state)
{
    return static_cast<LuaScript*>(lua_touserdata(state, lua_upvalueindex(1)));
}

void LuaBinder::PushScriptReference(lua_State* state, ScriptEngine& engine, LuaScript* script)
{
    if (!script) {
        lua_pushnil(state);
        return;
    }
    auto* reference = static_cast<ScriptReference*>(lua_newuserdata(state, sizeof(ScriptReference)));
    reference->engine = &engine;
    reference->id = script->Id();
    luaL_getmetatable(state, kScriptMeta);
    lua_setmetatable(state, -2);
}

void LuaBinder::PushThreadReference(lua_State* state, LuaScript* script, LuaThread* thread)
{
    if (!script || !thread) {
        lua_pushnil(state);
        return;
    }
    auto* reference = static_cast<ThreadReference*>(lua_newuserdata(state, sizeof(ThreadReference)));
    reference->script = script;
    reference->threadId = thread->Id();
    luaL_getmetatable(state, kThreadMeta);
    lua_setmetatable(state, -2);
}

std::string LuaBinder::ValueToString(lua_State* state, int index)
{
    int type = lua_type(state, index);
    switch (type) {
    case LUA_TSTRING:
    case LUA_TNUMBER:
        return lua_tostring(state, index);
    case LUA_TBOOLEAN:
        return lua_toboolean(state, index) ? "true" : "false";
    case LUA_TNIL:
        return "nil";
    default: {
        const char* name = lua_typename(state, type);
        int indexCopy = index;
        if (indexCopy < 0) indexCopy = lua_gettop(state) + indexCopy + 1;
        char buf[64];
        std::snprintf(buf, sizeof(buf), "%s: %p", name ? name : "value",
                      lua_topointer(state, indexCopy));
        return buf;
    }
    }
}

void LuaBinder::RegisterGlobal(lua_State* state, const char* name, lua_CFunction function,
                               LuaScript& script)
{
    lua_pushlightuserdata(state, &script);
    lua_pushcclosure(state, function, 1);
    lua_setglobal(state, name);
}

void LuaBinder::RegisterTableFunction(lua_State* state, int tableIndex, const char* name,
                                      lua_CFunction function, LuaScript& script)
{
    if (tableIndex < 0 && tableIndex > LUA_REGISTRYINDEX) tableIndex = lua_gettop(state) + tableIndex + 1;
    lua_pushstring(state, name);
    lua_pushlightuserdata(state, &script);
    lua_pushcclosure(state, function, 1);
    lua_settable(state, tableIndex);
}

void LuaBinder::Bind(ScriptEngine& engine, LuaScript& script)
{
    lua_State* state = script.State();
    if (!state) return;

    RegisterGlobal(state, "script_name", &LuaBinder::ScriptName, script);
    RegisterGlobal(state, "script_author", &LuaBinder::ScriptAuthor, script);
    RegisterGlobal(state, "script_authors", &LuaBinder::ScriptAuthors, script);
    RegisterGlobal(state, "script_version", &LuaBinder::ScriptVersion, script);
    RegisterGlobal(state, "script_version_number", &LuaBinder::ScriptVersionNumber, script);
    RegisterGlobal(state, "script_description", &LuaBinder::ScriptDescription, script);
    RegisterGlobal(state, "script_dependencies", &LuaBinder::ScriptDependencies, script);
    RegisterGlobal(state, "script_moonloader", &LuaBinder::ScriptMoonloader, script);
    RegisterGlobal(state, "script_url", &LuaBinder::ScriptUrl, script);
    RegisterGlobal(state, "script_properties", &LuaBinder::ScriptProperties, script);
    RegisterGlobal(state, "wait", &LuaBinder::Wait, script);
    RegisterGlobal(state, "print", &LuaBinder::Print, script);
    RegisterGlobal(state, "thisScript", &LuaBinder::ThisScript, script);
    RegisterGlobal(state, "reloadScripts", &LuaBinder::ReloadScripts, script);
    RegisterGlobal(state, "addEventHandler", &LuaBinder::AddEventHandler, script);
    RegisterGlobal(state, "removeEventHandler", &LuaBinder::RemoveEventHandler, script);
    RegisterGlobal(state, "isKeyDown", &LuaBinder::IsKeyDown, script);
    RegisterGlobal(state, "isKeyPressed", &LuaBinder::IsKeyPressed, script);
    RegisterGlobal(state, "isKeyJustPressed", &LuaBinder::IsKeyPressed, script);
    RegisterGlobal(state, "wasKeyPressed", &LuaBinder::IsKeyPressed, script);
    RegisterGlobal(state, "isKeyReleased", &LuaBinder::IsKeyReleased, script);
    RegisterGlobal(state, "isKeyJustReleased", &LuaBinder::IsKeyReleased, script);
    RegisterGlobal(state, "wasKeyReleased", &LuaBinder::IsKeyReleased, script);
    RegisterGlobal(state, "isKeyUp", &LuaBinder::IsKeyUp, script);
    RegisterGlobal(state, "isWindowFocused", &LuaBinder::IsWindowFocused, script);
    RegisterGlobal(state, "setGameInputBlocked", &LuaBinder::SetGameInputBlocked, script);
    RegisterGlobal(state, "isMouseButtonDown", &LuaBinder::IsMouseButtonDown, script);
    RegisterGlobal(state, "isMouseButtonPressed", &LuaBinder::IsMouseButtonPressed, script);
    RegisterGlobal(state, "isMouseButtonReleased", &LuaBinder::IsMouseButtonReleased, script);
    RegisterGlobal(state, "getMousePos", &LuaBinder::GetMousePos, script);
    RegisterGlobal(state, "setMousePos", &LuaBinder::SetMousePos, script);
    RegisterGlobal(state, "getCursorPos", &LuaBinder::GetMousePos, script);
    RegisterGlobal(state, "setCursorPos", &LuaBinder::SetMousePos, script);
    RegisterGlobal(state, "setCursorVisible", &LuaBinder::SetCursorVisible, script);
    RegisterGlobal(state, "isCursorVisible", &LuaBinder::IsCursorVisible, script);
    RegisterGlobal(state, "getTickCount", &LuaBinder::GetTickCount, script);
    RegisterGlobal(state, "getScreenResolution", &LuaBinder::GetScreenResolution, script);
    RegisterGlobal(state, "isPlayerPlaying", &LuaBinder::IsPlayerPlaying, script);
    RegisterGlobal(state, "getPlayerPos", &LuaBinder::GetPlayerPosition, script);
    RegisterGlobal(state, "getPlayerPed", &LuaBinder::GetPlayerPed, script);
    RegisterGlobal(state, "doesFileExist", &LuaBinder::DoesFileExist, script);
    RegisterGlobal(state, "doesDirectoryExist", &LuaBinder::DoesDirectoryExist, script);
    RegisterGlobal(state, "getWorkingDirectory", &LuaBinder::GetWorkingDirectory, script);
    RegisterGlobal(state, "getGameDirectory", &LuaBinder::GetGameDirectory, script);
    RegisterGlobal(state, "getScriptsDirectory", &LuaBinder::GetScriptsDirectory, script);
    RegisterGlobal(state, "getConfigDirectory", &LuaBinder::GetConfigDirectory, script);
    RegisterGlobal(state, "getPluginDirectory", &LuaBinder::GetPluginDirectory, script);
    RegisterGlobal(state, "getMoonloaderVersion", &LuaBinder::GetMoonloaderVersion, script);

    RegisterScriptObject(state, script);
    RegisterScriptLibrary(state, script);
    RegisterLuaThreadLibrary(state, script);
    RegisterMemoryLibrary(state, script);
    RegisterIniLibrary(state, script);
    RegisterGameLibrary(state, script);
    RegisterInputLibrary(state, script);
    GameApi::Bind(state, script);
    RegisterEntityWrappers(state);
    RegisterConsoleLibrary(state, script);
    RegisterCameraLibrary(state, script);
    ScmBridge::BindLua(state, script);
    ImGuiBinder::Bind(state, script);

    // Allow require() of user modules next to scripts.
    std::string scriptsDir = engine.Paths().ScriptsDir();
    for (char& c : scriptsDir) if (c == '\\') c = '/';
    lua_getglobal(state, "package");
    if (lua_istable(state, -1)) {
        lua_getfield(state, -1, "path");
        const char* current = lua_tostring(state, -1);
        std::string path = scriptsDir + "/?.lua;" + scriptsDir + "/?/init.lua;";
        if (current && *current) path += current;
        else path += "?.lua;?/init.lua";
        lua_pop(state, 1);
        lua_pushlstring(state, path.data(), path.size());
        lua_setfield(state, -2, "path");
    }
    lua_pop(state, 1);
}

void LuaBinder::RegisterScriptObject(lua_State* state, LuaScript& script)
{
    if (luaL_newmetatable(state, kScriptMeta)) {
        lua_pushcfunction(state, &LuaBinder::ScriptObjectIndex);
        lua_setfield(state, -2, "__index");
        lua_pushcfunction(state, &LuaBinder::ScriptObjectToString);
        lua_setfield(state, -2, "__tostring");
    }
    lua_pop(state, 1);
    (void)script;
}

void LuaBinder::RegisterScriptLibrary(lua_State* state, LuaScript& script)
{
    lua_newtable(state);
    int table = lua_gettop(state);
    RegisterTableFunction(state, table, "load", &LuaBinder::ScriptLoad, script);
    RegisterTableFunction(state, table, "find", &LuaBinder::ScriptFind, script);
    RegisterTableFunction(state, table, "list", &LuaBinder::ScriptList, script);
    RegisterTableFunction(state, table, "get", &LuaBinder::ScriptGet, script);
    if (script.State()) {
        PushScriptReference(state, script.Engine(), &script);
        lua_setfield(state, table, "this");
    }
    lua_setglobal(state, "script");
}

void LuaBinder::RegisterLuaThreadLibrary(lua_State* state, LuaScript& script)
{
    lua_newtable(state);
    int table = lua_gettop(state);
    RegisterTableFunction(state, table, "create", &LuaBinder::LuaThreadCreate, script);
    lua_setglobal(state, "lua_thread");

    if (luaL_newmetatable(state, kThreadMeta)) {
        lua_pushcfunction(state, &LuaBinder::ThreadObjectIndex);
        lua_setfield(state, -2, "__index");
        lua_pushcfunction(state, &LuaBinder::ThreadObjectToString);
        lua_setfield(state, -2, "__tostring");
    }
    lua_pop(state, 1);
}

void LuaBinder::RegisterMemoryLibrary(lua_State* state, LuaScript& script)
{
    lua_newtable(state);
    int table = lua_gettop(state);
    RegisterTableFunction(state, table, "read", &LuaBinder::MemoryRead, script);
    RegisterTableFunction(state, table, "write", &LuaBinder::MemoryWrite, script);
    RegisterTableFunction(state, table, "getint8", &LuaBinder::MemoryGetInt8, script);
    RegisterTableFunction(state, table, "getint16", &LuaBinder::MemoryGetInt16, script);
    RegisterTableFunction(state, table, "getint32", &LuaBinder::MemoryGetInt32, script);
    RegisterTableFunction(state, table, "setint8", &LuaBinder::MemorySetInt8, script);
    RegisterTableFunction(state, table, "setint16", &LuaBinder::MemorySetInt16, script);
    RegisterTableFunction(state, table, "setint32", &LuaBinder::MemorySetInt32, script);
    RegisterTableFunction(state, table, "getfloat", &LuaBinder::MemoryGetFloat, script);
    RegisterTableFunction(state, table, "setfloat", &LuaBinder::MemorySetFloat, script);
    RegisterTableFunction(state, table, "getdouble", &LuaBinder::MemoryGetDouble, script);
    RegisterTableFunction(state, table, "setdouble", &LuaBinder::MemorySetDouble, script);
    RegisterTableFunction(state, table, "getint64", &LuaBinder::MemoryGetInt64, script);
    RegisterTableFunction(state, table, "setint64", &LuaBinder::MemorySetInt64, script);
    RegisterTableFunction(state, table, "getpointer", &LuaBinder::MemoryGetPointer, script);
    RegisterTableFunction(state, table, "setpointer", &LuaBinder::MemorySetPointer, script);
    RegisterTableFunction(state, table, "valid", &LuaBinder::MemoryValid, script);
    RegisterTableFunction(state, table, "readString", &LuaBinder::MemoryReadString, script);
    RegisterTableFunction(state, table, "writeString", &LuaBinder::MemoryWriteString, script);
    RegisterTableFunction(state, table, "readBytes", &LuaBinder::MemoryReadBytes, script);
    RegisterTableFunction(state, table, "writeBytes", &LuaBinder::MemoryWriteBytes, script);
    RegisterTableFunction(state, table, "base", &LuaBinder::MemoryBase, script);
    RegisterTableFunction(state, table, "module", &LuaBinder::MemoryModule, script);
    RegisterTableFunction(state, table, "scan", &LuaBinder::MemoryScan, script);
    RegisterTableFunction(state, table, "find", &LuaBinder::MemoryFind, script);
    RegisterTableFunction(state, table, "protect", &LuaBinder::MemoryProtect, script);
    RegisterTableFunction(state, table, "alloc", &LuaBinder::MemoryAlloc, script);
    RegisterTableFunction(state, table, "free", &LuaBinder::MemoryFree, script);
    RegisterTableFunction(state, table, "call", &LuaBinder::MemoryCall, script);
    RegisterTableFunction(state, table, "hook", &LuaBinder::MemoryHook, script);
    RegisterTableFunction(state, table, "unhook", &LuaBinder::MemoryUnhook, script);
    RegisterTableFunction(state, table, "unhookAll", &LuaBinder::MemoryUnhookAll, script);
    RegisterTableFunction(state, table, "callOriginal", &LuaBinder::MemoryCallOriginal, script);
    RegisterTableFunction(state, table, "hookEnabled", &LuaBinder::MemoryHookEnabled, script);
    RegisterTableFunction(state, table, "hookStats", &LuaBinder::MemoryHookStats, script);
    lua_setglobal(state, "memory");
}

static bool g_cameraFree = false;

void LuaBinder::RegisterCameraLibrary(lua_State* state, LuaScript& script)
{
    lua_newtable(state);
    int table = lua_gettop(state);
    RegisterTableFunction(state, table, "set_free", &LuaBinder::CameraSetFree, script);
    RegisterTableFunction(state, table, "set_pose", &LuaBinder::CameraSetFree, script);
    RegisterTableFunction(state, table, "disable_free", &LuaBinder::CameraDisableFree, script);
    RegisterTableFunction(state, table, "restore", &LuaBinder::CameraDisableFree, script);
    RegisterTableFunction(state, table, "is_free", &LuaBinder::CameraIsFree, script);
    lua_setglobal(state, "camera");
}

int LuaBinder::SetGameInputBlocked(lua_State* state)
{
    ImGuiLayer::SetInputBlock(lua_toboolean(state, 1) != 0);
    return 0;
}

int LuaBinder::CameraSetFree(lua_State* state)
{
    float x = static_cast<float>(luaL_checknumber(state, 1));
    float y = static_cast<float>(luaL_checknumber(state, 2));
    float z = static_cast<float>(luaL_checknumber(state, 3));
    float yawDeg = static_cast<float>(luaL_optnumber(state, 4, 0.0));
    float pitchDeg = static_cast<float>(luaL_optnumber(state, 5, 0.0));
    float rollDeg = static_cast<float>(luaL_optnumber(state, 6, 0.0));
    (void)rollDeg;
    const float pi = 3.14159265358979323846f;
    float yaw = yawDeg * pi / 180.0f;
    float pitch = pitchDeg * pi / 180.0f;
    float cp = std::cos(pitch);
    float fx = -std::sin(yaw) * cp;
    float fy = std::cos(yaw) * cp;
    float fz = std::sin(pitch);
    float tx = x + fx * 20.0f;
    float ty = y + fy * 20.0f;
    float tz = z + fz * 20.0f;
    if (tz < -99.0f) tz = -99.0f;
    std::string error;
    bool ok = ScmBridge::InvokeCameraFixed(x, y, z, tx, ty, tz, 2, &error);
    if (ok) g_cameraFree = true;
    lua_pushboolean(state, ok ? 1 : 0);
    if (!ok) lua_pushstring(state, error.c_str()); else lua_pushnil(state);
    return 2;
}

int LuaBinder::CameraDisableFree(lua_State* state)
{
    std::vector<uint32_t> outputs;
    std::string error;
    bool ok = ScmBridge::Invoke("restore_camera", {}, outputs, &error, 500);
    if (ok) g_cameraFree = false;
    lua_pushboolean(state, ok ? 1 : 0);
    if (!ok) lua_pushstring(state, error.c_str()); else lua_pushnil(state);
    return 2;
}

int LuaBinder::CameraIsFree(lua_State* state)
{
    lua_pushboolean(state, g_cameraFree ? 1 : 0);
    return 1;
}

void LuaBinder::RegisterInputLibrary(lua_State* state, LuaScript& script)
{
    lua_newtable(state);
    int table = lua_gettop(state);
    RegisterTableFunction(state, table, "isKeyDown", &LuaBinder::IsKeyDown, script);
    RegisterTableFunction(state, table, "isKeyPressed", &LuaBinder::IsKeyPressed, script);
    RegisterTableFunction(state, table, "isKeyJustPressed", &LuaBinder::IsKeyPressed, script);
    RegisterTableFunction(state, table, "wasKeyPressed", &LuaBinder::IsKeyPressed, script);
    RegisterTableFunction(state, table, "isKeyReleased", &LuaBinder::IsKeyReleased, script);
    RegisterTableFunction(state, table, "isKeyJustReleased", &LuaBinder::IsKeyReleased, script);
    RegisterTableFunction(state, table, "wasKeyReleased", &LuaBinder::IsKeyReleased, script);
    RegisterTableFunction(state, table, "isKeyUp", &LuaBinder::IsKeyUp, script);
    RegisterTableFunction(state, table, "keyState", &LuaBinder::KeyState, script);
    RegisterTableFunction(state, table, "isAnyKeyDown", &LuaBinder::IsAnyKeyDown, script);
    RegisterTableFunction(state, table, "getDownKeys", &LuaBinder::GetDownKeys, script);
    RegisterTableFunction(state, table, "isMouseButtonDown", &LuaBinder::IsMouseButtonDown, script);
    RegisterTableFunction(state, table, "isMouseButtonPressed", &LuaBinder::IsMouseButtonPressed, script);
    RegisterTableFunction(state, table, "isMouseButtonReleased", &LuaBinder::IsMouseButtonReleased, script);
    RegisterTableFunction(state, table, "mouseButtonState", &LuaBinder::MouseButtonState, script);
    RegisterTableFunction(state, table, "getMousePos", &LuaBinder::GetMousePos, script);
    RegisterTableFunction(state, table, "setMousePos", &LuaBinder::SetMousePos, script);
    RegisterTableFunction(state, table, "getCursorPos", &LuaBinder::GetMousePos, script);
    RegisterTableFunction(state, table, "setCursorPos", &LuaBinder::SetMousePos, script);
    RegisterTableFunction(state, table, "setCursorVisible", &LuaBinder::SetCursorVisible, script);
    RegisterTableFunction(state, table, "isCursorVisible", &LuaBinder::IsCursorVisible, script);
    RegisterTableFunction(state, table, "isWindowFocused", &LuaBinder::IsWindowFocused, script);
    RegisterTableFunction(state, table, "getScreenResolution", &LuaBinder::GetScreenResolution, script);
    lua_setglobal(state, "input");
}

void LuaBinder::RegisterIniLibrary(lua_State* state, LuaScript& script)
{
    lua_newtable(state);
    int table = lua_gettop(state);
    RegisterTableFunction(state, table, "load", &LuaBinder::IniLoad, script);
    RegisterTableFunction(state, table, "save", &LuaBinder::IniSave, script);
    lua_setglobal(state, "inicfg");
}

void LuaBinder::RegisterGameLibrary(lua_State* state, LuaScript& script)
{
    lua_newtable(state);
    int table = lua_gettop(state);
    RegisterTableFunction(state, table, "isPlayerPlaying", &LuaBinder::GameIsPlayerPlaying, script);
    RegisterTableFunction(state, table, "getPlayerPos", &LuaBinder::GameGetPlayerPos, script);
    RegisterTableFunction(state, table, "getPlayerPed", &LuaBinder::GameGetPlayerPed, script);
    RegisterTableFunction(state, table, "print", &LuaBinder::GamePrint, script);
    lua_setglobal(state, "game");
}

int LuaBinder::ScriptName(lua_State* state)
{
    LuaScript* script = UpvalueScript(state);
    const char* value = luaL_optstring(state, 1, "");
    script->SetDisplayName(value);
    return 0;
}

int LuaBinder::ScriptAuthor(lua_State* state)
{
    LuaScript* script = UpvalueScript(state);
    const char* value = luaL_optstring(state, 1, "");
    script->MutableMetadata().author = value;
    if (!value[0]) return 0;
    auto& authors = script->MutableMetadata().authors;
    if (std::find(authors.begin(), authors.end(), value) == authors.end())
        authors.push_back(value);
    return 0;
}

namespace {
void AppendMetadataStrings(lua_State* state, int index, std::vector<std::string>& out)
{
    if (lua_istable(state, index)) {
        lua_Integer length = static_cast<lua_Integer>(lua_objlen(state, index));
        for (lua_Integer i = 1; i <= length; ++i) {
            lua_rawgeti(state, index, i);
            if (lua_isstring(state, -1)) {
                const char* value = lua_tostring(state, -1);
                if (value && *value) out.emplace_back(value);
            }
            lua_pop(state, 1);
        }
    } else if (lua_isstring(state, index)) {
        const char* value = lua_tostring(state, index);
        if (value && *value) out.emplace_back(value);
    }
}
}

int LuaBinder::ScriptAuthors(lua_State* state)
{
    LuaScript* script = UpvalueScript(state);
    int count = lua_gettop(state);
    std::vector<std::string> values;
    for (int i = 1; i <= count; i++) AppendMetadataStrings(state, i, values);
    auto& authors = script->MutableMetadata().authors;
    for (const auto& value : values) {
        if (std::find(authors.begin(), authors.end(), value) == authors.end())
            authors.push_back(value);
    }
    if (!script->MutableMetadata().authors.empty())
        script->MutableMetadata().author = script->MutableMetadata().authors.front();
    return 0;
}

int LuaBinder::ScriptVersion(lua_State* state)
{
    LuaScript* script = UpvalueScript(state);
    script->MutableMetadata().version = luaL_optstring(state, 1, "");
    return 0;
}

int LuaBinder::ScriptVersionNumber(lua_State* state)
{
    LuaScript* script = UpvalueScript(state);
    script->MutableMetadata().versionNumber = static_cast<uint32_t>(luaL_optinteger(state, 1, 0));
    return 0;
}

int LuaBinder::ScriptDescription(lua_State* state)
{
    LuaScript* script = UpvalueScript(state);
    script->MutableMetadata().description = luaL_optstring(state, 1, "");
    return 0;
}

int LuaBinder::ScriptDependencies(lua_State* state)
{
    LuaScript* script = UpvalueScript(state);
    int count = lua_gettop(state);
    for (int i = 1; i <= count; i++)
        AppendMetadataStrings(state, i, script->MutableMetadata().dependencies);
    return 0;
}

int LuaBinder::ScriptMoonloader(lua_State* state)
{
    LuaScript* script = UpvalueScript(state);
    script->MutableMetadata().moonloaderVersion = static_cast<int>(luaL_optinteger(state, 1, 0));
    return 0;
}

int LuaBinder::ScriptUrl(lua_State* state)
{
    LuaScript* script = UpvalueScript(state);
    script->MutableMetadata().url = luaL_optstring(state, 1, "");
    return 0;
}

int LuaBinder::ScriptProperties(lua_State* state)
{
    LuaScript* script = UpvalueScript(state);
    int count = lua_gettop(state);
    for (int i = 1; i <= count; i++)
        AppendMetadataStrings(state, i, script->MutableMetadata().properties);
    return 0;
}

int LuaBinder::Wait(lua_State* state)
{
    LuaScript* script = UpvalueScript(state);
    if (!script) return 0;
    int milliseconds = static_cast<int>(luaL_optinteger(state, 1, 0));
    LuaThread* thread = script->Engine().CurrentThread();
    if (!thread) return luaL_error(state, "wait() can only be used in main() or lua_thread");
    thread->RequestWait(milliseconds);
    return lua_yield(state, 0);
}

int LuaBinder::Print(lua_State* state)
{
    LuaScript* script = UpvalueScript(state);
    if (!script) return 0;
    int count = lua_gettop(state);
    std::string message;
    for (int i = 1; i <= count; i++) {
        if (i > 1) message += "\t";
        message += ValueToString(state, i);
    }
    script->Engine().OnLuaPrint(*script, message);
    return 0;
}

int LuaBinder::ThisScript(lua_State* state)
{
    LuaScript* script = UpvalueScript(state);
    if (!script) {
        lua_pushnil(state);
        return 1;
    }
    PushScriptReference(state, script->Engine(), script);
    return 1;
}

int LuaBinder::ReloadScripts(lua_State* state)
{
    LuaScript* script = UpvalueScript(state);
    if (script) script->Engine().RequestReload();
    return 0;
}

int LuaBinder::AddEventHandler(lua_State* state)
{
    LuaScript* script = UpvalueScript(state);
    if (!script) return 0;
    const char* eventName = luaL_checkstring(state, 1);
    luaL_checktype(state, 2, LUA_TFUNCTION);
    script->AddEventHandler(eventName, state, 2);
    return 0;
}

int LuaBinder::RemoveEventHandler(lua_State* state)
{
    LuaScript* script = UpvalueScript(state);
    if (!script) {
        lua_pushinteger(state, 0);
        return 1;
    }
    const char* eventName = luaL_checkstring(state, 1);
    luaL_checktype(state, 2, LUA_TFUNCTION);
    int removed = script->RemoveEventHandler(eventName, state, 2);
    lua_pushinteger(state, removed);
    return 1;
}

int LuaBinder::IsWindowFocused(lua_State* state)
{
    lua_pushboolean(state, IsOwnWindowFocused() ? 1 : 0);
    return 1;
}

int LuaBinder::IsKeyDown(lua_State* state)
{
    int key = static_cast<int>(luaL_checkinteger(state, 1));
    lua_pushboolean(state, InputState::Instance().IsKeyDown(key) ? 1 : 0);
    return 1;
}

int LuaBinder::IsKeyPressed(lua_State* state)
{
    int key = static_cast<int>(luaL_checkinteger(state, 1));
    lua_pushboolean(state, InputState::Instance().IsKeyPressed(key) ? 1 : 0);
    return 1;
}

int LuaBinder::IsKeyReleased(lua_State* state)
{
    int key = static_cast<int>(luaL_checkinteger(state, 1));
    lua_pushboolean(state, InputState::Instance().IsKeyReleased(key) ? 1 : 0);
    return 1;
}

int LuaBinder::IsKeyUp(lua_State* state)
{
    int key = static_cast<int>(luaL_checkinteger(state, 1));
    lua_pushboolean(state, InputState::Instance().IsFocused() && !InputState::Instance().IsKeyDown(key) ? 1 : 0);
    return 1;
}

int LuaBinder::KeyState(lua_State* state)
{
    int key = static_cast<int>(luaL_checkinteger(state, 1));
    const InputState& input = InputState::Instance();
    lua_pushboolean(state, input.IsKeyDown(key) ? 1 : 0);
    lua_pushboolean(state, input.IsKeyPressed(key) ? 1 : 0);
    lua_pushboolean(state, input.IsKeyReleased(key) ? 1 : 0);
    return 3;
}

int LuaBinder::IsAnyKeyDown(lua_State* state)
{
    lua_pushboolean(state, InputState::Instance().IsAnyKeyDown() ? 1 : 0);
    return 1;
}

int LuaBinder::GetDownKeys(lua_State* state)
{
    std::vector<int> keys = InputState::Instance().GetDownKeys();
    lua_newtable(state);
    for (size_t i = 0; i < keys.size(); ++i) {
        lua_pushinteger(state, keys[i]);
        lua_rawseti(state, -2, static_cast<lua_Integer>(i + 1));
    }
    return 1;
}

namespace {
int ResolveMouseButton(lua_State* state, int index)
{
    if (lua_type(state, index) == LUA_TSTRING) {
        const char* name = lua_tostring(state, index);
        if (name) {
            if (_stricmp(name, "left") == 0 || _stricmp(name, "l") == 0 || _stricmp(name, "1") == 0) return VK_LBUTTON;
            if (_stricmp(name, "right") == 0 || _stricmp(name, "r") == 0 || _stricmp(name, "2") == 0) return VK_RBUTTON;
            if (_stricmp(name, "middle") == 0 || _stricmp(name, "m") == 0 || _stricmp(name, "3") == 0) return VK_MBUTTON;
        }
        return 0;
    }
    int button = static_cast<int>(luaL_optinteger(state, index, 0));
    if (button == 0) return VK_LBUTTON;
    if (button == 1) return VK_RBUTTON;
    if (button == 2) return VK_MBUTTON;
    return 0;
}
}

int LuaBinder::IsMouseButtonDown(lua_State* state)
{
    int vk = ResolveMouseButton(state, 1);
    lua_pushboolean(state, InputState::Instance().IsMouseDown(vk) ? 1 : 0);
    return 1;
}

int LuaBinder::IsMouseButtonPressed(lua_State* state)
{
    int vk = ResolveMouseButton(state, 1);
    lua_pushboolean(state, InputState::Instance().IsMousePressed(vk) ? 1 : 0);
    return 1;
}

int LuaBinder::IsMouseButtonReleased(lua_State* state)
{
    int vk = ResolveMouseButton(state, 1);
    lua_pushboolean(state, InputState::Instance().IsMouseReleased(vk) ? 1 : 0);
    return 1;
}

int LuaBinder::MouseButtonState(lua_State* state)
{
    int vk = ResolveMouseButton(state, 1);
    const InputState& input = InputState::Instance();
    lua_pushboolean(state, input.IsMouseDown(vk) ? 1 : 0);
    lua_pushboolean(state, input.IsMousePressed(vk) ? 1 : 0);
    lua_pushboolean(state, input.IsMouseReleased(vk) ? 1 : 0);
    return 3;
}

int LuaBinder::GetMousePos(lua_State* state)
{
    POINT pt{};
    if (!GetCursorPos(&pt)) {
        lua_pushnil(state);
        return 1;
    }
    HWND hwnd = ImGuiLayer::WindowHandle();
    if (hwnd) ScreenToClient(hwnd, &pt);
    lua_pushnumber(state, static_cast<lua_Number>(pt.x));
    lua_pushnumber(state, static_cast<lua_Number>(pt.y));
    return 2;
}

int LuaBinder::SetMousePos(lua_State* state)
{
    POINT pt{static_cast<LONG>(luaL_checkinteger(state, 1)), static_cast<LONG>(luaL_checkinteger(state, 2))};
    HWND hwnd = ImGuiLayer::WindowHandle();
    if (hwnd) ClientToScreen(hwnd, &pt);
    lua_pushboolean(state, SetCursorPos(pt.x, pt.y) != 0);
    return 1;
}

int LuaBinder::SetCursorVisible(lua_State* state)
{
    bool visible = lua_toboolean(state, 1) != 0;
    if (visible) {
        for (int i = 0; i < 64 && ShowCursor(TRUE) < 0; ++i) {}
    } else {
        for (int i = 0; i < 64 && ShowCursor(FALSE) >= 0; ++i) {}
    }
    return 0;
}

int LuaBinder::IsCursorVisible(lua_State* state)
{
    CURSORINFO info{};
    info.cbSize = sizeof(info);
    bool visible = GetCursorInfo(&info) != 0 && (info.flags & CURSOR_SHOWING) != 0;
    lua_pushboolean(state, visible);
    return 1;
}

int LuaBinder::GetTickCount(lua_State* state)
{
    lua_pushnumber(state, static_cast<lua_Number>(GetTickCount64()));
    return 1;
}

int LuaBinder::DoesFileExist(lua_State* state)
{
    const char* path = luaL_checkstring(state, 1);
    lua_pushboolean(state, fs::Exists(path) && !fs::IsDirectory(path) ? 1 : 0);
    return 1;
}

int LuaBinder::DoesDirectoryExist(lua_State* state)
{
    const char* path = luaL_checkstring(state, 1);
    lua_pushboolean(state, fs::IsDirectory(path) ? 1 : 0);
    return 1;
}

int LuaBinder::GetWorkingDirectory(lua_State* state)
{
    LuaScript* script = UpvalueScript(state);
    if (!script) { lua_pushnil(state); return 1; }
    std::string dir = script->Engine().Paths().GameDir();
    if (!dir.empty() && dir.back() != '\\' && dir.back() != '/') dir += '\\';
    if (lua_toboolean(state, 1)) {
        while (dir.size() > 1 && (dir.back() == '\\' || dir.back() == '/')) dir.pop_back();
        size_t slash = dir.find_last_of("\\/");
        if (slash != std::string::npos) dir = dir.substr(slash + 1);
        dir += '\\';
    }
    lua_pushlstring(state, dir.data(), dir.size());
    return 1;
}

int LuaBinder::GetGameDirectory(lua_State* state)
{
    LuaScript* script = UpvalueScript(state);
    if (!script) { lua_pushnil(state); return 1; }
    const std::string& dir = script->Engine().Paths().GameDir();
    lua_pushlstring(state, dir.data(), dir.size());
    return 1;
}

int LuaBinder::GetScriptsDirectory(lua_State* state)
{
    LuaScript* script = UpvalueScript(state);
    if (!script) { lua_pushnil(state); return 1; }
    const std::string& dir = script->Engine().Paths().ScriptsDir();
    lua_pushlstring(state, dir.data(), dir.size());
    return 1;
}

int LuaBinder::GetConfigDirectory(lua_State* state)
{
    LuaScript* script = UpvalueScript(state);
    if (!script) { lua_pushnil(state); return 1; }
    const std::string& dir = script->Engine().Paths().ConfigDir();
    lua_pushlstring(state, dir.data(), dir.size());
    return 1;
}

int LuaBinder::GetPluginDirectory(lua_State* state)
{
    LuaScript* script = UpvalueScript(state);
    if (!script) { lua_pushnil(state); return 1; }
    const std::string& dir = script->Engine().Paths().PluginDir();
    lua_pushlstring(state, dir.data(), dir.size());
    return 1;
}

int LuaBinder::GetMoonloaderVersion(lua_State* state)
{
    lua_pushstring(state, common::PluginVersion);
    return 1;
}

int LuaBinder::GetScreenResolution(lua_State* state)
{
    HWND hwnd = ImGuiLayer::WindowHandle();
    RECT rect{};
    if (!hwnd || !GetClientRect(hwnd, &rect)) {
        lua_pushnil(state);
        return 1;
    }
    lua_pushinteger(state, rect.right - rect.left);
    lua_pushinteger(state, rect.bottom - rect.top);
    return 2;
}

int LuaBinder::IsPlayerPlaying(lua_State* state)
{
    LuaScript* script = UpvalueScript(state);
    bool playing = script && script->Engine().Game().IsGamePlaying();
    lua_pushboolean(state, playing);
    return 1;
}

int LuaBinder::GetPlayerPosition(lua_State* state)
{
    LuaScript* script = UpvalueScript(state);
    float x = 0.0f, y = 0.0f, z = 0.0f;
    if (!script || !script->Engine().Game().GetPlayerPosition(x, y, z)) {
        lua_pushnil(state);
        return 1;
    }
    lua_pushnumber(state, x);
    lua_pushnumber(state, y);
    lua_pushnumber(state, z);
    return 3;
}

int LuaBinder::GetPlayerPed(lua_State* state)
{
    LuaScript* script = UpvalueScript(state);
    uintptr_t ped = script ? script->Engine().Game().GetPlayerPed() : 0;
    if (!ped) {
        lua_pushnil(state);
        return 1;
    }
    lua_pushnumber(state, static_cast<lua_Number>(ped));
    return 1;
}

int LuaBinder::ScriptObjectIndex(lua_State* state)
{
    auto* reference = static_cast<ScriptReference*>(luaL_checkudata(state, 1, kScriptMeta));
    if (!reference || !reference->engine) return 0;
    const char* key = luaL_checkstring(state, 2);
    LuaScript* target = reference->engine->FindScriptById(reference->id);
    if (!target) {
        if (std::strcmp(key, "isValid") == 0) { lua_pushcfunction(state, &LuaBinder::ScriptMethodIsValid); return 1; }
        if (std::strcmp(key, "pause") == 0) { lua_pushcfunction(state, &LuaBinder::ScriptMethodPause); return 1; }
        if (std::strcmp(key, "resume") == 0) { lua_pushcfunction(state, &LuaBinder::ScriptMethodResume); return 1; }
        if (std::strcmp(key, "unload") == 0) { lua_pushcfunction(state, &LuaBinder::ScriptMethodUnload); return 1; }
        if (std::strcmp(key, "reload") == 0) { lua_pushcfunction(state, &LuaBinder::ScriptMethodReload); return 1; }
        if (std::strcmp(key, "status") == 0) { lua_pushstring(state, "dead"); return 1; }
        if (std::strcmp(key, "id") == 0) { lua_pushnumber(state, reference->id); return 1; }
        lua_pushnil(state);
        return 1;
    }
    if (std::strcmp(key, "name") == 0) {
        lua_pushstring(state, target->Name().c_str());
        return 1;
    }
    if (std::strcmp(key, "author") == 0) {
        lua_pushstring(state, target->Metadata().author.c_str());
        return 1;
    }
    if (std::strcmp(key, "version") == 0) {
        lua_pushstring(state, target->Metadata().version.c_str());
        return 1;
    }
    if (std::strcmp(key, "versionNumber") == 0) {
        lua_pushnumber(state, static_cast<lua_Number>(target->Metadata().versionNumber));
        return 1;
    }
    if (std::strcmp(key, "url") == 0) {
        lua_pushstring(state, target->Metadata().url.c_str());
        return 1;
    }
    if (std::strcmp(key, "moonloaderVersion") == 0) {
        lua_pushnumber(state, static_cast<lua_Number>(target->Metadata().moonloaderVersion));
        return 1;
    }
    if (std::strcmp(key, "dependencies") == 0 || std::strcmp(key, "properties") == 0) {
        const auto& values = std::strcmp(key, "dependencies") == 0
            ? target->Metadata().dependencies : target->Metadata().properties;
        lua_newtable(state);
        int index = 1;
        for (const auto& value : values) {
            lua_pushstring(state, value.c_str());
            lua_rawseti(state, -2, index++);
        }
        return 1;
    }
    if (std::strcmp(key, "description") == 0) {
        lua_pushstring(state, target->Metadata().description.c_str());
        return 1;
    }
    if (std::strcmp(key, "path") == 0) {
        lua_pushstring(state, target->Path().c_str());
        return 1;
    }
    if (std::strcmp(key, "filename") == 0) {
        lua_pushstring(state, target->Filename().c_str());
        return 1;
    }
    if (std::strcmp(key, "id") == 0) {
        lua_pushnumber(state, target->Id());
        return 1;
    }
    if (std::strcmp(key, "status") == 0) {
        lua_pushstring(state, target->IsFinished() ? "dead" : (target->IsPaused() ? "paused" : "running"));
        return 1;
    }
    if (std::strcmp(key, "authors") == 0) {
        lua_newtable(state);
        int index = 1;
        for (const auto& author : target->Metadata().authors) {
            lua_pushstring(state, author.c_str());
            lua_rawseti(state, -2, index++);
        }
        return 1;
    }
    if (std::strcmp(key, "pause") == 0) { lua_pushcfunction(state, &LuaBinder::ScriptMethodPause); return 1; }
    if (std::strcmp(key, "resume") == 0) { lua_pushcfunction(state, &LuaBinder::ScriptMethodResume); return 1; }
    if (std::strcmp(key, "unload") == 0) { lua_pushcfunction(state, &LuaBinder::ScriptMethodUnload); return 1; }
    if (std::strcmp(key, "reload") == 0) { lua_pushcfunction(state, &LuaBinder::ScriptMethodReload); return 1; }
    if (std::strcmp(key, "isValid") == 0) { lua_pushcfunction(state, &LuaBinder::ScriptMethodIsValid); return 1; }
    lua_pushnil(state);
    return 1;
}

int LuaBinder::ScriptObjectToString(lua_State* state)
{
    auto* reference = static_cast<ScriptReference*>(luaL_checkudata(state, 1, kScriptMeta));
    if (!reference || !reference->engine) {
        lua_pushstring(state, "LuaScript(?)");
        return 1;
    }
    LuaScript* target = reference->engine->FindScriptById(reference->id);
    std::string text = "LuaScript(" + (target ? target->Name() : std::string("dead")) + ")";
    lua_pushstring(state, text.c_str());
    return 1;
}

int LuaBinder::ScriptMethodPause(lua_State* state)
{
    LuaScript* target = ResolveScript(state, 1);
    if (target) target->Pause();
    return 0;
}

int LuaBinder::ScriptMethodResume(lua_State* state)
{
    LuaScript* target = ResolveScript(state, 1);
    if (target) target->Resume();
    return 0;
}

int LuaBinder::ScriptMethodUnload(lua_State* state)
{
    LuaScript* target = ResolveScript(state, 1);
    if (target) target->RequestUnload();
    return 0;
}

int LuaBinder::ScriptMethodReload(lua_State* state)
{
    LuaScript* target = ResolveScript(state, 1);
    if (target) target->RequestReload();
    return 0;
}

int LuaBinder::ScriptMethodIsValid(lua_State* state)
{
    LuaScript* target = ResolveScript(state, 1);
    lua_pushboolean(state, target && !target->IsFinished());
    return 1;
}

int LuaBinder::ScriptLoad(lua_State* state)
{
    LuaScript* script = UpvalueScript(state);
    if (!script) return 1;
    const char* filename = luaL_checkstring(state, 1);
    std::string path = script->Engine().Paths().ResolveUnderScripts(filename);
    LuaScript* loaded = script->Engine().LoadScript(path);
    PushScriptReference(state, script->Engine(), loaded);
    return 1;
}

int LuaBinder::ScriptFind(lua_State* state)
{
    LuaScript* script = UpvalueScript(state);
    if (!script) return 1;
    const char* name = luaL_checkstring(state, 1);
    LuaScript* found = script->Engine().FindScriptByName(name);
    PushScriptReference(state, script->Engine(), found);
    return 1;
}

int LuaBinder::ScriptList(lua_State* state)
{
    LuaScript* script = UpvalueScript(state);
    lua_newtable(state);
    if (!script) return 1;
    int index = 1;
    for (LuaScript* item : script->Engine().GetScripts()) {
        if (!item || item->IsFinished()) continue;
        PushScriptReference(state, script->Engine(), item);
        lua_rawseti(state, -2, index++);
    }
    return 1;
}

int LuaBinder::ScriptGet(lua_State* state)
{
    LuaScript* script = UpvalueScript(state);
    if (!script) return 1;
    int id = static_cast<int>(luaL_checkinteger(state, 1));
    LuaScript* found = script->Engine().FindScriptById(static_cast<uint32_t>(id));
    PushScriptReference(state, script->Engine(), found);
    return 1;
}

int LuaBinder::LuaThreadCreate(lua_State* state)
{
    LuaScript* script = UpvalueScript(state);
    if (!script) return 0;
    if (!lua_isfunction(state, 1))
        return luaL_error(state, "lua_thread.create expects a function as first argument");
    int argumentCount = lua_gettop(state);
    LuaThread* thread = script->SpawnThread(state, argumentCount);
    PushThreadReference(state, script, thread);
    return 1;
}

int LuaBinder::ThreadObjectIndex(lua_State* state)
{
    const char* key = luaL_checkstring(state, 2);
    if (std::strcmp(key, "terminate") == 0) {
        lua_pushcfunction(state, &LuaBinder::ThreadMethodTerminate);
        return 1;
    }
    if (std::strcmp(key, "resume") == 0) {
        lua_pushcfunction(state, &LuaBinder::ThreadMethodResume);
        return 1;
    }
    if (std::strcmp(key, "status") == 0) {
        lua_pushcfunction(state, &LuaBinder::ThreadMethodStatus);
        return 1;
    }
    lua_pushnil(state);
    return 1;
}

int LuaBinder::ThreadObjectToString(lua_State* state)
{
    lua_pushstring(state, "LuaThread");
    return 1;
}

int LuaBinder::ThreadMethodTerminate(lua_State* state)
{
    LuaThread* thread = ResolveThread(state);
    if (thread) thread->Terminate();
    return 0;
}

int LuaBinder::ThreadMethodResume(lua_State* state)
{
    LuaThread* thread = ResolveThread(state);
    if (thread) thread->Unpark();
    return 0;
}

int LuaBinder::ThreadMethodStatus(lua_State* state)
{
    LuaThread* thread = ResolveThread(state);
    if (!thread) {
        lua_pushstring(state, "dead");
    } else if (thread->IsFinished()) {
        lua_pushstring(state, "dead");
    } else if (thread->IsParked()) {
        lua_pushstring(state, "paused");
    } else {
        lua_pushstring(state, "running");
    }
    return 1;
}

namespace {

bool SafeRead(uintptr_t address, void* buffer, size_t size)
{
    if (!address || !size) return false;
    bool result = false;
    bool ok = SafePatch::Run([&]() {
        if (vcs_memory_readable(address, size)) {
            std::memcpy(buffer, reinterpret_cast<const void*>(address), size);
            result = true;
            return;
        }
        SIZE_T read = 0;
        result = ReadProcessMemory(GetCurrentProcess(), reinterpret_cast<const void*>(address), buffer, size, &read) && read == size;
    });
    if (!ok) {
        SafePatch::Report("memory.read");
        return false;
    }
    return result;
}

bool SafeWrite(uintptr_t address, const void* buffer, size_t size, bool unprotect)
{
    if (!address || !size) return false;
    bool result = false;
    bool ok = SafePatch::Run([&]() {
        if (unprotect) {
            DWORD old = 0;
            if (!VirtualProtect(reinterpret_cast<void*>(address), size, PAGE_EXECUTE_READWRITE, &old))
                return;
            std::memcpy(reinterpret_cast<void*>(address), buffer, size);
            DWORD tmp = 0;
            VirtualProtect(reinterpret_cast<void*>(address), size, old, &tmp);
            result = true;
            return;
        }
        SIZE_T written = 0;
        result = WriteProcessMemory(GetCurrentProcess(), reinterpret_cast<void*>(address), buffer, size, &written) && written == size;
    });
    if (!ok) {
        SafePatch::Report("memory.write");
        return false;
    }
    return result;
}

} // namespace

namespace {
bool CoerceNumber(lua_State* state, int index, double& out);
uintptr_t LuaAddress(lua_State* state, int index);
}

int LuaBinder::MemoryRead(lua_State* state)
{
    uintptr_t address = LuaAddress(state, 1);
    int size = static_cast<int>(luaL_optinteger(state, 2, 4));
    if (size <= 0 || size > 8) return luaL_error(state, "memory.read: size must be 1..8");
    uint64_t value = 0;
    if (!SafeRead(address, &value, static_cast<size_t>(size))) {
        lua_pushnil(state);
        return 1;
    }
    lua_pushnumber(state, static_cast<lua_Number>(value));
    return 1;
}

namespace {
uint64_t LuaWriteValue(lua_State* state, int index)
{
    double value = luaL_checknumber(state, index);
    if (!std::isfinite(value)) return 0;
    if (value < 0.0) {
        if (value <= -9223372036854775808.0) return 0;
        return static_cast<uint64_t>(static_cast<int64_t>(value));
    }
    if (value >= 18446744073709551616.0) return 0;
    return static_cast<uint64_t>(value);
}
}

int LuaBinder::MemoryWrite(lua_State* state)
{
    uintptr_t address = LuaAddress(state, 1);
    uint64_t value = LuaWriteValue(state, 2);
    int size = static_cast<int>(luaL_optinteger(state, 3, 4));
    bool unprotect = lua_toboolean(state, 4) != 0;
    if (size <= 0 || size > 8) return luaL_error(state, "memory.write: size must be 1..8");
    lua_pushboolean(state, SafeWrite(address, &value, static_cast<size_t>(size), unprotect));
    return 1;
}

int LuaBinder::MemoryGetInt(lua_State* state, int size)
{
    uintptr_t address = LuaAddress(state, 1);
    uint64_t value = 0;
    if (!SafeRead(address, &value, static_cast<size_t>(size))) {
        lua_pushnil(state);
        return 1;
    }
    lua_pushnumber(state, static_cast<lua_Number>(value));
    return 1;
}

int LuaBinder::MemorySetInt(lua_State* state, int size)
{
    uintptr_t address = LuaAddress(state, 1);
    uint64_t value = LuaWriteValue(state, 2);
    bool unprotect = lua_toboolean(state, 3) != 0;
    lua_pushboolean(state, SafeWrite(address, &value, static_cast<size_t>(size), unprotect));
    return 1;
}

int LuaBinder::MemoryGetInt8(lua_State* state) { return MemoryGetInt(state, 1); }
int LuaBinder::MemoryGetInt16(lua_State* state) { return MemoryGetInt(state, 2); }
int LuaBinder::MemoryGetInt32(lua_State* state) { return MemoryGetInt(state, 4); }
int LuaBinder::MemorySetInt8(lua_State* state) { return MemorySetInt(state, 1); }
int LuaBinder::MemorySetInt16(lua_State* state) { return MemorySetInt(state, 2); }
int LuaBinder::MemorySetInt32(lua_State* state) { return MemorySetInt(state, 4); }

int LuaBinder::MemoryGetFloat(lua_State* state)
{
    uintptr_t address = LuaAddress(state, 1);
    float value = 0.0f;
    if (!SafeRead(address, &value, sizeof(value))) {
        lua_pushnil(state);
        return 1;
    }
    lua_pushnumber(state, value);
    return 1;
}

int LuaBinder::MemorySetFloat(lua_State* state)
{
    uintptr_t address = LuaAddress(state, 1);
    float value = static_cast<float>(luaL_checknumber(state, 2));
    bool unprotect = lua_toboolean(state, 3) != 0;
    lua_pushboolean(state, SafeWrite(address, &value, sizeof(value), unprotect));
    return 1;
}


namespace {

bool CoerceNumber(lua_State* state, int index, double& out)
{
    if (lua_isnumber(state, index)) {
        out = lua_tonumber(state, index);
        return true;
    }
    if (lua_isnoneornil(state, index)) {
        out = 0.0;
        return true;
    }
    if (lua_isboolean(state, index)) {
        out = lua_toboolean(state, index) ? 1.0 : 0.0;
        return true;
    }
    // Accept LuaJIT FFI cdata (e.g. ffi.cast("uintptr_t", ptr)) through tonumber().
    lua_getglobal(state, "tonumber");
    if (!lua_isfunction(state, -1)) {
        lua_pop(state, 1);
        return false;
    }
    lua_pushvalue(state, index);
    if (lua_pcall(state, 1, 1, 0) != 0) {
        lua_pop(state, 1);
        return false;
    }
    if (lua_isnumber(state, -1)) {
        out = lua_tonumber(state, -1);
        lua_pop(state, 1);
        return true;
    }
    lua_pop(state, 1);

    // Pointer cdata (void*, T*) is not accepted by tonumber(); cast it via FFI.
    lua_getglobal(state, "ffi");
    if (!lua_istable(state, -1)) {
        lua_pop(state, 1);
        lua_getglobal(state, "require");
        if (!lua_isfunction(state, -1)) { lua_pop(state, 1); return false; }
        lua_pushliteral(state, "ffi");
        if (lua_pcall(state, 1, 1, 0) != 0) { lua_pop(state, 1); return false; }
        if (!lua_istable(state, -1)) { lua_pop(state, 1); return false; }
    }
    lua_getfield(state, -1, "cast");
    if (!lua_isfunction(state, -1)) { lua_pop(state, 2); return false; }
    lua_pushliteral(state, "uintptr_t");
    lua_pushvalue(state, index);
    if (lua_pcall(state, 2, 1, 0) != 0) { lua_pop(state, 2); return false; }
    lua_getglobal(state, "tonumber");
    if (!lua_isfunction(state, -1)) { lua_pop(state, 3); return false; }
    lua_pushvalue(state, -2);
    if (lua_pcall(state, 1, 1, 0) != 0) { lua_pop(state, 3); return false; }
    bool ok = lua_isnumber(state, -1) != 0;
    if (ok) out = lua_tonumber(state, -1);
    lua_pop(state, 3);
    return ok;
}

uintptr_t LuaAddress(lua_State* state, int index)
{
    double value = 0.0;
    if (!CoerceNumber(state, index, value)) {
        luaL_argerror(state, index, "address number or pointer expected");
        return 0;
    }
    if (!std::isfinite(value)) return 0;
    return static_cast<uintptr_t>(static_cast<uint64_t>(static_cast<int64_t>(value)));
}

uint64_t LuaU64(lua_State* state, int index)
{
    double value = 0.0;
    if (!CoerceNumber(state, index, value)) {
        luaL_argerror(state, index, "number or pointer expected");
        return 0;
    }
    if (!std::isfinite(value)) return 0;
    return static_cast<uint64_t>(static_cast<int64_t>(value));
}

bool GetModuleRange(const char* name, uintptr_t& base, size_t& size)
{
    HMODULE module = GetModuleHandleA(name && *name ? name : nullptr);
    if (!module) return false;
    base = reinterpret_cast<uintptr_t>(module);
    size = 0;
    auto* dos = reinterpret_cast<IMAGE_DOS_HEADER*>(base);
    if (dos && dos->e_magic == IMAGE_DOS_SIGNATURE) {
        auto* nt = reinterpret_cast<IMAGE_NT_HEADERS64*>(base + static_cast<uintptr_t>(dos->e_lfanew));
        if (nt && nt->Signature == IMAGE_NT_SIGNATURE)
            size = nt->OptionalHeader.SizeOfImage;
    }
    return true;
}

struct PatternByte {
    uint8_t value = 0;
    uint8_t mask = 0;
};

bool ParsePattern(const char* text, std::vector<PatternByte>& out)
{
    out.clear();
    if (!text) return false;
    auto hex = [](char c) -> int {
        if (c >= '0' && c <= '9') return c - '0';
        if (c >= 'a' && c <= 'f') return c - 'a' + 10;
        if (c >= 'A' && c <= 'F') return c - 'A' + 10;
        return -1;
    };
    auto isSeparator = [](char c) {
        return c == ' ' || c == '\t' || c == '\r' || c == '\n' || c == ',';
    };
    auto isWildcard = [](char c) { return c == '?' || c == '*'; };
    const char* p = text;
    while (*p) {
        while (*p && isSeparator(*p)) ++p;
        if (!*p) break;
        const char* token = p;
        while (*p && !isSeparator(*p)) ++p;
        size_t length = static_cast<size_t>(p - token);
        if (length == 0) continue;
        if (length == 1 && isWildcard(token[0])) {
            out.push_back(PatternByte{0, 0});
            continue;
        }
        // Allow both spaced/concatenated byte pairs ("48 8B ?? 4?", "488B??4?")
        // and nibble wildcards ("4?", "?4").
        if (length % 2 != 0) return false;
        for (size_t i = 0; i < length; i += 2) {
            char hiChar = token[i];
            char loChar = token[i + 1];
            bool hiWild = isWildcard(hiChar);
            bool loWild = isWildcard(loChar);
            int hi = hiWild ? 0 : hex(hiChar);
            int lo = loWild ? 0 : hex(loChar);
            if (hi < 0 || lo < 0) return false;
            PatternByte byte;
            if (hiWild && loWild) {
                byte.mask = 0;
            } else if (hiWild) {
                byte.mask = 0x0F;
                byte.value = static_cast<uint8_t>(lo);
            } else if (loWild) {
                byte.mask = 0xF0;
                byte.value = static_cast<uint8_t>(hi << 4);
            } else {
                byte.mask = 0xFF;
                byte.value = static_cast<uint8_t>((hi << 4) | lo);
            }
            out.push_back(byte);
        }
    }
    return !out.empty();
}

std::vector<uintptr_t> ScanPattern(const std::vector<PatternByte>& pattern, uintptr_t start, uintptr_t end, size_t limit)
{
    std::vector<uintptr_t> results;
    if (pattern.empty() || end <= start || limit == 0) return results;
    const size_t plen = pattern.size();
    constexpr size_t kChunkSize = 4u * 1024u * 1024u;
    std::vector<uint8_t> buffer;
    std::vector<uint8_t> tail;
    uintptr_t tailEnd = 0;
    uintptr_t cursor = start;
    while (cursor < end && results.size() < limit) {
        MEMORY_BASIC_INFORMATION mbi{};
        if (!VirtualQuery(reinterpret_cast<void*>(cursor), &mbi, sizeof(mbi))) break;
        uintptr_t regionBase = reinterpret_cast<uintptr_t>(mbi.BaseAddress);
        uintptr_t regionEnd = regionBase + mbi.RegionSize;
        if (regionEnd <= cursor) break;
        const bool readableRegion =
            mbi.State == MEM_COMMIT &&
            (mbi.Protect & (PAGE_NOACCESS | PAGE_GUARD)) == 0 &&
            (mbi.Protect & 0xFF) != PAGE_NOACCESS;
        if (readableRegion) {
            uintptr_t from = std::max(cursor, start);
            uintptr_t to = std::min(regionEnd, end);
            if (from < to) {
                if (tailEnd != from) tail.clear();
                for (uintptr_t pos = from; pos < to && results.size() < limit;) {
                    size_t chunkSize = static_cast<size_t>(std::min<uintptr_t>(kChunkSize, to - pos));
                    if (!tail.empty() && tailEnd != pos) tail.clear();
                    const size_t carried = tail.size();
                    buffer.resize(carried + chunkSize);
                    if (carried) std::memcpy(buffer.data(), tail.data(), carried);
                    SIZE_T read = 0;
                    bool readOk = false;
                    uint8_t* destination = buffer.data() + carried;
                    SafePatch::Run([&]() {
                        readOk = ReadProcessMemory(GetCurrentProcess(),
                                                   reinterpret_cast<const void*>(pos),
                                                   destination, chunkSize, &read) &&
                                 read == chunkSize;
                    });
                    if (readOk && read == chunkSize) {
                        const size_t total = buffer.size();
                        const uintptr_t baseAddress = pos - static_cast<uintptr_t>(carried);
                        if (total >= plen) {
                            for (size_t i = 0; i + plen <= total && results.size() < limit; ++i) {
                                bool match = true;
                                for (size_t j = 0; j < plen; ++j) {
                                    const PatternByte& byte = pattern[j];
                                    if ((buffer[i + j] & byte.mask) != byte.value) { match = false; break; }
                                }
                                if (match) results.push_back(baseAddress + i);
                            }
                        }
                        const size_t keep = std::min(plen - 1, total);
                        tail.assign(buffer.end() - static_cast<std::ptrdiff_t>(keep), buffer.end());
                        tailEnd = pos + chunkSize;
                    } else {
                        tail.clear();
                        tailEnd = 0;
                    }
                    pos += chunkSize;
                }
            }
        } else {
            tail.clear();
            tailEnd = 0;
        }
        if (regionEnd <= cursor) break;
        cursor = regionEnd;
    }
    return results;
}

DWORD ParseProtection(lua_State* state, int index)
{
    if (lua_isnumber(state, index)) return static_cast<DWORD>(lua_tointeger(state, index));
    const char* text = luaL_checkstring(state, index);
    if (!text) return PAGE_READWRITE;
    if (_stricmp(text, "rwx") == 0 || _stricmp(text, "rwxc") == 0 || _stricmp(text, "all") == 0) return PAGE_EXECUTE_READWRITE;
    if (_stricmp(text, "rw") == 0) return PAGE_READWRITE;
    if (_stricmp(text, "rx") == 0 || _stricmp(text, "r-x") == 0) return PAGE_EXECUTE_READ;
    if (_stricmp(text, "r") == 0) return PAGE_READONLY;
    if (_stricmp(text, "x") == 0) return PAGE_EXECUTE;
    if (_stricmp(text, "noaccess") == 0 || _stricmp(text, "none") == 0) return PAGE_NOACCESS;
    return PAGE_EXECUTE_READWRITE;
}

} // namespace

int LuaBinder::MemoryGetInt64(lua_State* state) { return MemoryGetInt(state, 8); }
int LuaBinder::MemorySetInt64(lua_State* state) { return MemorySetInt(state, 8); }
int LuaBinder::MemoryGetPointer(lua_State* state) { return MemoryGetInt(state, 8); }
int LuaBinder::MemorySetPointer(lua_State* state) { return MemorySetInt(state, 8); }

int LuaBinder::MemoryGetDouble(lua_State* state)
{
    uintptr_t address = LuaAddress(state, 1);
    double value = 0.0;
    if (!SafeRead(address, &value, sizeof(value))) { lua_pushnil(state); return 1; }
    lua_pushnumber(state, value);
    return 1;
}

int LuaBinder::MemorySetDouble(lua_State* state)
{
    uintptr_t address = LuaAddress(state, 1);
    double value = luaL_checknumber(state, 2);
    bool unprotect = lua_toboolean(state, 3) != 0;
    lua_pushboolean(state, SafeWrite(address, &value, sizeof(value), unprotect));
    return 1;
}

int LuaBinder::MemoryValid(lua_State* state)
{
    uintptr_t address = LuaAddress(state, 1);
    size_t size = static_cast<size_t>(luaL_optinteger(state, 2, 1));
    if (!address || !size) { lua_pushboolean(state, 0); return 1; }
    lua_pushboolean(state, vcs_memory_readable(address, size) ? 1 : 0);
    return 1;
}

int LuaBinder::MemoryReadString(lua_State* state)
{
    uintptr_t address = LuaAddress(state, 1);
    size_t maxLen = static_cast<size_t>(luaL_optinteger(state, 2, 256));
    if (maxLen > 65536) maxLen = 65536;
    std::string text;
    text.reserve(maxLen);
    if (!address) { lua_pushnil(state); return 1; }
    for (size_t i = 0; i < maxLen; ++i) {
        uint8_t c = 0;
        if (!SafeRead(address + i, &c, 1)) { lua_pushnil(state); return 1; }
        if (c == 0) break;
        text.push_back(static_cast<char>(c));
    }
    lua_pushlstring(state, text.data(), text.size());
    return 1;
}

int LuaBinder::MemoryWriteString(lua_State* state)
{
    uintptr_t address = LuaAddress(state, 1);
    size_t len = 0;
    const char* text = luaL_checklstring(state, 2, &len);
    bool nullTerminate = lua_isnoneornil(state, 3) ? true : (lua_toboolean(state, 3) != 0);
    if (!text) { lua_pushboolean(state, 0); return 1; }
    bool ok = len == 0 ? (address != 0) : SafeWrite(address, text, len, false);
    if (ok && nullTerminate) {
        char zero = 0;
        ok = SafeWrite(address + len, &zero, 1, false);
    }
    lua_pushboolean(state, ok);
    return 1;
}

int LuaBinder::MemoryReadBytes(lua_State* state)
{
    uintptr_t address = LuaAddress(state, 1);
    size_t size = static_cast<size_t>(luaL_optinteger(state, 2, 0));
    if (!address || !size || size > 1024 * 1024) { lua_pushnil(state); return 1; }
    std::string data(size, '\0');
    if (!SafeRead(address, data.data(), size)) { lua_pushnil(state); return 1; }
    lua_pushlstring(state, data.data(), data.size());
    return 1;
}

int LuaBinder::MemoryWriteBytes(lua_State* state)
{
    uintptr_t address = LuaAddress(state, 1);
    size_t len = 0;
    const char* data = luaL_checklstring(state, 2, &len);
    bool unprotect = lua_toboolean(state, 3) != 0;
    bool ok = data && (len == 0 ? (address != 0) : SafeWrite(address, data, len, unprotect));
    lua_pushboolean(state, ok ? 1 : 0);
    return 1;
}

int LuaBinder::MemoryBase(lua_State* state)
{
    LuaScript* script = UpvalueScript(state);
    const char* name = luaL_optstring(state, 1, nullptr);
    if (!name && script) {
        uintptr_t base = script->Engine().Game().Base();
        if (base) { lua_pushnumber(state, static_cast<lua_Number>(base)); return 1; }
    }
    uintptr_t base = 0;
    size_t size = 0;
    if (!GetModuleRange(name, base, size)) { lua_pushnil(state); return 1; }
    lua_pushnumber(state, static_cast<lua_Number>(base));
    return 1;
}

int LuaBinder::MemoryModule(lua_State* state)
{
    const char* name = luaL_optstring(state, 1, nullptr);
    uintptr_t base = 0;
    size_t size = 0;
    if (!GetModuleRange(name, base, size)) { lua_pushnil(state); return 1; }
    lua_pushnumber(state, static_cast<lua_Number>(base));
    lua_pushnumber(state, static_cast<lua_Number>(size));
    return 2;
}

int LuaBinder::MemoryScan(lua_State* state)
{
    const char* text = luaL_checkstring(state, 1);
    std::vector<PatternByte> pattern;
    if (!ParsePattern(text, pattern)) { lua_pushnil(state); return 1; }
    uintptr_t start = LuaAddress(state, 2);
    uintptr_t end = LuaAddress(state, 3);
    size_t limit = static_cast<size_t>(luaL_optinteger(state, 4, 64));
    if (limit > 1024) limit = 1024;
    if (!start || !end) {
        LuaScript* script = UpvalueScript(state);
        uintptr_t base = script ? script->Engine().Game().Base() : 0;
        size_t size = 0;
        if (!base || !GetModuleRange(nullptr, base, size)) { lua_pushnil(state); return 1; }
        if (!start) start = base;
        if (!end) end = base + size;
    }
    auto results = ScanPattern(pattern, start, end, limit);
    lua_newtable(state);
    for (size_t i = 0; i < results.size(); ++i) {
        lua_pushnumber(state, static_cast<lua_Number>(results[i]));
        lua_rawseti(state, -2, static_cast<lua_Integer>(i + 1));
    }
    return 1;
}

int LuaBinder::MemoryFind(lua_State* state)
{
    const char* text = luaL_checkstring(state, 1);
    std::vector<PatternByte> pattern;
    if (!ParsePattern(text, pattern)) { lua_pushnil(state); return 1; }
    uintptr_t start = LuaAddress(state, 2);
    uintptr_t end = LuaAddress(state, 3);
    if (!start || !end) {
        LuaScript* script = UpvalueScript(state);
        uintptr_t base = script ? script->Engine().Game().Base() : 0;
        size_t size = 0;
        if (!base || !GetModuleRange(nullptr, base, size)) { lua_pushnil(state); return 1; }
        if (!start) start = base;
        if (!end) end = base + size;
    }
    auto results = ScanPattern(pattern, start, end, 1);
    if (results.empty()) { lua_pushnil(state); return 1; }
    lua_pushnumber(state, static_cast<lua_Number>(results[0]));
    return 1;
}

int LuaBinder::MemoryProtect(lua_State* state)
{
    uintptr_t address = LuaAddress(state, 1);
    size_t size = static_cast<size_t>(luaL_optinteger(state, 2, 0));
    if (!address || !size) { lua_pushboolean(state, 0); return 1; }
    DWORD newProtect = ParseProtection(state, 3);
    DWORD old = 0;
    BOOL ok = FALSE;
    SafePatch::Run([&]() {
        ok = VirtualProtect(reinterpret_cast<void*>(address), size, newProtect, &old);
    });
    lua_pushboolean(state, ok ? 1 : 0);
    lua_pushinteger(state, static_cast<lua_Integer>(old));
    return 2;
}

int LuaBinder::MemoryAlloc(lua_State* state)
{
    size_t size = static_cast<size_t>(luaL_optinteger(state, 1, 4096));
    if (!size) size = 4096;
    void* ptr = VirtualAlloc(nullptr, size, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
    if (!ptr) { lua_pushnil(state); return 1; }
    lua_pushnumber(state, static_cast<lua_Number>(reinterpret_cast<uintptr_t>(ptr)));
    return 1;
}

int LuaBinder::MemoryFree(lua_State* state)
{
    uintptr_t address = LuaAddress(state, 1);
    if (!address) { lua_pushboolean(state, 0); return 1; }
    lua_pushboolean(state, VirtualFree(reinterpret_cast<void*>(address), 0, MEM_RELEASE) ? 1 : 0);
    return 1;
}

int LuaBinder::MemoryCall(lua_State* state)
{
    uintptr_t address = LuaAddress(state, 1);
    if (!address) { lua_pushnil(state); return 1; }
    uint64_t args[6] = {};
    int top = lua_gettop(state);
    for (int i = 0; i < 6 && i + 2 <= top; ++i) args[i] = LuaU64(state, i + 2);
    using Fn = uint64_t (__fastcall*)(uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t);
    uint64_t result = 0;
    bool ok = SafePatch::Run([&]() {
        result = reinterpret_cast<Fn>(address)(args[0], args[1], args[2], args[3], args[4], args[5]);
    });
    if (!ok) {
        SafePatch::Report("memory.call");
        lua_pushnil(state);
        return 1;
    }
    lua_pushnumber(state, static_cast<lua_Number>(result));
    return 1;
}

int LuaBinder::MemoryHook(lua_State* state)
{
    LuaScript* script = UpvalueScript(state);
    uintptr_t address = LuaAddress(state, 1);
    luaL_checktype(state, 2, LUA_TFUNCTION);
    if (!script || !address) { lua_pushnil(state); return 1; }
    lua_pushvalue(state, 2);
    int ref = luaL_ref(state, LUA_REGISTRYINDEX);
    int id = 0;
    std::string error;
    if (!NativeHook::Add(address, script, ref, id, error)) {
        luaL_unref(state, LUA_REGISTRYINDEX, ref);
        lua_pushnil(state);
        lua_pushstring(state, error.c_str());
        return 2;
    }
    lua_pushinteger(state, id);
    return 1;
}

int LuaBinder::MemoryUnhook(lua_State* state)
{
    int id = static_cast<int>(luaL_checkinteger(state, 1));
    lua_pushboolean(state, NativeHook::Remove(id) ? 1 : 0);
    return 1;
}

int LuaBinder::MemoryUnhookAll(lua_State* state)
{
    LuaScript* script = UpvalueScript(state);
    if (script) NativeHook::RemoveForScript(script->Id());
    lua_pushboolean(state, 1);
    return 1;
}

int LuaBinder::MemoryCallOriginal(lua_State* state)
{
    int id = static_cast<int>(luaL_checkinteger(state, 1));
    uint64_t args[6] = {};
    int top = lua_gettop(state);
    for (int i = 0; i < 6 && i + 2 <= top; ++i) args[i] = LuaU64(state, i + 2);
    uint64_t result = NativeHook::CallOriginal(id, args, 6);
    lua_pushnumber(state, static_cast<lua_Number>(result));
    return 1;
}

int LuaBinder::MemoryHookEnabled(lua_State* state)
{
    int id = static_cast<int>(luaL_checkinteger(state, 1));
    bool enabled = lua_toboolean(state, 2) != 0;
    lua_pushboolean(state, NativeHook::SetEnabled(id, enabled) ? 1 : 0);
    return 1;
}

int LuaBinder::MemoryHookStats(lua_State* state)
{
    int id = static_cast<int>(luaL_checkinteger(state, 1));
    HookStats stats;
    if (!NativeHook::GetStats(id, stats)) { lua_pushnil(state); return 1; }
    lua_newtable(state);
    lua_pushnumber(state, static_cast<lua_Number>(stats.calls)); lua_setfield(state, -2, "calls");
    lua_pushnumber(state, static_cast<lua_Number>(stats.skipped)); lua_setfield(state, -2, "skipped");
    lua_pushnumber(state, static_cast<lua_Number>(stats.errors)); lua_setfield(state, -2, "errors");
    lua_pushboolean(state, stats.enabled ? 1 : 0); lua_setfield(state, -2, "enabled");
    lua_pushboolean(state, stats.active ? 1 : 0); lua_setfield(state, -2, "active");
    lua_pushnumber(state, static_cast<lua_Number>(stats.target)); lua_setfield(state, -2, "target");
    return 1;
}

int LuaBinder::IniLoad(lua_State* state)
{
    LuaScript* script = UpvalueScript(state);
    if (!script) return 1;
    int defaultsIndex = lua_istable(state, 1) ? 1 : 0;
    std::string filename;
    if (lua_isstring(state, 2)) filename = lua_tostring(state, 2);
    else if (lua_isstring(state, 1)) filename = lua_tostring(state, 1);
    if (filename.empty()) filename = script->Name() + ".ini";

    lua_newtable(state);
    int resultIndex = lua_gettop(state);
    if (defaultsIndex) CopyDefaults(state, defaultsIndex, resultIndex);

    std::string path = script->Engine().Paths().ResolveUnderConfig(filename);
    std::ifstream input(path, std::ios::binary);
    if (input) {
        std::ostringstream buffer;
        buffer << input.rdbuf();
        ParseIniIntoTable(state, buffer.str(), resultIndex);
    }
    return 1;
}

int LuaBinder::IniSave(lua_State* state)
{
    LuaScript* script = UpvalueScript(state);
    if (!script) {
        lua_pushboolean(state, 0);
        return 1;
    }
    luaL_checktype(state, 1, LUA_TTABLE);
    int tableIndex = 1;
    std::string filename;
    if (lua_isstring(state, 2)) filename = lua_tostring(state, 2);
    if (filename.empty()) filename = script->Name() + ".ini";
    std::string path = script->Engine().Paths().ResolveUnderConfig(filename);
    if (!fs::EnsureParentDirectory(path)) {
        lua_pushboolean(state, 0);
        return 1;
    }

    std::ostringstream out;
    WriteIniTable(out, state, tableIndex, "");
    WriteIniSections(out, state, tableIndex);
    std::ofstream output(path, std::ios::binary | std::ios::trunc);
    if (!output) {
        lua_pushboolean(state, 0);
        return 1;
    }
    std::string data = out.str();
    output.write(data.data(), static_cast<std::streamsize>(data.size()));
    output.flush();
    bool ok = output.good();
    output.close();
    lua_pushboolean(state, ok ? 1 : 0);
    return 1;
}

int LuaBinder::GameIsPlayerPlaying(lua_State* state)
{
    return IsPlayerPlaying(state);
}

int LuaBinder::GameGetPlayerPos(lua_State* state)
{
    return GetPlayerPosition(state);
}

int LuaBinder::GameGetPlayerPed(lua_State* state)
{
    return GetPlayerPed(state);
}

int LuaBinder::GamePrint(lua_State* state)
{
    return Print(state);
}

namespace {

Console* UpvalueConsole(lua_State* state)
{
    auto* engine = static_cast<ScriptEngine*>(lua_touserdata(state, lua_upvalueindex(1)));
    return engine ? engine->GetConsole() : nullptr;
}

} // namespace

void LuaBinder::RegisterConsoleLibrary(lua_State* state, LuaScript& script)
{
    lua_newtable(state);
    int table = lua_gettop(state);
    lua_pushstring(state, "exec");
    lua_pushlightuserdata(state, &script.Engine());
    lua_pushcclosure(state, &LuaBinder::ConsoleExec, 1);
    lua_settable(state, table);
    lua_pushstring(state, "open");
    lua_pushlightuserdata(state, &script.Engine());
    lua_pushcclosure(state, &LuaBinder::ConsoleOpen, 1);
    lua_settable(state, table);
    lua_pushstring(state, "close");
    lua_pushlightuserdata(state, &script.Engine());
    lua_pushcclosure(state, &LuaBinder::ConsoleClose, 1);
    lua_settable(state, table);
    lua_pushstring(state, "is_open");
    lua_pushlightuserdata(state, &script.Engine());
    lua_pushcclosure(state, &LuaBinder::ConsoleIsOpen, 1);
    lua_settable(state, table);
    lua_pushstring(state, "clear");
    lua_pushlightuserdata(state, &script.Engine());
    lua_pushcclosure(state, &LuaBinder::ConsoleClear, 1);
    lua_settable(state, table);
    lua_pushstring(state, "print");
    lua_pushlightuserdata(state, &script.Engine());
    lua_pushcclosure(state, &LuaBinder::ConsolePrint, 1);
    lua_settable(state, table);
    lua_setglobal(state, "console");
}

int LuaBinder::ConsoleExec(lua_State* state)
{
    Console* console = UpvalueConsole(state);
    if (!console) {
        lua_pushboolean(state, 0);
        lua_pushstring(state, "console unavailable");
        return 2;
    }
    const char* line = luaL_checkstring(state, 1);
    bool ok = false;
    std::string output = console->ExecuteAndCapture(line, ok);
    lua_pushboolean(state, ok ? 1 : 0);
    lua_pushlstring(state, output.data(), output.size());
    return 2;
}

int LuaBinder::ConsoleOpen(lua_State* state)
{
    if (Console* console = UpvalueConsole(state)) console->Open();
    return 0;
}

int LuaBinder::ConsoleClose(lua_State* state)
{
    if (Console* console = UpvalueConsole(state)) console->Close();
    return 0;
}

int LuaBinder::ConsoleIsOpen(lua_State* state)
{
    Console* console = UpvalueConsole(state);
    lua_pushboolean(state, console && console->IsOpen() ? 1 : 0);
    return 1;
}

int LuaBinder::ConsoleClear(lua_State* state)
{
    if (Console* console = UpvalueConsole(state)) console->Clear();
    return 0;
}

int LuaBinder::ConsolePrint(lua_State* state)
{
    Console* console = UpvalueConsole(state);
    if (!console) return 0;
    int count = lua_gettop(state);
    std::string message;
    for (int i = 1; i <= count; ++i) {
        if (i > 1) message += "\t";
        if (lua_isstring(state, i) || lua_isnumber(state, i)) {
            const char* text = lua_tostring(state, i);
            if (text) message += text;
        } else if (lua_isboolean(state, i)) {
            message += lua_toboolean(state, i) ? "true" : "false";
        } else if (lua_isnil(state, i)) {
            message += "nil";
        } else {
            char buffer[64];
            std::snprintf(buffer, sizeof(buffer), "%s: %p",
                          lua_typename(state, lua_type(state, i)), lua_topointer(state, i));
            message += buffer;
        }
    }
    console->Print(message, ConsoleLevel::Output);
    return 0;
}

} // namespace moonloader
