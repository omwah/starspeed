#include "sim/refresh_grid.h"

#include <algorithm>

namespace starspeed::sim {

void refresh_grid::set_period(std::uint64_t ns) {
    const std::uint64_t p = ns > 0 ? ns : 1'000'000'000 / 60;
    if (p == period_)
        return;
    period_ = p;
    reset();
}

void refresh_grid::reset() {
    started_ = false;
    locked_ = false;
    anchor_ = 0;
    anchor_no_ = 0;
    spread_ = 0;
    last_ = 0;
    seen_ = 0;
}

std::int64_t refresh_grid::refreshes_to(std::uint64_t t) const {
    const auto p = static_cast<std::int64_t>(period_);
    const std::int64_t d = t >= anchor_ ? static_cast<std::int64_t>(t - anchor_)
                                        : -static_cast<std::int64_t>(anchor_ - t);
    // (Rounded to the nearest, halves away from the anchor's side below.)
    return d >= 0 ? (d + p / 2) / p : -((-d + p / 2 - 1) / p);
}

void refresh_grid::presented(std::uint64_t at) {
    const auto p = static_cast<std::int64_t>(period_);
    // (A present after a long gap, or one before the last, starts the grid again.)
    if (started_ && (at < last_ || at - last_ > period_ * stale_after))
        reset();
    if (!started_) {
        started_ = true;
        anchor_ = at;
        anchor_no_ = 0;
        // (Taken as far off as can be until presents say otherwise.)
        spread_ = p / 4;
        seen_ = 1;
        last_ = at;
        return;
    }
    last_ = at;
    const std::int64_t n = refreshes_to(at);
    const std::int64_t grid_at = static_cast<std::int64_t>(anchor_) + n * p;
    const std::int64_t off = static_cast<std::int64_t>(at) - grid_at; // within half a refresh
    anchor_ = static_cast<std::uint64_t>(grid_at + off / 8);
    anchor_no_ += n;
    spread_ += ((off < 0 ? -off : off) - spread_) / 8;
    if (seen_ < presents_to_lock)
        ++seen_;
    // (Locked under a tenth of a refresh, let go over a fifth.)
    if (!locked_)
        locked_ = seen_ >= presents_to_lock && spread_ < p / 10;
    else if (spread_ > p / 5)
        locked_ = false;
}

bool refresh_grid::locked(std::uint64_t now) const {
    return locked_ && (now <= last_ || now - last_ <= period_ * stale_after);
}

std::uint64_t refresh_grid::expected_display(std::uint64_t now) const {
    const auto p = static_cast<std::int64_t>(period_);
    return static_cast<std::uint64_t>(static_cast<std::int64_t>(anchor_) +
                                      (refreshes_to(now) + 1) * p);
}

std::int64_t refresh_grid::refresh_number(std::uint64_t now) const {
    return anchor_no_ + refreshes_to(now) + 1;
}

bool present_waited(std::uint64_t began, std::uint64_t ended, std::uint64_t period) {
    return ended > began && ended - began >= period / 16;
}

std::uint64_t drawn_time(const refresh_grid& grid, bool from_display, std::uint64_t woke) {
    return from_display && grid.locked(woke) ? grid.expected_display(woke) : woke;
}

std::uint64_t pass_clock::next(std::uint64_t woke, std::uint64_t asked, std::uint64_t period) {
    if (!started_) {
        started_ = true;
        woke_ = woke;
        at_ = asked;
        return at_;
    }
    const std::uint64_t gone = woke > woke_ ? woke - woke_ : 0;
    woke_ = std::max(woke_, woke);
    // (On by at least half the time gone, or half a refresh where more went by; by at most the
    // time gone, or a refresh where less went by, and half a refresh more.)
    // (A pass that asks for the very time the clock stands at, the same refresh as the last, is
    // not pushed on by the least: passes that run nothing would push it on and on.)
    const std::uint64_t most = at_ + std::max(gone, period) + period / 2;
    const std::uint64_t least = asked == at_ ? at_ : at_ + std::min(gone, period) / 2;
    at_ = std::clamp(asked, least, most);
    return at_;
}

std::uint64_t next_tick_wall(const refresh_grid& grid, bool from_display, std::uint64_t woke,
                             std::uint64_t run_to, std::uint64_t until_next_tick) {
    const std::uint64_t tick = run_to + until_next_tick;
    if (!from_display || !grid.locked(woke))
        return woke + until_next_tick;
    return std::max(woke, grid.first_reaching(tick));
}

std::uint64_t refresh_grid::first_reaching(std::uint64_t target) const {
    const auto p = static_cast<std::int64_t>(period_);
    const std::int64_t d = target >= anchor_ ? static_cast<std::int64_t>(target - anchor_)
                                             : -static_cast<std::int64_t>(anchor_ - target);
    // (The first refresh at or after the target is anchor + k refreshes; `refreshes_to` rounds a
    // time of half a refresh before anchor + (k - 1) refreshes to it.)
    const std::int64_t k = d >= 0 ? (d + p - 1) / p : -((-d) / p);
    return static_cast<std::uint64_t>(static_cast<std::int64_t>(anchor_) + (k - 1) * p - p / 2);
}

} // namespace starspeed::sim
