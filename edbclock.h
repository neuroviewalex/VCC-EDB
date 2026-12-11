#pragma once
#include <cstdint>
#include <cmath>

// VCC-EDB timing candidate. Exact EDB clock specification and 8960 tick
// resolution follow Brian Holman's VCC Plus 3.9.0 build 82 design.
namespace edbclock {
constexpr std::uint64_t master_hz = 14318180;
constexpr std::uint64_t resolution = 8960;
constexpr std::uint64_t tick_hz = master_hz * resolution;
constexpr unsigned multiplier = 140; // relative to slow CPU clock
constexpr std::uint64_t fast_ticks = 8 * resolution / 70;
constexpr std::uint64_t cpu_hz = tick_hz / fast_ticks;
constexpr double slow_mhz = static_cast<double>(master_hz) / 16000000.0;
static_assert(fast_ticks == 1024 && cpu_hz == 125284075, "EDB timing");
constexpr unsigned effective_multiplier(bool doubled, bool overclock,
                                        unsigned configured, unsigned turbo) {
    return !doubled ? 1u : (overclock && configured == multiplier)
        ? multiplier : (overclock ? configured : 2u) * turbo;
}
// Bridge existing nanosecond event slices to the integer EDB timebase.
// Keep sub-tick conversion residual; CPU instruction debt remains in CPUCycle.
// This is NOT a replacement for the existing peripheral scheduler.
class SliceClock {
    double residual_ = 0.0;
public:
    void reset() { residual_ = 0.0; }
    double cycles(double ns) {
        if (ns <= 0.0) return 0.0;
        const double exact = ns * (static_cast<double>(tick_hz) / 1.0e9) + residual_;
        const auto whole = static_cast<std::uint64_t>(std::floor(exact));
        residual_ = exact - static_cast<double>(whole);
        return static_cast<double>(whole) / fast_ticks;
    }
};

// Relative integer deadlines avoid overflow and preserve phase across rebase.
// A rational period distributes sub-tick residue across successive events.
using Tick = std::uint64_t;
constexpr unsigned field_lines = 262;
constexpr unsigned field_hz = 60;
struct RasterSlice { Tick active, sync; };
// Exact integer division with rational carry. The retained Windows raster
// model is 262 lines at 60 Hz; HSYNC occupies 5 microseconds per line.
class RasterClock {
    Tick linePhase_ = 0, syncPhase_ = 0;
public:
    void reset() { linePhase_ = syncPhase_ = 0; }
    RasterSlice next() {
        const Tick lineSum = tick_hz + linePhase_;
        const Tick line = lineSum / (field_hz * field_lines);
        linePhase_ = lineSum % (field_hz * field_lines);
        const Tick syncSum = tick_hz * 5 + syncPhase_;
        const Tick sync = syncSum / 1000000;
        syncPhase_ = syncSum % 1000000;
        return {line - sync, sync};
    }
};
// Four VSYNC and three post-VSYNC lines precede the display layout.
constexpr unsigned trailing_blank(unsigned topOff, unsigned top,
                                   unsigned active, unsigned bottom) {
    const auto used = 7u + topOff + top + active + bottom;
    return used < field_lines ? field_lines - used : 0;
}
constexpr Tick slow_ticks = 16 * resolution;
class Deadline {
    Tick numerator_ = 0, denominator_ = 1, phase_ = 0, remaining_ = 0;
public:
    void arm(Tick numerator, Tick denominator = 1) {
        numerator_ = numerator; denominator_ = denominator ? denominator : 1;
        phase_ = 0; reload();
    }
    void disable() { numerator_ = remaining_ = phase_ = 0; denominator_ = 1; }
    bool active() const { return numerator_ != 0; }
    bool due() const { return active() && remaining_ == 0; }
    Tick remaining() const { return remaining_; }
    void advance(Tick elapsed) {
        if (active()) remaining_ = elapsed >= remaining_ ? 0 : remaining_ - elapsed;
    }
    void reload() {
        if (!active()) return;
        const Tick sum = numerator_ + phase_;
        remaining_ = sum / denominator_;
        phase_ = sum % denominator_;
        if (remaining_ == 0) remaining_ = 1;
    }
};

// Signed CPU-time credit retains fractional cycles and complete-instruction
// overshoot in master ticks, including across a guest clock-speed change.
class Timeline {
    double fraction_ = 0.0;
    std::int64_t credit_ = 0;
public:
    void reset() { fraction_ = 0; credit_ = 0; }
    Tick quantize(double ns) {
        if (ns <= 0) return 0;
        const double exact = ns * (static_cast<double>(tick_hz) / 1.0e9) + fraction_;
        const auto whole = static_cast<Tick>(std::floor(exact));
        fraction_ = exact - static_cast<double>(whole);
        return whole;
    }
    int budget(Tick elapsed, Tick cycle_ticks) const {
        const auto available = static_cast<std::int64_t>(elapsed) + credit_;
        return available > 0 ? static_cast<int>(available / static_cast<std::int64_t>(cycle_ticks)) : 0;
    }
    Tick finish(Tick planned, Tick cycle_ticks, int requested, int unused, bool yielded) {
        const auto executed = static_cast<std::int64_t>(requested) - unused;
        const auto spent = executed * static_cast<std::int64_t>(cycle_ticks);
        Tick elapsed = planned;
        if (yielded) {
            const auto needed = spent - credit_;
            elapsed = needed <= 0 ? 0 : static_cast<Tick>(needed);
            if (elapsed > planned) elapsed = planned;
        }
        credit_ += static_cast<std::int64_t>(elapsed) - spent;
        return elapsed;
    }
    std::int64_t credit() const { return credit_; }
};
}
