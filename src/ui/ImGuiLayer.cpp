#include "ImGuiLayer.hpp"

#include "input/InputHook.hpp"

#include "imgui.h"
#include "backends/imgui_impl_dx9.h"
#include "backends/imgui_impl_win32.h"

#include <d3d9.h>

#include <cstdio>
#include <cstring>

extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam);

namespace moonloader {

ImGuiLayer* ImGuiLayer::active_ = nullptr;
bool ImGuiLayer::inFrame_ = false;
DWORD ImGuiLayer::renderThreadId_ = 0;
bool ImGuiLayer::overlayCapture_ = false;
std::atomic<bool> ImGuiLayer::scriptCapture_{false};
std::atomic<bool> ImGuiLayer::inputBlock_{false};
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

void ImGuiLayer::SetWindowMessageCallback(WindowMessageCallback callback)
{
    windowMessageCallback_ = std::move(callback);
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

void ImGuiLayer::RenderFrame(const std::function<void()>& drawCallback, bool captureHud, bool consoleOpen)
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
    const bool uiCapture = overlayCapture_ || scriptCapture_.load();
    const bool effectiveCapture = uiCapture || inputBlock_.load();
    if (InputHook::IsCaptureActive() != effectiveCapture) {
        InputHook::SetOverlayCapture(effectiveCapture);
    }
    const bool forceCapture = uiCapture;
    wantCaptureMouse_ = io.WantCaptureMouse || forceCapture;
    wantCaptureKeyboard_ = io.WantCaptureKeyboard || io.WantTextInput || forceCapture;
    io.MouseDrawCursor = wantCaptureMouse_;
    if (wantCaptureMouse_) SetCursor(nullptr);

    ImGui::Render();
    ImDrawData* current = ImGui::GetDrawData();

    if (captureHud && hudCache_) {
        hudCache_->Clear();
        if (current && current->Valid) {
            hudCache_->data.DisplayPos = current->DisplayPos;
            hudCache_->data.DisplaySize = current->DisplaySize;
            hudCache_->data.FramebufferScale = current->FramebufferScale;
            hudCache_->data.Textures = nullptr;
            for (ImDrawList* list : current->CmdLists) {
                if (!list || hudCache_->count >= 256) continue;
                if (consoleOpen) {
                    const char* owner = list->_OwnerName ? list->_OwnerName : "";
                    if (std::strstr(owner, "moonloader_console") || std::strstr(owner, "Background"))
                        continue;
                }
                ImDrawList* clone = list->CloneOutput();
                if (!clone) continue;
                clone->_VtxWritePtr = clone->VtxBuffer.Data + clone->VtxBuffer.Size;
                clone->_IdxWritePtr = clone->IdxBuffer.Data + clone->IdxBuffer.Size;
                clone->_VtxCurrentIdx = static_cast<unsigned int>(clone->VtxBuffer.Size);
                hudCache_->lists[hudCache_->count++] = clone;
                hudCache_->data.AddDrawList(clone);
            }
        }
        if (current) ImGui_ImplDX9_RenderDrawData(current);
        return;
    }

    if (current && current->Valid) {
        ImGui_ImplDX9_RenderDrawData(current);
    }
    if (hudCache_ && hudCache_->count > 0) {
        ImGui_ImplDX9_RenderDrawData(&hudCache_->data);
    }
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

void* ImGuiLayer::DeviceHandle()
{
    return active_ ? active_->device_ : nullptr;
}

HWND ImGuiLayer::WindowHandle()
{
    return active_ ? active_->hwnd_ : nullptr;
}

ImFont* ImGuiLayer::MonospaceFont()
{
    return monospaceFont_;
}

void ImGuiLayer::SetOverlayCapture(bool capture)
{
    overlayCapture_ = capture;
}

void ImGuiLayer::SetScriptCapture(bool capture)
{
    scriptCapture_.store(capture);
}

void ImGuiLayer::SetInputBlock(bool block)
{
    inputBlock_.store(block);
}

bool ImGuiLayer::IsInputCaptured()
{
    return overlayCapture_ || scriptCapture_.load();
}

namespace {

wchar_t RussianCharFromScancode(UINT scancode, bool upper)
{
    struct KeyMap { UINT sc; wchar_t lower; };
    static const KeyMap kMap[] = {
        { 0x10, L'й' }, { 0x11, L'ц' }, { 0x12, L'у' }, { 0x13, L'к' }, { 0x14, L'е' },
        { 0x15, L'н' }, { 0x16, L'г' }, { 0x17, L'ш' }, { 0x18, L'о' }, { 0x19, L'п' },
        { 0x1A, L'х' }, { 0x1B, L'ъ' },
        { 0x1E, L'ф' }, { 0x1F, L'ы' }, { 0x20, L'в' }, { 0x21, L'а' }, { 0x22, L'п' },
        { 0x23, L'р' }, { 0x24, L'о' }, { 0x25, L'л' }, { 0x26, L'д' }, { 0x27, L'ж' },
        { 0x28, L'э' }, { 0x29, L'ё' },
        { 0x2C, L'я' }, { 0x2D, L'ч' }, { 0x2E, L'с' }, { 0x2F, L'м' }, { 0x30, L'и' },
        { 0x31, L'т' }, { 0x32, L'ь' }, { 0x33, L'б' }, { 0x34, L'ю' }
    };
    for (const auto& key : kMap) {
        if (key.sc == scancode) {
            wchar_t ch = key.lower;
            if (upper) ch = static_cast<wchar_t>(ch - L'а' + L'А');
            return ch;
        }
    }
    return 0;
}

void AddInputCharFromWin32(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam)
{
    ImGuiIO& io = ImGui::GetIO();
    if (message == WM_UNICHAR) {
        if (wParam != UNICODE_NOCHAR && wParam <= 0x10FFFF)
            io.AddInputCharacter(static_cast<unsigned int>(wParam));
        return;
    }

    // Wine converts Cyrillic letters to '?' when translating ANSI/Unicode messages
    // (the game window uses a code page without Cyrillic). Recover the letter from
    // the physical scancode using the standard Windows Russian layout.
    const UINT scancode = static_cast<UINT>((lParam >> 16) & 0xFF);
    wchar_t ch = (wParam > 0 && wParam <= 0xFFFF) ? static_cast<wchar_t>(wParam) : 0;
    if (wParam == '?' && scancode) {
        bool shift = (GetKeyState(VK_SHIFT) & 0x8000) != 0;
        bool caps = (GetKeyState(VK_CAPITAL) & 0x0001) != 0;
        wchar_t ru = RussianCharFromScancode(scancode, shift != caps);
        if (ru) ch = ru;
    }

    if (IsWindowUnicode(hwnd)) {
        if (ch > 0)
            io.AddInputCharacterUTF16(static_cast<unsigned short>(ch));
        return;
    }

    if (ch > 0x7F) {
        io.AddInputCharacter(static_cast<unsigned int>(ch));
        return;
    }

    HKL layout = GetKeyboardLayout(0);
    UINT vk = static_cast<UINT>(wParam);
    if (scancode) {
        UINT mapped = MapVirtualKeyW(scancode, MAPVK_VSC_TO_VK_EX);
        if (mapped) vk = mapped;
        wchar_t translated[4] = {};
        BYTE keys[256] = {};
        if (GetKeyboardState(keys)) {
            int count = ToUnicodeEx(vk, scancode, keys, translated, 4, 0, layout);
            if (count == 1 && translated[0] >= 0x20 && translated[0] != 0x7F &&
                translated[0] != 0xFFFD) {
                if (translated[0] != '?' || wParam == '?') {
                    io.AddInputCharacter(static_cast<unsigned int>(translated[0]));
                    return;
                }
            }
        }
    }

    UINT codepage = CP_ACP;
    LCID lcid = MAKELCID(LOWORD(layout), SORT_DEFAULT);
    DWORD layoutCp = 0;
    if (GetLocaleInfoA(lcid, LOCALE_RETURN_NUMBER | LOCALE_IDEFAULTANSICODEPAGE,
                       reinterpret_cast<LPSTR>(&layoutCp), sizeof(layoutCp)) != 0 &&
        layoutCp != 0) {
        codepage = layoutCp;
    }
    char bytes[2] = { static_cast<char>(wParam & 0xFF), static_cast<char>((wParam >> 8) & 0xFF) };
    int byteCount = (wParam > 0xFF) ? 2 : 1;
    wchar_t wch = 0;
    if (MultiByteToWideChar(codepage, MB_PRECOMPOSED, bytes, byteCount, &wch, 1) == 1 && wch != 0) {
        io.AddInputCharacter(static_cast<unsigned int>(wch));
        return;
    }
    if (ch > 0)
        io.AddInputCharacter(static_cast<unsigned int>(ch));
}

} // namespace

LRESULT CALLBACK ImGuiLayer::HookedWndProc(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam)
{
    ImGuiLayer* layer = active_;
    if (layer && layer->windowMessageCallback_) {
        layer->windowMessageCallback_(message, wParam, lParam);
    }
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
            isKeyMessage = true;
            break;
        default:
            break;
        }
        bool isCharMessage = (message == WM_CHAR || message == WM_UNICHAR || message == WM_IME_CHAR);
        if (isCharMessage) {
            if (message == WM_UNICHAR && wParam == UNICODE_NOCHAR) {
                return TRUE;
            }
            AddInputCharFromWin32(hwnd, message, wParam, lParam);
            if (layer->wantCaptureKeyboard_) return 1;
        } else if (isMouseMessage || isKeyMessage) {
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
