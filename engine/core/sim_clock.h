#pragma once

#include <chrono>
#include <cstdint>

namespace starspeed::core {

/// One frame of the original game's 70 Hz timer (a VGA vertical retrace).
/// Rules that the original expressed as "N frames" are written with this unit
/// so they keep their meaning when the simulation rate is changed.
using original_frames = std::chrono::duration<std::int64_t, std::ratio<1, 70>>;

/// The simulation rate: converts durations to a whole number of ticks.
///
/// The simulation is a fixed-step loop. The default is 70 Hz, the rate the
/// original ran at, and at that rate every `original_frames` duration converts
/// to exactly that many ticks (this is what the component-exact tests rely on).
/// At other rates durations are rounded to the nearest tick, and any non-zero
/// duration lasts at least one tick.
class sim_clock {
public:
    static constexpr std::int64_t default_rate_hz = 70;

    /// @throws std::invalid_argument if @p rate_hz is not positive.
    explicit sim_clock(std::int64_t rate_hz = default_rate_hz);

    std::int64_t rate_hz() const noexcept { return rate_hz_; }

    /// Length of one tick.
    std::chrono::nanoseconds tick_length() const noexcept;

    /// Converts any duration to ticks (see the class comment for rounding).
    /// The arithmetic is exact rational integer math, so `original_frames`
    /// convert without the error a nanosecond conversion would introduce.
    template <class Rep, class Period>
    std::int64_t to_ticks(std::chrono::duration<Rep, Period> d) const noexcept {
        return scale(static_cast<std::int64_t>(d.count()) * Period::num * rate_hz_, Period::den);
    }

private:
    /// Rounds num/den to the nearest tick; non-zero values last at least one tick.
    static std::int64_t scale(std::int64_t num, std::int64_t den) noexcept;

    std::int64_t rate_hz_;
};

}  // namespace starspeed::core
