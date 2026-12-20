#include "MoonLoaderPlugin.hpp"

#include "vcsplugin.h"
#include "game/D3D9FrameHook.hpp"
#include "game/GameSignatures.hpp"
#include "input/InputHook.hpp"
#include "core/SafePatch.hpp"
#include "core/Security.hpp"
#include "scm/ScmBridge.hpp"

#include <windows.h>

namespace moonloader {

MoonLoaderPlugin& MoonLoaderPlugin::Instance()
{
    static MoonLoaderPlugin instance;
    return instance;
}

int MoonLoaderPlugin::Initialize(const VCSPLUGIN_Context* context, const void* pluginAnchor)
{
    if (initialized_) return 1;
    if (!context || context->api_version < 3) return 0;

    if (!paths_.Initialize(pluginAnchor)) return 0;

    HANDLE truncate = CreateFileA(paths_.LogPath().c_str(), GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE,
                                  nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (truncate != INVALID_HANDLE_VALUE) CloseHandle(truncate);
    logger_.Initialize(paths_.LogPath());
    logger_.Info("MoonLoader for GTA Vice City Stories 20th Anniversary Edition");
    logger_.Info("Game directory: " + paths_.GameDir());
    logger_.Info("Scripts directory: " + paths_.ScriptsDir());
    SafePatch::SetLogger(&logger_);
    SecurityManager::Instance().Initialize(paths_.ScriptsDir(), logger_);
    if (SafePatch::Initialize()) logger_.Info("SAFE_PATCH crash guard enabled");
    else logger_.Warning("SAFE_PATCH crash guard could not be initialized");

    // Install the D3D9 frame hook before heavy signature scans: the game starts
    // creating its device early, and a delayed IAT hook misses Direct3DCreate9.
    imgui_ = std::make_unique<ImGuiLayer>(logger_);
    auto frameHook = std::make_unique<D3D9FrameHook>(logger_, context->base);
    {
        FrameHookEvents events;
        events.onFrame = [this]() {
            if (ScriptEngine* engine = engineRaw_.load(std::memory_order_acquire))
                engine->OnFrame();
        };
        events.onAfterFrame = [this](void* device) {
            if (AiBridge* ai = aiRaw_.load(std::memory_order_acquire)) ai->OnEndScene(device);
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
        frameHook->Install(std::move(events));
    }
    if (!InputHook::Install(context->base)) {
        logger_.Warning("input hooks were not fully installed; console mouse capture may be limited");
    } else {
        logger_.Info("Console input hooks installed");
    }
    // If an autoload script is present, set gbNoMovies before heavy signature
    // scanning so the startup state machine cannot enter logo/intro movies
    // before Lua runs game.skipIntro().
    {
        std::string autoloadPath = paths_.ScriptsDir();
        if (!autoloadPath.empty() && autoloadPath.back() != '\\' && autoloadPath.back() != '/')
            autoloadPath += '\\';
        autoloadPath += "autoload.lua";
        if (GetFileAttributesA(autoloadPath.c_str()) != INVALID_FILE_ATTRIBUTES) {
            uintptr_t noMovies = 0;
            if (GameAddresses::ResolveNoMoviesAddress(context->base, noMovies) &&
                vcs_memory_readable(noMovies, 1)) {
                *reinterpret_cast<volatile uint8_t*>(noMovies) = 1;
            }
        }
    }

    GameAddresses::Instance().Resolve(context->base);
     {
        const GameAddresses& addresses = GameAddresses::Instance();
        if (addresses.resolved == addresses.total) {
            logger_.Info("Game signatures resolved: " + std::to_string(addresses.resolved) + "/" +
                         std::to_string(addresses.total));
        } else {
            logger_.Warning("Game signatures resolved: " + std::to_string(addresses.resolved) + "/" +
                            std::to_string(addresses.total) + " (the rest use fallback RVAs)");
        }
    }
    if (!game_.Resolve(context->base)) {
        logger_.Warning("player signature was not resolved; player helpers are unavailable");
    }
    if (!ScmBridge::Initialize(context->base)) {
        logger_.Warning("SCM scripting runtime was not initialized; SCM command bindings will be unavailable");
    } else {
        logger_.Info("SCM scripting runtime is ready");
        logger_.Info(std::string("SCM SAFE_PATCH process hook: ") +
                     (ScmBridge::IsSafePatchActive() ? "active" : "not installed"));
    }
    engine_ = std::make_unique<ScriptEngine>(logger_, paths_, game_, std::move(frameHook), imgui_.get());
    if (!engine_->Initialize(context->base)) {
        logger_.Error("failed to initialize script engine");
        engine_.reset();
        return 0;
    }
    engineRaw_.store(engine_.get(), std::memory_order_release);
    console_ = std::make_unique<Console>(logger_, *engine_, paths_, game_);
    console_->Initialize();
    engine_->SetConsole(console_.get());
    logger_.SetSink([this](const std::string& level, const std::string& message) {
        if (!console_) return;
        ConsoleLevel consoleLevel = level == "ERROR" ? ConsoleLevel::Error : ConsoleLevel::Warning;
        console_->AppendExternal("[" + level + "] " + message, consoleLevel);
    });
    engine_->Start();
    ai_ = std::make_unique<AiBridge>(logger_, paths_, game_, *engine_, *console_);
    aiRaw_.store(ai_.get(), std::memory_order_release);
    console_->SetAiBridge(ai_.get());
    char autoStart[16] = {};
    DWORD autoStartLen = GetEnvironmentVariableA("MOONLOADER_AI_AUTOSTART", autoStart, sizeof(autoStart));
    if (autoStartLen > 0 && autoStartLen < sizeof(autoStart) && autoStart[0] != '0') {
        ai_->Start();
    } else {
        logger_.Info("AI bridge: disabled by default (F1 -> Live Edit -> Start live edit)");
    }
    initialized_ = true;
    return 1;
}

} // namespace moonloader
