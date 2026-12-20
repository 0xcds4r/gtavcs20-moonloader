#pragma once

#include <cstdint>
#include <vector>

#include "VcsStructures.hpp"

namespace moonloader {

class GameMemory {
public:
    bool Resolve(uintptr_t base);
    uintptr_t Base() const { return base_; }

    bool IsPlayerAvailable() const;
    bool IsGamePlaying() const;
    bool IsGameLoaded() const;
    bool IsMenuActive() const;
    int32_t GameState() const;
    bool SkipIntro() const;
    uintptr_t GetPlayerPed() const;
    bool GetPlayerHandle(uint32_t& handle) const;
    bool GetCharPointer(uint32_t handle, uintptr_t& out) const;
    bool GetVehiclePointer(uint32_t handle, uintptr_t& out) const;
    bool GetPedHealth(uint32_t handle, float& health) const;
    bool GetVehicleHealth(uint32_t handle, float& health) const;
    bool GetPlayerPosition(float& x, float& y, float& z) const;
    bool SetPlayerPosition(float x, float y, float z) const;
    void GetPeds(std::vector<uint32_t>& out, size_t limit) const;
    void GetNearbyPeds(float x, float y, float z, float radius,
                       std::vector<uint32_t>& out, size_t limit) const;
    void GetVehicles(std::vector<uint32_t>& out, size_t limit) const;
    void GetNearbyVehicles(float x, float y, float z, float radius,
                           std::vector<uint32_t>& out, size_t limit) const;
    void GetObjects(std::vector<uint32_t>& out, size_t limit) const;
    void GetNearbyObjects(float x, float y, float z, float radius,
                          std::vector<uint32_t>& out, size_t limit) const;

private:
    uint8_t* ResolvePositionObject() const;
    bool ReadEntityPosition(uintptr_t entity, float& x, float& y, float& z) const;
    bool ReadDirectPosition(uintptr_t entity, float& x, float& y, float& z) const;
    const vcs::CPool* ReadPool(uintptr_t slotAddress) const;
    const vcs::CPools* Pools() const;
    template <typename Callback>
    void ForEachPoolEntity(const vcs::CPool* pool, uint32_t stride, Callback&& callback) const;
    using GetPlayerPedFn = void* (__fastcall*)();
    GetPlayerPedFn getPlayerPed_ = nullptr;
    uintptr_t base_ = 0;
    uintptr_t poolManagerAddr_ = 0;
};

} // namespace moonloader
