#include "GameMemory.hpp"

#include "vcsmemory.h"
#include "common.h"

#include <algorithm>
#include <utility>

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

namespace {

bool ReadByte(uintptr_t address, uint8_t& out)
{
    if (!address || !vcs_memory_readable(address, 1)) return false;
    out = *reinterpret_cast<volatile uint8_t*>(address);
    return true;
}

bool WriteByte(uintptr_t address, uint8_t value)
{
    if (!address || !vcs_memory_readable(address, 1)) return false;
    *reinterpret_cast<volatile uint8_t*>(address) = value;
    return true;
}

} // namespace

int32_t GameMemory::GameState() const
{
    const uintptr_t address = base_ + common::GameOffsets::GameState;
    if (!base_ || !vcs_memory_readable(address, sizeof(int32_t))) return -1;
    return *reinterpret_cast<volatile int32_t*>(address);
}

bool GameMemory::IsMenuActive() const
{
    uint8_t value = 0;
    if (!base_ || !ReadByte(base_ + common::GameOffsets::MenuActive, value)) return false;
    return value != 0;
}

bool GameMemory::IsGamePlaying() const
{
    return GameState() == static_cast<int32_t>(common::GameState::PlayingGame) && IsPlayerAvailable();
}

bool GameMemory::IsGameLoaded() const
{
    if (GameState() != static_cast<int32_t>(common::GameState::PlayingGame)) return false;
    uint8_t notLoaded = 0;
    if (base_ && ReadByte(base_ + common::GameOffsets::GameNotLoaded, notLoaded) && notLoaded) return false;
    return IsPlayerAvailable();
}

bool GameMemory::SkipIntro() const
{
    if (!base_) return false;
    bool ok = WriteByte(base_ + common::GameOffsets::NoMovies, 1);
    const uintptr_t skipAddress = base_ + common::GameOffsets::MovieSkipFlag;
    if (vcs_memory_readable(skipAddress, sizeof(int32_t)) &&
        *reinterpret_cast<volatile int32_t*>(skipAddress) == 0) {
        *reinterpret_cast<volatile int32_t*>(skipAddress) = 1;
    }
    return ok;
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
    if (diff % common::PoolOffsets::PedStride != 0) return false;
    uintptr_t index = diff / common::PoolOffsets::PedStride;
    if (index > common::PlayerMemoryOffsets::MaxPoolIndex ||
        !vcs_memory_readable(flags + index, 1)) return false;
    uint8_t flag = *reinterpret_cast<volatile uint8_t*>(flags + index);
    if ((flag & 1) == 0) return false;
    uint8_t type = flag & 0x7F;
    if (!type) type = 1;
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
    uint8_t actual = *reinterpret_cast<volatile uint8_t*>(flags + index) & 0x7F;
    if (!actual || actual != type) return false;
    uintptr_t ptr = poolBase + static_cast<uintptr_t>(index) * common::PoolOffsets::PedStride;
    if (!vcs_memory_readable(ptr, 0x40)) return false;
    out = ptr;
    return true;
}

bool GameMemory::GetVehiclePointer(uint32_t handle, uintptr_t& out) const
{
    out = 0;
    if (!handle || !base_ || !vcs_memory_readable(base_ + common::PoolOffsets::VehicleManagerRva, 8)) return false;
    uintptr_t manager = vcs_read_u64(base_ + common::PoolOffsets::VehicleManagerRva);
    if (!manager || !vcs_memory_readable(manager, 0x18)) return false;
    uintptr_t poolBase = vcs_read_u64(manager + common::PlayerMemoryOffsets::PoolBaseOffset);
    uintptr_t flags = vcs_read_u64(manager + common::PlayerMemoryOffsets::PoolFlagsOffset);
    if (!poolBase || !flags) return false;
    uint32_t index = handle >> 8;
    uint32_t type = handle & 0xFF;
    uint32_t size = *reinterpret_cast<volatile uint32_t*>(manager + common::PoolOffsets::ManagerSizeOffset);
    if (!size || size > common::PoolOffsets::MaxPoolSize || index >= size) return false;
    if (!vcs_memory_readable(flags + index, 1)) return false;
    uint8_t flag = *reinterpret_cast<volatile uint8_t*>(flags + index);
    if ((flag & 1) == 0) return false;
    uint32_t actual = flag & 0x7F;
    if (!actual || actual != type) return false;
    uintptr_t ptr = poolBase + static_cast<uintptr_t>(index) * common::PoolOffsets::VehicleStride;
    if (!vcs_memory_readable(ptr, 0x40)) return false;
    out = ptr;
    return true;
}

bool GameMemory::GetPedHealth(uint32_t handle, float& health) const
{
    uintptr_t ped = 0;
    if (!GetCharPointer(handle, ped)) return false;
    uintptr_t address = ped + common::PlayerMemoryOffsets::PedHealth;
    if (!vcs_memory_readable(address, sizeof(float))) return false;
    health = *reinterpret_cast<volatile float*>(address);
    return true;
}

bool GameMemory::GetVehicleHealth(uint32_t handle, float& health) const
{
    uintptr_t vehicle = 0;
    if (!GetVehiclePointer(handle, vehicle)) return false;
    uintptr_t address = vehicle + common::PlayerMemoryOffsets::VehicleHealth;
    if (!vcs_memory_readable(address, sizeof(float))) return false;
    health = *reinterpret_cast<volatile float*>(address);
    return true;
}

uint8_t* GameMemory::ResolvePositionObject() const
{
    if (!getPlayerPed_) return nullptr;
    uint8_t* ped = static_cast<uint8_t*>(getPlayerPed_());
    if (!ped) return nullptr;
    const uintptr_t pedAddress = reinterpret_cast<uintptr_t>(ped);
    if (!vcs_memory_readable(pedAddress + common::PlayerMemoryOffsets::PedInVehicleFlag, 1)) return nullptr;
    uint8_t* obj = ped;
    if (*reinterpret_cast<volatile uint8_t*>(ped + common::PlayerMemoryOffsets::PedInVehicleFlag) != 0) {
        if (!vcs_memory_readable(pedAddress + common::PlayerMemoryOffsets::PedVehiclePointer, sizeof(uintptr_t)))
            return nullptr;
        obj = *reinterpret_cast<uint8_t* volatile*>(ped + common::PlayerMemoryOffsets::PedVehiclePointer);
        if (!obj) return nullptr;
    }
    const uintptr_t positionAddress = reinterpret_cast<uintptr_t>(obj) + common::PlayerMemoryOffsets::PositionX;
    const size_t positionSize = (common::PlayerMemoryOffsets::PositionZ -
                                 common::PlayerMemoryOffsets::PositionX) + sizeof(float);
    if (!vcs_memory_readable(positionAddress, positionSize)) return nullptr;
    return obj;
}

bool GameMemory::ReadEntityPosition(uintptr_t entity, float& x, float& y, float& z) const
{
    if (!entity || !vcs_memory_readable(entity + common::PlayerMemoryOffsets::PedInVehicleFlag, 1)) return false;
    uintptr_t obj = entity;
    if (*reinterpret_cast<volatile uint8_t*>(entity + common::PlayerMemoryOffsets::PedInVehicleFlag) != 0) {
        if (!vcs_memory_readable(entity + common::PlayerMemoryOffsets::PedVehiclePointer, sizeof(uintptr_t)))
            return false;
        obj = *reinterpret_cast<uintptr_t volatile*>(entity + common::PlayerMemoryOffsets::PedVehiclePointer);
        if (!obj) return false;
    }
    return ReadDirectPosition(obj, x, y, z);
}

bool GameMemory::ReadDirectPosition(uintptr_t entity, float& x, float& y, float& z) const
{
    uintptr_t position = entity + common::PlayerMemoryOffsets::PositionX;
    size_t size = (common::PlayerMemoryOffsets::PositionZ - common::PlayerMemoryOffsets::PositionX) + sizeof(float);
    if (!entity || !vcs_memory_readable(position, size)) return false;
    x = *reinterpret_cast<volatile float*>(entity + common::PlayerMemoryOffsets::PositionX);
    y = *reinterpret_cast<volatile float*>(entity + common::PlayerMemoryOffsets::PositionY);
    z = *reinterpret_cast<volatile float*>(entity + common::PlayerMemoryOffsets::PositionZ);
    return true;
}

template <typename Callback>
void GameMemory::ForEachPoolEntity(uintptr_t managerAddress, uint32_t stride, Callback&& callback) const
{
    if (!managerAddress || !vcs_memory_readable(managerAddress, sizeof(uintptr_t))) return;
    uintptr_t manager = vcs_read_u64(managerAddress);
    if (!manager || !vcs_memory_readable(manager, 0x18)) return;
    uintptr_t poolBase = vcs_read_u64(manager + common::PlayerMemoryOffsets::PoolBaseOffset);
    uintptr_t flags = vcs_read_u64(manager + common::PlayerMemoryOffsets::PoolFlagsOffset);
    if (!poolBase || !flags || !vcs_memory_readable(manager + common::PoolOffsets::ManagerSizeOffset, 4)) return;
    uint32_t size = *reinterpret_cast<volatile uint32_t*>(manager + common::PoolOffsets::ManagerSizeOffset);
    if (!size || size > common::PoolOffsets::MaxPoolSize) return;
    if (!vcs_memory_readable(flags, size)) return;
    const uint8_t* flagBytes = reinterpret_cast<const uint8_t*>(flags);
    for (uint32_t index = 0; index < size; ++index) {
        uint8_t flag = flagBytes[index];
        if ((flag & 1) == 0) continue;
        uint8_t type = flag & 0x7F;
        if (!type) type = 1;
        uintptr_t entity = poolBase + static_cast<uintptr_t>(index) * stride;
        if (!vcs_memory_readable(entity + common::PlayerMemoryOffsets::PositionX, 0x10)) continue;
        uint32_t handle = (index << 8) | type;
        if (!callback(handle, entity)) break;
    }
}

void GameMemory::GetPeds(std::vector<uint32_t>& out, size_t limit) const
{
    out.clear();
    if (!limit) limit = 256;
    ForEachPoolEntity(base_ + common::PoolOffsets::PedManagerRva, common::PoolOffsets::PedStride,
                      [&](uint32_t handle, uintptr_t) {
        out.push_back(handle);
        return out.size() < limit;
    });
}

void GameMemory::GetNearbyPeds(float x, float y, float z, float radius,
                               std::vector<uint32_t>& out, size_t limit) const
{
    out.clear();
    if (!limit) limit = 256;
    if (radius < 0.0f) radius = 0.0f;
    const float radiusSquared = radius * radius;
    std::vector<std::pair<float, uint32_t>> found;
    ForEachPoolEntity(base_ + common::PoolOffsets::PedManagerRva, common::PoolOffsets::PedStride,
                      [&](uint32_t handle, uintptr_t ped) {
        float px = 0.0f, py = 0.0f, pz = 0.0f;
        if (!ReadEntityPosition(ped, px, py, pz)) return true;
        float dx = px - x, dy = py - y, dz = pz - z;
        float distance = dx * dx + dy * dy + dz * dz;
        if (distance <= radiusSquared) found.emplace_back(distance, handle);
        return true;
    });
    std::sort(found.begin(), found.end(),
              [](const auto& a, const auto& b) { return a.first < b.first; });
    for (const auto& entry : found) {
        out.push_back(entry.second);
        if (out.size() >= limit) break;
    }
}

void GameMemory::GetVehicles(std::vector<uint32_t>& out, size_t limit) const
{
    out.clear();
    if (!limit) limit = 256;
    ForEachPoolEntity(base_ + common::PoolOffsets::VehicleManagerRva, common::PoolOffsets::VehicleStride,
                      [&](uint32_t handle, uintptr_t) {
        out.push_back(handle);
        return out.size() < limit;
    });
}

void GameMemory::GetNearbyVehicles(float x, float y, float z, float radius,
                                   std::vector<uint32_t>& out, size_t limit) const
{
    out.clear();
    if (!limit) limit = 256;
    if (radius < 0.0f) radius = 0.0f;
    const float radiusSquared = radius * radius;
    std::vector<std::pair<float, uint32_t>> found;
    ForEachPoolEntity(base_ + common::PoolOffsets::VehicleManagerRva, common::PoolOffsets::VehicleStride,
                      [&](uint32_t handle, uintptr_t vehicle) {
        float px = 0.0f, py = 0.0f, pz = 0.0f;
        if (!ReadDirectPosition(vehicle, px, py, pz)) return true;
        float dx = px - x, dy = py - y, dz = pz - z;
        float distance = dx * dx + dy * dy + dz * dz;
        if (distance <= radiusSquared) found.emplace_back(distance, handle);
        return true;
    });
    std::sort(found.begin(), found.end(),
              [](const auto& a, const auto& b) { return a.first < b.first; });
    for (const auto& entry : found) {
        out.push_back(entry.second);
        if (out.size() >= limit) break;
    }
}

void GameMemory::GetObjects(std::vector<uint32_t>& out, size_t limit) const
{
    out.clear();
    if (!limit) limit = 256;
    ForEachPoolEntity(base_ + common::PoolOffsets::ObjectManagerRva, common::PoolOffsets::ObjectStride,
                      [&](uint32_t handle, uintptr_t) {
        out.push_back(handle);
        return out.size() < limit;
    });
}

void GameMemory::GetNearbyObjects(float x, float y, float z, float radius,
                                  std::vector<uint32_t>& out, size_t limit) const
{
    out.clear();
    if (!limit) limit = 256;
    if (radius < 0.0f) radius = 0.0f;
    const float radiusSquared = radius * radius;
    std::vector<std::pair<float, uint32_t>> found;
    ForEachPoolEntity(base_ + common::PoolOffsets::ObjectManagerRva, common::PoolOffsets::ObjectStride,
                      [&](uint32_t handle, uintptr_t object) {
        float px = 0.0f, py = 0.0f, pz = 0.0f;
        if (!ReadDirectPosition(object, px, py, pz)) return true;
        float dx = px - x, dy = py - y, dz = pz - z;
        float distance = dx * dx + dy * dy + dz * dz;
        if (distance <= radiusSquared) found.emplace_back(distance, handle);
        return true;
    });
    std::sort(found.begin(), found.end(),
              [](const auto& a, const auto& b) { return a.first < b.first; });
    for (const auto& entry : found) {
        out.push_back(entry.second);
        if (out.size() >= limit) break;
    }
}

bool GameMemory::GetPlayerPosition(float& x, float& y, float& z) const
{
    uint8_t* obj = ResolvePositionObject();
    if (!obj) return false;
    x = *reinterpret_cast<volatile float*>(obj + common::PlayerMemoryOffsets::PositionX);
    y = *reinterpret_cast<volatile float*>(obj + common::PlayerMemoryOffsets::PositionY);
    z = *reinterpret_cast<volatile float*>(obj + common::PlayerMemoryOffsets::PositionZ);
    return true;
}

bool GameMemory::SetPlayerPosition(float x, float y, float z) const
{
    uint8_t* obj = ResolvePositionObject();
    if (!obj) return false;
    *reinterpret_cast<volatile float*>(obj + common::PlayerMemoryOffsets::PositionX) = x;
    *reinterpret_cast<volatile float*>(obj + common::PlayerMemoryOffsets::PositionY) = y;
    *reinterpret_cast<volatile float*>(obj + common::PlayerMemoryOffsets::PositionZ) = z;
    return true;
}

} // namespace moonloader
