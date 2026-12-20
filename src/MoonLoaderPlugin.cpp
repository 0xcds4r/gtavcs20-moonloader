#include "MoonLoaderPlugin.hpp"

#include "vcsplugin.h"
#include "game/D3D9FrameHook.hpp"
#include "game/GameSignatures.hpp"
#include "input/InputHook.hpp"
#include "core/SafePatch.hpp"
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
    if (SafePatch::Initialize()) logger_.Info("SAFE_PATCH crash guard enabled");
    else logger_.Warning("SAFE_PATCH crash guard could not be initialized");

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
    if (!InputHook::Install(context->base)) {
        logger_.Warning("input hooks were not fully installed; console mouse capture may be limited");
    } else {
        logger_.Info("Console input hooks installed");
    }

    imgui_ = std::make_unique<ImGuiLayer>(logger_);
    auto frameHook = std::make_unique<D3D9FrameHook>(logger_, context->base);
    engine_ = std::make_unique<ScriptEngine>(logger_, paths_, game_, std::move(frameHook), imgui_.get());
    if (!engine_->Initialize(context->base)) {
        logger_.Error("failed to initialize script engine");
        engine_.reset();
        return 0;
    }
    console_ = std::make_unique<Console>(logger_, *engine_, paths_, game_);
    console_->Initialize();
    engine_->SetConsole(console_.get());
    engine_->SetAfterFrameCallback([this](void* device) {
        if (ai_) ai_->OnEndScene(device);
    });
    engine_->Start();
    ai_ = std::make_unique<AiBridge>(logger_, paths_, game_, *engine_, *console_);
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
