#include "GameMemory.hpp"

#include "vcsmemory.h"
#include "common.h"

#include <algorithm>
#include <utility>

namespace moonloader {

static_assert(offsetof(vcs::CPed, health) == common::PlayerMemoryOffsets::PedHealth, "PedHealth mismatch");
static_assert(offsetof(vcs::CVehicle, health) == common::PlayerMemoryOffsets::VehicleHealth, "VehicleHealth mismatch");
static_assert(offsetof(vcs::CPed, vehicle) == common::PlayerMemoryOffsets::PedVehiclePointer, "PedVehiclePointer mismatch");
static_assert(offsetof(vcs::CPed, inVehicle) == common::PlayerMemoryOffsets::PedInVehicleFlag, "PedInVehicleFlag mismatch");
static_assert(sizeof(vcs::CPed) == common::PoolOffsets::PedStride, "PedStride mismatch");
static_assert(sizeof(vcs::CVehicle) == common::PoolOffsets::VehicleStride, "VehicleStride mismatch");
static_assert(sizeof(vcs::CObject) == common::PoolOffsets::ObjectStride, "ObjectStride mismatch");
static_assert(offsetof(vcs::CPools, pedPool) == common::PoolOffsets::PedManagerRva - common::PoolOffsets::PoolsGlobalRva, "Ped pool slot mismatch");
static_assert(offsetof(vcs::CPools, vehiclePool) == common::PoolOffsets::VehicleManagerRva - common::PoolOffsets::PoolsGlobalRva, "Vehicle pool slot mismatch");
static_assert(offsetof(vcs::CPools, objectPool) == common::PoolOffsets::ObjectManagerRva - common::PoolOffsets::PoolsGlobalRva, "Object pool slot mismatch");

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
    const uintptr_t ped = GetPlayerPed();
    if (!ped) return false;
    const vcs::CPool* pool = Pools() ? ReadPool(reinterpret_cast<uintptr_t>(&Pools()->pedPool)) : nullptr;
    if (!pool || !pool->data || !pool->flags) return false;
    const uintptr_t poolBase = reinterpret_cast<uintptr_t>(pool->data);
    if (ped < poolBase) return false;
    uintptr_t diff = ped - poolBase;
    if (diff % sizeof(vcs::CPed) != 0) return false;
    uintptr_t index = diff / sizeof(vcs::CPed);
    if (index > common::PlayerMemoryOffsets::MaxPoolIndex ||
        !vcs_memory_readable(reinterpret_cast<uintptr_t>(pool->flags) + index, 1)) return false;
    uint8_t flag = pool->flags[index];
    if ((flag & 1) == 0) return false;
    uint8_t type = flag & 0x7F;
    if (!type) type = 1;
    handle = (static_cast<uint32_t>(index) << 8) | type;
    return true;
}

const vcs::CPools* GameMemory::Pools() const
{
    if (!base_) return nullptr;
    uintptr_t address = base_ + common::PoolOffsets::PoolsGlobalRva;
    if (!vcs_memory_readable(address, sizeof(vcs::CPools))) return nullptr;
    return reinterpret_cast<const vcs::CPools*>(address);
}

const vcs::CPool* GameMemory::ReadPool(uintptr_t slotAddress) const
{
    if (!slotAddress || !vcs_memory_readable(slotAddress, sizeof(uintptr_t))) return nullptr;
    uintptr_t manager = vcs_read_u64(slotAddress);
    if (!manager || !vcs_memory_readable(manager, offsetof(vcs::CPool, used) + sizeof(uint32_t))) return nullptr;
    return reinterpret_cast<const vcs::CPool*>(manager);
}

bool GameMemory::GetCharPointer(uint32_t handle, uintptr_t& out) const
{
    out = 0;
    if (!handle) return false;
    const vcs::CPools* pools = Pools();
    if (!pools) return false;
    uintptr_t slot = poolManagerAddr_;
    if (!slot) slot = reinterpret_cast<uintptr_t>(&pools->pedPool);
    const vcs::CPool* pool = ReadPool(slot);
    if (!pool) pool = ReadPool(reinterpret_cast<uintptr_t>(&pools->pedPool));
    if (!pool || !pool->data || !pool->flags) return false;
    uint32_t index = handle >> 8;
    uint32_t type = handle & 0xFF;
    if (index > common::PlayerMemoryOffsets::MaxPoolIndex) return false;
    if (!vcs_memory_readable(reinterpret_cast<uintptr_t>(pool->flags) + index, 1)) return false;
    uint8_t actual = pool->flags[index] & 0x7F;
    if (!actual || actual != type) return false;
    uintptr_t ptr = reinterpret_cast<uintptr_t>(pool->data) + static_cast<uintptr_t>(index) * sizeof(vcs::CPed);
    if (!vcs_memory_readable(ptr, sizeof(vcs::CEntity))) return false;
    out = ptr;
    return true;
}

bool GameMemory::GetVehiclePointer(uint32_t handle, uintptr_t& out) const
{
    out = 0;
    if (!handle) return false;
    const vcs::CPools* pools = Pools();
    if (!pools) return false;
    const vcs::CPool* pool = ReadPool(reinterpret_cast<uintptr_t>(&pools->vehiclePool));
    if (!pool || !pool->data || !pool->flags) return false;
    uint32_t index = handle >> 8;
    uint32_t type = handle & 0xFF;
    uint32_t size = pool->size;
    if (!size || size > common::PoolOffsets::MaxPoolSize || index >= size) return false;
    if (!vcs_memory_readable(reinterpret_cast<uintptr_t>(pool->flags) + index, 1)) return false;
    uint8_t flag = pool->flags[index];
    if ((flag & 1) == 0) return false;
    uint32_t actual = flag & 0x7F;
    if (!actual || actual != type) return false;
    uintptr_t ptr = reinterpret_cast<uintptr_t>(pool->data) + static_cast<uintptr_t>(index) * sizeof(vcs::CVehicle);
    if (!vcs_memory_readable(ptr, sizeof(vcs::CEntity))) return false;
    out = ptr;
    return true;
}

bool GameMemory::GetPedHealth(uint32_t handle, float& health) const
{
    uintptr_t pedPtr = 0;
    if (!GetCharPointer(handle, pedPtr)) return false;
    auto* ped = reinterpret_cast<volatile const vcs::CPed*>(pedPtr);
    if (!vcs_memory_readable(pedPtr + offsetof(vcs::CPed, health), sizeof(float))) return false;
    health = ped->health;
    return true;
}

bool GameMemory::GetVehicleHealth(uint32_t handle, float& health) const
{
    uintptr_t vehiclePtr = 0;
    if (!GetVehiclePointer(handle, vehiclePtr)) return false;
    auto* vehicle = reinterpret_cast<volatile const vcs::CVehicle*>(vehiclePtr);
    if (!vcs_memory_readable(vehiclePtr + offsetof(vcs::CVehicle, health), sizeof(float))) return false;
    health = vehicle->health;
    return true;
}

uint8_t* GameMemory::ResolvePositionObject() const
{
    if (!getPlayerPed_) return nullptr;
    uintptr_t pedPtr = reinterpret_cast<uintptr_t>(getPlayerPed_());
    if (!pedPtr || !vcs_memory_readable(pedPtr, sizeof(vcs::CPed))) return nullptr;
    auto* ped = reinterpret_cast<volatile const vcs::CPed*>(pedPtr);
    if (ped->inVehicle != 0) {
        if (!vcs_memory_readable(pedPtr + offsetof(vcs::CPed, vehicle), sizeof(void*))) return nullptr;
        uintptr_t vehiclePtr = reinterpret_cast<uintptr_t>(ped->vehicle);
        if (!vehiclePtr || !vcs_memory_readable(vehiclePtr, sizeof(vcs::CEntity))) return nullptr;
        return reinterpret_cast<uint8_t*>(vehiclePtr);
    }
    return reinterpret_cast<uint8_t*>(pedPtr);
}

bool GameMemory::ReadEntityPosition(uintptr_t entity, float& x, float& y, float& z) const
{
    if (!entity || !vcs_memory_readable(entity, sizeof(vcs::CPed))) return false;
    auto* ped = reinterpret_cast<volatile const vcs::CPed*>(entity);
    if (ped->inVehicle != 0) {
        uintptr_t vehiclePtr = reinterpret_cast<uintptr_t>(ped->vehicle);
        if (!vehiclePtr) return false;
        return ReadDirectPosition(vehiclePtr, x, y, z);
    }
    return ReadDirectPosition(entity, x, y, z);
}

bool GameMemory::ReadDirectPosition(uintptr_t entity, float& x, float& y, float& z) const
{
    if (!entity || !vcs_memory_readable(entity + offsetof(vcs::CEntity, positionX),
                                        sizeof(float) * 3)) return false;
    auto* base = reinterpret_cast<volatile const vcs::CEntity*>(entity);
    x = base->positionX;
    y = base->positionY;
    z = base->positionZ;
    return true;
}

template <typename Callback>
void GameMemory::ForEachPoolEntity(const vcs::CPool* pool, uint32_t stride, Callback&& callback) const
{
    if (!pool || !pool->data || !pool->flags) return;
    uint32_t size = pool->size;
    if (!size || size > common::PoolOffsets::MaxPoolSize) return;
    uintptr_t poolBase = reinterpret_cast<uintptr_t>(pool->data);
    uintptr_t flags = reinterpret_cast<uintptr_t>(pool->flags);
    if (!vcs_memory_readable(flags, size)) return;
    for (uint32_t index = 0; index < size; ++index) {
        uint8_t flag = pool->flags[index];
        if ((flag & 1) == 0) continue;
        uint8_t type = flag & 0x7F;
        if (!type) type = 1;
        uintptr_t entity = poolBase + static_cast<uintptr_t>(index) * stride;
        if (!vcs_memory_readable(entity + offsetof(vcs::CEntity, positionX), sizeof(float) * 3)) continue;
        uint32_t handle = (index << 8) | type;
        if (!callback(handle, entity)) break;
    }
}

void GameMemory::GetPeds(std::vector<uint32_t>& out, size_t limit) const
{
    out.clear();
    if (!limit) limit = 256;
    const vcs::CPools* pools = Pools();
    const vcs::CPool* pool = pools ? ReadPool(reinterpret_cast<uintptr_t>(&pools->pedPool)) : nullptr;
    ForEachPoolEntity(pool, sizeof(vcs::CPed),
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
    const vcs::CPools* pools = Pools();
    const vcs::CPool* pool = pools ? ReadPool(reinterpret_cast<uintptr_t>(&pools->pedPool)) : nullptr;
    ForEachPoolEntity(pool, sizeof(vcs::CPed),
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
    const vcs::CPools* pools = Pools();
    const vcs::CPool* pool = pools ? ReadPool(reinterpret_cast<uintptr_t>(&pools->vehiclePool)) : nullptr;
    ForEachPoolEntity(pool, sizeof(vcs::CVehicle),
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
    const vcs::CPools* pools = Pools();
    const vcs::CPool* pool = pools ? ReadPool(reinterpret_cast<uintptr_t>(&pools->vehiclePool)) : nullptr;
    ForEachPoolEntity(pool, sizeof(vcs::CVehicle),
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
    const vcs::CPools* pools = Pools();
    const vcs::CPool* pool = pools ? ReadPool(reinterpret_cast<uintptr_t>(&pools->objectPool)) : nullptr;
    ForEachPoolEntity(pool, sizeof(vcs::CObject),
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
    const vcs::CPools* pools = Pools();
    const vcs::CPool* pool = pools ? ReadPool(reinterpret_cast<uintptr_t>(&pools->objectPool)) : nullptr;
    ForEachPoolEntity(pool, sizeof(vcs::CObject),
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
    return ReadDirectPosition(reinterpret_cast<uintptr_t>(obj), x, y, z);
}

bool GameMemory::SetPlayerPosition(float x, float y, float z) const
{
    uint8_t* obj = ResolvePositionObject();
    if (!obj) return false;
    uintptr_t address = reinterpret_cast<uintptr_t>(obj);
    if (!vcs_memory_readable(address + offsetof(vcs::CEntity, positionX), sizeof(float) * 3)) return false;
    auto* base = reinterpret_cast<volatile vcs::CEntity*>(address);
    base->positionX = x;
    base->positionY = y;
    base->positionZ = z;
    return true;
}

} // namespace moonloader
