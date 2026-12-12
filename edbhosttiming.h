#pragma once
#include <cstdint>
namespace edbhost {
// Host QPC deadlines are independent of guest time and audio-device clocks.
class Pacer {
    std::int64_t frequency_ = 0, phase_ = 0, deadline_ = 0;
public:
    void reset(std::int64_t frequency) {
        frequency_=frequency; phase_=deadline_=0;
    }
    std::int64_t next(std::int64_t start, unsigned fields=1) {
        if (!fields) fields=1;
        const auto numerator = frequency_*fields + phase_;
        const auto duration = numerator/60;
        phase_=numerator%60;
        const auto lag=start-deadline_;
        const auto anchor=deadline_ && lag>=0 && lag<duration ? deadline_ : start;
        return deadline_=anchor+duration;
    }
};

// Absolute byte accounting for DirectSound's modulo play cursor. Prefill
// silence is counted as queued data, and no producer write can enter the
// hardware's protected play-to-write interval.
class AudioRing {
    std::uint32_t capacity_=0, lastPlay_=0;
    std::uint64_t produced_=0, consumed_=0;
public:
    enum class Result { write, full, underrun };
    void prime(std::uint32_t capacity, std::uint32_t lead) {
        capacity_=capacity; lastPlay_=0; consumed_=0; produced_=lead;
    }
    bool advance(std::uint32_t play) {
        if (!capacity_ || play>=capacity_) return false;
        consumed_+=(static_cast<std::uint64_t>(play)+capacity_-lastPlay_)%capacity_;
        lastPlay_=play;
        return consumed_<=produced_;
    }
    Result plan(std::uint32_t play, std::uint32_t safeWrite, std::uint32_t bytes,
                std::uint32_t reserve) const {
        if (!capacity_ || play>=capacity_ || safeWrite>=capacity_ ||
            consumed_>produced_) return Result::underrun;
        const auto queued=produced_-consumed_;
        const auto protectedBytes=(static_cast<std::uint64_t>(safeWrite)+capacity_-play)%capacity_;
        if (queued<=protectedBytes || queued>=capacity_) return Result::underrun;
        if (queued+bytes+reserve>capacity_) return Result::full;
        return Result::write;
    }
    std::uint32_t offset() const { return capacity_ ? static_cast<std::uint32_t>(produced_%capacity_) : 0; }
    void commit(std::uint32_t bytes) { produced_+=bytes; }
};
}
