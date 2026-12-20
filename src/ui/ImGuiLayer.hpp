#pragma once

#include "core/Logger.hpp"

#include <windows.h>

#include <atomic>
#include <functional>
#include <memory>

struct ImFont;

namespace moonloader {

class ImGuiLayer {
public:
    explicit ImGuiLayer(Logger& logger);
    ~ImGuiLayer();

    ImGuiLayer(const ImGuiLayer&) = delete;
    ImGuiLayer& operator=(const ImGuiLayer&) = delete;

    using WindowMessageCallback = std::function<void(UINT, WPARAM, LPARAM)>;
    void SetWindowMessageCallback(WindowMessageCallback callback);
    void OnDeviceCreated(void* device, void* hwnd);
    void OnDevicePreReset();
    void OnDevicePostReset();
    void RenderFrame(const std::function<void()>& drawCallback, bool captureHud, bool consoleOpen);
    void RenderLastFrame();
    bool IsReady() const { return ready_; }

    static bool IsInFrame();
    static bool IsRendering();
    static bool IsAvailable();
    static void SetOverlayCapture(bool capture);
    static void SetScriptCapture(bool capture);
    static void SetInputBlock(bool block);
    static bool IsInputCaptured();
    static HWND WindowHandle();
    static void* DeviceHandle();
    static ImFont* MonospaceFont();

private:
    static LRESULT CALLBACK HookedWndProc(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam);

    Logger& logger_;
    void* device_ = nullptr;
    HWND hwnd_ = nullptr;
    WNDPROC originalWndProc_ = nullptr;
    WindowMessageCallback windowMessageCallback_;
    bool ready_ = false;
    bool wantCaptureMouse_ = false;
    bool wantCaptureKeyboard_ = false;
    struct HudCache;
    std::unique_ptr<HudCache> hudCache_;

    static ImGuiLayer* active_;
    static bool inFrame_;
    static DWORD renderThreadId_;
    static bool overlayCapture_;
    static std::atomic<bool> scriptCapture_;
    static std::atomic<bool> inputBlock_;
    static ImFont* monospaceFont_;
};

} // namespace moonloader
