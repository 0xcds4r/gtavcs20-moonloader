#include "GameEvents.hpp"

#include "GameMemory.hpp"
#include "core/SafePatch.hpp"
#include "scm/ScmBridge.hpp"
#include "common.h"

#include "MinHook.h"

#include <algorithm>
#include <cstring>

namespace moonloader {

namespace {

using GenericLoadFn = bool (__fastcall*)();
using SaveSlotFn = uint8_t (__fastcall*)(void* result, int slot);
using GenericSaveFn = bool (__fastcall*)(int handle);

GameEvents* g_activeEvents = nullptr;
thread_local int g_currentSaveSlot = -1;

} // namespace

GameEvents::GameEvents(GameMemory& game) : game_(game) {}

void GameEvents::TrackPed(uint32_t handle)
{
    if (!handle || handle == 0xFFFFFFFFu) return;
    std::lock_guard<std::mutex> lock(trackedMutex_);
    if (std::find(trackedPeds_.begin(), trackedPeds_.end(), handle) == trackedPeds_.end())
        trackedPeds_.push_back(handle);
}

void GameEvents::UntrackPed(uint32_t handle)
{
    std::lock_guard<std::mutex> lock(trackedMutex_);
    trackedPeds_.erase(std::remove(trackedPeds_.begin(), trackedPeds_.end(), handle), trackedPeds_.end());
}

void GameEvents::TrackVehicle(uint32_t handle)
{
    if (!handle || handle == 0xFFFFFFFFu) return;
    std::lock_guard<std::mutex> lock(trackedMutex_);
    if (std::find(trackedVehicles_.begin(), trackedVehicles_.end(), handle) == trackedVehicles_.end())
        trackedVehicles_.push_back(handle);
}

void GameEvents::UntrackVehicle(uint32_t handle)
{
    std::lock_guard<std::mutex> lock(trackedMutex_);
    trackedVehicles_.erase(std::remove(trackedVehicles_.begin(), trackedVehicles_.end(), handle),
                           trackedVehicles_.end());
}

void GameEvents::TrackObject(uint32_t handle)
{
    if (!handle || handle == 0xFFFFFFFFu) return;
    std::lock_guard<std::mutex> lock(trackedMutex_);
    if (std::find(trackedObjects_.begin(), trackedObjects_.end(), handle) == trackedObjects_.end())
        trackedObjects_.push_back(handle);
}

void GameEvents::UntrackObject(uint32_t handle)
{
    std::lock_guard<std::mutex> lock(trackedMutex_);
    trackedObjects_.erase(std::remove(trackedObjects_.begin(), trackedObjects_.end(), handle),
                          trackedObjects_.end());
}

std::vector<uint32_t> GameEvents::TrackedPeds() const
{
    std::lock_guard<std::mutex> lock(trackedMutex_);
    return trackedPeds_;
}

std::vector<uint32_t> GameEvents::TrackedVehicles() const
{
    std::lock_guard<std::mutex> lock(trackedMutex_);
    return trackedVehicles_;
}

std::vector<uint32_t> GameEvents::TrackedObjects() const
{
    std::lock_guard<std::mutex> lock(trackedMutex_);
    return trackedObjects_;
}

namespace {

int32_t BitsToInt(uint32_t bits)
{
    int32_t value = 0;
    std::memcpy(&value, &bits, sizeof(value));
    return value;
}

bool InvokeCondition(const char* command, const std::vector<ScmInput>& inputs, bool& result)
{
    result = false;
    if (!ScmBridge::IsAvailable()) return false;
    std::vector<uint32_t> outputs;
    std::string error;
    return ScmBridge::Invoke(command, inputs, outputs, &error, 1000, &result);
}

bool InvokeGetInt(const char* command, const std::vector<ScmInput>& inputs, int32_t& value)
{
    if (!ScmBridge::IsAvailable()) return false;
    std::vector<uint32_t> outputs;
    std::string error;
    if (!ScmBridge::Invoke(command, inputs, outputs, &error, 1000) || outputs.empty()) return false;
    value = BitsToInt(outputs[0]);
    return true;
}

}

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

void GameEvents::PollGameplay()
{
    if (!game_.IsGameLoaded() || !ScmBridge::IsAvailable()) return;
    uint64_t now = GetTickCount64();
    if (lastGameplayPoll_ != 0 && now - lastGameplayPoll_ < 100) return;
    lastGameplayPoll_ = now;

    uint32_t playerHandle = 0;
    if (game_.GetPlayerHandle(playerHandle)) {
        int32_t health = 0;
        if (InvokeGetInt("get_char_health", { ScmInput::MakeInt(playerHandle) }, health)) {
            bool dead = health <= 0;
            if (dead && !playerWasDead_) pendingEvents_.push_back(Event{Type::PlayerWasted, -1, 0, 0});
            else if (!dead && playerWasDead_) pendingEvents_.push_back(Event{Type::PlayerRespawn, -1, 0, 0});
            playerWasDead_ = dead;
        }
        bool shooting = false;
        if (InvokeCondition("is_char_shooting", { ScmInput::MakeInt(playerHandle) }, shooting)) {
            if (shooting && !playerWasShooting_) {
                int32_t weapon = 0;
                int32_t ammo = 0;
                if (InvokeGetInt("get_current_char_weapon", { ScmInput::MakeInt(playerHandle) }, weapon)) {
                    InvokeGetInt("get_ammo_in_char_weapon",
                                 { ScmInput::MakeInt(playerHandle), ScmInput::MakeInt(weapon) }, ammo);
                }
                pendingEvents_.push_back(Event{Type::WeaponFired, -1,
                    static_cast<uint32_t>(weapon), static_cast<uint32_t>(ammo)});
            }
            playerWasShooting_ = shooting;
        }
    } else {
        playerWasDead_ = false;
        playerWasShooting_ = false;
    }

    std::vector<uint32_t> peds;
    std::vector<uint32_t> vehicles;
    {
        std::lock_guard<std::mutex> lock(trackedMutex_);
        peds = trackedPeds_;
        vehicles = trackedVehicles_;
    }
    for (uint32_t handle : peds) {
        bool exists = false;
        bool known = InvokeCondition("does_char_exist", { ScmInput::MakeInt(handle) }, exists);
        if (known && !exists) {
            pendingEvents_.push_back(Event{Type::PedKilled, -1, handle, 0});
            UntrackPed(handle);
            continue;
        }
        int32_t health = 0;
        if (known && InvokeGetInt("get_char_health", { ScmInput::MakeInt(handle) }, health) && health <= 0) {
            pendingEvents_.push_back(Event{Type::PedKilled, -1, handle, 0});
            UntrackPed(handle);
        }
    }
    for (uint32_t handle : vehicles) {
        bool exists = false;
        bool known = InvokeCondition("does_vehicle_exist", { ScmInput::MakeInt(handle) }, exists);
        if (known && !exists) {
            pendingEvents_.push_back(Event{Type::VehicleDestroyed, -1, handle, 0});
            UntrackVehicle(handle);
            continue;
        }
        int32_t health = 0;
        if (known && InvokeGetInt("get_car_health", { ScmInput::MakeInt(handle) }, health) && health <= 0) {
            pendingEvents_.push_back(Event{Type::VehicleDestroyed, -1, handle, 0});
            UntrackVehicle(handle);
        }
    }
}

GameEvents::Event GameEvents::Poll()
{
    if (!pendingEvents_.empty()) {
        Event event = pendingEvents_.front();
        pendingEvents_.pop_front();
        return event;
    }

    Event event;
    int saveSlot = pendingSaveSlot_.exchange(-1, std::memory_order_acq_rel);
    if (saveSlot >= 0) {
        event.type = Type::SaveGame;
        event.slot = saveSlot;
        return event;
    }

    pendingMissionPassed_ += ScmBridge::ConsumeMissionPassed();
    if (pendingMissionPassed_ > 0) {
        --pendingMissionPassed_;
        event.type = Type::MissionPassed;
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
    if (event.type != Type::None) return event;

    PollGameplay();
    if (!pendingEvents_.empty()) {
        event = pendingEvents_.front();
        pendingEvents_.pop_front();
    }
    return event;
}

} // namespace moonloader
