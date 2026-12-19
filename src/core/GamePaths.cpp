#include "GamePaths.hpp"

#include <windows.h>

#include <algorithm>
#include <vector>

namespace moonloader {

namespace {

std::string ToString(const wchar_t* text)
{
    if (!text || !*text) return {};
    int needed = WideCharToMultiByte(CP_UTF8, 0, text, -1, nullptr, 0, nullptr, nullptr);
    if (needed <= 0) return {};
    std::string out(static_cast<size_t>(needed - 1), '\0');
    WideCharToMultiByte(CP_UTF8, 0, text, -1, out.data(), needed, nullptr, nullptr);
    return out;
}

std::string ModuleFilePath(HMODULE module)
{
    std::vector<wchar_t> buffer(MAX_PATH);
    for (;;) {
        DWORD len = GetModuleFileNameW(module, buffer.data(), static_cast<DWORD>(buffer.size()));
        if (len == 0) return {};
        if (len < buffer.size() - 1) return ToString(buffer.data());
        buffer.resize(buffer.size() * 2);
    }
}

} // namespace

bool GamePaths::Initialize(const void* pluginAnchor)
{
    HMODULE self = nullptr;
    if (!pluginAnchor ||
        !GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
                                GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                            static_cast<LPCSTR>(pluginAnchor), &self) ||
        !self) {
        return false;
    }

    std::string modulePath = ModuleFilePath(self);
    if (modulePath.empty()) return false;

    pluginDir_ = ParentDirectory(modulePath);
    gameDir_ = ParentDirectory(pluginDir_);
    scriptsDir_ = gameDir_ + "\\scripts";
    configDir_ = scriptsDir_ + "\\config";
    logPath_ = scriptsDir_ + "\\moonloader.log";

    EnsureDirectory(scriptsDir_);
    EnsureDirectory(configDir_);
    return !gameDir_.empty() && !scriptsDir_.empty();
}

std::string GamePaths::ResolveUnderScripts(const std::string& relativePath) const
{
    if (relativePath.empty()) return scriptsDir_;
    if (relativePath.size() > 2 && relativePath[1] == ':') return relativePath;
    if (relativePath[0] == '\\' || relativePath[0] == '/') return relativePath;
    return scriptsDir_ + "\\" + relativePath;
}

std::string GamePaths::ResolveUnderConfig(const std::string& relativePath) const
{
    if (relativePath.empty()) return configDir_;
    if (relativePath.size() > 2 && relativePath[1] == ':') return relativePath;
    if (relativePath[0] == '\\' || relativePath[0] == '/') return relativePath;
    return configDir_ + "\\" + relativePath;
}

std::string GamePaths::ParentDirectory(const std::string& path)
{
    std::string trimmed = path;
    while (!trimmed.empty() && (trimmed.back() == '\\' || trimmed.back() == '/')) trimmed.pop_back();
    size_t slash = trimmed.find_last_of("\\/");
    if (slash == std::string::npos) return {};
    return trimmed.substr(0, slash);
}

bool GamePaths::EnsureDirectory(const std::string& path)
{
    if (path.empty()) return false;
    if (CreateDirectoryA(path.c_str(), nullptr)) return true;
    return GetLastError() == ERROR_ALREADY_EXISTS;
}

} // namespace moonloader
