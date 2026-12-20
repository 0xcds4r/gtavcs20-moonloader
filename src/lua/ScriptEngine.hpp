#pragma once

#include "IScript.hpp"
#include "core/GamePaths.hpp"
#include "core/Logger.hpp"
#include "game/GameMemory.hpp"
#include "game/GameActions.hpp"
#include "game/GameEvents.hpp"
#include "game/IFrameHook.hpp"

#include <windows.h>

#include <atomic>
#include <cstdint>
#include <deque>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

struct lua_State;

namespace moonloader {

class Console;
class ImGuiLayer;
class LuaScript;
class LuaThread;

class ScriptEngine {
public:
    ScriptEngine(Logger& logger, GamePaths& paths, GameMemory& game,
                 std::unique_ptr<IFrameHook> frameHook, ImGuiLayer* imgui);
    ~ScriptEngine();

    ScriptEngine(const ScriptEngine&) = delete;
    ScriptEngine& operator=(const ScriptEngine&) = delete;

    bool Initialize(uintptr_t gameBase);
    void Start();
    void Shutdown(bool quitGame);
    void Tick();
    void OnFrame();
    void NotifyFrame();
    void RenderImGui();

    void RequestReload();
    void RequestScriptReload(const std::string& path);
    void ReloadAll();
    void LoadInitialScripts();

    LuaScript* LoadScript(const std::string& path);
    LuaScript* FindScriptById(uint32_t id) const;
    LuaScript* FindScriptByName(const std::string& name) const;
    LuaScript* ReloadScript(const std::string& query, std::string& error);
    bool UnloadScript(const std::string& query);
    std::vector<LuaScript*> GetScripts() const;

    void SetConsole(Console* console) { console_ = console; }
    Console* GetConsole() const { return console_; }
    void SetAfterFrameCallback(std::function<void(void*)> callback) { afterFrameCallback_ = std::move(callback); }
    void LockLua() { EnterCriticalSection(&luaLock_); }
    void UnlockLua() { LeaveCriticalSection(&luaLock_); }
    bool TryLockLua() { return TryEnterCriticalSection(&luaLock_) != 0; }

    void OnLuaPrint(LuaScript& source, const std::string& message);
    void OnWindowMessage(UINT message, WPARAM wParam, LPARAM lParam);
    void DispatchQuitGame();
    void SystemMessage(const std::string& message, int type = 0);
    void BroadcastEvent(const std::string& eventName,
                        const std::function<void(lua_State*)>& pushArguments,
                        int argumentCount);

    Logger& Log() { return logger_; }
    const GamePaths& Paths() const { return paths_; }
    GameMemory& Game() { return game_; }
    GameActions& Actions() { return *actions_; }
    GameEvents& Events() { return *events_; }
    uint32_t NextScriptId() { return nextScriptId_++; }

    LuaScript* CurrentScript() const { return currentScript_; }
    LuaThread* CurrentThread() const { return currentThread_; }

    class ExecutionContextGuard {
    public:
        ExecutionContextGuard(ScriptEngine& engine, LuaScript* script, LuaThread* thread);
        ~ExecutionContextGuard();
        ExecutionContextGuard(const ExecutionContextGuard&) = delete;
        ExecutionContextGuard& operator=(const ExecutionContextGuard&) = delete;
    private:
        ScriptEngine& engine_;
        LuaScript* previousScript_;
        LuaThread* previousThread_;
    };

private:
    static DWORD WINAPI WorkerProc(LPVOID param);
    void WorkerLoop();
    void LoadScriptsFromDirectory();
    LuaScript* FindScriptByPath(const std::string& path) const;
    void RemoveFinishedScripts();
    void DispatchGameEvents();
    void DispatchWindowMessages();

    Logger& logger_;
    GamePaths& paths_;
    GameMemory& game_;
    std::unique_ptr<IFrameHook> frameHook_;
    std::unique_ptr<GameActions> actions_;
    std::unique_ptr<GameEvents> events_;
    ImGuiLayer* imgui_ = nullptr;
    Console* console_ = nullptr;
    mutable CRITICAL_SECTION luaLock_;
    std::vector<std::unique_ptr<LuaScript>> scripts_;
    std::vector<std::string> loadingScripts_;
    std::mutex pendingReloadMutex_;
    std::string pendingReloadPath_;
    uintptr_t gameBase_ = 0;
    uint32_t nextScriptId_ = 1;
    bool initialized_ = false;
    bool started_ = false;
    bool dispatchingMessage_ = false;
    std::atomic<bool> ticking_{false};
    std::atomic<bool> reloadRequested_{false};
    std::atomic<bool> quitRequested_{false};
    std::atomic<bool> quitDispatched_{false};
    std::atomic<bool> stopWorker_{false};
    HANDLE frameEvent_ = nullptr;
    HANDLE workerThread_ = nullptr;
    std::function<void(void*)> afterFrameCallback_;
    bool lastFrameConsoleOpen_ = false;
    LuaScript* currentScript_ = nullptr;
    LuaThread* currentThread_ = nullptr;
    struct WindowMessageEvent {
        uint32_t message = 0;
        uintptr_t wParam = 0;
        uintptr_t lParam = 0;
    };
    std::mutex windowMessageMutex_;
    std::deque<WindowMessageEvent> windowMessages_;
};

} // namespace moonloader
