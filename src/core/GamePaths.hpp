#pragma once

#include <string>

namespace moonloader {

class GamePaths {
public:
    bool Initialize(const void* pluginAnchor);

    const std::string& PluginDir() const { return pluginDir_; }
    const std::string& GameDir() const { return gameDir_; }
    const std::string& ScriptsDir() const { return scriptsDir_; }
    const std::string& ConfigDir() const { return configDir_; }
    const std::string& LogPath() const { return logPath_; }

    std::string ResolveUnderScripts(const std::string& relativePath) const;
    std::string ResolveUnderConfig(const std::string& relativePath) const;

private:
    static std::string ParentDirectory(const std::string& path);
    static bool EnsureDirectory(const std::string& path);

    std::string pluginDir_;
    std::string gameDir_;
    std::string scriptsDir_;
    std::string configDir_;
    std::string logPath_;
};

} // namespace moonloader
