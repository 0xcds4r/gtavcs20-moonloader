#include "GameActions.hpp"

#include "GameMemory.hpp"
#include "GameEvents.hpp"
#include "core/SafePatch.hpp"
#include "common.h"

#include "vcsmemory.h"
#include "MinHook.h"

namespace moonloader {

namespace {

using CheckSlotFn = bool (__fastcall*)(int slot);
using DoSettingsFn = void (__fastcall*)(void* menuManager);
using FrontendIdleFn = void (__fastcall*)(void* param);
using SaveSlotFn = uint8_t (__fastcall*)(void* result, int slot);

GameActions* g_activeActions = nullptr;

bool ReadU8(uintptr_t address, uint8_t& value)
{
    if (!address || !vcs_memory_readable(address, 1)) return false;
    value = *reinterpret_cast<volatile uint8_t*>(address);
    return true;
}

bool WriteU8(uintptr_t address, uint8_t value)
{
    if (!address || !vcs_memory_readable(address, 1)) return false;
    *reinterpret_cast<volatile uint8_t*>(address) = value;
    return true;
}

} // namespace

GameActions::GameActions(GameMemory& game, GameEvents* events) : game_(game), events_(events) {}

GameActions::~GameActions()
{
    Shutdown();
}

bool GameActions::Initialize(uintptr_t base)
{
    base_ = base;
    pendingSlot_.store(-1, std::memory_order_relaxed);
    loadStatus_.store(static_cast<int>(LoadStatus::Idle), std::memory_order_relaxed);
    pendingSaveSlot_.store(-1, std::memory_order_relaxed);
    saveStatus_.store(static_cast<int>(SaveStatus::Idle), std::memory_order_relaxed);
    g_activeActions = this;
    if (!base_) return false;
    if (!hookInstalled_) {
        MH_STATUS status = MH_Initialize();
        if (status != MH_OK && status != MH_ERROR_ALREADY_INITIALIZED) return false;
        void* frontend = reinterpret_cast<void*>(base_ + common::GameOffsets::FrontendIdleRva);
        void* gameIdle = reinterpret_cast<void*>(base_ + common::GameOffsets::GameIdleRva);
        MH_STATUS s1 = MH_CreateHook(frontend, reinterpret_cast<void*>(&GameActions::FrontendIdleDetour),
                                     &originalFrontendIdle_);
        MH_STATUS s2 = MH_CreateHook(gameIdle, reinterpret_cast<void*>(&GameActions::GameIdleDetour),
                                     &originalGameIdle_);
        bool ok1 = s1 == MH_OK && MH_EnableHook(frontend) == MH_OK;
        bool ok2 = s2 == MH_OK && MH_EnableHook(gameIdle) == MH_OK;
        hookInstalled_ = ok1 && ok2;
    }
    return hookInstalled_;
}

void GameActions::Shutdown()
{
    if (hookInstalled_ && base_) {
        void* frontend = reinterpret_cast<void*>(base_ + common::GameOffsets::FrontendIdleRva);
        void* gameIdle = reinterpret_cast<void*>(base_ + common::GameOffsets::GameIdleRva);
        MH_DisableHook(frontend);
        MH_RemoveHook(frontend);
        MH_DisableHook(gameIdle);
        MH_RemoveHook(gameIdle);
        hookInstalled_ = false;
    }
    originalFrontendIdle_ = nullptr;
    originalGameIdle_ = nullptr;
    if (g_activeActions == this) g_activeActions = nullptr;
}

void __fastcall GameActions::FrontendIdleDetour(void* param)
{
    if (g_activeActions) g_activeActions->Tick();
    auto original = reinterpret_cast<FrontendIdleFn>(g_activeActions ? g_activeActions->originalFrontendIdle_ : nullptr);
    if (original) original(param);
}

void __fastcall GameActions::GameIdleDetour(void* param)
{
    if (g_activeActions) g_activeActions->Tick();
    auto original = reinterpret_cast<FrontendIdleFn>(g_activeActions ? g_activeActions->originalGameIdle_ : nullptr);
    if (original) original(param);
}

bool GameActions::RequestLoadSave(int slot)
{
    if (!base_ || slot < 0 || slot > 7) return false;
    int expected = -1;
    if (!pendingSlot_.compare_exchange_strong(expected, slot, std::memory_order_acq_rel))
        return false;
    loadStatus_.store(static_cast<int>(LoadStatus::Pending), std::memory_order_release);
    if (events_) events_->NotifyLoadQueued();
    return true;
}

bool GameActions::RequestSaveGame(int slot)
{
    if (!base_ || slot < 0 || slot > 7) return false;
    int expected = -1;
    if (!pendingSaveSlot_.compare_exchange_strong(expected, slot, std::memory_order_acq_rel))
        return false;
    saveStatus_.store(static_cast<int>(SaveStatus::Pending), std::memory_order_release);
    return true;
}

void GameActions::CancelSaveGame()
{
    int slot = pendingSaveSlot_.exchange(-1, std::memory_order_acq_rel);
    if (slot >= 0) saveStatus_.store(static_cast<int>(SaveStatus::Idle), std::memory_order_release);
}

GameActions::SaveStatus GameActions::GetSaveStatus() const
{
    return static_cast<SaveStatus>(saveStatus_.load(std::memory_order_acquire));
}

const char* GameActions::SaveStatusName(SaveStatus status)
{
    switch (status) {
    case SaveStatus::Idle: return "idle";
    case SaveStatus::Pending: return "pending";
    case SaveStatus::Saved: return "saved";
    case SaveStatus::Failed: return "failed";
    }
    return "unknown";
}

void GameActions::NotifyLoadCompleted()
{
    if (loadStatus_.exchange(static_cast<int>(LoadStatus::Idle), std::memory_order_acq_rel) ==
        static_cast<int>(LoadStatus::Scheduled)) {
        // Completed load returns to idle; scripts get onLoadGame separately.
    }
}

void GameActions::CancelLoadSave()
{
    int slot = pendingSlot_.exchange(-1, std::memory_order_acq_rel);
    if (slot >= 0) {
        loadStatus_.store(static_cast<int>(LoadStatus::Idle), std::memory_order_release);
        if (events_) events_->NotifyLoadFailed();
    }
}

GameActions::LoadStatus GameActions::GetLoadStatus() const
{
    return static_cast<LoadStatus>(loadStatus_.load(std::memory_order_acquire));
}

const char* GameActions::StatusName(LoadStatus status)
{
    switch (status) {
    case LoadStatus::Idle: return "idle";
    case LoadStatus::Pending: return "pending";
    case LoadStatus::Scheduled: return "scheduled";
    case LoadStatus::NoValidSave: return "no_valid_save";
    case LoadStatus::Failed: return "failed";
    }
    return "unknown";
}

void GameActions::Tick()
{
    if (!base_) return;

    const int saveSlot = pendingSaveSlot_.load(std::memory_order_acquire);
    if (saveSlot >= 0 &&
        game_.GameState() == static_cast<int32_t>(common::GameState::PlayingGame) &&
        game_.IsGameLoaded()) {
        SaveSlotFn saveSlotFn = reinterpret_cast<SaveSlotFn>(base_ + common::GameOffsets::SaveSlotRva);
        int code = -1;
        bool safe = SafePatch::Run([&]() {
            code = static_cast<int>(saveSlotFn(
                reinterpret_cast<void*>(base_ + common::GameOffsets::SaveResultFlag), saveSlot));
        });
        int status = 0;
        uintptr_t statusAddress = base_ + common::GameOffsets::SaveResultFlag;
        if (vcs_memory_readable(statusAddress, sizeof(int32_t)))
            status = *reinterpret_cast<volatile int32_t*>(statusAddress);
        pendingSaveSlot_.store(-1, std::memory_order_release);
        bool success = safe && status == 0;
        saveStatus_.store(static_cast<int>(success ? SaveStatus::Saved : SaveStatus::Failed),
                          std::memory_order_release);
        return;
    }

    const int slot = pendingSlot_.load(std::memory_order_acquire);
    if (slot < 0) return;

    // Execute only from the real frontend menu, never during startup/loading.
    if (game_.GameState() != static_cast<int32_t>(common::GameState::Frontend)) return;
    uint8_t menuActive = 0;
    if (!ReadU8(base_ + common::GameOffsets::MenuActive, menuActive) || !menuActive) return;

    CheckSlotFn checkSlot = reinterpret_cast<CheckSlotFn>(base_ + common::GameOffsets::CheckSlotRva);
    bool valid = false;
    bool safe = SafePatch::Run([&]() { valid = checkSlot(slot); });
    if (!safe) {
        pendingSlot_.store(-1, std::memory_order_release);
        loadStatus_.store(static_cast<int>(LoadStatus::Failed), std::memory_order_release);
        if (events_) events_->NotifyLoadFailed();
        SafePatch::Report("GameActions::CheckSlot");
        return;
    }
    if (!valid) {
        pendingSlot_.store(-1, std::memory_order_release);
        loadStatus_.store(static_cast<int>(LoadStatus::NoValidSave), std::memory_order_release);
        if (events_) events_->NotifyLoadFailed();
        return;
    }

    DoSettingsFn doSettings = reinterpret_cast<DoSettingsFn>(base_ + common::GameOffsets::DoSettingsRva);
    void* manager = reinterpret_cast<void*>(base_ + common::GameOffsets::FrontEndManager);
    bool settingsOk = SafePatch::Run([&]() { doSettings(manager); });
    if (!settingsOk) {
        pendingSlot_.store(-1, std::memory_order_release);
        loadStatus_.store(static_cast<int>(LoadStatus::Failed), std::memory_order_release);
        if (events_) events_->NotifyLoadFailed();
        return;
    }

    bool restarted = WriteU8(base_ + common::GameOffsets::WantToRestart, 1);
    bool wrote = restarted && WriteU8(base_ + common::GameOffsets::WantToLoad, 1);
    pendingSlot_.store(-1, std::memory_order_release);
    loadStatus_.store(static_cast<int>(wrote ? LoadStatus::Scheduled : LoadStatus::Failed),
                      std::memory_order_release);
    if (!wrote && events_) events_->NotifyLoadFailed();
}

} // namespace moonloader
