#pragma once

#include <atomic>
#include <cstdint>

namespace moonloader {

class GameMemory;

// Main-thread game actions (currently asynchronous save loading). Requests are
// queued from any thread and executed from the game/render frame callback.
class GameActions {
public:
    enum class LoadStatus : int {
        Idle = 0,
        Pending = 1,
        Scheduled = 2,
        NoValidSave = 3,
        Failed = 4,
    };

    explicit GameActions(GameMemory& game);
    ~GameActions();

    bool Initialize(uintptr_t base);
    void Shutdown();
    void Tick();

    bool RequestLoadSave(int slot);
    void CancelLoadSave();
    LoadStatus GetLoadStatus() const;
    static const char* StatusName(LoadStatus status);

private:
    static void __fastcall FrontendIdleDetour(void* param);

    GameMemory& game_;
    uintptr_t base_ = 0;
    std::atomic<int> pendingSlot_{-1};
    std::atomic<int> loadStatus_{static_cast<int>(LoadStatus::Idle)};
    void* originalFrontendIdle_ = nullptr;
    bool hookInstalled_ = false;
};

} // namespace moonloader
