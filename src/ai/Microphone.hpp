#pragma once

#include <windows.h>
#include <mmsystem.h>

#include <atomic>
#include <cstdint>
#include <string>
#include <vector>

namespace moonloader {

class Microphone {
public:
    Microphone();
    ~Microphone();

    Microphone(const Microphone&) = delete;
    Microphone& operator=(const Microphone&) = delete;

    bool Start();
    void Stop();
    bool IsRunning() const { return running_.load(); }

    struct Status {
        bool running = false;
        std::string device;
        std::string error;
        uint32_t sampleRate = 16000;
        uint16_t channels = 1;
        uint16_t bits = 16;
        double level = 0.0;
        uint64_t totalSamples = 0;
        uint64_t chunks = 0;
        double bufferedSeconds = 0.0;
    };

    Status GetStatus() const;
    std::string LastError() const;

    // Returns the last maxSeconds of captured audio as 16 kHz mono 16-bit WAV.
    bool BuildWav(size_t maxSeconds, std::vector<uint8_t>& out, std::string& error) const;

private:
    static DWORD WINAPI PollProc(LPVOID param);
    void PollLoop();
    void PushSamples(const int16_t* samples, size_t count);

    static constexpr uint32_t kSampleRate = 16000;
    static constexpr size_t kBufferCount = 8;
    static constexpr size_t kBufferSamples = 2000; // 125 ms
    static constexpr size_t kRingCapacity = kSampleRate * 30; // 30 seconds

    std::atomic<bool> running_{false};
    HWAVEIN waveIn_ = nullptr;
    HANDLE pollThread_ = nullptr;
    WAVEHDR headers_[kBufferCount] = {};
    std::vector<int16_t> buffers_[kBufferCount];

    mutable CRITICAL_SECTION lock_;
    std::vector<int16_t> ring_;
    size_t ringWrite_ = 0;
    size_t ringFilled_ = 0;
    double level_ = 0.0;
    uint64_t totalSamples_ = 0;
    uint64_t chunks_ = 0;
    std::string device_;
    std::string error_;
};

} // namespace moonloader
