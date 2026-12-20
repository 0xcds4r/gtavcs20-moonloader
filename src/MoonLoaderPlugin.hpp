#pragma once

#include "core/GamePaths.hpp"
#include "core/Logger.hpp"
#include "game/GameMemory.hpp"
#include "console/Console.hpp"
#include "lua/ScriptEngine.hpp"
#include "ui/ImGuiLayer.hpp"
#include "ai/AiBridge.hpp"

#include <atomic>
#include <memory>

struct VCSPLUGIN_Context;
struct VCSPLUGIN_Context;

namespace moonloader {

class MoonLoaderPlugin {
public:
    static MoonLoaderPlugin& Instance();

    int Initialize(const VCSPLUGIN_Context* context, const void* pluginAnchor);

private:
    MoonLoaderPlugin() = default;
    MoonLoaderPlugin(const MoonLoaderPlugin&) = delete;
    MoonLoaderPlugin& operator=(const MoonLoaderPlugin&) = delete;

    Logger logger_;
    GamePaths paths_;
    GameMemory game_;
    std::unique_ptr<ImGuiLayer> imgui_;
    std::unique_ptr<ScriptEngine> engine_;
    std::unique_ptr<Console> console_;
    std::unique_ptr<AiBridge> ai_;
    std::atomic<ScriptEngine*> engineRaw_{nullptr};
    std::atomic<AiBridge*> aiRaw_{nullptr};
    bool initialized_ = false;
};

} // namespace moonloader
