#include "GameEvents.hpp"

#include "GameMemory.hpp"
#include "core/SafePatch.hpp"
#include "common.h"

#include "MinHook.h"

namespace moonloader {

namespace {

using GenericLoadFn = bool (__fastcall*)();
using SaveSlotFn = uint8_t (__fastcall*)(void* result, int slot);
using GenericSaveFn = bool (__fastcall*)(int handle);

GameEvents* g_activeEvents = nullptr;
thread_local int g_currentSaveSlot = -1;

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
        void* genericSave = reinterpret_cast<void*>(base_ + common::GameOffsets::GenericSaveRva);
        MH_STATUS s1 = MH_CreateHook(genericLoad, reinterpret_cast<void*>(&GameEvents::GenericLoadDetour),
                                     &originalGenericLoad_);
        MH_STATUS s2 = MH_CreateHook(saveSlot, reinterpret_cast<void*>(&GameEvents::SaveSlotDetour),
                                     &originalSaveSlot_);
        MH_STATUS s3 = MH_CreateHook(genericSave, reinterpret_cast<void*>(&GameEvents::GenericSaveDetour),
                                     &originalGenericSave_);
        bool ok1 = s1 == MH_OK && MH_EnableHook(genericLoad) == MH_OK;
        bool ok2 = s2 == MH_OK && MH_EnableHook(saveSlot) == MH_OK;
        bool ok3 = s3 == MH_OK && MH_EnableHook(genericSave) == MH_OK;
        hooksInstalled_ = ok1 && ok2 && ok3;
    }
    return hooksInstalled_;
}

void GameEvents::Shutdown()
{
    if (hooksInstalled_ && base_) {
        void* genericLoad = reinterpret_cast<void*>(base_ + common::GameOffsets::GenericLoadRva);
        void* saveSlot = reinterpret_cast<void*>(base_ + common::GameOffsets::SaveSlotRva);
        void* genericSave = reinterpret_cast<void*>(base_ + common::GameOffsets::GenericSaveRva);
        MH_DisableHook(genericLoad);
        MH_RemoveHook(genericLoad);
        MH_DisableHook(saveSlot);
        MH_RemoveHook(saveSlot);
        MH_DisableHook(genericSave);
        MH_RemoveHook(genericSave);
        hooksInstalled_ = false;
    }
    originalGenericLoad_ = nullptr;
    originalSaveSlot_ = nullptr;
    originalGenericSave_ = nullptr;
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
        g_activeEvents->loadQueued_.store(false, std::memory_order_release);
        g_activeEvents->pendingLoad_.fetch_add(1, std::memory_order_release);
    }
    return result;
}

uint8_t __fastcall GameEvents::SaveSlotDetour(void* result, int slot)
{
    auto original = reinterpret_cast<SaveSlotFn>(g_activeEvents ? g_activeEvents->originalSaveSlot_ : nullptr);
    if (!original) return 0;
    int previous = g_currentSaveSlot;
    g_currentSaveSlot = slot;
    uint8_t value = 0;
    bool safe = SafePatch::Run([&]() { value = original(result, slot); });
    g_currentSaveSlot = previous;
    if (!safe) SafePatch::Report("GameEvents::SaveSlot");
    return value;
}

bool __fastcall GameEvents::GenericSaveDetour(int handle)
{
    auto original = reinterpret_cast<GenericSaveFn>(g_activeEvents ? g_activeEvents->originalGenericSave_ : nullptr);
    if (!original) return false;
    bool saved = false;
    bool safe = SafePatch::Run([&]() { saved = original(handle); });
    if (!safe) {
        SafePatch::Report("GameEvents::GenericSave");
        return false;
    }
    if (saved && g_activeEvents && g_currentSaveSlot >= 0) {
        g_activeEvents->pendingSaveSlot_.store(g_currentSaveSlot, std::memory_order_release);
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
        if (loads > 0) {
            loadQueued_.store(false, std::memory_order_release);
            event.type = Type::LoadGame;
        } else if (!loadQueued_.load(std::memory_order_acquire)) {
            event.type = Type::StartNewGame;
        }
    }
    previousLoaded_ = loaded;
    return event;
}

} // namespace moonloader
