#pragma once
// When a pass of the main loop draws a picture, and how long the loop waits before its next pass.
//
// The simulation runs its ticks at a fixed rate whatever the display does (`simulation::advance`).
// A pass draws and presents only when something on display may have changed: a tick ran, input was
// fed, the window was shown, uncovered, resized or lost its device, or what is on display moves
// between the ticks (a view drawn at the display's rate). Otherwise the picture would be the same
// one again, and the pass only waits for the next tick. Nothing is drawn while the window is
// minimised, hidden or covered: the present could block for good, and the loop goes on by the
// ticks alone.
//
// With vsync the present has waited for the display's refresh, and the loop goes on at once (it is
// held to at most four passes a refresh, in case a present does not wait, as some window systems
// do while the window is hidden). Without it (the low-latency choice, or a display that cannot
// sync), the loop waits until the next tick is due, or, while what is on display moves between
// the ticks, until the next refresh of the display, whichever comes first.

#include <cstdint>

namespace starspeed::sim {

/// What a pass of the main loop saw.
struct loop_pass {
    int ticks_run = 0;                ///< ticks the simulation ran in it
    bool input = false;               ///< input was fed to the game (or the readout switched)
    bool window_changed = false;      ///< the window was shown, uncovered, resized or reset
    bool moves_between_ticks = false; ///< what is on display changes between the ticks
    bool first = false;               ///< the loop's first pass
    /// The window can be seen: not minimised, hidden or covered by others. While it cannot, no
    /// pass draws (a present may then not return for a long time, or ever, on some window systems,
    /// and the ticks, the sound and the music must go on); the passes wait for the ticks.
    bool visible = true;
};

/// Whether the pass draws and presents a picture: never while the window cannot be seen; else
/// when anything may have changed. (The window shown again counts as changed.)
bool pass_draws(const loop_pass& pass);

/// How pictures reach the display.
struct display_pacing {
    bool vsync = false;           ///< a present waits for the display's refresh
    std::uint64_t refresh_ns = 0; ///< the display's refresh interval (0: unknown, 1/60 s)
};

/// The display's refresh interval, 1/60 s where it is not known.
std::uint64_t refresh_or_usual(const display_pacing& pacing);

/// The most a pass waits for anything (so that the window's events are seen): 50 ms.
inline constexpr std::uint64_t longest_wait_ns = 50'000'000;

/// The time (on the loop's clock, ns) until which the loop waits after a pass that ended at `now`:
/// `drew` says whether it presented a picture, `moves_between_ticks` whether what is on display
/// changes between the ticks, `next_tick_at` the time the next tick is due (the time the
/// simulation was last advanced to, plus `simulation::until_next_tick`) and
/// `last_drawn` when the last pass that drew began to draw (this pass, if it drew; 0: none yet).
/// `now` itself is no wait. With vsync a pass that drew waits only where its drawing and present
/// took less than a quarter of a refresh (a present that did not wait).
std::uint64_t wait_until(const display_pacing& pacing, bool drew, bool moves_between_ticks,
                         std::uint64_t now, std::uint64_t next_tick_at, std::uint64_t last_drawn);

} // namespace starspeed::sim
