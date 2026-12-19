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

    static const char* kSigPoolManager =
        "40 55 57 48 81 EC E8 00 00 00 48 8D 6C 24 20 48 8D 0D ?? ?? ?? ?? "
        "E8 ?? ?? ?? ?? 48 8B 05 ?? ?? ?? ?? 48 8D A5";
    uintptr_t hits[32] = {};
    size_t hitCount = vcs_find_pattern_image_all(base, kSigPoolManager, hits, 32);
    for (size_t i = 0; i < hitCount && poolManagerCandidateCount_ < 32; ++i) {
        uintptr_t addr = vcs_resolve_rip32(hits[i] + 0x1B, 7, 3);
        if (addr && vcs_memory_readable(addr, 8)) {
            poolManagerCandidates_[poolManagerCandidateCount_++] = addr;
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
    if (!ped) return false;
    for (int candidate = 0; candidate < poolManagerCandidateCount_; ++candidate) {
        uintptr_t addr = poolManagerCandidates_[candidate];
        if (!addr || !vcs_memory_readable(addr, 8)) continue;
        uintptr_t manager = vcs_read_u64(addr);
        if (!manager || !vcs_memory_readable(manager, 16)) continue;
        uintptr_t poolBase = vcs_read_u64(manager);
        uintptr_t flags = vcs_read_u64(manager + 8);
        if (!poolBase || !flags || ped < poolBase) continue;
        uintptr_t diff = ped - poolBase;
        if (diff % 0x970 != 0) continue;
        uintptr_t index = diff / 0x970;
        if (index > 0xFFFF || !vcs_memory_readable(flags + index, 1)) continue;
        uint8_t type = *reinterpret_cast<volatile uint8_t*>(flags + index);
        if (!type) continue;
        handle = (static_cast<uint32_t>(index) << 8) | type;
        return true;
    }
    return false;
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
