#include "D3D9FrameHook.hpp"

#include "vcsmemory.h"
#include "common.h"

#include <cstring>

namespace moonloader {

D3D9FrameHook* D3D9FrameHook::instance_ = nullptr;
D3D9FrameHook::Direct3DCreate9Fn D3D9FrameHook::originalCreate9_ = nullptr;
D3D9FrameHook::CreateDeviceFn D3D9FrameHook::originalCreateDevice_ = nullptr;
D3D9FrameHook::EndSceneFn D3D9FrameHook::originalEndScene_ = nullptr;
D3D9FrameHook::ResetFn D3D9FrameHook::originalReset_ = nullptr;
bool D3D9FrameHook::create9VTablePatched_ = false;
bool D3D9FrameHook::deviceVTablePatched_ = false;

D3D9FrameHook::D3D9FrameHook(Logger& logger, uintptr_t gameBase)
    : logger_(logger), gameBase_(gameBase)
{
}

D3D9FrameHook::~D3D9FrameHook()
{
    Uninstall();
}

bool D3D9FrameHook::Install(FrameHookEvents events)
{
    if (started_.exchange(true)) return true;
    events_ = std::move(events);
    instance_ = this;
    stop_.store(false);
    worker_ = CreateThread(nullptr, 0, &D3D9FrameHook::WorkerProc, this, 0, nullptr);
    if (worker_) CloseHandle(worker_);
    worker_ = nullptr;
    Log("D3D9 frame hook installer started");
    return true;
}

void D3D9FrameHook::Uninstall()
{
    stop_.store(true);
    events_ = {};
}

void D3D9FrameHook::Log(const std::string& message)
{
    logger_.Info("D3D9Hook: " + message);
}

DWORD WINAPI D3D9FrameHook::WorkerProc(LPVOID param)
{
    static_cast<D3D9FrameHook*>(param)->Worker();
    return 0;
}

void D3D9FrameHook::Worker()
{
    const ULONGLONG start = GetTickCount64();
    while (!stop_.load()) {
        if (TryHookIat()) {
            Log("Direct3DCreate9 IAT hooked");
            return;
        }
        if (GetTickCount64() - start > 20000) {
            Log("Direct3DCreate9 IAT slot not found (timeout)");
            return;
        }
        Sleep(25);
    }
}

bool D3D9FrameHook::FindIatSlot()
{
    if (iatSlot_) return true;
    auto* dos = reinterpret_cast<IMAGE_DOS_HEADER*>(gameBase_);
    if (!vcs_memory_readable(gameBase_, sizeof(IMAGE_DOS_HEADER)) ||
        dos->e_magic != IMAGE_DOS_SIGNATURE) return false;
    auto* nt = reinterpret_cast<IMAGE_NT_HEADERS64*>(gameBase_ + static_cast<uintptr_t>(dos->e_lfanew));
    if (!vcs_memory_readable(reinterpret_cast<uintptr_t>(nt), sizeof(IMAGE_NT_HEADERS64)) ||
        nt->Signature != IMAGE_NT_SIGNATURE) return false;
    IMAGE_DATA_DIRECTORY* imp = &nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
    if (!imp->VirtualAddress || !imp->Size) return false;
    auto* desc = reinterpret_cast<IMAGE_IMPORT_DESCRIPTOR*>(gameBase_ + imp->VirtualAddress);
    for (; desc->Name; ++desc) {
        const char* dll = reinterpret_cast<const char*>(gameBase_ + desc->Name);
        if (!vcs_memory_readable(reinterpret_cast<uintptr_t>(dll), 1)) continue;
        if (_stricmp(dll, common::D3D9HookOffsets::ModuleName) != 0) continue;
        IMAGE_THUNK_DATA64* orig = reinterpret_cast<IMAGE_THUNK_DATA64*>(
            gameBase_ + desc->OriginalFirstThunk);
        IMAGE_THUNK_DATA64* iat = reinterpret_cast<IMAGE_THUNK_DATA64*>(gameBase_ + desc->FirstThunk);
        if (!orig || !iat) continue;
        for (; orig->u1.AddressOfData; ++orig, ++iat) {
            if (IMAGE_SNAP_BY_ORDINAL64(orig->u1.Ordinal)) continue;
            auto* ibn = reinterpret_cast<IMAGE_IMPORT_BY_NAME*>(
                gameBase_ + orig->u1.AddressOfData);
            if (!vcs_memory_readable(reinterpret_cast<uintptr_t>(ibn), sizeof(WORD))) continue;
            if (std::strcmp(reinterpret_cast<const char*>(ibn->Name), common::D3D9HookOffsets::CreateFunctionName) == 0) {
                iatSlot_ = reinterpret_cast<uintptr_t*>(&iat->u1.Function);
                return true;
            }
        }
    }
    return false;
}

bool D3D9FrameHook::IsPlausibleD3D9Pointer(uintptr_t pointer) const
{
    if (!pointer) return false;
    HMODULE d3d9 = GetModuleHandleA("d3d9.dll");
    if (d3d9) {
        auto* dos = reinterpret_cast<IMAGE_DOS_HEADER*>(d3d9);
        if (dos->e_magic == IMAGE_DOS_SIGNATURE) {
            auto* nt = reinterpret_cast<IMAGE_NT_HEADERS64*>(reinterpret_cast<uintptr_t>(d3d9) + dos->e_lfanew);
            if (nt->Signature == IMAGE_NT_SIGNATURE) {
                uintptr_t start = reinterpret_cast<uintptr_t>(d3d9);
                uintptr_t end = start + nt->OptionalHeader.SizeOfImage;
                if (pointer >= start && pointer < end) return true;
                if (pointer < reinterpret_cast<uintptr_t>(gameBase_) - common::D3D9HookOffsets::PointerBelowGameBaseMin ||
                    pointer > reinterpret_cast<uintptr_t>(gameBase_) + common::D3D9HookOffsets::PointerAboveGameBaseMax)
                    return true;
                return false;
            }
        }
    }
    return pointer >= reinterpret_cast<uintptr_t>(gameBase_) &&
           pointer < reinterpret_cast<uintptr_t>(gameBase_) + common::D3D9HookOffsets::GameImageSizeBound;
}

bool D3D9FrameHook::TryHookIat()
{
    if (!FindIatSlot() || !iatSlot_) return false;
    uintptr_t current = *reinterpret_cast<volatile uintptr_t*>(iatSlot_);
    if (!IsPlausibleD3D9Pointer(current)) return false;
    DWORD oldProtect = 0;
    if (!VirtualProtect(iatSlot_, sizeof(void*), PAGE_EXECUTE_READWRITE, &oldProtect)) return false;
    originalCreate9_ = reinterpret_cast<Direct3DCreate9Fn>(current);
    *iatSlot_ = reinterpret_cast<uintptr_t>(&D3D9FrameHook::HookDirect3DCreate9);
    DWORD tmp = 0;
    VirtualProtect(iatSlot_, sizeof(void*), oldProtect, &tmp);
    FlushInstructionCache(GetCurrentProcess(), iatSlot_, sizeof(void*));
    iatHooked_.store(true);
    return true;
}

void D3D9FrameHook::PatchVTableSlot(void** vtable, int slot, void* replacement, void** original)
{
    DWORD oldProtect = 0;
    if (!VirtualProtect(&vtable[slot], sizeof(void*), PAGE_EXECUTE_READWRITE, &oldProtect)) return;
    if (original) *original = vtable[slot];
    vtable[slot] = replacement;
    DWORD tmp = 0;
    VirtualProtect(&vtable[slot], sizeof(void*), oldProtect, &tmp);
    FlushInstructionCache(GetCurrentProcess(), &vtable[slot], sizeof(void*));
}

void* WINAPI D3D9FrameHook::HookDirect3DCreate9(UINT sdkVersion)
{
    if (!originalCreate9_) return nullptr;
    void* d3d = originalCreate9_(sdkVersion);
    if (d3d && instance_ && !create9VTablePatched_) {
        void** vtable = *reinterpret_cast<void***>(d3d);
        if (vtable) {
            PatchVTableSlot(vtable, common::D3D9HookOffsets::CreateDeviceVTableSlot,
                            reinterpret_cast<void*>(&D3D9FrameHook::HookCreateDevice),
                            reinterpret_cast<void**>(&originalCreateDevice_));
            create9VTablePatched_ = true;
        }
    }
    return d3d;
}

HRESULT WINAPI D3D9FrameHook::HookCreateDevice(void* self, UINT adapter, D3DDEVTYPE deviceType,
                                               HWND hwnd, DWORD flags, D3DPRESENT_PARAMETERS* params,
                                               void** device)
{
    if (!originalCreateDevice_) return D3DERR_INVALIDCALL;
    HRESULT hr = originalCreateDevice_(self, adapter, deviceType, hwnd, flags, params, device);
    if (SUCCEEDED(hr) && device && *device && instance_ && !deviceVTablePatched_) {
        void** vtable = *reinterpret_cast<void***>(*device);
        if (vtable) {
            PatchVTableSlot(vtable, common::D3D9HookOffsets::EndSceneVTableSlot,
                            reinterpret_cast<void*>(&D3D9FrameHook::HookEndScene),
                            reinterpret_cast<void**>(&originalEndScene_));
            PatchVTableSlot(vtable, common::D3D9HookOffsets::ResetVTableSlot,
                            reinterpret_cast<void*>(&D3D9FrameHook::HookReset),
                            reinterpret_cast<void**>(&originalReset_));
            deviceVTablePatched_ = true;
            instance_->deviceHooked_.store(true);
            instance_->Log("EndScene and Reset hooked on D3D9 device");
            if (instance_->events_.onDeviceCreated) {
                try {
                    instance_->events_.onDeviceCreated(*device, hwnd);
                } catch (...) {
                    instance_->Log("exception in device-created callback");
                }
            }
        }
    }
    return hr;
}

HRESULT WINAPI D3D9FrameHook::HookEndScene(void* self)
{
    if (instance_ && instance_->events_.onFrame) {
        try {
            instance_->events_.onFrame();
        } catch (...) {
            if (instance_) instance_->Log("exception in frame callback");
        }
    }
    if (instance_ && instance_->events_.onAfterFrame) {
        try {
            instance_->events_.onAfterFrame(self);
        } catch (...) {
            if (instance_) instance_->Log("exception in after-frame callback");
        }
    }
    if (originalEndScene_) return originalEndScene_(self);
    return D3DERR_INVALIDCALL;
}

HRESULT WINAPI D3D9FrameHook::HookReset(void* self, D3DPRESENT_PARAMETERS* params)
{
    if (instance_ && instance_->events_.onDevicePreReset) {
        try {
            instance_->events_.onDevicePreReset();
        } catch (...) {
            if (instance_) instance_->Log("exception in pre-reset callback");
        }
    }
    HRESULT hr = originalReset_ ? originalReset_(self, params) : D3DERR_INVALIDCALL;
    if (SUCCEEDED(hr) && instance_ && instance_->events_.onDevicePostReset) {
        try {
            instance_->events_.onDevicePostReset();
        } catch (...) {
            if (instance_) instance_->Log("exception in post-reset callback");
        }
    }
    return hr;
}

} // namespace moonloader
