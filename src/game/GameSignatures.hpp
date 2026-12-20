#pragma once

#include <cstdint>

namespace moonloader {

// Runtime addresses resolved from byte signatures (with legacy RVA fallback).
struct GameAddresses {
    uintptr_t gameState = 0;
    uintptr_t frontEndManager = 0;
    uintptr_t menuActive = 0;
    uintptr_t wantToRestart = 0;
    uintptr_t wantToLoad = 0;
    uintptr_t gameNotLoaded = 0;
    uintptr_t noMovies = 0;
    uintptr_t movieSkipFlag = 0;
    uintptr_t saveResultFlag = 0;
    uintptr_t pedPoolSlot = 0;
    uintptr_t vehiclePoolSlot = 0;
    uintptr_t objectPoolSlot = 0;
    uintptr_t checkSlot = 0;
    uintptr_t doSettings = 0;
    uintptr_t frontendIdle = 0;
    uintptr_t genericLoad = 0;
    uintptr_t saveSlot = 0;
    uintptr_t genericSave = 0;
    uintptr_t gameIdle = 0;
    int resolved = 0;
    int total = 0;

    static GameAddresses& Instance();
    static bool ResolveNoMoviesAddress(uintptr_t base, uintptr_t& out);
    bool Resolve(uintptr_t base);
    void Reset();
};

} // namespace moonloader
