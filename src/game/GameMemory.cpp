#include "GameMemory.hpp"

#include "vcsmemory.h"

namespace moonloader {

bool GameMemory::Resolve(uintptr_t base)
{
    static const char* kSigNear =
        "40 55 57 48 81 EC F8 00 00 00 48 8D 6C 24 30 "
        "48 8D 0D ?? ?? ?? ?? E8 ?? ?? ?? ?? E8 ?? ?? ?? ?? 48 85 C0";
    uintptr_t nearFn = 0;
    if (!vcs_find_pattern_image(base, kSigNear, &nearFn)) return false;
    if (!vcs_check_pattern(nearFn + 0x1B, "E8 ?? ?? ?? ??")) return false;
    uintptr_t findVehicle = static_cast<uintptr_t>(
        static_cast<intptr_t>(nearFn + 0x20) + static_cast<intptr_t>(vcs_read_i32(nearFn + 0x1C)));
    uintptr_t fn = vcs_follow_jmp(findVehicle);
    if (!fn || !vcs_check_bytes(fn + 0x1B, "\xE8", 1)) return false;
    uintptr_t getPed = static_cast<uintptr_t>(
        static_cast<intptr_t>(fn + 0x20) + static_cast<intptr_t>(vcs_read_i32(fn + 0x1C)));
    getPed = vcs_follow_jmp(getPed);
    if (!getPed) return false;
    getPlayerPed_ = reinterpret_cast<GetPlayerPedFn>(getPed);

    static const char* kSigCharCoordinatesHandler =
        "E8 ?? ?? ?? ?? 48 8B 8D 70 17 00 00 48 8B 95 68 17 00 00 8B 14 11 48 8B C8 E8 ?? ?? ?? ?? 48 89 85 F8 05 00 00 E8 ?? ?? ?? ?? 48 8D 8D 38 06 00 00 E8 ?? ?? ?? ?? 48 8B 85 F8 05 00 00 0F B6 80 E0 04 00 00 85 C0 74 ?? 48 8B 85 F8 05 00 00 48 8B 80 D8 04 00 00";
    uintptr_t handlerCall = 0;
    if (vcs_find_pattern_image(base, kSigCharCoordinatesHandler, &handlerCall)) {
        uintptr_t getterThunk = vcs_resolve_rip32(handlerCall, 5, 1);
        uintptr_t getter = vcs_follow_jmp(getterThunk);
        if (getter && vcs_check_bytes(getter + 0x1B, "\x48\x8B\x05", 3)) {
            uintptr_t addr = vcs_resolve_rip32(getter + 0x1B, 7, 3);
            if (addr && vcs_memory_readable(addr, 8)) poolManagerAddr_ = addr;
        }
    }
    return true;
}

bool GameMemory::IsPlayerAvailable() const
{
    if (!getPlayerPed_) return false;
    return getPlayerPed_() != nullptr;
}

uintptr_t GameMemory::GetPlayerPed() const
{
    if (!getPlayerPed_) return 0;
    return reinterpret_cast<uintptr_t>(getPlayerPed_());
}

bool GameMemory::GetPlayerHandle(uint32_t& handle) const
{
    handle = 0;
    uintptr_t ped = GetPlayerPed();
    if (!ped || !poolManagerAddr_ || !vcs_memory_readable(poolManagerAddr_, 8)) return false;
    uintptr_t manager = vcs_read_u64(poolManagerAddr_);
    if (!manager || !vcs_memory_readable(manager, 16)) return false;
    uintptr_t poolBase = vcs_read_u64(manager);
    uintptr_t flags = vcs_read_u64(manager + 8);
    if (!poolBase || !flags || ped < poolBase) return false;
    uintptr_t diff = ped - poolBase;
    if (diff % 0x970 != 0) return false;
    uintptr_t index = diff / 0x970;
    if (index > 0xFFFF || !vcs_memory_readable(flags + index, 1)) return false;
    uint8_t type = *reinterpret_cast<volatile uint8_t*>(flags + index);
    if (!type) return false;
    handle = (static_cast<uint32_t>(index) << 8) | type;
    return true;
}

bool GameMemory::GetPlayerPosition(float& x, float& y, float& z) const
{
    if (!getPlayerPed_) return false;
    uint8_t* ped = static_cast<uint8_t*>(getPlayerPed_());
    if (!ped) return false;
    uint8_t* obj = ped;
    if (*reinterpret_cast<volatile uint8_t*>(ped + 0x4E0) != 0) {
        obj = *reinterpret_cast<uint8_t* volatile*>(ped + 0x4D8);
        if (!obj) return false;
    }
    x = *reinterpret_cast<volatile float*>(obj + 0x38);
    y = *reinterpret_cast<volatile float*>(obj + 0x3C);
    z = *reinterpret_cast<volatile float*>(obj + 0x40);
    return true;
}

bool GameMemory::SetPlayerPosition(float x, float y, float z) const
{
    if (!getPlayerPed_) return false;
    uint8_t* ped = static_cast<uint8_t*>(getPlayerPed_());
    if (!ped) return false;
    uint8_t* obj = ped;
    if (*reinterpret_cast<volatile uint8_t*>(ped + 0x4E0) != 0) {
        obj = *reinterpret_cast<uint8_t* volatile*>(ped + 0x4D8);
        if (!obj) return false;
    }
    *reinterpret_cast<volatile float*>(obj + 0x38) = x;
    *reinterpret_cast<volatile float*>(obj + 0x3C) = y;
    *reinterpret_cast<volatile float*>(obj + 0x40) = z;
    return true;
}

} // namespace moonloader
