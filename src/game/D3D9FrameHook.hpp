#pragma once

#include "IFrameHook.hpp"
#include "core/Logger.hpp"

#include <d3d9.h>
#include <windows.h>

#include <atomic>
#include <cstdint>
#include <functional>

namespace moonloader {

class D3D9FrameHook final : public IFrameHook {
public:
    D3D9FrameHook(Logger& logger, uintptr_t gameBase);
    ~D3D9FrameHook() override;

    bool Install(FrameHookEvents events) override;
    void Uninstall() override;
    bool IsDeviceHooked() const { return deviceHooked_.load(); }

private:
    using Direct3DCreate9Fn = void* (WINAPI*)(UINT);
    using CreateDeviceFn = HRESULT (WINAPI*)(void*, UINT, D3DDEVTYPE, HWND, DWORD,
                                             D3DPRESENT_PARAMETERS*, void**);
    using EndSceneFn = HRESULT (WINAPI*)(void*);
    using ResetFn = HRESULT (WINAPI*)(void*, D3DPRESENT_PARAMETERS*);

    static DWORD WINAPI WorkerProc(LPVOID param);
    static void* WINAPI HookDirect3DCreate9(UINT sdkVersion);
    static HRESULT WINAPI HookCreateDevice(void* self, UINT adapter, D3DDEVTYPE deviceType,
                                           HWND hwnd, DWORD flags, D3DPRESENT_PARAMETERS* params,
                                           void** device);
    static HRESULT WINAPI HookEndScene(void* self);
    static HRESULT WINAPI HookReset(void* self, D3DPRESENT_PARAMETERS* params);

    void Worker();
    bool TryHookIat();
    bool FindIatSlot();
    bool IsPlausibleD3D9Pointer(uintptr_t pointer) const;
    static void PatchVTableSlot(void** vtable, int slot, void* replacement, void** original);
    void Log(const std::string& message);

    Logger& logger_;
    uintptr_t gameBase_;
    FrameHookEvents events_;
    std::atomic<bool> started_{false};
    std::atomic<bool> stop_{false};
    std::atomic<bool> iatHooked_{false};
    std::atomic<bool> deviceHooked_{false};
    HANDLE worker_ = nullptr;
    uintptr_t* iatSlot_ = nullptr;

    static D3D9FrameHook* instance_;
    static Direct3DCreate9Fn originalCreate9_;
    static CreateDeviceFn originalCreateDevice_;
    static EndSceneFn originalEndScene_;
    static ResetFn originalReset_;
    static bool create9VTablePatched_;
    static bool deviceVTablePatched_;
};

} // namespace moonloader
