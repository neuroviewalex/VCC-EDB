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
}
