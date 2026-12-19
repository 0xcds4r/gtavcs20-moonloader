#pragma once

#include <functional>

namespace moonloader {

struct FrameHookEvents {
    std::function<void()> onFrame;
    std::function<void(void* device)> onAfterFrame;
    std::function<void(void* device, void* hwnd)> onDeviceCreated;
    std::function<void()> onDevicePreReset;
    std::function<void()> onDevicePostReset;
};

class IFrameHook {
public:
    virtual ~IFrameHook() = default;
    virtual bool Install(FrameHookEvents events) = 0;
    virtual void Uninstall() = 0;
};

} // namespace moonloader
