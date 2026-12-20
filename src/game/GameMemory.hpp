#pragma once

#include <cstdint>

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
    bool GetPlayerPosition(float& x, float& y, float& z) const;
    bool SetPlayerPosition(float x, float y, float z) const;

private:
    uint8_t* ResolvePositionObject() const;
    using GetPlayerPedFn = void* (__fastcall*)();
    GetPlayerPedFn getPlayerPed_ = nullptr;
    uintptr_t base_ = 0;
    uintptr_t poolManagerAddr_ = 0;
};

} // namespace moonloader
