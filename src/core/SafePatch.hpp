#pragma once

#include <windows.h>

#include <csetjmp>
#include <cstdint>
#include <string>

namespace moonloader {

class Logger;

struct SafePatchFrame {
    jmp_buf env;
    SafePatchFrame* previous;
};

extern thread_local SafePatchFrame* g_safePatchCurrent;

class SafePatch {
public:
    static bool Initialize();
    static void Shutdown();
    static void SetLogger(Logger* logger);
    static bool IsActive();
    static DWORD LastCode();
    static uintptr_t LastAddress();
    static unsigned LastCount();
    static void ResetStats();
    static void Report(const std::string& context);

    template <typename Fn>
    static bool Run(Fn&& fn)
    {
        SafePatchFrame frame{};
        frame.previous = g_safePatchCurrent;
        g_safePatchCurrent = &frame;
        if (setjmp(frame.env) == 0) {
            fn();
            if (g_safePatchCurrent) g_safePatchCurrent = g_safePatchCurrent->previous;
            return true;
        }
        if (g_safePatchCurrent) g_safePatchCurrent = g_safePatchCurrent->previous;
        return false;
    }
};

} // namespace moonloader
