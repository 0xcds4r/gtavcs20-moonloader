#include "Microphone.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace moonloader {

Microphone::Microphone()
{
    InitializeCriticalSection(&lock_);
    ring_.assign(kRingCapacity, 0);
    for (size_t i = 0; i < kBufferCount; ++i) {
        buffers_[i].assign(kBufferSamples, 0);
    }
}

Microphone::~Microphone()
{
    Stop();
    DeleteCriticalSection(&lock_);
}

DWORD WINAPI Microphone::PollProc(LPVOID param)
{
    static_cast<Microphone*>(param)->PollLoop();
    return 0;
}

bool Microphone::Start()
{
    if (running_.load()) return true;

    EnterCriticalSection(&lock_);
    error_.clear();
    WAVEINCAPSA caps{};
    if (waveInGetNumDevs() == 0 ||
        waveInGetDevCapsA(WAVE_MAPPER, &caps, sizeof(caps)) != MMSYSERR_NOERROR) {
        error_ = "no recording device available";
        LeaveCriticalSection(&lock_);
        return false;
    }
    device_ = caps.szPname;
    LeaveCriticalSection(&lock_);

    WAVEFORMATEX format{};
    format.wFormatTag = WAVE_FORMAT_PCM;
    format.nChannels = 1;
    format.nSamplesPerSec = kSampleRate;
    format.wBitsPerSample = 16;
    format.nBlockAlign = static_cast<WORD>(format.nChannels * format.wBitsPerSample / 8);
    format.nAvgBytesPerSec = format.nSamplesPerSec * format.nBlockAlign;
    format.cbSize = 0;

    HWAVEIN handle = nullptr;
    MMRESULT result = waveInOpen(&handle, WAVE_MAPPER, &format, 0, 0, CALLBACK_NULL);
    if (result != MMSYSERR_NOERROR || !handle) {
        EnterCriticalSection(&lock_);
        error_ = "waveInOpen failed (code " + std::to_string(static_cast<int>(result)) + ")";
        LeaveCriticalSection(&lock_);
        return false;
    }
    waveIn_ = handle;

    for (size_t i = 0; i < kBufferCount; ++i) {
        std::memset(&headers_[i], 0, sizeof(WAVEHDR));
        std::fill(buffers_[i].begin(), buffers_[i].end(), 0);
        headers_[i].lpData = reinterpret_cast<LPSTR>(buffers_[i].data());
        headers_[i].dwBufferLength = static_cast<DWORD>(buffers_[i].size() * sizeof(int16_t));
        headers_[i].dwUser = i;
        waveInPrepareHeader(waveIn_, &headers_[i], sizeof(WAVEHDR));
        waveInAddBuffer(waveIn_, &headers_[i], sizeof(WAVEHDR));
    }
    result = waveInStart(waveIn_);
    if (result != MMSYSERR_NOERROR) {
        for (size_t i = 0; i < kBufferCount; ++i) {
            if (headers_[i].dwFlags & WHDR_PREPARED) {
                waveInUnprepareHeader(waveIn_, &headers_[i], sizeof(WAVEHDR));
            }
        }
        waveInClose(waveIn_);
        waveIn_ = nullptr;
        EnterCriticalSection(&lock_);
        error_ = "waveInStart failed (code " + std::to_string(static_cast<int>(result)) + ")";
        LeaveCriticalSection(&lock_);
        return false;
    }

    running_.store(true);
    pollThread_ = CreateThread(nullptr, 0, &Microphone::PollProc, this, 0, nullptr);
    if (!pollThread_) {
        running_.store(false);
        waveInStop(waveIn_);
        waveInReset(waveIn_);
        for (size_t i = 0; i < kBufferCount; ++i) {
            if (headers_[i].dwFlags & WHDR_PREPARED) {
                waveInUnprepareHeader(waveIn_, &headers_[i], sizeof(WAVEHDR));
            }
        }
        waveInClose(waveIn_);
        waveIn_ = nullptr;
        EnterCriticalSection(&lock_);
        error_ = "cannot create microphone polling thread";
        LeaveCriticalSection(&lock_);
        return false;
    }
    return true;
}

void Microphone::Stop()
{
    if (!running_.exchange(false)) return;
    if (pollThread_) {
        WaitForSingleObject(pollThread_, 1000);
        CloseHandle(pollThread_);
        pollThread_ = nullptr;
    }
    HWAVEIN handle = waveIn_;
    waveIn_ = nullptr;
    if (handle) {
        waveInStop(handle);
        waveInReset(handle);
        for (size_t i = 0; i < kBufferCount; ++i) {
            if (headers_[i].dwFlags & WHDR_PREPARED) {
                waveInUnprepareHeader(handle, &headers_[i], sizeof(WAVEHDR));
            }
        }
        waveInClose(handle);
    }
}

void Microphone::PollLoop()
{
    while (running_.load()) {
        bool processed = false;
        for (size_t i = 0; i < kBufferCount; ++i) {
            WAVEHDR& header = headers_[i];
            if (!(header.dwFlags & WHDR_DONE)) continue;
            processed = true;
            if (header.dwBytesRecorded > 0) {
                PushSamples(reinterpret_cast<const int16_t*>(header.lpData),
                            static_cast<size_t>(header.dwBytesRecorded / sizeof(int16_t)));
            }
            header.dwBytesRecorded = 0;
            header.dwFlags &= ~WHDR_DONE;
            if (running_.load() && waveIn_) {
                waveInAddBuffer(waveIn_, &header, sizeof(WAVEHDR));
            }
        }
        Sleep(processed ? 2 : 8);
    }
}

void Microphone::PushSamples(const int16_t* samples, size_t count)
{
    if (!samples || count == 0) return;
    double sumSquares = 0.0;
    for (size_t i = 0; i < count; ++i) {
        double v = static_cast<double>(samples[i]);
        sumSquares += v * v;
    }
    double instLevel = std::sqrt(sumSquares / static_cast<double>(count)) / 32768.0;
    instLevel = std::min(1.0, std::max(0.0, instLevel));

    EnterCriticalSection(&lock_);
    const size_t capacity = ring_.size();
    if (count >= capacity) {
        std::memcpy(ring_.data(), samples + (count - capacity), capacity * sizeof(int16_t));
        ringWrite_ = 0;
        ringFilled_ = capacity;
    } else {
        size_t first = std::min(count, capacity - ringWrite_);
        std::memcpy(ring_.data() + ringWrite_, samples, first * sizeof(int16_t));
        if (first < count) {
            std::memcpy(ring_.data(), samples + first, (count - first) * sizeof(int16_t));
        }
        ringWrite_ = (ringWrite_ + count) % capacity;
        ringFilled_ = std::min(capacity, ringFilled_ + count);
    }
    level_ = level_ * 0.65 + instLevel * 0.35;
    totalSamples_ += count;
    ++chunks_;
    LeaveCriticalSection(&lock_);
}

Microphone::Status Microphone::GetStatus() const
{
    Status status;
    status.running = running_.load();
    status.sampleRate = kSampleRate;
    status.channels = 1;
    status.bits = 16;
    EnterCriticalSection(&lock_);
    status.device = device_;
    status.error = error_;
    status.level = level_;
    status.totalSamples = totalSamples_;
    status.chunks = chunks_;
    status.bufferedSeconds = static_cast<double>(ringFilled_) / static_cast<double>(kSampleRate);
    LeaveCriticalSection(&lock_);
    return status;
}

std::string Microphone::LastError() const
{
    EnterCriticalSection(&lock_);
    std::string result = error_;
    LeaveCriticalSection(&lock_);
    return result;
}

bool Microphone::BuildWav(size_t maxSeconds, std::vector<uint8_t>& out, std::string& error) const
{
    std::vector<int16_t> samples;
    uint32_t rate = kSampleRate;
    {
        EnterCriticalSection(&lock_);
        size_t want = std::min<size_t>(ringFilled_, std::max<size_t>(maxSeconds, 1) * kSampleRate);
        if (want == 0) {
            error = running_.load() ? "no audio captured yet" : "microphone is not listening";
            LeaveCriticalSection(&lock_);
            return false;
        }
        samples.resize(want);
        size_t capacity = ring_.size();
        size_t start = (ringWrite_ + capacity - want) % capacity;
        size_t first = std::min(want, capacity - start);
        std::memcpy(samples.data(), ring_.data() + start, first * sizeof(int16_t));
        if (first < want) {
            std::memcpy(samples.data() + first, ring_.data(), (want - first) * sizeof(int16_t));
        }
        LeaveCriticalSection(&lock_);
    }

    uint32_t dataSize = static_cast<uint32_t>(samples.size() * sizeof(int16_t));
    uint32_t riffSize = 36u + dataSize;
    uint16_t channels = 1;
    uint16_t bits = 16;
    uint32_t byteRate = rate * channels * bits / 8;
    uint16_t blockAlign = static_cast<uint16_t>(channels * bits / 8);

    out.clear();
    out.reserve(44 + dataSize);
    auto append = [&](const void* data, size_t size) {
        const uint8_t* bytes = static_cast<const uint8_t*>(data);
        out.insert(out.end(), bytes, bytes + size);
    };
    append("RIFF", 4);
    append(&riffSize, 4);
    append("WAVE", 4);
    append("fmt ", 4);
    uint32_t fmtSize = 16;
    append(&fmtSize, 4);
    uint16_t format = 1;
    append(&format, 2);
    append(&channels, 2);
    append(&rate, 4);
    append(&byteRate, 4);
    append(&blockAlign, 2);
    append(&bits, 2);
    append("data", 4);
    append(&dataSize, 4);
    if (!samples.empty()) append(samples.data(), samples.size() * sizeof(int16_t));
    return true;
}

} // namespace moonloader
