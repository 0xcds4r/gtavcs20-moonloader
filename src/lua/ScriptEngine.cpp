#include "ScriptEngine.hpp"

#include "LuaBinder.hpp"
#include "input/InputState.hpp"
#include "LuaScript.hpp"
#include "console/Console.hpp"
#include "ui/ImGuiLayer.hpp"
#include "core/FileSystem.hpp"
#include "core/SafePatch.hpp"
#include "core/PerfStats.hpp"
#include "scm/ScmBridge.hpp"

extern "C" {
#include "lua.h"
#include "lauxlib.h"
#include "luajit.h"
}

#include <windows.h>

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <cstring>

namespace moonloader {

ScriptEngine::ScriptEngine(Logger& logger, GamePaths& paths, GameMemory& game,
                           std::unique_ptr<IFrameHook> frameHook, ImGuiLayer* imgui)
    : logger_(logger), paths_(paths), game_(game), frameHook_(std::move(frameHook)),
      imgui_(imgui)
{
    InitializeCriticalSection(&luaLock_);
}

ScriptEngine::~ScriptEngine()
{
    if (started_) Shutdown(false);
    DeleteCriticalSection(&luaLock_);
}

ScriptEngine::ExecutionContextGuard::ExecutionContextGuard(ScriptEngine& engine, LuaScript* script,
                                                           LuaThread* thread)
    : engine_(engine), previousScript_(engine.currentScript_), previousThread_(engine.currentThread_)
{
    engine_.currentScript_ = script;
    engine_.currentThread_ = thread;
}

ScriptEngine::ExecutionContextGuard::~ExecutionContextGuard()
{
    engine_.currentScript_ = previousScript_;
    engine_.currentThread_ = previousThread_;
}

bool ScriptEngine::Initialize(uintptr_t gameBase)
{
    gameBase_ = gameBase;
    events_ = std::make_unique<GameEvents>(game_);
    events_->Initialize(gameBase);
    events_->SetQuitCallback([this]() { DispatchQuitGame(); });
    if (imgui_) {
        imgui_->SetWindowMessageCallback([this](UINT message, WPARAM wParam, LPARAM lParam) {
            OnWindowMessage(message, wParam, lParam);
        });
    }
    actions_ = std::make_unique<GameActions>(game_, events_.get());
    actions_->Initialize(gameBase);
    logger_.Info(std::string("Lua runtime: ") + LUAJIT_VERSION + " (JIT + FFI enabled)");
    initialized_ = true;
    return true;
}

void ScriptEngine::Start()
{
    if (!initialized_ || started_) return;
    started_ = true;

    LoadInitialScripts();
    BroadcastEvent("onSystemInitialized", nullptr, 0);

    frameEvent_ = CreateEventA(nullptr, FALSE, FALSE, nullptr);
    stopWorker_.store(false);
    workerThread_ = CreateThread(nullptr, 0, &ScriptEngine::WorkerProc, this, 0, nullptr);
    if (frameHook_) {
        FrameHookEvents events;
        events.onFrame = [this]() {
            RenderImGui();
            NotifyFrame();
        };
        events.onAfterFrame = [this](void* device) {
            if (afterFrameCallback_) afterFrameCallback_(device);
        };
        events.onDeviceCreated = [this](void* device, void* hwnd) {
            if (imgui_) imgui_->OnDeviceCreated(device, hwnd);
        };
        events.onDevicePreReset = [this]() {
            if (imgui_) imgui_->OnDevicePreReset();
        };
        events.onDevicePostReset = [this]() {
            if (imgui_) imgui_->OnDevicePostReset();
        };
        frameHook_->Install(std::move(events));
    }
}

DWORD WINAPI ScriptEngine::WorkerProc(LPVOID param)
{
    static_cast<ScriptEngine*>(param)->WorkerLoop();
    return 0;
}

void ScriptEngine::WorkerLoop()
{
    while (!stopWorker_.load()) {
        if (frameEvent_) {
            WaitForSingleObject(frameEvent_, 50);
        } else {
            Sleep(16);
        }
        if (stopWorker_.load()) break;
        EnterCriticalSection(&luaLock_);
        bool safe = SafePatch::Run([this]() { Tick(); });
        LeaveCriticalSection(&luaLock_);
        if (!safe) {
            ticking_.store(false);
            SafePatch::Report("Lua worker tick");
            logger_.Error("SAFE_PATCH: Lua tick aborted after native exception");
            if (currentScript_) {
                currentScript_->Pause();
                logger_.Error("SAFE_PATCH: paused script [" + currentScript_->Name() + "]");
            }
            currentScript_ = nullptr;
            currentThread_ = nullptr;
        }
    }
}

void ScriptEngine::NotifyFrame()
{
    if (frameEvent_) SetEvent(frameEvent_);
}

void ScriptEngine::RenderImGui()
{
    if (!imgui_ || !imgui_->IsReady()) return;
    if (console_) console_->PollToggleKey();
    const bool consoleOpen = console_ && console_->IsOpen();
    const bool gotLock = TryEnterCriticalSection(&luaLock_) != 0;

    if (!gotLock && !consoleOpen && !lastFrameConsoleOpen_) {
        // Reuse the last full frame without starting a new ImGui frame: queued
        // mouse/keyboard events stay pending and are handled as soon as a script
        // frame gets the Lua lock.
        imgui_->RenderLastFrame();
        lastFrameConsoleOpen_ = false;
        return;
    }

    imgui_->RenderFrame([this, gotLock]() {
        if (gotLock) {
            std::vector<LuaScript*> snapshot;
            snapshot.reserve(scripts_.size());
            for (const auto& script : scripts_) {
                if (script && !script->IsFinished()) snapshot.push_back(script.get());
            }
            for (LuaScript* script : snapshot) {
                if (script && !script->IsFinished()) script->RenderImGui();
            }
        }
        if (console_) console_->Render();
    }, gotLock, consoleOpen);

    if (gotLock) LeaveCriticalSection(&luaLock_);
    lastFrameConsoleOpen_ = consoleOpen;
}

void ScriptEngine::Shutdown(bool quitGame)
{
    if (!started_) return;
    started_ = false;
    if (actions_) actions_->Shutdown();
    if (events_) events_->Shutdown();
    if (imgui_) imgui_->SetWindowMessageCallback(nullptr);
    stopWorker_.store(true);
    if (frameEvent_) SetEvent(frameEvent_);
    if (workerThread_) {
        WaitForSingleObject(workerThread_, 3000);
        CloseHandle(workerThread_);
        workerThread_ = nullptr;
    }
    if (frameEvent_) {
        CloseHandle(frameEvent_);
        frameEvent_ = nullptr;
    }
    if (frameHook_) frameHook_->Uninstall();

    EnterCriticalSection(&luaLock_);
    for (auto& script : scripts_) {
        if (script) script->Shutdown(quitGame);
    }
    scripts_.clear();
    LeaveCriticalSection(&luaLock_);
}

void ScriptEngine::RequestReload()
{
    reloadRequested_.store(true);
}

void ScriptEngine::RequestScriptReload(const std::string& path)
{
    std::lock_guard<std::mutex> lock(pendingReloadMutex_);
    pendingReloadPath_ = path;
}

void ScriptEngine::LoadInitialScripts()
{
    LoadScriptsFromDirectory();
    logger_.Info("MoonLoader initialized, scripts loaded: " + std::to_string(scripts_.size()));
}

namespace {

bool HasScriptExtension(const std::string& name)
{
    size_t dot = name.find_last_of('.');
    if (dot == std::string::npos) return false;
    std::string ext = name.substr(dot);
    for (char& c : ext) c = static_cast<char>(tolower(static_cast<unsigned char>(c)));
    return ext == ".lua" || ext == ".luac";
}

void CollectScripts(const std::string& directory, std::vector<std::string>& paths)
{
    std::string pattern = directory + "\\*";
    WIN32_FIND_DATAA data{};
    HANDLE find = FindFirstFileA(pattern.c_str(), &data);
    if (find == INVALID_HANDLE_VALUE) return;
    do {
        if (std::strcmp(data.cFileName, ".") == 0 || std::strcmp(data.cFileName, "..") == 0) continue;
        std::string fullPath = directory + "\\" + data.cFileName;
        if (data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
            if (data.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) continue;
            CollectScripts(fullPath, paths);
        } else if (HasScriptExtension(data.cFileName)) {
            paths.push_back(fullPath);
        }
    } while (FindNextFileA(find, &data));
    FindClose(find);
}

} // namespace

void ScriptEngine::LoadScriptsFromDirectory()
{
    std::vector<std::string> paths;
    CollectScripts(paths_.ScriptsDir(), paths);
    std::sort(paths.begin(), paths.end());
    for (const auto& path : paths) {
        LoadScript(path);
    }
}

namespace {

std::vector<std::string> ReadScriptDependencies(const std::string& path)
{
    std::vector<std::string> dependencies;
    std::string content;
    std::string error;
    if (!fs::ReadTextFile(path, content, error)) return dependencies;
    size_t pos = 0;
    while ((pos = content.find("script_dependencies", pos)) != std::string::npos) {
        // Ignore commented-out directives on the same line.
        size_t lineStart = content.rfind('\n', pos);
        lineStart = (lineStart == std::string::npos) ? 0 : lineStart + 1;
        size_t comment = content.find("--", lineStart);
        if (comment != std::string::npos && comment < pos) { pos = comment + 2; continue; }
        size_t open = content.find('(', pos + 19);
        if (open == std::string::npos) break;
        size_t close = content.find(')', open + 1);
        if (close == std::string::npos) break;
        size_t i = open + 1;
        while (i < close) {
            char quote = content[i];
            if (quote != '"' && quote != '\'') { ++i; continue; }
            ++i;
            std::string value;
            while (i < close && content[i] != quote) {
                if (content[i] == '\\' && i + 1 < close) ++i;
                value.push_back(content[i++]);
            }
            if (i < close) ++i;
            if (!value.empty()) dependencies.push_back(value);
        }
        pos = close + 1;
    }
    return dependencies;
}

}

LuaScript* ScriptEngine::FindScriptByPath(const std::string& path) const
{
    for (const auto& script : scripts_) {
        if (script && !script->IsFinished() && fs::EqualsIgnoreCase(script->Path(), path))
            return script.get();
    }
    return nullptr;
}

LuaScript* ScriptEngine::LoadScript(const std::string& path)
{
    if (LuaScript* existing = FindScriptByPath(path)) return existing;
    for (const auto& loading : loadingScripts_) {
        if (fs::EqualsIgnoreCase(loading, path)) return nullptr;
    }
    loadingScripts_.push_back(path);
    for (const auto& dependency : ReadScriptDependencies(path)) {
        std::string resolved = paths_.ResolveUnderScripts(dependency);
        if (fs::Exists(resolved) && !FindScriptByPath(resolved)) {
            logger_.Info("Loading dependency: " + dependency + " for " + fs::BaseName(path));
            LoadScript(resolved);
        }
    }
    loadingScripts_.erase(std::remove_if(loadingScripts_.begin(), loadingScripts_.end(),
        [&path](const std::string& value) { return fs::EqualsIgnoreCase(value, path); }), loadingScripts_.end());

    auto script = std::make_unique<LuaScript>(*this, NextScriptId(), path);
    LuaScript* raw = script.get();
    scripts_.push_back(std::move(script));
    if (!raw->Load()) {
        logger_.Error("failed to load script: " + path);
        for (auto it = scripts_.begin(); it != scripts_.end(); ++it) {
            if (it->get() == raw) {
                scripts_.erase(it);
                break;
            }
        }
        return nullptr;
    }
    logger_.Info("Loaded script: " + raw->Name() + " (" + raw->Filename() + ")");
    BroadcastEvent("onScriptLoad", [this, raw](lua_State* state) {
        LuaBinder::PushScriptReference(state, *this, raw);
    }, 1);
    return raw;
}

void ScriptEngine::RemoveFinishedScripts()
{
    for (size_t i = 0; i < scripts_.size();) {
        LuaScript* script = scripts_[i].get();
        if (script && script->IsFinished()) {
            LuaScript* finished = script;
            BroadcastEvent("onScriptTerminate", [this, finished](lua_State* state) {
                LuaBinder::PushScriptReference(state, *this, finished);
                lua_pushboolean(state, 0);
            }, 2);
            scripts_.erase(scripts_.begin() + static_cast<std::ptrdiff_t>(i));
            continue;
        }
        ++i;
    }
}

void ScriptEngine::ReloadAll()
{
    if (currentScript_) {
        // Called from Lua (for example via console.exec): defer until the tick ends.
        RequestReload();
        return;
    }
    logger_.Info("Reloading scripts");
    for (auto& script : scripts_) {
        if (script) script->Shutdown(false);
    }
    scripts_.clear();
    LoadScriptsFromDirectory();
    BroadcastEvent("onSystemInitialized", nullptr, 0);
    logger_.Info("Scripts reloaded: " + std::to_string(scripts_.size()));
}

void ScriptEngine::DispatchQuitGame()
{
    if (!started_ || quitDispatched_.load(std::memory_order_acquire)) return;
    ScmBridge::AbortPendingOnQuit();
    int attempts = 0;
    while (attempts < 1000 && !TryLockLua()) { Sleep(1); ++attempts; }
    if (attempts >= 1000) {
        logger_.Warning("onQuitGame: Lua lock busy, event was not delivered");
        return;
    }
    if (!quitDispatched_.exchange(true, std::memory_order_acq_rel)) {
        quitRequested_.store(false, std::memory_order_release);
        logger_.Info("Dispatching onQuitGame");
        BroadcastEvent("onQuitGame", nullptr, 0);
        stopWorker_.store(true, std::memory_order_release);
    }
    UnlockLua();
}

void ScriptEngine::OnWindowMessage(UINT message, WPARAM wParam, LPARAM lParam)
{
    if (!started_ || stopWorker_.load(std::memory_order_relaxed)) return;
    if (message == WM_CLOSE || message == WM_DESTROY ||
        (message == WM_ENDSESSION && wParam != 0)) {
        quitRequested_.store(true, std::memory_order_release);
        DispatchQuitGame();
    }
    std::lock_guard<std::mutex> lock(windowMessageMutex_);
    if (windowMessages_.size() >= 256) windowMessages_.pop_front();
    windowMessages_.push_back(WindowMessageEvent{
        static_cast<uint32_t>(message),
        static_cast<uintptr_t>(wParam),
        static_cast<uintptr_t>(lParam)});
}

void ScriptEngine::DispatchWindowMessages()
{
    std::deque<WindowMessageEvent> events;
    {
        std::lock_guard<std::mutex> lock(windowMessageMutex_);
        if (windowMessages_.empty()) return;
        events.swap(windowMessages_);
    }
    for (const WindowMessageEvent& event : events) {
        BroadcastEvent("onWindowMessage", [event](lua_State* state) {
            lua_pushnumber(state, static_cast<lua_Number>(event.message));
            lua_pushnumber(state, static_cast<lua_Number>(event.wParam));
            lua_pushnumber(state, static_cast<lua_Number>(event.lParam));
        }, 3);
    }
}

void ScriptEngine::DispatchGameEvents()
{
    if (!events_) return;
    GameEvents::Event event = events_->Poll();
    if (event.type == GameEvents::Type::LoadGame) {
        if (actions_) actions_->NotifyLoadCompleted();
        BroadcastEvent("onLoadGame", nullptr, 0);
    } else if (event.type == GameEvents::Type::StartNewGame) {
        BroadcastEvent("onStartNewGame", nullptr, 0);
    } else if (event.type == GameEvents::Type::SaveGame) {
        BroadcastEvent("onSaveGame", [event](lua_State* state) {
            lua_pushinteger(state, static_cast<lua_Integer>(event.slot));
        }, 1);
    } else if (event.type == GameEvents::Type::PlayerWasted) {
        BroadcastEvent("onPlayerWasted", nullptr, 0);
    } else if (event.type == GameEvents::Type::PlayerRespawn) {
        BroadcastEvent("onPlayerRespawn", nullptr, 0);
    } else if (event.type == GameEvents::Type::WeaponFired) {
        BroadcastEvent("onWeaponFired", [event](lua_State* state) {
            lua_pushinteger(state, static_cast<lua_Integer>(event.a));
            lua_pushinteger(state, static_cast<lua_Integer>(event.b));
        }, 2);
    } else if (event.type == GameEvents::Type::MissionPassed) {
        BroadcastEvent("onMissionPassed", nullptr, 0);
    } else if (event.type == GameEvents::Type::PedKilled) {
        BroadcastEvent("onPedKilled", [event](lua_State* state) {
            lua_pushnumber(state, static_cast<lua_Number>(event.a));
        }, 1);
    } else if (event.type == GameEvents::Type::VehicleDestroyed) {
        BroadcastEvent("onVehicleDestroyed", [event](lua_State* state) {
            lua_pushnumber(state, static_cast<lua_Number>(event.a));
        }, 1);
    }
}

void ScriptEngine::Tick()
{
    if (!started_ || ticking_.exchange(true)) return;
    ScopedPerfTimer perfTimer(PerfStats::Instance().tick);

    InputState::Instance().Update();
    DispatchGameEvents();
    DispatchWindowMessages();
    if (quitRequested_.load(std::memory_order_acquire)) DispatchQuitGame();

    std::string singleReload;
    {
        std::lock_guard<std::mutex> lock(pendingReloadMutex_);
        if (!pendingReloadPath_.empty()) singleReload.swap(pendingReloadPath_);
    }
    if (!singleReload.empty()) {
        std::string error;
        ReloadScript(singleReload, error);
    }
    if (reloadRequested_.exchange(false)) {
        ReloadAll();
    }

    uint64_t now = GetTickCount64();
    size_t count = scripts_.size();
    bool reloadDuringTick = false;
    for (size_t i = 0; i < count && i < scripts_.size(); ++i) {
        LuaScript* script = scripts_[i].get();
        if (!script) continue;
        script->Update(now);
        if (reloadRequested_.exchange(false)) {
            reloadDuringTick = true;
            break;
        }
    }
    RemoveFinishedScripts();
    ticking_.store(false);
    if (reloadDuringTick || reloadRequested_.exchange(false)) {
        // Deferred to the next frame to avoid re-entrant script updates.
        RequestReload();
    }
}

LuaScript* ScriptEngine::FindScriptById(uint32_t id) const
{
    for (const auto& script : scripts_) {
        if (script && script->Id() == id) return script.get();
    }
    return nullptr;
}

LuaScript* ScriptEngine::FindScriptByName(const std::string& name) const
{
    for (const auto& script : scripts_) {
        if (script && (_stricmp(script->Name().c_str(), name.c_str()) == 0 ||
                       _stricmp(script->Filename().c_str(), name.c_str()) == 0)) {
            return script.get();
        }
    }
    return nullptr;
}

LuaScript* ScriptEngine::ReloadScript(const std::string& query, std::string& error)
{
    EnterCriticalSection(&luaLock_);
    LuaScript* target = nullptr;
    bool numeric = !query.empty();
    for (char c : query) {
        if (!std::isdigit(static_cast<unsigned char>(c))) { numeric = false; break; }
    }
    if (numeric) {
        target = FindScriptById(static_cast<uint32_t>(std::strtoul(query.c_str(), nullptr, 10)));
    }
    if (!target) target = FindScriptByName(query);
    if (!target) {
        std::string resolved = paths_.ResolveUnderScripts(query);
        for (const auto& script : scripts_) {
            if (!script) continue;
            if (_stricmp(script->Path().c_str(), query.c_str()) == 0 ||
                _stricmp(script->Path().c_str(), resolved.c_str()) == 0) {
                target = script.get();
                break;
            }
        }
    }
    if (!target) {
        error = "script not found: " + query;
        LeaveCriticalSection(&luaLock_);
        return nullptr;
    }
    if (currentScript_) {
        target->RequestReload();
        LeaveCriticalSection(&luaLock_);
        return target;
    }
    std::string path = target->Path();
    for (auto it = scripts_.begin(); it != scripts_.end(); ++it) {
        if (it->get() == target) {
            (*it)->Shutdown(false);
            scripts_.erase(it);
            break;
        }
    }
    LuaScript* loaded = LoadScript(path);
    if (!loaded) error = "failed to load: " + path;
    LeaveCriticalSection(&luaLock_);
    if (loaded) {
        BroadcastEvent("onScriptReload", [this, loaded](lua_State* state) {
            LuaBinder::PushScriptReference(state, *this, loaded);
        }, 1);
    }
    return loaded;
}

bool ScriptEngine::UnloadScript(const std::string& query)
{
    EnterCriticalSection(&luaLock_);
    LuaScript* target = nullptr;
    bool numeric = !query.empty();
    for (char c : query) {
        if (!std::isdigit(static_cast<unsigned char>(c))) { numeric = false; break; }
    }
    if (numeric) {
        target = FindScriptById(static_cast<uint32_t>(std::strtoul(query.c_str(), nullptr, 10)));
    }
    if (!target) target = FindScriptByName(query);
    if (!target) {
        std::string resolved = paths_.ResolveUnderScripts(query);
        for (const auto& script : scripts_) {
            if (!script) continue;
            if (_stricmp(script->Path().c_str(), query.c_str()) == 0 ||
                _stricmp(script->Path().c_str(), resolved.c_str()) == 0) {
                target = script.get();
                break;
            }
        }
    }
    if (!target) {
        LeaveCriticalSection(&luaLock_);
        return false;
    }
    if (currentScript_) {
        // Called from Lua (for example via console.exec): request a deferred unload.
        target->RequestUnload();
        LeaveCriticalSection(&luaLock_);
        return true;
    }
    for (auto it = scripts_.begin(); it != scripts_.end(); ++it) {
        if (it->get() == target) {
            (*it)->Shutdown(false);
            scripts_.erase(it);
            break;
        }
    }
    LeaveCriticalSection(&luaLock_);
    return true;
}

std::vector<LuaScript*> ScriptEngine::GetScripts() const
{
    std::vector<LuaScript*> result;
    result.reserve(scripts_.size());
    for (const auto& script : scripts_) {
        if (script) result.push_back(script.get());
    }
    return result;
}

void ScriptEngine::OnLuaPrint(LuaScript& source, const std::string& message)
{
    logger_.ScriptPrint(source.Name(), message);
    if (dispatchingMessage_) return;
    dispatchingMessage_ = true;
    BroadcastEvent("onScriptMessage", [&](lua_State* state) {
        lua_pushlstring(state, message.data(), message.size());
        LuaBinder::PushScriptReference(state, *this, &source);
    }, 2);
    dispatchingMessage_ = false;
}

void ScriptEngine::SystemMessage(const std::string& message, int type)
{
    logger_.Info("System: " + message);
    if (dispatchingMessage_) return;
    dispatchingMessage_ = true;
    BroadcastEvent("onSystemMessage", [&](lua_State* state) {
        lua_pushlstring(state, message.data(), message.size());
        lua_pushinteger(state, type);
        lua_pushnil(state);
    }, 3);
    dispatchingMessage_ = false;
}

void ScriptEngine::BroadcastEvent(const std::string& eventName,
                                  const std::function<void(lua_State*)>& pushArguments,
                                  int argumentCount)
{
    EnterCriticalSection(&luaLock_);
    std::vector<LuaScript*> snapshot;
    snapshot.reserve(scripts_.size());
    for (const auto& script : scripts_) {
        if (script && !script->IsFinished()) snapshot.push_back(script.get());
    }
    for (LuaScript* script : snapshot) {
        if (!script || script->IsFinished()) continue;
        script->DispatchEvent(eventName, pushArguments, argumentCount);
    }
    LeaveCriticalSection(&luaLock_);
}

} // namespace moonloader
