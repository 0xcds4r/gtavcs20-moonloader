#include "Speaker.hpp"

#include <mmsystem.h>

#include <cstring>

namespace moonloader {

namespace {

uint32_t ReadU32(const uint8_t* p)
{
    return static_cast<uint32_t>(p[0]) | (static_cast<uint32_t>(p[1]) << 8) |
           (static_cast<uint32_t>(p[2]) << 16) | (static_cast<uint32_t>(p[3]) << 24);
}

uint16_t ReadU16(const uint8_t* p)
{
    return static_cast<uint16_t>(p[0]) | (static_cast<uint16_t>(p[1]) << 8);
}

bool ParseWavInfo(const std::vector<uint8_t>& wav, uint64_t& durationMs, std::string& error)
{
    if (wav.size() < 44) {
        error = "audio data is too small to be a WAV file";
        return false;
    }
    if (std::memcmp(wav.data(), "RIFF", 4) != 0 || std::memcmp(wav.data() + 8, "WAVE", 4) != 0) {
        error = "expected a RIFF/WAVE file";
        return false;
    }
    uint16_t channels = 0;
    uint32_t sampleRate = 0;
    uint16_t bits = 0;
    uint32_t dataSize = 0;
    bool haveFmt = false;
    size_t pos = 12;
    while (pos + 8 <= wav.size()) {
        const uint8_t* chunk = wav.data() + pos;
        uint32_t chunkSize = ReadU32(chunk + 4);
        size_t payload = pos + 8;
        if (std::memcmp(chunk, "fmt ", 4) == 0 && chunkSize >= 16 && payload + 16 <= wav.size()) {
            channels = ReadU16(wav.data() + payload + 2);
            sampleRate = ReadU32(wav.data() + payload + 4);
            bits = ReadU16(wav.data() + payload + 14);
            haveFmt = true;
        } else if (std::memcmp(chunk, "data", 4) == 0) {
            dataSize = chunkSize;
            if (dataSize == 0 || payload + dataSize > wav.size()) {
                dataSize = static_cast<uint32_t>(wav.size() - payload);
            }
            break;
        }
        if (chunkSize > wav.size() - payload) break;
        pos = payload + chunkSize + (chunkSize & 1u);
    }
    if (!haveFmt || channels == 0 || sampleRate == 0 || bits == 0) {
        error = "WAV file is missing a valid fmt chunk";
        return false;
    }
    uint32_t byteRate = sampleRate * channels * (bits / 8u);
    durationMs = byteRate ? (static_cast<uint64_t>(dataSize) * 1000ull) / byteRate : 0;
    return true;
}

} // namespace

Speaker::Speaker()
{
    InitializeCriticalSection(&lock_);
}

Speaker::~Speaker()
{
    Stop();
    DeleteCriticalSection(&lock_);
}

bool Speaker::PlayWav(const std::vector<uint8_t>& wav, std::string& error)
{
    uint64_t durationMs = 0;
    if (!ParseWavInfo(wav, durationMs, error)) return false;
    if (wav.size() > 32 * 1024 * 1024) {
        error = "WAV file is too large (max 32 MB)";
        return false;
    }

    EnterCriticalSection(&lock_);
    PlaySoundA(nullptr, nullptr, 0);
    current_ = wav;
    BOOL ok = PlaySoundA(reinterpret_cast<LPCSTR>(current_.data()), nullptr,
                         SND_MEMORY | SND_ASYNC | SND_NODEFAULT);
    if (!ok) {
        current_.clear();
        playing_ = false;
        durationMs_ = 0;
        endTick_ = 0;
        LeaveCriticalSection(&lock_);
        error = "PlaySound failed to play WAV data";
        return false;
    }
    playing_ = true;
    durationMs_ = durationMs;
    endTick_ = GetTickCount64() + durationMs;
    LeaveCriticalSection(&lock_);
    return true;
}

void Speaker::Stop()
{
    EnterCriticalSection(&lock_);
    PlaySoundA(nullptr, nullptr, 0);
    playing_ = false;
    current_.clear();
    endTick_ = 0;
    LeaveCriticalSection(&lock_);
}

bool Speaker::IsPlaying() const
{
    EnterCriticalSection(&lock_);
    bool playing = playing_;
    if (playing && GetTickCount64() >= endTick_) {
        playing_ = false;
        playing = false;
    }
    LeaveCriticalSection(&lock_);
    return playing;
}

Speaker::Status Speaker::GetStatus() const
{
    Status status;
    EnterCriticalSection(&lock_);
    if (playing_ && GetTickCount64() >= endTick_) playing_ = false;
    status.playing = playing_;
    status.bytes = current_.size();
    status.durationMs = durationMs_;
    LeaveCriticalSection(&lock_);
    return status;
}

} // namespace moonloader
