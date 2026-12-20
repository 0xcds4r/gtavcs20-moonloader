#include "GameEvents.hpp"

#include "GameMemory.hpp"
#include "GameSignatures.hpp"
#include "core/SafePatch.hpp"
#include "core/PerfStats.hpp"
#include "scm/ScmBridge.hpp"
#include "common.h"

#include "MinHook.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace moonloader {

namespace {

using GenericLoadFn = bool (__fastcall*)();
using SaveSlotFn = uint8_t (__fastcall*)(void* result, int slot);
using GenericSaveFn = bool (__fastcall*)(int handle);
using ExitProcessFn = void (WINAPI*)(UINT);
using PostQuitMessageFn = void (WINAPI*)(int);
using TerminateProcessFn = BOOL (WINAPI*)(HANDLE, UINT);

uintptr_t* FindIatSlot(uintptr_t base, const char* moduleName, const char* functionName)
{
    auto* dos = reinterpret_cast<IMAGE_DOS_HEADER*>(base);
    if (!dos || dos->e_magic != IMAGE_DOS_SIGNATURE) return nullptr;
    auto* nt = reinterpret_cast<IMAGE_NT_HEADERS64*>(base + static_cast<uintptr_t>(dos->e_lfanew));
    if (!nt || nt->Signature != IMAGE_NT_SIGNATURE) return nullptr;
    IMAGE_DATA_DIRECTORY* imp = &nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
    if (!imp->VirtualAddress || !imp->Size) return nullptr;
    auto* desc = reinterpret_cast<IMAGE_IMPORT_DESCRIPTOR*>(base + imp->VirtualAddress);
    for (; desc->Name; ++desc) {
        const char* dll = reinterpret_cast<const char*>(base + desc->Name);
        if (!dll || _stricmp(dll, moduleName) != 0) continue;
        auto* orig = reinterpret_cast<IMAGE_THUNK_DATA64*>(base + desc->OriginalFirstThunk);
        auto* iat = reinterpret_cast<IMAGE_THUNK_DATA64*>(base + desc->FirstThunk);
        if (!orig || !iat) continue;
        for (; orig->u1.AddressOfData; ++orig, ++iat) {
            if (IMAGE_SNAP_BY_ORDINAL64(orig->u1.Ordinal)) continue;
            auto* ibn = reinterpret_cast<IMAGE_IMPORT_BY_NAME*>(base + orig->u1.AddressOfData);
            if (!ibn) continue;
            if (std::strcmp(reinterpret_cast<const char*>(ibn->Name), functionName) == 0)
                return reinterpret_cast<uintptr_t*>(&iat->u1.Function);
        }
    }
    return nullptr;
}

bool PatchIatSlot(uintptr_t* slot, void* replacement, void** original)
{
    if (!slot) return false;
    DWORD oldProtect = 0;
    if (!VirtualProtect(slot, sizeof(void*), PAGE_EXECUTE_READWRITE, &oldProtect)) return false;
    if (original) *original = reinterpret_cast<void*>(*slot);
    *slot = reinterpret_cast<uintptr_t>(replacement);
    DWORD ignored = 0;
    VirtualProtect(slot, sizeof(void*), oldProtect, &ignored);
    FlushInstructionCache(GetCurrentProcess(), slot, sizeof(void*));
    return true;
}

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

bool PlausibleHealth(float health)
{
    return std::isfinite(health) && health >= -100.0f && health <= 10000.0f;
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
        void* genericLoad = reinterpret_cast<void*>(GameAddresses::Instance().genericLoad);
        void* saveSlot = reinterpret_cast<void*>(GameAddresses::Instance().saveSlot);
        void* genericSave = reinterpret_cast<void*>(GameAddresses::Instance().genericSave);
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

        exitProcessSlot_ = FindIatSlot(base_, "KERNEL32.dll", "ExitProcess");
        PatchIatSlot(exitProcessSlot_, reinterpret_cast<void*>(&GameEvents::ExitProcessDetour),
                     &originalExitProcess_);
        terminateProcessSlot_ = FindIatSlot(base_, "KERNEL32.dll", "TerminateProcess");
        PatchIatSlot(terminateProcessSlot_, reinterpret_cast<void*>(&GameEvents::TerminateProcessDetour),
                     &originalTerminateProcess_);
        postQuitMessageSlot_ = FindIatSlot(base_, "USER32.dll", "PostQuitMessage");
        PatchIatSlot(postQuitMessageSlot_, reinterpret_cast<void*>(&GameEvents::PostQuitMessageDetour),
                     &originalPostQuitMessage_);
    }
    return hooksInstalled_;
}

void GameEvents::Shutdown()
{
    if (hooksInstalled_ && base_) {
        void* genericLoad = reinterpret_cast<void*>(GameAddresses::Instance().genericLoad);
        void* saveSlot = reinterpret_cast<void*>(GameAddresses::Instance().saveSlot);
        void* genericSave = reinterpret_cast<void*>(GameAddresses::Instance().genericSave);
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
    if (exitProcessSlot_) PatchIatSlot(exitProcessSlot_, originalExitProcess_, nullptr);
    if (terminateProcessSlot_) PatchIatSlot(terminateProcessSlot_, originalTerminateProcess_, nullptr);
    if (postQuitMessageSlot_) PatchIatSlot(postQuitMessageSlot_, originalPostQuitMessage_, nullptr);
    exitProcessSlot_ = nullptr;
    terminateProcessSlot_ = nullptr;
    postQuitMessageSlot_ = nullptr;
    originalGenericSave_ = nullptr;
    originalExitProcess_ = nullptr;
    originalPostQuitMessage_ = nullptr;
    originalTerminateProcess_ = nullptr;
    quitCallback_ = nullptr;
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
    if (!game_.IsGameLoaded() || !ScmBridge::IsAvailable()) {
        livePeds_.clear();
        liveVehicles_.clear();
        reportedDeadPeds_.clear();
        reportedDeadVehicles_.clear();
        entityBaselineSeeded_ = false;
        return;
    }
    uint64_t now = GetTickCount64();
    if (lastGameplayPoll_ != 0 && now - lastGameplayPoll_ < 100) return;
    lastGameplayPoll_ = now;
    ScopedPerfTimer perfTimer(PerfStats::Instance().gameplayPoll);

    uint32_t playerHandle = 0;
    if (game_.GetPlayerHandle(playerHandle)) {
        bool healthKnown = false;
        bool dead = false;
        float health = 0.0f;
        if (game_.GetPedHealth(playerHandle, health) && PlausibleHealth(health)) {
            healthKnown = true;
            dead = health <= 0.0f;
        } else {
            int32_t scmHealth = 0;
            if (InvokeGetInt("get_char_health", { ScmInput::MakeInt(playerHandle) }, scmHealth)) {
                healthKnown = true;
                dead = scmHealth <= 0;
            }
        }
        if (healthKnown) {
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
        bool known = false;
        bool dead = false;
        float health = 0.0f;
        if (game_.GetPedHealth(handle, health) && PlausibleHealth(health)) {
            known = true;
            dead = health <= 0.0f;
        } else {
            bool exists = false;
            if (InvokeCondition("does_char_exist", { ScmInput::MakeInt(handle) }, exists)) {
                if (!exists) {
                    known = true;
                    dead = true;
                } else {
                    int32_t scmHealth = 0;
                    if (InvokeGetInt("get_char_health", { ScmInput::MakeInt(handle) }, scmHealth)) {
                        known = true;
                        dead = scmHealth <= 0;
                    }
                }
            }
        }
        if (known && dead) {
            pendingEvents_.push_back(Event{Type::PedKilled, -1, handle, 0});
            UntrackPed(handle);
            livePeds_.erase(handle);
            reportedDeadPeds_.insert(handle);
        }
    }
    for (uint32_t handle : vehicles) {
        bool known = false;
        bool dead = false;
        float health = 0.0f;
        if (game_.GetVehicleHealth(handle, health) && PlausibleHealth(health)) {
            known = true;
            dead = health <= 0.0f;
        } else {
            bool exists = false;
            if (InvokeCondition("does_vehicle_exist", { ScmInput::MakeInt(handle) }, exists)) {
                if (!exists) {
                    known = true;
                    dead = true;
                } else {
                    int32_t scmHealth = 0;
                    if (InvokeGetInt("get_car_health", { ScmInput::MakeInt(handle) }, scmHealth)) {
                        known = true;
                        dead = scmHealth <= 0;
                    }
                }
            }
        }
        if (known && dead) {
            pendingEvents_.push_back(Event{Type::VehicleDestroyed, -1, handle, 0});
            UntrackVehicle(handle);
            liveVehicles_.erase(handle);
            reportedDeadVehicles_.insert(handle);
        }
    }

    if (!globalEntityEvents_.load(std::memory_order_acquire)) return;
    std::vector<uint32_t> currentPeds;
    std::vector<uint32_t> currentVehicles;
    game_.GetPeds(currentPeds, 1024);
    game_.GetVehicles(currentVehicles, 1024);
    auto isTracked = [](const std::vector<uint32_t>& list, uint32_t handle) {
        return std::find(list.begin(), list.end(), handle) != list.end();
    };
    if (!entityBaselineSeeded_) {
        livePeds_.clear();
        liveVehicles_.clear();
        reportedDeadPeds_.clear();
        reportedDeadVehicles_.clear();
        for (uint32_t handle : currentPeds) {
            if (isTracked(peds, handle)) continue;
            float health = 0.0f;
            if (game_.GetPedHealth(handle, health) && PlausibleHealth(health) && health > 0.0f)
                livePeds_.insert(handle);
            else
                reportedDeadPeds_.insert(handle);
        }
        for (uint32_t handle : currentVehicles) {
            if (isTracked(vehicles, handle)) continue;
            float health = 0.0f;
            if (game_.GetVehicleHealth(handle, health) && PlausibleHealth(health) && health > 0.0f)
                liveVehicles_.insert(handle);
            else
                reportedDeadVehicles_.insert(handle);
        }
        entityBaselineSeeded_ = true;
        return;
    }
    std::unordered_set<uint32_t> nextPeds;
    for (uint32_t handle : currentPeds) {
        if (isTracked(peds, handle)) continue;
        float health = 0.0f;
        bool alive = game_.GetPedHealth(handle, health) && PlausibleHealth(health) && health > 0.0f;
        if (alive) {
            nextPeds.insert(handle);
            reportedDeadPeds_.erase(handle);
        } else if (reportedDeadPeds_.insert(handle).second) {
            pendingEvents_.push_back(Event{Type::PedKilled, -1, handle, 0});
        }
    }
    for (uint32_t handle : livePeds_) {
        if (nextPeds.find(handle) == nextPeds.end()) {
            bool stillInPool = std::find(currentPeds.begin(), currentPeds.end(), handle) != currentPeds.end();
            if (!stillInPool && reportedDeadPeds_.insert(handle).second)
                pendingEvents_.push_back(Event{Type::PedKilled, -1, handle, 0});
        }
    }
    livePeds_ = std::move(nextPeds);

    std::unordered_set<uint32_t> nextVehicles;
    for (uint32_t handle : currentVehicles) {
        if (isTracked(vehicles, handle)) continue;
        float health = 0.0f;
        bool alive = game_.GetVehicleHealth(handle, health) && PlausibleHealth(health) && health > 0.0f;
        if (alive) {
            nextVehicles.insert(handle);
            reportedDeadVehicles_.erase(handle);
        } else if (reportedDeadVehicles_.insert(handle).second) {
            pendingEvents_.push_back(Event{Type::VehicleDestroyed, -1, handle, 0});
        }
    }
    for (uint32_t handle : liveVehicles_) {
        if (nextVehicles.find(handle) == nextVehicles.end()) {
            bool stillInPool = std::find(currentVehicles.begin(), currentVehicles.end(), handle) != currentVehicles.end();
            if (!stillInPool && reportedDeadVehicles_.insert(handle).second)
                pendingEvents_.push_back(Event{Type::VehicleDestroyed, -1, handle, 0});
        }
    }
    liveVehicles_ = std::move(nextVehicles);
}

void WINAPI GameEvents::ExitProcessDetour(UINT code)
{
    if (g_activeEvents && g_activeEvents->quitCallback_) {
        auto callback = g_activeEvents->quitCallback_;
        callback();
    }
    auto original = reinterpret_cast<ExitProcessFn>(g_activeEvents ? g_activeEvents->originalExitProcess_ : nullptr);
    if (original) original(code);
    ExitProcess(code);
}

BOOL WINAPI GameEvents::TerminateProcessDetour(HANDLE process, UINT code)
{
    if (g_activeEvents && g_activeEvents->quitCallback_) {
        auto callback = g_activeEvents->quitCallback_;
        callback();
    }
    auto original = reinterpret_cast<TerminateProcessFn>(g_activeEvents ? g_activeEvents->originalTerminateProcess_ : nullptr);
    if (original) return original(process, code);
    return FALSE;
}

void WINAPI GameEvents::PostQuitMessageDetour(int code)
{
    if (g_activeEvents && g_activeEvents->quitCallback_) {
        auto callback = g_activeEvents->quitCallback_;
        callback();
    }
    auto original = reinterpret_cast<PostQuitMessageFn>(g_activeEvents ? g_activeEvents->originalPostQuitMessage_ : nullptr);
    if (original) original(code);
    else PostQuitMessage(code);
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
