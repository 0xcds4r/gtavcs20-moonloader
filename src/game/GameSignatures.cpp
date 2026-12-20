#include "GameSignatures.hpp"

#include "common.h"
#include "vcsmemory.h"

#include <cstdint>

namespace moonloader {

namespace {

bool ResolveRipTarget(uintptr_t base, const char* pattern, uint8_t dispOffset, uint8_t nextOffset,
                      uintptr_t& out)
{
    out = 0;
    uintptr_t match = 0;
    if (!base || !pattern || !vcs_find_pattern_image(base, pattern, &match) || !match) return false;
    int32_t disp = vcs_read_i32(match + dispOffset);
    uintptr_t target = static_cast<uintptr_t>(
        static_cast<intptr_t>(match + nextOffset) + static_cast<intptr_t>(disp));
    if (!target || !vcs_memory_readable(target, 1)) return false;
    out = target;
    return true;
}

bool ResolveFunction(uintptr_t base, const char* pattern, uintptr_t& out)
{
    out = 0;
    uintptr_t match = 0;
    if (!base || !pattern || !vcs_find_pattern_image(base, pattern, &match) || !match) return false;
    out = match;
    return true;
}

} // namespace

bool GameAddresses::ResolveNoMoviesAddress(uintptr_t base, uintptr_t& out)
{
    using namespace common;
    return ResolveRipTarget(base, GameSignatures::NoMovies, GameSignatures::NoMoviesDisp,
                            GameSignatures::NoMoviesNext, out) ||
        ResolveRipTarget(base, GameSignatures::NoMoviesAlt, GameSignatures::NoMoviesDisp,
                         GameSignatures::NoMoviesNext, out);
}

GameAddresses& GameAddresses::Instance()
{
    static GameAddresses addresses;
    return addresses;
}

void GameAddresses::Reset()
{
    gameState = frontEndManager = menuActive = wantToRestart = wantToLoad = 0;
    gameNotLoaded = noMovies = movieSkipFlag = saveResultFlag = 0;
    pedPoolSlot = vehiclePoolSlot = objectPoolSlot = 0;
    checkSlot = doSettings = frontendIdle = genericLoad = saveSlot = genericSave = gameIdle = 0;
    resolved = total = 0;
}

bool GameAddresses::Resolve(uintptr_t base)
{
    Reset();
    if (!base) return false;
    using namespace common;

    auto rip = [&](const char* name, const char* pattern, uint8_t disp, uint8_t next,
                   const char* altPattern, uint8_t altDisp, uint8_t altNext,
                   uintptr_t& field, uintptr_t fallbackRva) {
        ++total;
        if (ResolveRipTarget(base, pattern, disp, next, field) ||
            (altPattern && ResolveRipTarget(base, altPattern, altDisp, altNext, field))) {
            ++resolved;
            return;
        }
        field = base + fallbackRva;
        (void)name;
    };
    auto func = [&](const char* name, const char* pattern, uintptr_t& field, uintptr_t fallbackRva) {
        ++total;
        if (ResolveFunction(base, pattern, field)) {
            ++resolved;
            return;
        }
        field = base + fallbackRva;
        (void)name;
    };

    rip("GameState", GameSignatures::GameState, GameSignatures::GameStateDisp,
        GameSignatures::GameStateNext, GameSignatures::GameStateAlt, GameSignatures::GameStateDisp,
        GameSignatures::GameStateNext, gameState, GameOffsets::GameState);
    rip("FrontEndManager", GameSignatures::FrontEndManager, GameSignatures::FrontEndManagerDisp,
        GameSignatures::FrontEndManagerNext, GameSignatures::FrontEndManagerAlt,
        GameSignatures::FrontEndManagerDisp, GameSignatures::FrontEndManagerNext,
        frontEndManager, GameOffsets::FrontEndManager);
    rip("MenuActive", GameSignatures::MenuActive, GameSignatures::MenuActiveDisp,
        GameSignatures::MenuActiveNext, GameSignatures::MenuActiveAlt, GameSignatures::MenuActiveDisp,
        GameSignatures::MenuActiveNext, menuActive, GameOffsets::MenuActive);
    rip("WantToRestart", GameSignatures::WantToRestart, GameSignatures::WantToRestartDisp,
        GameSignatures::WantToRestartNext, GameSignatures::WantToRestartAlt,
        GameSignatures::WantToRestartDisp, GameSignatures::WantToRestartNext,
        wantToRestart, GameOffsets::WantToRestart);
    rip("WantToLoad", GameSignatures::WantToLoad, GameSignatures::WantToLoadDisp,
        GameSignatures::WantToLoadNext, GameSignatures::WantToLoadAlt, GameSignatures::WantToLoadDisp,
        GameSignatures::WantToLoadNext, wantToLoad, GameOffsets::WantToLoad);
    rip("GameNotLoaded", GameSignatures::GameNotLoaded, GameSignatures::GameNotLoadedDisp,
        GameSignatures::GameNotLoadedNext, GameSignatures::GameNotLoadedAlt,
        GameSignatures::GameNotLoadedDisp, GameSignatures::GameNotLoadedNext,
        gameNotLoaded, GameOffsets::GameNotLoaded);
    rip("NoMovies", GameSignatures::NoMovies, GameSignatures::NoMoviesDisp,
        GameSignatures::NoMoviesNext, GameSignatures::NoMoviesAlt, GameSignatures::NoMoviesDisp,
        GameSignatures::NoMoviesNext, noMovies, GameOffsets::NoMovies);
    rip("MovieSkipFlag", GameSignatures::MovieSkipFlag, GameSignatures::MovieSkipFlagDisp,
        GameSignatures::MovieSkipFlagNext, GameSignatures::MovieSkipFlagAlt,
        GameSignatures::MovieSkipFlagDisp, GameSignatures::MovieSkipFlagNext,
        movieSkipFlag, GameOffsets::MovieSkipFlag);
    rip("SaveResultFlag", GameSignatures::SaveResultFlag, GameSignatures::SaveResultFlagDisp,
        GameSignatures::SaveResultFlagNext, GameSignatures::SaveResultFlagAlt,
        GameSignatures::SaveResultFlagAltDisp, GameSignatures::SaveResultFlagAltNext,
        saveResultFlag, GameOffsets::SaveResultFlag);
    rip("PedPoolSlot", GameSignatures::PedPoolSlot, GameSignatures::PoolSlotDisp,
        GameSignatures::PoolSlotNext, GameSignatures::PedPoolSlotAlt, GameSignatures::PoolSlotDisp,
        GameSignatures::PoolSlotNext, pedPoolSlot, PoolOffsets::PedManagerRva);
    rip("VehiclePoolSlot", GameSignatures::VehiclePoolSlot, GameSignatures::PoolSlotDisp,
        GameSignatures::PoolSlotNext, GameSignatures::VehiclePoolSlotAlt, GameSignatures::PoolSlotDisp,
        GameSignatures::PoolSlotNext, vehiclePoolSlot, PoolOffsets::VehicleManagerRva);
    rip("ObjectPoolSlot", GameSignatures::ObjectPoolSlot, GameSignatures::PoolSlotDisp,
        GameSignatures::PoolSlotNext, GameSignatures::ObjectPoolSlotAlt, GameSignatures::PoolSlotDisp,
        GameSignatures::PoolSlotNext, objectPoolSlot, PoolOffsets::ObjectManagerRva);

    func("CheckSlot", GameSignatures::CheckSlot, checkSlot, GameOffsets::CheckSlotRva);
    func("DoSettings", GameSignatures::DoSettings, doSettings, GameOffsets::DoSettingsRva);
    func("FrontendIdle", GameSignatures::FrontendIdle, frontendIdle, GameOffsets::FrontendIdleRva);
    func("GenericLoad", GameSignatures::GenericLoad, genericLoad, GameOffsets::GenericLoadRva);
    func("SaveSlot", GameSignatures::SaveSlot, saveSlot, GameOffsets::SaveSlotRva);
    func("GenericSave", GameSignatures::GenericSave, genericSave, GameOffsets::GenericSaveRva);
    func("GameIdle", GameSignatures::GameIdle, gameIdle, GameOffsets::GameIdleRva);
    return resolved > 0;
}

} // namespace moonloader
