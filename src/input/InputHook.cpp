#include "InputHook.hpp"

#include <windows.h>

#include "common.h"

#include <atomic>
#include <cstring>

namespace moonloader {

namespace {

using DirectInput8CreateFn = HRESULT (WINAPI*)(HINSTANCE, DWORD, const void*, void**, void*);
using DirectInputCreateDeviceFn = HRESULT (WINAPI*)(void*, const void*, void**, void*);
using DirectInputGetDeviceStateFn = HRESULT (WINAPI*)(void*, DWORD, void*);
using DirectInputGetDeviceDataFn = HRESULT (WINAPI*)(void*, DWORD, void*, DWORD*, DWORD);
using SetCursorPosFn = BOOL (WINAPI*)(int, int);
using ClipCursorFn = BOOL (WINAPI*)(const RECT*);
using ShowCursorFn = int (WINAPI*)(BOOL);
using SetCursorFn = HCURSOR (WINAPI*)(HCURSOR);

std::atomic<bool> g_capture{false};
uintptr_t g_gameBase = 0;

DirectInput8CreateFn g_origDirectInput8Create = nullptr;
DirectInputCreateDeviceFn g_origCreateDevice = nullptr;
DirectInputGetDeviceStateFn g_origGetDeviceState = nullptr;
DirectInputGetDeviceDataFn g_origGetDeviceData = nullptr;

SetCursorPosFn g_origSetCursorPos = nullptr;
ClipCursorFn g_origClipCursor = nullptr;
ShowCursorFn g_origShowCursor = nullptr;
SetCursorFn g_origSetCursor = nullptr;

void* g_diVtables[common::InputHookOffsets::MaxDeviceVTables] = {};
DirectInputGetDeviceStateFn g_diState[common::InputHookOffsets::MaxDeviceVTables] = {};
DirectInputGetDeviceDataFn g_diData[common::InputHookOffsets::MaxDeviceVTables] = {};
int g_diVtableCount = 0;

bool PatchIatSlot(uintptr_t* slot, void* replacement, void** original)
{
    if (!slot) return false;
    DWORD oldProtect = 0;
    if (!VirtualProtect(slot, sizeof(void*), PAGE_EXECUTE_READWRITE, &oldProtect)) return false;
    if (original) *original = reinterpret_cast<void*>(*slot);
    *slot = reinterpret_cast<uintptr_t>(replacement);
    DWORD ignored = 0;
    VirtualProtect(slot, sizeof(void*), oldProtect, &ignored);
    FlushInstructionCache(GetCurrentProcess(), slot, sizeof(void*));
    return true;
}

uintptr_t* FindIatSlot(uintptr_t base, const char* moduleName, const char* functionName)
{
    auto* dos = reinterpret_cast<IMAGE_DOS_HEADER*>(base);
    if (!dos || dos->e_magic != IMAGE_DOS_SIGNATURE) return nullptr;
    auto* nt = reinterpret_cast<IMAGE_NT_HEADERS64*>(base + static_cast<uintptr_t>(dos->e_lfanew));
    if (!nt || nt->Signature != IMAGE_NT_SIGNATURE) return nullptr;
    IMAGE_DATA_DIRECTORY* imp = &nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
    if (!imp->VirtualAddress || !imp->Size) return nullptr;
    auto* desc = reinterpret_cast<IMAGE_IMPORT_DESCRIPTOR*>(base + imp->VirtualAddress);
    for (; desc->Name; ++desc) {
        const char* dll = reinterpret_cast<const char*>(base + desc->Name);
        if (!dll || _stricmp(dll, moduleName) != 0) continue;
        auto* orig = reinterpret_cast<IMAGE_THUNK_DATA64*>(base + desc->OriginalFirstThunk);
        auto* iat = reinterpret_cast<IMAGE_THUNK_DATA64*>(base + desc->FirstThunk);
        if (!orig || !iat) continue;
        for (; orig->u1.AddressOfData; ++orig, ++iat) {
            if (IMAGE_SNAP_BY_ORDINAL64(orig->u1.Ordinal)) continue;
            auto* ibn = reinterpret_cast<IMAGE_IMPORT_BY_NAME*>(base + orig->u1.AddressOfData);
            if (!ibn) continue;
            if (std::strcmp(reinterpret_cast<const char*>(ibn->Name), functionName) == 0) {
                return reinterpret_cast<uintptr_t*>(&iat->u1.Function);
            }
        }
    }
    return nullptr;
}

int FindVTableIndex(void* self)
{
    if (!self) return -1;
    auto** vtable = *reinterpret_cast<void***>(self);
    if (!vtable) return -1;
    for (int i = 0; i < g_diVtableCount; ++i) {
        if (g_diVtables[i] == vtable) return i;
    }
    return -1;
}

HRESULT WINAPI HookGetDeviceState(void* self, DWORD cbData, void* data)
{
    int index = FindVTableIndex(self);
    DirectInputGetDeviceStateFn original = (index >= 0 && g_diState[index])
        ? g_diState[index] : g_origGetDeviceState;
    HRESULT hr = original ? original(self, cbData, data) : E_FAIL;
    if (SUCCEEDED(hr) && g_capture.load() && data && cbData > 0 && cbData <= 1024) {
        std::memset(data, 0, cbData);
    }
    return hr;
}

HRESULT WINAPI HookGetDeviceData(void* self, DWORD cbObjectData, void* data, DWORD* inOut, DWORD flags)
{
    int index = FindVTableIndex(self);
    DirectInputGetDeviceDataFn original = (index >= 0 && g_diData[index])
        ? g_diData[index] : g_origGetDeviceData;
    HRESULT hr = original ? original(self, cbObjectData, data, inOut, flags) : E_FAIL;
    if (SUCCEEDED(hr) && g_capture.load() && inOut) {
        *inOut = 0;
    }
    return hr;
}

void PatchDeviceVTable(void* device)
{
    if (!device) return;
    auto** vtable = *reinterpret_cast<void***>(device);
    if (!vtable) return;
    if (FindVTableIndex(device) >= 0) return;
    if (g_diVtableCount >= common::InputHookOffsets::MaxDeviceVTables) return;
    int index = g_diVtableCount++;
    g_diVtables[index] = vtable;
    PatchIatSlot(reinterpret_cast<uintptr_t*>(&vtable[common::InputHookOffsets::DeviceGetDeviceStateVTableSlot]),
                 reinterpret_cast<void*>(&HookGetDeviceState),
                 reinterpret_cast<void**>(&g_diState[index]));
    PatchIatSlot(reinterpret_cast<uintptr_t*>(&vtable[common::InputHookOffsets::DeviceGetDeviceDataVTableSlot]),
                 reinterpret_cast<void*>(&HookGetDeviceData),
                 reinterpret_cast<void**>(&g_diData[index]));
    if (!g_origGetDeviceState) g_origGetDeviceState = g_diState[index];
    if (!g_origGetDeviceData) g_origGetDeviceData = g_diData[index];
}

HRESULT WINAPI HookCreateDevice(void* self, const void* rguid, void** out, void* unk)
{
    HRESULT hr = g_origCreateDevice ? g_origCreateDevice(self, rguid, out, unk) : E_FAIL;
    if (SUCCEEDED(hr) && out && *out) PatchDeviceVTable(*out);
    return hr;
}

HRESULT WINAPI HookDirectInput8Create(HINSTANCE hinst, DWORD version, const void* riid,
                                      void** out, void* unk)
{
    HRESULT hr = g_origDirectInput8Create
        ? g_origDirectInput8Create(hinst, version, riid, out, unk) : E_FAIL;
    if (SUCCEEDED(hr) && out && *out) {
        auto** vtable = *reinterpret_cast<void***>(*out);
        if (vtable && !g_origCreateDevice) {
            PatchIatSlot(reinterpret_cast<uintptr_t*>(&vtable[common::InputHookOffsets::DInputCreateDeviceVTableSlot]),
                         reinterpret_cast<void*>(&HookCreateDevice),
                         reinterpret_cast<void**>(&g_origCreateDevice));
        }
    }
    return hr;
}

BOOL WINAPI HookSetCursorPos(int x, int y)
{
    if (g_capture.load()) return TRUE;
    return g_origSetCursorPos ? g_origSetCursorPos(x, y) : FALSE;
}

BOOL WINAPI HookClipCursor(const RECT* rect)
{
    if (g_capture.load()) return TRUE;
    return g_origClipCursor ? g_origClipCursor(rect) : FALSE;
}

int WINAPI HookShowCursor(BOOL show)
{
    if (g_capture.load()) return 0;
    return g_origShowCursor ? g_origShowCursor(show) : 0;
}

HCURSOR WINAPI HookSetCursor(HCURSOR cursor)
{
    if (g_capture.load()) return nullptr;
    return g_origSetCursor ? g_origSetCursor(cursor) : nullptr;
}

} // namespace

bool InputHook::Install(uintptr_t gameBase)
{
    g_gameBase = gameBase;
    int hooked = 0;

    if (uintptr_t* slot = FindIatSlot(gameBase, common::InputHookOffsets::DInputModule, common::InputHookOffsets::DInputCreateFunction)) {
        if (PatchIatSlot(slot, reinterpret_cast<void*>(&HookDirectInput8Create),
                         reinterpret_cast<void**>(&g_origDirectInput8Create))) ++hooked;
    }
    if (uintptr_t* slot = FindIatSlot(gameBase, common::InputHookOffsets::User32Module, common::InputHookOffsets::SetCursorPosFunction)) {
        if (PatchIatSlot(slot, reinterpret_cast<void*>(&HookSetCursorPos),
                         reinterpret_cast<void**>(&g_origSetCursorPos))) ++hooked;
    }
    if (uintptr_t* slot = FindIatSlot(gameBase, common::InputHookOffsets::User32Module, common::InputHookOffsets::ClipCursorFunction)) {
        if (PatchIatSlot(slot, reinterpret_cast<void*>(&HookClipCursor),
                         reinterpret_cast<void**>(&g_origClipCursor))) ++hooked;
    }
    if (uintptr_t* slot = FindIatSlot(gameBase, common::InputHookOffsets::User32Module, common::InputHookOffsets::ShowCursorFunction)) {
        if (PatchIatSlot(slot, reinterpret_cast<void*>(&HookShowCursor),
                         reinterpret_cast<void**>(&g_origShowCursor))) ++hooked;
    }
    if (uintptr_t* slot = FindIatSlot(gameBase, common::InputHookOffsets::User32Module, common::InputHookOffsets::SetCursorFunction)) {
        if (PatchIatSlot(slot, reinterpret_cast<void*>(&HookSetCursor),
                         reinterpret_cast<void**>(&g_origSetCursor))) ++hooked;
    }
    return hooked >= common::InputHookOffsets::MinHooksRequired; // at least dinput or user32 hooks installed
}

void InputHook::SetOverlayCapture(bool capture)
{
    bool previous = g_capture.exchange(capture);
    if (previous != capture) OnCaptureChanged(capture);
}

bool InputHook::IsCaptureActive()
{
    return g_capture.load();
}

void InputHook::OnCaptureChanged(bool capture)
{
    if (capture) {
        if (g_origClipCursor) g_origClipCursor(nullptr);
        if (g_origSetCursor) g_origSetCursor(nullptr);
    } else {
        if (g_origClipCursor) g_origClipCursor(nullptr);
        if (g_origSetCursor) g_origSetCursor(LoadCursorA(nullptr, IDC_ARROW));
    }
}

} // namespace moonloader
