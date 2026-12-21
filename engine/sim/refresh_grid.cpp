#include "sim/refresh_grid.h"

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
    anchor_ = 0;
    anchor_no_ = 0;
    spread_ = 0;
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
    if (!started_) {
        started_ = true;
        anchor_ = at;
        anchor_no_ = 0;
        // (Taken as far off as can be until presents say otherwise.)
        spread_ = p / 4;
        seen_ = 1;
        return;
    }
    const std::int64_t n = refreshes_to(at);
    const std::int64_t grid_at = static_cast<std::int64_t>(anchor_) + n * p;
    const std::int64_t off = static_cast<std::int64_t>(at) - grid_at; // within half a refresh
    anchor_ = static_cast<std::uint64_t>(grid_at + off / 8);
    anchor_no_ += n;
    spread_ += ((off < 0 ? -off : off) - spread_) / 8;
    if (seen_ < presents_to_lock)
        ++seen_;
}

bool refresh_grid::locked() const {
    return started_ && seen_ >= presents_to_lock &&
           spread_ < static_cast<std::int64_t>(period_) / 10;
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
    return from_display && grid.locked() ? grid.expected_display(woke) : woke;
}

} // namespace starspeed::sim
