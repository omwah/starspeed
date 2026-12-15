#pragma once

#include "ext/event_bus.h"
#include "sim/schedule.h"
#include "sim/world.h"

#include <chrono>
#include <cstdint>

namespace starspeed::sim {

/// Published before the systems of a tick run. `tick` is the number of the
/// tick about to run (the first tick is 0).
struct tick_begin {
    std::uint64_t tick;
};
/// Published after the systems of a tick ran. `tick` is the tick just run.
struct tick_end {
    std::uint64_t tick;
};

/// Drives the world at a fixed rate.
///
/// Real elapsed time is fed to `advance`, which runs as many whole ticks as
/// it covers. Time is tracked exactly (in rate-scaled integer units, so a
/// 70 Hz tick is exactly 1/70 s, not a rounded number of nanoseconds), which
/// keeps long runs in step with the original's frame count.
class simulation {
public:
    simulation(world& w, schedule& s, ext::event_bus& events)
        : world_(&w), schedule_(&s), events_(&events) {}

    /// Runs exactly one tick.
    void step();

    /// Runs the ticks covered by `elapsed` (plus any time carried over).
    /// At most `max_ticks` run; surplus time is dropped so a long stall does
    /// not make the game spiral trying to catch up.
    /// @return the number of ticks run.
    int advance(std::chrono::nanoseconds elapsed, int max_ticks = 8);

    /// How far through the next tick we are, 0.0 <= x < 1.0 (for interpolated drawing).
    double fraction() const;
    /// The same in 65536ths, 0 to 65535, exactly (rounded down): what a picture drawn now takes
    /// for the part of the next tick gone by.
    std::int32_t part_of_tick() const;

    /// The time still to go before the next tick is due (at least 1 ns, at most a tick), so that
    /// a loop with nothing to do can wait for it.
    std::chrono::nanoseconds until_next_tick() const;

private:
    static constexpr std::int64_t ns_per_second = 1'000'000'000;

    world* world_;
    schedule* schedule_;
    ext::event_bus* events_;
    // Accumulated time in units of (1 / rate_hz) ns... i.e. ns * rate_hz; one tick = 1e9.
    std::int64_t carry_ = 0;
};

} // namespace starspeed::sim
