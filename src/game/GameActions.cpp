#include "GameActions.hpp"

#include "GameMemory.hpp"
#include "core/SafePatch.hpp"
#include "common.h"

#include "vcsmemory.h"
#include "MinHook.h"

namespace moonloader {

namespace {

using CheckSlotFn = bool (__fastcall*)(int slot);
using DoSettingsFn = void (__fastcall*)(void* menuManager);
using FrontendIdleFn = void (__fastcall*)(void* param);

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

GameActions::GameActions(GameMemory& game) : game_(game) {}

GameActions::~GameActions()
{
    Shutdown();
}

bool GameActions::Initialize(uintptr_t base)
{
    base_ = base;
    pendingSlot_.store(-1, std::memory_order_relaxed);
    loadStatus_.store(static_cast<int>(LoadStatus::Idle), std::memory_order_relaxed);
    g_activeActions = this;
    if (!base_) return false;
    if (!hookInstalled_) {
        MH_STATUS status = MH_Initialize();
        if (status != MH_OK && status != MH_ERROR_ALREADY_INITIALIZED) return false;
        void* target = reinterpret_cast<void*>(base_ + common::GameOffsets::FrontendIdleRva);
        status = MH_CreateHook(target, reinterpret_cast<void*>(&GameActions::FrontendIdleDetour),
                               &originalFrontendIdle_);
        if (status == MH_OK) {
            status = MH_EnableHook(target);
            if (status == MH_OK) hookInstalled_ = true;
        }
    }
    return true;
}

void GameActions::Shutdown()
{
    if (hookInstalled_ && base_) {
        void* target = reinterpret_cast<void*>(base_ + common::GameOffsets::FrontendIdleRva);
        MH_DisableHook(target);
        MH_RemoveHook(target);
        hookInstalled_ = false;
    }
    originalFrontendIdle_ = nullptr;
    if (g_activeActions == this) g_activeActions = nullptr;
}

void __fastcall GameActions::FrontendIdleDetour(void* param)
{
    if (g_activeActions) g_activeActions->Tick();
    auto original = reinterpret_cast<FrontendIdleFn>(g_activeActions ? g_activeActions->originalFrontendIdle_ : nullptr);
    if (original) original(param);
}

bool GameActions::RequestLoadSave(int slot)
{
    if (!base_ || slot < 0 || slot > 31) return false;
    int expected = -1;
    if (!pendingSlot_.compare_exchange_strong(expected, slot, std::memory_order_acq_rel))
        return false;
    loadStatus_.store(static_cast<int>(LoadStatus::Pending), std::memory_order_release);
    return true;
}

void GameActions::CancelLoadSave()
{
    int slot = pendingSlot_.exchange(-1, std::memory_order_acq_rel);
    if (slot >= 0) loadStatus_.store(static_cast<int>(LoadStatus::Idle), std::memory_order_release);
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
        SafePatch::Report("GameActions::CheckSlot");
        return;
    }
    if (!valid) {
        pendingSlot_.store(-1, std::memory_order_release);
        loadStatus_.store(static_cast<int>(LoadStatus::NoValidSave), std::memory_order_release);
        return;
    }

    DoSettingsFn doSettings = reinterpret_cast<DoSettingsFn>(base_ + common::GameOffsets::DoSettingsRva);
    void* manager = reinterpret_cast<void*>(base_ + common::GameOffsets::FrontEndManager);
    bool settingsOk = SafePatch::Run([&]() { doSettings(manager); });
    if (!settingsOk) {
        pendingSlot_.store(-1, std::memory_order_release);
        loadStatus_.store(static_cast<int>(LoadStatus::Failed), std::memory_order_release);
        return;
    }

    WriteU8(base_ + common::GameOffsets::WantToRestart, 1);
    bool wrote = WriteU8(base_ + common::GameOffsets::WantToLoad, 1);
    pendingSlot_.store(-1, std::memory_order_release);
    loadStatus_.store(static_cast<int>(wrote ? LoadStatus::Scheduled : LoadStatus::Failed),
                      std::memory_order_release);
}

} // namespace moonloader
