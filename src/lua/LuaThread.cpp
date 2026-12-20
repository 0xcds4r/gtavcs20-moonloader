#include "LuaThread.hpp"

#include "LuaScript.hpp"
#include "ScriptEngine.hpp"
#include "core/SafePatch.hpp"

extern "C" {
#include "lua.h"
#include "lauxlib.h"
}

#include <windows.h>

#include <atomic>

namespace moonloader {

namespace {
std::atomic<uint64_t> g_nextThreadId{1};
}

LuaThread::LuaThread(LuaScript& script, lua_State* state, int registryRef, bool mainThread,
                     std::string name, int initialArguments)
    : script_(script), id_(g_nextThreadId.fetch_add(1, std::memory_order_relaxed)), state_(state),
      registryRef_(registryRef), mainThread_(mainThread), wakeTick_(0),
      pendingArguments_(initialArguments), name_(std::move(name))
{
}

LuaThread::~LuaThread()
{
    if (registryRef_ != LUA_NOREF) {
        lua_State* state = script_.State();
        if (state) luaL_unref(state, LUA_REGISTRYINDEX, registryRef_);
        registryRef_ = LUA_NOREF;
    }
}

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

void LuaThread::Unpark()
{
    if (!finished_ && IsParked()) wakeTick_ = 0;
}

void LuaThread::Resume()
{
    if (finished_ || !state_) return;
    ScriptEngine& engine = script_.Engine();
    ScriptEngine::ExecutionContextGuard guard(engine, &script_, this);
    int arguments = pendingArguments_;
    pendingArguments_ = 0;
    int status = LUA_ERRRUN;
    bool safe = SafePatch::Run([&]() { status = lua_resume(state_, arguments); });
    if (!safe) {
        engine.Log().Error("SAFE_PATCH [" + script_.Name() +
                           "]: native exception caught while running Lua thread; script paused");
        SafePatch::Report("Lua thread [" + script_.Name() + "]");
        finished_ = true;
        script_.Pause();
        script_.NotifyThreadFinished(*this);
        return;
    }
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
