#include "LuaThread.hpp"

#include "LuaScript.hpp"
#include "ScriptEngine.hpp"

extern "C" {
#include "lua.h"
#include "lauxlib.h"
}

#include <windows.h>

namespace moonloader {

LuaThread::LuaThread(LuaScript& script, lua_State* state, int registryRef, bool mainThread,
                     std::string name, int initialArguments)
    : script_(script), state_(state), registryRef_(registryRef), mainThread_(mainThread),
      wakeTick_(0), pendingArguments_(initialArguments), name_(std::move(name))
{
}

LuaThread::~LuaThread() = default;

void LuaThread::RequestWait(int milliseconds)
{
    uint64_t now = GetTickCount64();
    if (milliseconds < 0) {
        wakeTick_ = kForever;
    } else if (milliseconds == 0) {
        wakeTick_ = now;
    } else {
        wakeTick_ = now + static_cast<uint64_t>(milliseconds);
    }
}

void LuaThread::Resume()
{
    if (finished_ || !state_) return;
    ScriptEngine& engine = script_.Engine();
    ScriptEngine::ExecutionContextGuard guard(engine, &script_, this);
    int arguments = pendingArguments_;
    pendingArguments_ = 0;
    int status = lua_resume(state_, arguments);
    if (status == 0) {
        finished_ = true;
        script_.NotifyThreadFinished(*this);
    } else if (status == LUA_YIELD) {
        // wait() has already updated wakeTick_
    } else {
        const char* message = lua_tostring(state_, -1);
        engine.Log().Error("Lua error [" + script_.Name() + "]: " +
                           (message ? message : "unknown error"));
        lua_pop(state_, 1);
        finished_ = true;
        script_.NotifyThreadFinished(*this);
    }
}

void LuaThread::Terminate()
{
    finished_ = true;
}

} // namespace moonloader
