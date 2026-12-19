#pragma once

#include <cstdint>

namespace moonloader {

class GameMemory {
public:
    bool Resolve(uintptr_t base);

    bool IsPlayerAvailable() const;
    bool GetPlayerPosition(float& x, float& y, float& z) const;

private:
    using GetPlayerPedFn = void* (__fastcall*)();
    GetPlayerPedFn getPlayerPed_ = nullptr;
};

} // namespace moonloader
