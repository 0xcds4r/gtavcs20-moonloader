#include "LuaScript.hpp"
#include "core/SafePatch.hpp"
#include "core/Security.hpp"
#include "core/NativeHook.hpp"
#include "ui/ImGuiLayer.hpp"

#include "LuaBinder.hpp"
#include "LuaThread.hpp"

extern "C" {
#include "lua.h"
#include "lauxlib.h"
}

#include <windows.h>

#include <algorithm>
#include <cstring>

namespace moonloader {

namespace {

std::string BaseName(const std::string& path)
{
    size_t slash = path.find_last_of("\\/");
    return slash == std::string::npos ? path : path.substr(slash + 1);
}

std::string StripExtension(const std::string& filename)
{
    size_t dot = filename.find_last_of('.');
    return dot == std::string::npos ? filename : filename.substr(0, dot);
}

} // namespace

LuaScript::LuaScript(ScriptEngine& engine, uint32_t id, std::string path)
    : engine_(engine), id_(id), path_(std::move(path)), filename_(BaseName(path_)),
      name_(StripExtension(filename_))
{
    metadata_.name = name_;
}

LuaScript::~LuaScript()
{
    NativeHook::RemoveForScript(id_);
    ImGuiLayer::SetScriptCapture(false);
    if (!finished_) {
        finished_ = true;
        state_.Close();
    }
}

bool LuaScript::Load()
{
    if (loaded_) return true;
    if (!state_.Open()) {
        engine_.Log().Error("failed to create Lua state for " + filename_);
        return false;
    }

    LuaBinder::Bind(engine_, *this);
    SecurityManager::Instance().InspectScript(path_, filename_, name_);
    if (!SecurityManager::Instance().ApplySandboxIfNeeded(state_.Raw(), path_, filename_)) {
        state_.Close();
        return false;
    }
    std::string error;
    if (!state_.LoadFile(path_, error)) {
        engine_.Log().Error("[" + filename_ + "] " + error);
        state_.Close();
        return false;
    }
    if (!state_.PCall(0, 0, error)) {
        engine_.Log().Error("[" + filename_ + "] " + error);
        state_.Close();
        return false;
    }

    if (metadata_.name.empty()) metadata_.name = StripExtension(filename_);
    name_ = metadata_.name;
    loaded_ = true;

    CreateMainThread();
    return true;
}

void LuaScript::CreateMainThread()
{
    lua_State* state = state_.Raw();
    if (!state) return;
    lua_getglobal(state, "main");
    if (!lua_isfunction(state, -1)) {
        lua_pop(state, 1);
        return;
    }
    lua_State* co = lua_newthread(state);
    int ref = luaL_ref(state, LUA_REGISTRYINDEX);
    lua_xmove(state, co, 1);
    auto thread = std::make_unique<LuaThread>(*this, co, ref, true, "main");
    LuaThread* raw = thread.get();
    threads_.push_back(std::move(thread));
    raw->Resume();
}

LuaThread* LuaScript::FindThreadById(uint64_t id) const
{
    if (!id) return nullptr;
    for (const auto& thread : threads_) {
        if (thread && thread->Id() == id) return thread.get();
    }
    return nullptr;
}

LuaThread* LuaScript::SpawnThread(lua_State* callerState, int argumentCount)
{
    if (!callerState || argumentCount <= 0) return nullptr;
    lua_State* co = lua_newthread(callerState);
    if (!co) return nullptr;
    int ref = luaL_ref(callerState, LUA_REGISTRYINDEX);
    lua_xmove(callerState, co, argumentCount);
    auto thread = std::make_unique<LuaThread>(*this, co, ref, false, "thread", argumentCount - 1);
    LuaThread* raw = thread.get();
    threads_.push_back(std::move(thread));
    raw->Resume();
    return raw;
}

void LuaScript::NotifyThreadFinished(LuaThread& thread)
{
    if (thread.IsMain()) mainFinished_ = true;
}

bool LuaScript::HasGlobalFunction(const char* functionName) const
{
    lua_State* state = const_cast<LuaScript*>(this)->state_.Raw();
    if (!state) return false;
    int top = lua_gettop(state);
    lua_getglobal(state, functionName);
    bool result = lua_isfunction(state, -1) != 0;
    lua_settop(state, top);
    return result;
}

bool LuaScript::HasEventBinding() const
{
    if (!eventHandlers_.empty()) return true;
    static const char* kEvents[] = {
        "onExitScript", "onQuitGame", "onScriptLoad", "onScriptTerminate",
        "onSystemInitialized", "onScriptMessage", "onSystemMessage",
        "onWindowMessage", "onStartNewGame", "onLoadGame", "onSaveGame", "onScriptReload",
        "onPlayerWasted", "onPlayerRespawn", "onWeaponFired", "onMissionPassed",
        "onPedKilled", "onVehicleDestroyed"
    };
    for (const char* event : kEvents) {
        if (HasGlobalFunction(event)) return true;
    }
    return false;
}

void LuaScript::AddEventHandler(const std::string& eventName, lua_State* callerState, int functionIndex)
{
    lua_State* state = callerState ? callerState : state_.Raw();
    if (!state) return;
    lua_pushvalue(state, functionIndex);
    int ref = luaL_ref(state, LUA_REGISTRYINDEX);
    eventHandlers_[eventName].push_back(ref);
}

int LuaScript::RemoveEventHandler(const std::string& eventName, lua_State* callerState, int functionIndex)
{
    lua_State* state = callerState ? callerState : state_.Raw();
    if (!state) return 0;
    auto it = eventHandlers_.find(eventName);
    if (it == eventHandlers_.end()) return 0;
    int removed = 0;
    auto& refs = it->second;
    for (size_t i = 0; i < refs.size();) {
        int top = lua_gettop(state);
        lua_rawgeti(state, LUA_REGISTRYINDEX, refs[i]);
        lua_pushvalue(state, functionIndex);
        bool same = lua_rawequal(state, -1, -2) != 0;
        lua_settop(state, top);
        if (same) {
            luaL_unref(state, LUA_REGISTRYINDEX, refs[i]);
            refs.erase(refs.begin() + static_cast<std::ptrdiff_t>(i));
            ++removed;
        } else {
            ++i;
        }
    }
    if (refs.empty()) eventHandlers_.erase(it);
    return removed;
}

int LuaScript::ReferenceFunction(lua_State* callerState, int functionIndex)
{
    lua_State* state = callerState ? callerState : state_.Raw();
    if (!state) return LUA_NOREF;
    lua_pushvalue(state, functionIndex);
    return luaL_ref(state, LUA_REGISTRYINDEX);
}

void LuaScript::DispatchEvent(const std::string& eventName,
                              const std::function<void(lua_State*)>& pushArguments,
                              int argumentCount)
{
    if (!loaded_ || finished_) return;
    lua_State* state = state_.Raw();
    if (!state) return;

    ScriptEngine::ExecutionContextGuard guard(engine_, this, nullptr);
    int top = lua_gettop(state);

    auto invoke = [&](bool fromRegistry, int registryRef) {
        if (fromRegistry) {
            lua_rawgeti(state, LUA_REGISTRYINDEX, registryRef);
        } else {
            lua_getglobal(state, eventName.c_str());
        }
        if (!lua_isfunction(state, -1)) {
            lua_pop(state, 1);
            return;
        }
        if (pushArguments) pushArguments(state);
        // Event handlers run as coroutines so they can call wait().
        lua_State* co = lua_newthread(state);
        int ref = luaL_ref(state, LUA_REGISTRYINDEX);
        lua_xmove(state, co, argumentCount + 1);
        auto thread = std::make_unique<LuaThread>(*this, co, ref, false, eventName, argumentCount);
        LuaThread* raw = thread.get();
        threads_.push_back(std::move(thread));
        raw->Resume();
        lua_settop(state, top);
    };

    invoke(false, 0);

    auto handlerIt = eventHandlers_.find(eventName);
    if (handlerIt != eventHandlers_.end()) {
        std::vector<int> handlers = handlerIt->second;
        for (int ref : handlers) {
            invoke(true, ref);
        }
    }
    lua_settop(state, top);
}

void LuaScript::AddImGuiCallback(lua_State* callerState, int functionIndex)
{
    lua_State* state = callerState ? callerState : state_.Raw();
    if (!state) return;
    lua_pushvalue(state, functionIndex);
    int ref = luaL_ref(state, LUA_REGISTRYINDEX);
    imguiCallbacks_.push_back(ref);
}

void LuaScript::ClearImGuiCallbacks()
{
    lua_State* state = state_.Raw();
    if (state) {
        for (int ref : imguiCallbacks_) luaL_unref(state, LUA_REGISTRYINDEX, ref);
    }
    imguiCallbacks_.clear();
}

void LuaScript::RenderImGui()
{
    if (!loaded_ || finished_ || paused_ || imguiCallbacks_.empty()) return;
    lua_State* state = state_.Raw();
    if (!state) return;
    ScriptEngine::ExecutionContextGuard guard(engine_, this, nullptr);
    std::vector<int> callbacks = imguiCallbacks_;
    for (int ref : callbacks) {
        int top = lua_gettop(state);
        lua_rawgeti(state, LUA_REGISTRYINDEX, ref);
        if (!lua_isfunction(state, -1)) {
            lua_settop(state, top);
            continue;
        }
        std::string error;
        bool pcallOk = false;
        bool safe = SafePatch::Run([&]() { pcallOk = state_.PCall(0, 0, error); });
        if (!safe) {
            SafePatch::Report("ImGui callback [" + name_ + "]");
            engine_.Log().Error("[" + name_ + "] imgui draw callback: native exception caught by SAFE_PATCH; script paused");
            paused_ = true;
            lua_settop(state, top);
            break;
        }
        if (!pcallOk) {
            engine_.Log().Error("[" + name_ + "] imgui draw callback: " + error);
        }
        lua_settop(state, top);
    }
}

void LuaScript::Update(uint64_t now)
{
    if (!loaded_ || finished_) return;

    if (reloadRequested_) {
        reloadRequested_ = false;
        engine_.RequestScriptReload(path_);
        return;
    }
    if (unloadRequested_) {
        Finish(false);
        return;
    }
    if (paused_) return;

    for (size_t i = 0; i < threads_.size();) {
        LuaThread* thread = threads_[i].get();
        if (!thread || thread->IsFinished()) {
            threads_.erase(threads_.begin() + static_cast<std::ptrdiff_t>(i));
            continue;
        }
        if (!thread->IsParked() && thread->WakeTick() <= now) {
            thread->Resume();
        }
        if (thread->IsFinished()) {
            threads_.erase(threads_.begin() + static_cast<std::ptrdiff_t>(i));
            continue;
        }
        ++i;
    }

    if (mainFinished_) {
        bool hasLiveThread = false;
        for (const auto& thread : threads_) {
            if (thread && !thread->IsFinished()) {
                hasLiveThread = true;
                break;
            }
        }
        if (!hasLiveThread && !HasEventBinding()) {
            Finish(false);
        }
    }
}

void LuaScript::Finish(bool quitGame)
{
    if (finished_) return;
    NativeHook::RemoveForScript(id_);
    ImGuiLayer::SetScriptCapture(false);
    if (loaded_) {
        DispatchEvent("onExitScript", [quitGame](lua_State* state) {
            lua_pushboolean(state, quitGame ? 1 : 0);
        }, 1);
    }
    finished_ = true;
    loaded_ = false;
    threads_.clear();
    imguiCallbacks_.clear();
    state_.Close();
}

void LuaScript::Shutdown(bool quitGame)
{
    if (finished_) return;
    NativeHook::RemoveForScript(id_);
    ImGuiLayer::SetScriptCapture(false);
    if (loaded_) {
        if (quitGame) {
            DispatchEvent("onQuitGame", nullptr, 0);
        }
        DispatchEvent("onExitScript", [quitGame](lua_State* state) {
            lua_pushboolean(state, quitGame ? 1 : 0);
        }, 1);
    }
    finished_ = true;
    loaded_ = false;
    threads_.clear();
    imguiCallbacks_.clear();
    state_.Close();
}

void LuaScript::RequestReload()
{
    reloadRequested_ = true;
}

} // namespace moonloader
