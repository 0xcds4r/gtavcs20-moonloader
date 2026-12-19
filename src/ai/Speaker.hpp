#pragma once

#include <windows.h>

#include <cstdint>
#include <string>
#include <vector>

namespace moonloader {

class Speaker {
public:
    Speaker();
    ~Speaker();

    Speaker(const Speaker&) = delete;
    Speaker& operator=(const Speaker&) = delete;

    bool PlayWav(const std::vector<uint8_t>& wav, std::string& error);
    void Stop();
    bool IsPlaying() const;

    struct Status {
        bool playing = false;
        uint64_t bytes = 0;
        uint64_t durationMs = 0;
    };
    Status GetStatus() const;

private:
    mutable CRITICAL_SECTION lock_;
    std::vector<uint8_t> current_;
    mutable bool playing_ = false;
    uint64_t durationMs_ = 0;
    uint64_t endTick_ = 0;
};

} // namespace moonloader
