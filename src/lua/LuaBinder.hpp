#pragma once

#include <cstdint>
#include <string>

extern "C" {
#include "lua.h"
}

namespace moonloader {

class LuaScript;
class LuaThread;
class ScriptEngine;

class LuaBinder {
public:
    static void Bind(ScriptEngine& engine, LuaScript& script);
    static void PushScriptReference(lua_State* state, ScriptEngine& engine, LuaScript* script);
    static void PushThreadReference(lua_State* state, LuaScript* script, LuaThread* thread);

private:
    static LuaScript* UpvalueScript(lua_State* state);
    static void RegisterGlobal(lua_State* state, const char* name, lua_CFunction function,
                               LuaScript& script);
    static void RegisterTableFunction(lua_State* state, int tableIndex, const char* name,
                                      lua_CFunction function, LuaScript& script);
    static void RegisterScriptObject(lua_State* state, LuaScript& script);
    static void RegisterScriptLibrary(lua_State* state, LuaScript& script);
    static void RegisterLuaThreadLibrary(lua_State* state, LuaScript& script);
    static void RegisterMemoryLibrary(lua_State* state, LuaScript& script);
    static void RegisterIniLibrary(lua_State* state, LuaScript& script);
    static void RegisterGameLibrary(lua_State* state, LuaScript& script);
    static void RegisterConsoleLibrary(lua_State* state, LuaScript& script);
    static void RegisterCameraLibrary(lua_State* state, LuaScript& script);
    static void RegisterInputLibrary(lua_State* state, LuaScript& script);
    static std::string ValueToString(lua_State* state, int index);

    static int ScriptName(lua_State* state);
    static int ScriptAuthor(lua_State* state);
    static int ScriptAuthors(lua_State* state);
    static int ScriptVersion(lua_State* state);
    static int ScriptVersionNumber(lua_State* state);
    static int ScriptDescription(lua_State* state);
    static int ScriptDependencies(lua_State* state);
    static int ScriptMoonloader(lua_State* state);
    static int ScriptUrl(lua_State* state);
    static int ScriptProperties(lua_State* state);
    static int Wait(lua_State* state);
    static int Print(lua_State* state);
    static int ThisScript(lua_State* state);
    static int ReloadScripts(lua_State* state);
    static int AddEventHandler(lua_State* state);
    static int RemoveEventHandler(lua_State* state);
    static int IsWindowFocused(lua_State* state);
    static int SetGameInputBlocked(lua_State* state);
    static int CameraSetFree(lua_State* state);
    static int CameraDisableFree(lua_State* state);
    static int CameraIsFree(lua_State* state);
    static int IsKeyDown(lua_State* state);
    static int IsKeyPressed(lua_State* state);
    static int IsKeyReleased(lua_State* state);
    static int IsKeyUp(lua_State* state);
    static int KeyState(lua_State* state);
    static int IsAnyKeyDown(lua_State* state);
    static int GetDownKeys(lua_State* state);
    static int IsMouseButtonDown(lua_State* state);
    static int IsMouseButtonPressed(lua_State* state);
    static int IsMouseButtonReleased(lua_State* state);
    static int MouseButtonState(lua_State* state);
    static int GetMousePos(lua_State* state);
    static int SetMousePos(lua_State* state);
    static int SetCursorVisible(lua_State* state);
    static int IsCursorVisible(lua_State* state);
    static int GetTickCount(lua_State* state);
    static int GetScreenResolution(lua_State* state);
    static int DoesFileExist(lua_State* state);
    static int DoesDirectoryExist(lua_State* state);
    static int GetWorkingDirectory(lua_State* state);
    static int GetGameDirectory(lua_State* state);
    static int GetScriptsDirectory(lua_State* state);
    static int GetConfigDirectory(lua_State* state);
    static int GetPluginDirectory(lua_State* state);
    static int GetMoonloaderVersion(lua_State* state);
    static int IsPlayerPlaying(lua_State* state);
    static int GetPlayerPosition(lua_State* state);
    static int GetPlayerPed(lua_State* state);
    static int ScriptObjectIndex(lua_State* state);
    static int ScriptObjectToString(lua_State* state);
    static int ScriptMethodPause(lua_State* state);
    static int ScriptMethodResume(lua_State* state);
    static int ScriptMethodUnload(lua_State* state);
    static int ScriptMethodReload(lua_State* state);
    static int ScriptMethodIsValid(lua_State* state);
    static int ScriptLoad(lua_State* state);
    static int ScriptFind(lua_State* state);
    static int ScriptList(lua_State* state);
    static int ScriptGet(lua_State* state);
    static int LuaThreadCreate(lua_State* state);
    static int ThreadObjectIndex(lua_State* state);
    static int ThreadMethodTerminate(lua_State* state);
    static int ThreadMethodResume(lua_State* state);
    static int ThreadMethodStatus(lua_State* state);
    static int ThreadObjectToString(lua_State* state);
    static int MemoryRead(lua_State* state);
    static int MemoryWrite(lua_State* state);
    static int MemoryGetInt(lua_State* state, int size);
    static int MemorySetInt(lua_State* state, int size);
    static int MemoryGetInt8(lua_State* state);
    static int MemoryGetInt16(lua_State* state);
    static int MemoryGetInt32(lua_State* state);
    static int MemorySetInt8(lua_State* state);
    static int MemorySetInt16(lua_State* state);
    static int MemorySetInt32(lua_State* state);
    static int MemoryGetFloat(lua_State* state);
    static int MemorySetFloat(lua_State* state);
    static int MemoryGetInt64(lua_State* state);
    static int MemorySetInt64(lua_State* state);
    static int MemoryGetPointer(lua_State* state);
    static int MemorySetPointer(lua_State* state);
    static int MemoryGetDouble(lua_State* state);
    static int MemorySetDouble(lua_State* state);
    static int MemoryValid(lua_State* state);
    static int MemoryReadString(lua_State* state);
    static int MemoryWriteString(lua_State* state);
    static int MemoryReadBytes(lua_State* state);
    static int MemoryWriteBytes(lua_State* state);
    static int MemoryBase(lua_State* state);
    static int MemoryModule(lua_State* state);
    static int MemoryScan(lua_State* state);
    static int MemoryFind(lua_State* state);
    static int MemoryProtect(lua_State* state);
    static int MemoryAlloc(lua_State* state);
    static int MemoryFree(lua_State* state);
    static int MemoryCall(lua_State* state);
    static int MemoryHook(lua_State* state);
    static int MemoryUnhook(lua_State* state);
    static int MemoryUnhookAll(lua_State* state);
    static int MemoryCallOriginal(lua_State* state);
    static int MemoryHookEnabled(lua_State* state);
    static int MemoryHookStats(lua_State* state);
    static int IniLoad(lua_State* state);
    static int IniSave(lua_State* state);
    static int GameIsPlayerPlaying(lua_State* state);
    static int GameGetPlayerPos(lua_State* state);
    static int GameGetPlayerPed(lua_State* state);
    static int GamePrint(lua_State* state);
    static int ConsoleExec(lua_State* state);
    static int ConsoleOpen(lua_State* state);
    static int ConsoleClose(lua_State* state);
    static int ConsoleIsOpen(lua_State* state);
    static int ConsoleClear(lua_State* state);
    static int ConsolePrint(lua_State* state);
};

} // namespace moonloader
