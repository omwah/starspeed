#pragma once
// When the display's refreshes come, as the loop can tell them: the time a picture drawn now is
// expected to be shown at.
//
// SDL's renderer and its GPU API tell no time of presentation, so the refreshes are found from the
// presents that waited for one (vsync): such a present comes back just after a refresh, late by
// what the window system and the scheduler add, which varies from present to present (about 1.7 ms
// on a real display, against 0.4 ms at the display itself, and now and then several ms more). The
// grid keeps the refreshes as a time and the display's refresh interval, follows each present back
// by an eighth of how far it came from the grid (so that the varying lateness is averaged away and
// a display a little off its stated rate is followed), and keeps how far the presents come from it
// on average. It locks once that is under a tenth of a refresh, after enough presents, and lets go
// only when it is over a fifth (so that a present now and then much later than the others does not
// make it lock and let go over and over), or when no present has waited for a refresh for 120
// refreshes (a hidden or covered window, vsync gone, the machine suspended: a present after such a
// gap starts the grid again). A picture drawn at `now` is then expected at the refresh after the
// one nearest `now` (`expected_display`): the loop, which wakes just after a refresh, is half a
// refresh from either edge of that rule, so the lateness of a wake does not move the picture to
// another refresh.
//
// With vsync off, or presents that do not wait (they come back at no refresh), the grid does not
// lock, and nothing is expected of it.

#include <cstdint>

namespace starspeed::sim {

class refresh_grid {
public:
    /// The display's refresh interval (ns; 0 is taken as 1/60 s). A change of it starts the grid
    /// again.
    void set_period(std::uint64_t ns);
    std::uint64_t period() const { return period_; }

    /// A present that waited for the display's refresh came back at `at` (on the loop's clock).
    void presented(std::uint64_t at);
    /// Forgets the refreshes seen (vsync turned off).
    void reset();

    /// Whether the refreshes are known well enough at `now` to say when a picture will be shown:
    /// locked, and a present waited for a refresh within the last `stale_after` refreshes.
    bool locked(std::uint64_t now) const;
    /// The refresh a picture drawn at `now` is expected to be shown at: the one after the refresh
    /// nearest `now`. Only meaningful while `locked`.
    std::uint64_t expected_display(std::uint64_t now) const;
    /// The number of that refresh, counted on from the grid's first (consecutive refreshes have
    /// consecutive numbers, while the grid is not started again).
    std::int64_t refresh_number(std::uint64_t now) const;
    /// The time from which `expected_display` is `target` or after: half a refresh before the
    /// refresh before the first refresh at or after `target` (below the grid's anchor, a
    /// nanosecond after the first such time).
    std::uint64_t first_reaching(std::uint64_t target) const;

    /// How many presents in a row must have been seen before the grid is locked.
    static constexpr int presents_to_lock = 16;
    /// The refreshes with no present that waited after which the grid is not locked.
    static constexpr int stale_after = 120;

private:
    /// The refreshes from the anchor to the refresh nearest `t` (negative before it).
    std::int64_t refreshes_to(std::uint64_t t) const;

    std::uint64_t period_ = 1'000'000'000 / 60;
    bool started_ = false;
    bool locked_ = false;
    std::uint64_t anchor_ = 0;   ///< a refresh, as the grid now has it
    std::int64_t anchor_no_ = 0; ///< its number
    std::int64_t spread_ = 0;    ///< how far presents come from the grid, on average (ns)
    std::uint64_t last_ = 0;     ///< when the last present that waited came back
    int seen_ = 0; ///< presents seen since the grid was started (up to presents_to_lock)
};

/// Whether a present that began at `began` and came back at `ended` waited for a refresh of
/// `period` ns (it took a sixteenth of one or more; one that found room in the queue comes back at
/// once, at no refresh, and says nothing of them).
bool present_waited(std::uint64_t began, std::uint64_t ended, std::uint64_t period);

/// The time the loop would run the simulation to in a pass that woke at `woke`, and so the time
/// the picture drawn in it shows (a tick behind it, between the ticks): with `from_display`
/// (smooth motion on, vsync working) and the grid locked, the refresh the picture is expected to
/// be shown at, so that what moves moves by the time between the refreshes it is shown at;
/// otherwise the time it woke, as without a grid. (Only when the ticks are run is chosen: what
/// they do is not.) `pass_clock` takes it there over a few passes where it jumps.
std::uint64_t drawn_time(const refresh_grid& grid, bool from_display, std::uint64_t woke);

/// The time the simulation is run to, pass after pass, towards the time asked for (`drawn_time`):
/// never back, and on from the last pass by at least half the time between the two wakes (half a
/// refresh of `period` at most; not at all where the time asked is the very time it stands at) and
/// by at most that time (a refresh at least) and half a refresh. Where the time asked for jumps
/// (the grid locks, lets go or is started again: about a refresh either way) the clock goes there
/// over two or three passes, never standing still and never running two refreshes at once; while it
/// does not, the clock is the time asked for.
class pass_clock {
public:
    std::uint64_t next(std::uint64_t woke, std::uint64_t asked, std::uint64_t period);

private:
    bool started_ = false;
    std::uint64_t woke_ = 0, at_ = 0;
};

/// When (on the loop's clock) a pass that woke at `woke` and ran the simulation to `run_to` wakes
/// for the next tick, due `until_next_tick` after `run_to`: the first time at which the time a
/// pass runs to (`drawn_time` with `from_display`) reaches the tick. With the grid locked that is
/// half a refresh before the refresh before the first refresh at or after the tick (the time
/// asked goes by whole refreshes; waking sooner would run no tick, and wake again and again);
/// otherwise the run time follows the wake, and the tick is due that long after it. Never before
/// `woke`.
std::uint64_t next_tick_wall(const refresh_grid& grid, bool from_display, std::uint64_t woke,
                             std::uint64_t run_to, std::uint64_t until_next_tick);

} // namespace starspeed::sim
