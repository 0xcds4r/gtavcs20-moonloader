#pragma once

#include <windows.h>

#include <atomic>
#include <cstdint>
#include <deque>
#include <functional>
#include <unordered_set>
#include <mutex>
#include <vector>

namespace moonloader {

class GameMemory;

// Detects game lifecycle transitions on the game thread and exposes them via
// lock-free flags for the Lua worker thread to dispatch as script events.
class GameEvents {
public:
    enum class Type {
        None = 0,
        LoadGame,
        StartNewGame,
        SaveGame,
        PlayerWasted,
        PlayerRespawn,
        WeaponFired,
        MissionPassed,
        PedKilled,
        VehicleDestroyed,
    };

    struct Event {
        Type type = Type::None;
        int slot = -1;
        uint32_t a = 0;
        uint32_t b = 0;
    };

    explicit GameEvents(GameMemory& game);
    ~GameEvents();

    bool Initialize(uintptr_t base);
    void Shutdown();
    Event Poll();
    void NotifyLoadQueued() { loadQueued_.store(true, std::memory_order_release); }
    void NotifyLoadFailed() { loadQueued_.store(false, std::memory_order_release); }
    void SetGlobalEntityEvents(bool enabled) { globalEntityEvents_.store(enabled, std::memory_order_release); }
    bool GlobalEntityEvents() const { return globalEntityEvents_.load(std::memory_order_acquire); }
    void SetQuitCallback(std::function<void()> callback) { quitCallback_ = std::move(callback); }
    void TrackPed(uint32_t handle);
    void UntrackPed(uint32_t handle);
    void TrackVehicle(uint32_t handle);
    void UntrackVehicle(uint32_t handle);
    void TrackObject(uint32_t handle);
    void UntrackObject(uint32_t handle);
    std::vector<uint32_t> TrackedPeds() const;
    std::vector<uint32_t> TrackedVehicles() const;
    std::vector<uint32_t> TrackedObjects() const;

private:
    static bool __fastcall GenericLoadDetour();
    static uint8_t __fastcall SaveSlotDetour(void* result, int slot);
    static bool __fastcall GenericSaveDetour(int handle);
    static void WINAPI ExitProcessDetour(UINT code);
    static void WINAPI PostQuitMessageDetour(int code);
    static BOOL WINAPI TerminateProcessDetour(HANDLE process, UINT code);
    void PollGameplay();

    GameMemory& game_;
    uintptr_t base_ = 0;
    void* originalGenericLoad_ = nullptr;
    void* originalSaveSlot_ = nullptr;
    void* originalGenericSave_ = nullptr;
    void* originalExitProcess_ = nullptr;
    void* originalPostQuitMessage_ = nullptr;
    void* originalTerminateProcess_ = nullptr;
    uintptr_t* exitProcessSlot_ = nullptr;
    uintptr_t* postQuitMessageSlot_ = nullptr;
    uintptr_t* terminateProcessSlot_ = nullptr;
    std::function<void()> quitCallback_;
    bool hooksInstalled_ = false;
    bool previousLoaded_ = false;
    std::atomic<int> pendingLoad_{0};
    std::atomic<int> pendingSaveSlot_{-1};
    std::atomic<bool> loadQueued_{false};
    uint32_t pendingMissionPassed_ = 0;
    bool playerWasDead_ = false;
    bool playerWasShooting_ = false;
    uint64_t lastGameplayPoll_ = 0;
    std::deque<Event> pendingEvents_;
    mutable std::mutex trackedMutex_;
    std::vector<uint32_t> trackedPeds_;
    std::vector<uint32_t> trackedVehicles_;
    std::vector<uint32_t> trackedObjects_;
    std::atomic<bool> globalEntityEvents_{true};
    std::unordered_set<uint32_t> livePeds_;
    std::unordered_set<uint32_t> liveVehicles_;
    std::unordered_set<uint32_t> reportedDeadPeds_;
    std::unordered_set<uint32_t> reportedDeadVehicles_;
    bool entityBaselineSeeded_ = false;
};

} // namespace moonloader
