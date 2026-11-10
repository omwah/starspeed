#include "sim/simulation.h"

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

} // namespace starspeed::sim
