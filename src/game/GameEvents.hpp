#pragma once

#include <atomic>
#include <cstdint>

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
    };

    struct Event {
        Type type = Type::None;
        int slot = -1;
    };

    explicit GameEvents(GameMemory& game);
    ~GameEvents();

    bool Initialize(uintptr_t base);
    void Shutdown();
    Event Poll();
    void NotifyLoadQueued() { loadQueued_.store(true, std::memory_order_release); }
    void NotifyLoadFailed() { loadQueued_.store(false, std::memory_order_release); }

private:
    static bool __fastcall GenericLoadDetour();
    static uint8_t __fastcall SaveSlotDetour(void* result, int slot);
    static bool __fastcall GenericSaveDetour(int handle);

    GameMemory& game_;
    uintptr_t base_ = 0;
    void* originalGenericLoad_ = nullptr;
    void* originalSaveSlot_ = nullptr;
    void* originalGenericSave_ = nullptr;
    bool hooksInstalled_ = false;
    bool previousLoaded_ = false;
    std::atomic<int> pendingLoad_{0};
    std::atomic<int> pendingSaveSlot_{-1};
    std::atomic<bool> loadQueued_{false};
};

} // namespace moonloader
