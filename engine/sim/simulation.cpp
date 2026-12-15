#include "sim/simulation.h"

#include <algorithm>

namespace starspeed::sim {

void simulation::step() {
    const auto n = world_->tick_;
    events_->publish(tick_begin{n});
    schedule_->run(*world_);
    ++world_->tick_;
    events_->publish(tick_end{n});
}

int simulation::advance(std::chrono::nanoseconds elapsed, int max_ticks) {
    if (elapsed.count() > 0)
        carry_ += elapsed.count() * world_->clock().rate_hz();
    int ran = 0;
    while (carry_ >= ns_per_second && ran < max_ticks) {
        carry_ -= ns_per_second;
        step();
        ++ran;
    }
    if (carry_ >= ns_per_second)
        carry_ %= ns_per_second; // drop the backlog
    return ran;
}

double simulation::fraction() const {
    return static_cast<double>(carry_) / static_cast<double>(ns_per_second);
}

std::int32_t simulation::part_of_tick() const {
    // (What is carried is under a tick's worth, so this is under 65536.)
    return static_cast<std::int32_t>(std::clamp<std::int64_t>(carry_, 0, ns_per_second - 1) *
                                     65536 / ns_per_second);
}

std::chrono::nanoseconds simulation::until_next_tick() const {
    const std::int64_t rate = world_->clock().rate_hz();
    const std::int64_t left = ns_per_second - carry_; // (in ns times the rate)
    return std::chrono::nanoseconds(std::max<std::int64_t>(1, (left + rate - 1) / rate));
}

} // namespace starspeed::sim
