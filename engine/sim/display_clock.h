#pragma once
// The clock of the main loop: it runs the simulation's ticks from a monotonic clock, and tells a
// picture drawn now how far into the next tick it is drawn.
//
// The simulation runs a fixed number of ticks a second (70 for the original games) whatever the
// display does; the display presents at its own rate (60, 144 or 30 pictures a second, or as fast
// as the pictures are made without vsync). Each pass of the loop reads the clock once: the time
// since the last pass is added to what the simulation carries, the whole ticks in it are run (at
// most `most_ticks` in a pass: the rest of a long stall is dropped, so that the game never
// spirals trying to catch up), and what is left over, under a tick, is the part of the next tick
// gone by. A picture drawn in that pass is drawn that part of the way between the last two ticks
// (`sub_tick`), a tick late, so that what it shows moves on by the time between two presents and
// not by whole ticks: at 60 pictures a second and 70 ticks a picture shows 7/6 of a tick more than
// the last, every time, where whole ticks would give one, then one, ..., then two.
//
// The part is taken when the pass reads the clock, just before the picture is drawn and
// presented, and nothing else: it is never fed back into the simulation, which runs whole ticks
// only and is the same whatever the display does (a replay, a walk and a recording run the same
// ticks with pictures between them or none). With drawing between the ticks off, every picture is
// drawn at its last tick (`at_tick`), as headless runs, shots and tests always draw.

#include "sim/simulation.h"

#include <cstdint>

namespace starspeed::sim {

/// A picture drawn at the last tick itself, not between it and the next (65536 65536ths).
inline constexpr std::int32_t at_tick = 65536;

class display_clock {
public:
    /// The clock of `sim`, which outlives it; with `between_ticks` pictures are drawn between the
    /// ticks.
    explicit display_clock(simulation& sim, bool between_ticks = true)
        : sim_(&sim), between_(between_ticks) {}

    /// Sets the clock going at `now_ns` (on a monotonic clock): the first pass counts from there.
    void start(std::uint64_t now_ns);
    /// A pass of the loop at `now_ns`: runs the ticks due since the last pass (or since `start`; a
    /// first pass with neither only sets the clock going), at most `most_ticks`, and returns how
    /// many ran. A time before the last pass's is taken as no time.
    int pass(std::uint64_t now_ns, int most_ticks = 8);

    /// For a picture drawn now (after a pass): the part of the next tick gone by, 0 to 65535, or
    /// `at_tick` where pictures are not drawn between the ticks.
    std::int32_t sub_tick() const;

    /// Whether pictures are drawn between the ticks ([video] interpolation).
    bool between_ticks() const { return between_; }
    void set_between_ticks(bool on) { between_ = on; }

    /// The time a picture drawn now shows, in 65536ths of a tick: the ticks run since the clock was
    /// set going and the part of the next one. (What is shown is a tick behind it.)
    std::int64_t shown() const;
    /// The ticks run since the clock was set going.
    std::int64_t ticks() const { return ticks_; }

private:
    simulation* sim_;
    bool between_ = true;
    bool started_ = false;
    std::uint64_t last_ = 0;
    std::int64_t ticks_ = 0;
};

} // namespace starspeed::sim
