#pragma once

#include <cstdint>

namespace moonloader {

class GameMemory {
public:
    bool Resolve(uintptr_t base);

    bool IsPlayerAvailable() const;
    uintptr_t GetPlayerPed() const;
    bool GetPlayerHandle(uint32_t& handle) const;
    bool GetPlayerPosition(float& x, float& y, float& z) const;
    bool SetPlayerPosition(float x, float y, float z) const;

private:
    using GetPlayerPedFn = void* (__fastcall*)();
    GetPlayerPedFn getPlayerPed_ = nullptr;
    uintptr_t poolManagerCandidates_[32] = {};
    int poolManagerCandidateCount_ = 0;
};

} // namespace moonloader
