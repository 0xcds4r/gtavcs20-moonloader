#include "GameEvents.hpp"

#include "GameMemory.hpp"
#include "core/SafePatch.hpp"
#include "common.h"

#include "MinHook.h"

namespace moonloader {

namespace {

using GenericLoadFn = bool (__fastcall*)();
using SaveSlotFn = bool (__fastcall*)(void* result, int slot);

GameEvents* g_activeEvents = nullptr;

} // namespace

GameEvents::GameEvents(GameMemory& game) : game_(game) {}

GameEvents::~GameEvents()
{
    Shutdown();
}

bool GameEvents::Initialize(uintptr_t base)
{
    base_ = base;
    previousLoaded_ = game_.IsGameLoaded();
    pendingLoad_.store(0, std::memory_order_relaxed);
    pendingSaveSlot_.store(-1, std::memory_order_relaxed);
    g_activeEvents = this;
    if (!base_) return false;

    if (!hooksInstalled_) {
        MH_STATUS status = MH_Initialize();
        if (status != MH_OK && status != MH_ERROR_ALREADY_INITIALIZED) return false;
        void* genericLoad = reinterpret_cast<void*>(base_ + common::GameOffsets::GenericLoadRva);
        void* saveSlot = reinterpret_cast<void*>(base_ + common::GameOffsets::SaveSlotRva);
        MH_STATUS s1 = MH_CreateHook(genericLoad, reinterpret_cast<void*>(&GameEvents::GenericLoadDetour),
                                     &originalGenericLoad_);
        MH_STATUS s2 = MH_CreateHook(saveSlot, reinterpret_cast<void*>(&GameEvents::SaveSlotDetour),
                                     &originalSaveSlot_);
        bool ok1 = s1 == MH_OK && MH_EnableHook(genericLoad) == MH_OK;
        bool ok2 = s2 == MH_OK && MH_EnableHook(saveSlot) == MH_OK;
        hooksInstalled_ = ok1 && ok2;
    }
    return hooksInstalled_;
}

void GameEvents::Shutdown()
{
    if (hooksInstalled_ && base_) {
        void* genericLoad = reinterpret_cast<void*>(base_ + common::GameOffsets::GenericLoadRva);
        void* saveSlot = reinterpret_cast<void*>(base_ + common::GameOffsets::SaveSlotRva);
        MH_DisableHook(genericLoad);
        MH_RemoveHook(genericLoad);
        MH_DisableHook(saveSlot);
        MH_RemoveHook(saveSlot);
        hooksInstalled_ = false;
    }
    originalGenericLoad_ = nullptr;
    originalSaveSlot_ = nullptr;
    if (g_activeEvents == this) g_activeEvents = nullptr;
}

bool __fastcall GameEvents::GenericLoadDetour()
{
    auto original = reinterpret_cast<GenericLoadFn>(g_activeEvents ? g_activeEvents->originalGenericLoad_ : nullptr);
    if (!original) return false;
    bool result = false;
    bool safe = SafePatch::Run([&]() { result = original(); });
    if (!safe) {
        SafePatch::Report("GameEvents::GenericLoad");
        return false;
    }
    if (result && g_activeEvents) {
        g_activeEvents->pendingLoad_.fetch_add(1, std::memory_order_release);
    }
    return result;
}

bool __fastcall GameEvents::SaveSlotDetour(void* result, int slot)
{
    auto original = reinterpret_cast<SaveSlotFn>(g_activeEvents ? g_activeEvents->originalSaveSlot_ : nullptr);
    if (!original) return false;
    bool saved = false;
    bool safe = SafePatch::Run([&]() { saved = original(result, slot); });
    if (!safe) {
        SafePatch::Report("GameEvents::SaveSlot");
        return false;
    }
    if (saved && g_activeEvents) {
        g_activeEvents->pendingSaveSlot_.store(slot, std::memory_order_release);
    }
    return saved;
}

GameEvents::Event GameEvents::Poll()
{
    Event event;
    int saveSlot = pendingSaveSlot_.exchange(-1, std::memory_order_acq_rel);
    if (saveSlot >= 0) {
        event.type = Type::SaveGame;
        event.slot = saveSlot;
        return event;
    }

    bool loaded = game_.IsGameLoaded();
    if (loaded && !previousLoaded_) {
        int loads = pendingLoad_.exchange(0, std::memory_order_acq_rel);
        event.type = loads > 0 ? Type::LoadGame : Type::StartNewGame;
    }
    previousLoaded_ = loaded;
    return event;
}

} // namespace moonloader
