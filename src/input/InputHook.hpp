#pragma once

#include <cstdint>

namespace moonloader {

class InputHook {
public:
    static bool Install(uintptr_t gameBase);
    static void SetOverlayCapture(bool capture);
    static bool IsCaptureActive();

private:
    static void OnCaptureChanged(bool capture);
};

} // namespace moonloader
