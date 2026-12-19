#pragma once

#include <functional>

namespace moonloader {

class IFrameHook {
public:
    virtual ~IFrameHook() = default;
    virtual bool Install(std::function<void()> callback) = 0;
    virtual void Uninstall() = 0;
};

} // namespace moonloader
