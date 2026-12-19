#pragma once

#include "core/GamePaths.hpp"
#include "core/Logger.hpp"
#include "game/GameMemory.hpp"
#include "lua/ScriptEngine.hpp"
#include "console/Console.hpp"
#include "Microphone.hpp"
#include "Speaker.hpp"

#include <windows.h>

#include <atomic>
#include <cstdint>
#include <deque>
#include <string>
#include <vector>

namespace moonloader {

class AiBridge {
public:
    AiBridge(Logger& logger, const GamePaths& paths, GameMemory& game,
             ScriptEngine& engine, Console& console);
    ~AiBridge();

    AiBridge(const AiBridge&) = delete;
    AiBridge& operator=(const AiBridge&) = delete;

    bool Start();
    void Stop();

    // Called on the render thread after ImGui has been rendered, before EndScene returns.
    void OnEndScene(void* device);

    uint16_t Port() const { return port_; }
    bool IsRunning() const { return running_.load(); }

    struct RequestLogEntry {
        std::string time;
        std::string method;
        std::string target;
    };
    std::vector<RequestLogEntry> RecentRequests() const;
    uint64_t TotalRequests() const;

    bool IsMicrophoneEnabled() const { return mic_.IsRunning(); }
    bool SetMicrophoneEnabled(bool enabled, std::string* error = nullptr);
    Microphone::Status GetMicrophoneStatus() const { return mic_.GetStatus(); }
    std::string LastVoiceText() const;
    bool IsSpeakerPlaying() const { return speaker_.IsPlaying(); }
    bool SubmitTextMessage(const std::string& text);
    bool PopTextMessage(std::string& out);

private:
    static DWORD WINAPI WorkerProc(LPVOID param);
    void Worker();
    void HandleClient(uintptr_t clientSocket);
    bool RequestScreenshot(std::vector<uint8_t>& png, std::string& error);

    Logger& logger_;
    const GamePaths& paths_;
    GameMemory& game_;
    ScriptEngine& engine_;
    Console& console_;
    uint16_t port_ = 38765;
    std::atomic<uintptr_t> listenSocket_{static_cast<uintptr_t>(-1)};
    HANDLE worker_ = nullptr;
    std::atomic<bool> running_{false};

    CRITICAL_SECTION shotLock_;
    CONDITION_VARIABLE shotCv_;
    bool shotPending_ = false;
    bool shotDone_ = false;
    bool shotOk_ = false;
    std::string shotError_;
    std::vector<uint8_t> shotData_;

    mutable CRITICAL_SECTION logLock_;
    std::deque<RequestLogEntry> requests_;
    uint64_t totalRequests_ = 0;
    std::string lastVoiceText_;
    std::deque<std::string> textQueue_;
    Microphone mic_;
    Speaker speaker_;
};

} // namespace moonloader
