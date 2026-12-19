#pragma once

#include <windows.h>

namespace moonloader {

// True when this process owns the foreground game window. Under Wine two game
// windows can run at once; GetAsyncKeyState reports keys globally, so input
// helpers must ignore key presses while another window is focused.
inline bool IsOwnWindowFocused()
{
    const DWORD myPid = GetCurrentProcessId();
    HWND fg = GetForegroundWindow();
    if (fg) {
        DWORD pid = 0;
        GetWindowThreadProcessId(fg, &pid);
        if (pid != 0) return pid == myPid;
    }
    HWND active = GetActiveWindow();
    if (active) {
        DWORD pid = 0;
        GetWindowThreadProcessId(active, &pid);
        if (pid != 0) return pid == myPid;
    }
    // If the windowing system reports no active window, keep input working.
    return true;
}

}
