#include "ImGuiLayer.hpp"

#include "input/InputHook.hpp"

#include "imgui.h"
#include "backends/imgui_impl_dx9.h"
#include "backends/imgui_impl_win32.h"

#include <d3d9.h>

#include <cstdio>

extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam);

namespace moonloader {

ImGuiLayer* ImGuiLayer::active_ = nullptr;
bool ImGuiLayer::inFrame_ = false;
DWORD ImGuiLayer::renderThreadId_ = 0;
bool ImGuiLayer::overlayCapture_ = false;
ImFont* ImGuiLayer::monospaceFont_ = nullptr;

struct ImGuiLayer::HudCache {
    ImDrawData data;
    ImDrawList* lists[256] = {};
    int count = 0;

    ~HudCache() { Clear(); }

    void Clear()
    {
        for (int i = 0; i < count; ++i) {
            delete lists[i];
            lists[i] = nullptr;
        }
        count = 0;
        data.Clear();
    }
};

ImGuiLayer::ImGuiLayer(Logger& logger) : logger_(logger), hudCache_(std::make_unique<HudCache>())
{
}

ImGuiLayer::~ImGuiLayer()
{
    if (active_ == this) active_ = nullptr;
}

void ImGuiLayer::OnDeviceCreated(void* device, void* hwnd)
{
    if (ready_) return;
    if (!device) return;

    device_ = device;
    hwnd_ = static_cast<HWND>(hwnd);
    if (!hwnd_) {
        auto* d3dDevice = static_cast<IDirect3DDevice9*>(device);
        D3DDEVICE_CREATION_PARAMETERS params{};
        if (SUCCEEDED(d3dDevice->GetCreationParameters(&params)))
            hwnd_ = params.hFocusWindow;
    }

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.IniFilename = nullptr;
    io.LogFilename = nullptr;
    io.MouseDrawCursor = false;
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
    io.ConfigFlags |= ImGuiConfigFlags_NoMouseCursorChange;
    ImGui::StyleColorsDark();
    ImGuiStyle& style = ImGui::GetStyle();
    style.WindowRounding = 8.0f;
    style.FrameRounding = 5.0f;
    style.GrabRounding = 4.0f;
    style.TabRounding = 4.0f;
    style.ScrollbarRounding = 6.0f;
    style.WindowPadding = ImVec2(10.0f, 8.0f);
    style.FramePadding = ImVec2(8.0f, 4.0f);
    style.ItemSpacing = ImVec2(8.0f, 6.0f);
    style.Colors[ImGuiCol_CheckMark] = ImVec4(0.35f, 0.80f, 1.0f, 1.0f);

    static const char* kMonoFonts[] = {
        "C:\\Windows\\Fonts\\consola.ttf",
        "C:\\Windows\\Fonts\\lucon.ttf",
        "C:\\Windows\\Fonts\\cour.ttf",
        "Z:\\usr\\share\\fonts\\TTF\\DejaVuSansMono.ttf",
        "Z:\\usr\\share\\fonts\\truetype\\dejavu\\DejaVuSansMono.ttf"
    };
    for (const char* fontPath : kMonoFonts) {
        FILE* test = std::fopen(fontPath, "rb");
        if (!test) continue;
        std::fclose(test);
        ImFont* loaded = io.Fonts->AddFontFromFileTTF(fontPath, 15.0f);
        if (loaded) { monospaceFont_ = loaded; break; }
    }
    if (monospaceFont_) logger_.Info(std::string("Monospace font loaded for editor"));

    if (hwnd_) {
        ImGui_ImplWin32_Init(hwnd_);
        originalWndProc_ = reinterpret_cast<WNDPROC>(
            SetWindowLongPtrW(hwnd_, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(&ImGuiLayer::HookedWndProc)));
    }
    ImGui_ImplDX9_Init(static_cast<IDirect3DDevice9*>(device_));
    active_ = this;
    ready_ = true;
    logger_.Info("ImGui initialized (D3D9)");
}

void ImGuiLayer::OnDevicePreReset()
{
    if (ready_) ImGui_ImplDX9_InvalidateDeviceObjects();
}

void ImGuiLayer::OnDevicePostReset()
{
    if (ready_) ImGui_ImplDX9_CreateDeviceObjects();
}

void ImGuiLayer::RenderLastFrame()
{
    if (!ready_ || !device_) return;
    if (ImDrawData* drawData = ImGui::GetDrawData())
        ImGui_ImplDX9_RenderDrawData(drawData);
}

void ImGuiLayer::RenderFrame(const std::function<void()>& drawCallback)
{
    if (!ready_ || !device_) return;

    ImGui_ImplDX9_NewFrame();
    ImGui_ImplWin32_NewFrame();
    ImGui::NewFrame();

    renderThreadId_ = GetCurrentThreadId();
    inFrame_ = true;
    if (drawCallback) {
        try {
            drawCallback();
        } catch (...) {
            logger_.Error("ImGui: exception in draw callback");
        }
    }
    inFrame_ = false;

    ImGuiIO& io = ImGui::GetIO();
    const bool forceCapture = overlayCapture_;
    wantCaptureMouse_ = io.WantCaptureMouse || forceCapture;
    wantCaptureKeyboard_ = io.WantCaptureKeyboard || io.WantTextInput || forceCapture;
    io.MouseDrawCursor = wantCaptureMouse_;
    if (wantCaptureMouse_) SetCursor(nullptr);

    ImGui::Render();
    ImGui_ImplDX9_RenderDrawData(ImGui::GetDrawData());
}

void ImGuiLayer::RenderHudFrame(const std::function<void()>& drawCallback)
{
    if (!ready_ || !device_) return;

    ImGui_ImplDX9_NewFrame();
    ImGui_ImplWin32_NewFrame();
    ImGui::NewFrame();

    renderThreadId_ = GetCurrentThreadId();
    inFrame_ = true;
    if (drawCallback) {
        try {
            drawCallback();
        } catch (...) {
            logger_.Error("ImGui: exception in HUD draw callback");
        }
    }
    inFrame_ = false;

    ImGui::Render();
    if (hudCache_) {
        hudCache_->Clear();
        ImDrawData* cur = ImGui::GetDrawData();
        if (cur && cur->Valid) {
            hudCache_->data.DisplayPos = cur->DisplayPos;
            hudCache_->data.DisplaySize = cur->DisplaySize;
            hudCache_->data.FramebufferScale = cur->FramebufferScale;
            hudCache_->data.Textures = nullptr;
            for (ImDrawList* list : cur->CmdLists) {
                if (!list || hudCache_->count >= 256) continue;
                ImDrawList* clone = list->CloneOutput();
                if (!clone) continue;
                hudCache_->lists[hudCache_->count++] = clone;
                hudCache_->data.AddDrawList(clone);
            }
        }
    }
    ImGui_ImplDX9_RenderDrawData(ImGui::GetDrawData());
}

void ImGuiLayer::ReplayHud()
{
    if (!ready_ || !device_ || !hudCache_ || hudCache_->count == 0) return;
    if (hudCache_->data.DisplaySize.x <= 0.0f || hudCache_->data.DisplaySize.y <= 0.0f) return;
    ImGui_ImplDX9_RenderDrawData(&hudCache_->data);
}

void ImGuiLayer::RenderConsoleFrame(const std::function<void()>& drawCallback)
{
    if (!ready_ || !device_) return;

    ImGui_ImplDX9_NewFrame();
    ImGui_ImplWin32_NewFrame();
    ImGui::NewFrame();

    renderThreadId_ = GetCurrentThreadId();
    inFrame_ = true;
    if (drawCallback) {
        try {
            drawCallback();
        } catch (...) {
            logger_.Error("ImGui: exception in console draw callback");
        }
    }
    inFrame_ = false;

    ImGuiIO& io = ImGui::GetIO();
    const bool forceCapture = overlayCapture_;
    wantCaptureMouse_ = io.WantCaptureMouse || forceCapture;
    wantCaptureKeyboard_ = io.WantCaptureKeyboard || io.WantTextInput || forceCapture;
    io.MouseDrawCursor = wantCaptureMouse_;
    if (wantCaptureMouse_) SetCursor(nullptr);

    ImGui::Render();
    ImGui_ImplDX9_RenderDrawData(ImGui::GetDrawData());
}

void ImGuiLayer::ClearCapture()
{
    SetOverlayCapture(false);
    wantCaptureMouse_ = false;
    wantCaptureKeyboard_ = false;
}

bool ImGuiLayer::IsInFrame()
{
    return inFrame_ && renderThreadId_ == GetCurrentThreadId();
}

bool ImGuiLayer::IsRendering()
{
    return inFrame_;
}

bool ImGuiLayer::IsAvailable()
{
    return active_ && active_->ready_;
}

ImFont* ImGuiLayer::MonospaceFont()
{
    return monospaceFont_;
}

void ImGuiLayer::SetOverlayCapture(bool capture)
{
    if (overlayCapture_ == capture) return;
    overlayCapture_ = capture;
    InputHook::SetOverlayCapture(capture);
}

LRESULT CALLBACK ImGuiLayer::HookedWndProc(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam)
{
    ImGuiLayer* layer = active_;
    if (layer && layer->ready_) {
        bool isMouseMessage = false;
        switch (message) {
        case WM_MOUSEMOVE:
        case WM_LBUTTONDOWN: case WM_LBUTTONUP: case WM_LBUTTONDBLCLK:
        case WM_RBUTTONDOWN: case WM_RBUTTONUP: case WM_RBUTTONDBLCLK:
        case WM_MBUTTONDOWN: case WM_MBUTTONUP: case WM_MBUTTONDBLCLK:
        case WM_MOUSEWHEEL: case WM_MOUSEHWHEEL:
            isMouseMessage = true;
            break;
        default:
            break;
        }
        bool isKeyMessage = false;
        switch (message) {
        case WM_KEYDOWN: case WM_KEYUP:
        case WM_SYSKEYDOWN: case WM_SYSKEYUP:
        case WM_CHAR:
            isKeyMessage = true;
            break;
        default:
            break;
        }
        if (isMouseMessage || isKeyMessage) {
            ImGui_ImplWin32_WndProcHandler(hwnd, message, wParam, lParam);
            if (isMouseMessage && layer->wantCaptureMouse_) return 1;
            if (isKeyMessage && layer->wantCaptureKeyboard_) return 1;
        } else if (message == WM_SETCURSOR && layer->wantCaptureMouse_) {
            SetCursor(nullptr);
            return TRUE;
        }
    }
    if (layer && layer->originalWndProc_)
        return CallWindowProcW(layer->originalWndProc_, hwnd, message, wParam, lParam);
    return DefWindowProcW(hwnd, message, wParam, lParam);
}

} // namespace moonloader
