#include "GameMemory.hpp"

#include "vcsmemory.h"
#include "common.h"

namespace moonloader {

bool GameMemory::Resolve(uintptr_t base)
{
    using namespace common;
    base_ = base;

    const char* sigNear = EngineSignatures::PlayerResolveNear;
    uintptr_t nearFn = 0;
    if (!vcs_find_pattern_image(base, sigNear, &nearFn)) return false;
    if (!vcs_check_pattern(nearFn + PlayerMemoryOffsets::CallCheckOffset,
                           EngineSignatures::CallRel32Check)) return false;
    uintptr_t findVehicle = static_cast<uintptr_t>(
        static_cast<intptr_t>(nearFn + PlayerMemoryOffsets::CallNextInstruction) +
        static_cast<intptr_t>(vcs_read_i32(nearFn + PlayerMemoryOffsets::CallDispOffset)));
    uintptr_t fn = vcs_follow_jmp(findVehicle);
    if (!fn || !vcs_check_bytes(fn + PlayerMemoryOffsets::CallCheckOffset,
                                EngineSignatures::CallRel32Byte, 1)) return false;
    uintptr_t getPed = static_cast<uintptr_t>(
        static_cast<intptr_t>(fn + PlayerMemoryOffsets::CallNextInstruction) +
        static_cast<intptr_t>(vcs_read_i32(fn + PlayerMemoryOffsets::CallDispOffset)));
    getPed = vcs_follow_jmp(getPed);
    if (!getPed) return false;
    getPlayerPed_ = reinterpret_cast<GetPlayerPedFn>(getPed);

    uintptr_t handlerCall = 0;
    if (vcs_find_pattern_image(base, EngineSignatures::CharCoordinatesHandler, &handlerCall)) {
        uintptr_t getterThunk = vcs_resolve_rip32(
            handlerCall, PlayerMemoryOffsets::HandlerGetterCallLength,
            PlayerMemoryOffsets::HandlerGetterCallDispOffset);
        uintptr_t getter = vcs_follow_jmp(getterThunk);
        if (getter && vcs_check_bytes(getter + PlayerMemoryOffsets::GetterPoolManagerMovOffset,
                                      EngineSignatures::MovRaxRipCheck, 3)) {
            uintptr_t addr = vcs_resolve_rip32(
                getter + PlayerMemoryOffsets::GetterPoolManagerMovOffset,
                PlayerMemoryOffsets::GetterPoolManagerMovLength,
                PlayerMemoryOffsets::GetterPoolManagerMovDispOffset);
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
    uintptr_t poolBase = vcs_read_u64(manager + common::PlayerMemoryOffsets::PoolBaseOffset);
    uintptr_t flags = vcs_read_u64(manager + common::PlayerMemoryOffsets::PoolFlagsOffset);
    if (!poolBase || !flags || ped < poolBase) return false;
    uintptr_t diff = ped - poolBase;
    if (diff % common::PlayerMemoryOffsets::PoolEntityStride != 0) return false;
    uintptr_t index = diff / common::PlayerMemoryOffsets::PoolEntityStride;
    if (index > common::PlayerMemoryOffsets::MaxPoolIndex ||
        !vcs_memory_readable(flags + index, 1)) return false;
    uint8_t type = *reinterpret_cast<volatile uint8_t*>(flags + index);
    if (!type) return false;
    handle = (static_cast<uint32_t>(index) << 8) | type;
    return true;
}

bool GameMemory::GetCharPointer(uint32_t handle, uintptr_t& out) const
{
    out = 0;
    if (!handle || !poolManagerAddr_ || !vcs_memory_readable(poolManagerAddr_, 8)) return false;
    uintptr_t manager = vcs_read_u64(poolManagerAddr_);
    if (!manager || !vcs_memory_readable(manager, 16)) return false;
    uintptr_t poolBase = vcs_read_u64(manager + common::PlayerMemoryOffsets::PoolBaseOffset);
    uintptr_t flags = vcs_read_u64(manager + common::PlayerMemoryOffsets::PoolFlagsOffset);
    if (!poolBase || !flags) return false;
    uint32_t index = handle >> 8;
    uint32_t type = handle & 0xFF;
    if (index > common::PlayerMemoryOffsets::MaxPoolIndex) return false;
    if (!vcs_memory_readable(flags + index, 1)) return false;
    uint8_t actual = *reinterpret_cast<volatile uint8_t*>(flags + index);
    if (!actual || actual != type) return false;
    uintptr_t ptr = poolBase + static_cast<uintptr_t>(index) * common::PlayerMemoryOffsets::PoolEntityStride;
    if (!vcs_memory_readable(ptr, 0x40)) return false;
    out = ptr;
    return true;
}

bool GameMemory::GetPlayerPosition(float& x, float& y, float& z) const
{
    if (!getPlayerPed_) return false;
    uint8_t* ped = static_cast<uint8_t*>(getPlayerPed_());
    if (!ped) return false;
    uint8_t* obj = ped;
    if (*reinterpret_cast<volatile uint8_t*>(ped + common::PlayerMemoryOffsets::PedInVehicleFlag) != 0) {
        obj = *reinterpret_cast<uint8_t* volatile*>(ped + common::PlayerMemoryOffsets::PedVehiclePointer);
        if (!obj) return false;
    }
    x = *reinterpret_cast<volatile float*>(obj + common::PlayerMemoryOffsets::PositionX);
    y = *reinterpret_cast<volatile float*>(obj + common::PlayerMemoryOffsets::PositionY);
    z = *reinterpret_cast<volatile float*>(obj + common::PlayerMemoryOffsets::PositionZ);
    return true;
}

bool GameMemory::SetPlayerPosition(float x, float y, float z) const
{
    if (!getPlayerPed_) return false;
    uint8_t* ped = static_cast<uint8_t*>(getPlayerPed_());
    if (!ped) return false;
    uint8_t* obj = ped;
    if (*reinterpret_cast<volatile uint8_t*>(ped + common::PlayerMemoryOffsets::PedInVehicleFlag) != 0) {
        obj = *reinterpret_cast<uint8_t* volatile*>(ped + common::PlayerMemoryOffsets::PedVehiclePointer);
        if (!obj) return false;
    }
    *reinterpret_cast<volatile float*>(obj + common::PlayerMemoryOffsets::PositionX) = x;
    *reinterpret_cast<volatile float*>(obj + common::PlayerMemoryOffsets::PositionY) = y;
    *reinterpret_cast<volatile float*>(obj + common::PlayerMemoryOffsets::PositionZ) = z;
    return true;
}

} // namespace moonloader
