#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace moonloader {

struct ScriptMetadata {
    std::string name;
    std::string author;
    std::vector<std::string> authors;
    std::string version;
    uint32_t versionNumber = 0;
    std::string description;
    std::string url;
    std::vector<std::string> dependencies;
    std::vector<std::string> properties;
    int moonloaderVersion = 0;
};

class IScript {
public:
    virtual ~IScript() = default;
    virtual bool Load() = 0;
    virtual void Update(uint64_t now) = 0;
    virtual void Shutdown(bool quitGame) = 0;
    virtual uint32_t Id() const = 0;
    virtual const std::string& Name() const = 0;
    virtual bool IsFinished() const = 0;
};

} // namespace moonloader
