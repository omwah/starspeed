#include "sim/frame_pacing.h"

#include <algorithm>

namespace starspeed::sim {

bool pass_draws(const loop_pass& pass) {
    if (!pass.visible)
        return false;
    return pass.first || pass.ticks_run > 0 || pass.input || pass.window_changed ||
           pass.moves_between_ticks;
}

std::uint64_t refresh_or_usual(const display_pacing& pacing) {
    constexpr std::uint64_t sixtieth = 1'000'000'000 / 60;
    return pacing.refresh_ns > 0 ? pacing.refresh_ns : sixtieth;
}

std::uint64_t wait_until(const display_pacing& pacing, bool drew, bool moves_between_ticks,
                         std::uint64_t now, std::uint64_t next_tick_at, std::uint64_t last_drawn) {
    const std::uint64_t refresh = refresh_or_usual(pacing);
    // (The present waited for the refresh: on at once. One that did not is held to four a
    // refresh.)
    if (drew && pacing.vsync)
        return last_drawn == 0 ? now : std::max(now, last_drawn + refresh / 4);
    std::uint64_t until = std::max(now, std::min(next_tick_at, now + longest_wait_ns));
    if (drew && moves_between_ticks && last_drawn != 0)
        until = std::min(until, std::max(now, last_drawn + refresh));
    return until;
}

} // namespace starspeed::sim
