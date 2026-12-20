#pragma once

#include <windows.h>

#include <atomic>
#include <cstdint>

namespace moonloader {

struct PerfCounter {
    std::atomic<uint64_t> count{0};
    std::atomic<uint64_t> totalMicros{0};
    std::atomic<uint64_t> maxMicros{0};

    void Add(uint64_t micros)
    {
        count.fetch_add(1, std::memory_order_relaxed);
        totalMicros.fetch_add(micros, std::memory_order_relaxed);
        uint64_t previous = maxMicros.load(std::memory_order_relaxed);
        while (micros > previous &&
               !maxMicros.compare_exchange_weak(previous, micros, std::memory_order_relaxed)) {
        }
    }

    void Reset()
    {
        count.store(0, std::memory_order_relaxed);
        totalMicros.store(0, std::memory_order_relaxed);
        maxMicros.store(0, std::memory_order_relaxed);
    }

    double AverageMs() const
    {
        uint64_t c = count.load(std::memory_order_relaxed);
        if (!c) return 0.0;
        return static_cast<double>(totalMicros.load(std::memory_order_relaxed)) / static_cast<double>(c) / 1000.0;
    }

    double MaxMs() const
    {
        return static_cast<double>(maxMicros.load(std::memory_order_relaxed)) / 1000.0;
    }
};

struct PerfStats {
    PerfCounter tick;
    PerfCounter gameplayPoll;
    PerfCounter scmInvoke;

    static PerfStats& Instance()
    {
        static PerfStats stats;
        return stats;
    }

    void Reset()
    {
        tick.Reset();
        gameplayPoll.Reset();
        scmInvoke.Reset();
    }
};

inline uint64_t PerfNowMicros()
{
    static const LARGE_INTEGER frequency = []() {
        LARGE_INTEGER value{};
        QueryPerformanceFrequency(&value);
        return value;
    }();
    LARGE_INTEGER counter{};
    QueryPerformanceCounter(&counter);
    if (frequency.QuadPart <= 0) return 0;
    return static_cast<uint64_t>((counter.QuadPart * 1000000ULL) / static_cast<uint64_t>(frequency.QuadPart));
}

class ScopedPerfTimer {
public:
    explicit ScopedPerfTimer(PerfCounter& counter) : counter_(counter), start_(PerfNowMicros()) {}
    ~ScopedPerfTimer()
    {
        uint64_t end = PerfNowMicros();
        counter_.Add(end >= start_ ? end - start_ : 0);
    }
    ScopedPerfTimer(const ScopedPerfTimer&) = delete;
    ScopedPerfTimer& operator=(const ScopedPerfTimer&) = delete;

private:
    PerfCounter& counter_;
    uint64_t start_;
};

} // namespace moonloader
