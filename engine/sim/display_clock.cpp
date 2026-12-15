#include "sim/display_clock.h"

#include <chrono>

namespace starspeed::sim {

void display_clock::start(std::uint64_t now_ns) {
    started_ = true;
    last_ = now_ns;
}

int display_clock::pass(std::uint64_t now_ns, int most_ticks) {
    if (!started_) {
        start(now_ns);
        return 0;
    }
    const std::uint64_t since = now_ns > last_ ? now_ns - last_ : 0;
    if (now_ns > last_)
        last_ = now_ns;
    const int ran =
        sim_->advance(std::chrono::nanoseconds(static_cast<std::int64_t>(since)), most_ticks);
    ticks_ += ran;
    return ran;
}

std::int32_t display_clock::sub_tick() const {
    return between_ ? sim_->part_of_tick() : at_tick;
}

std::int64_t display_clock::shown() const {
    return ticks_ * 65536 + sim_->part_of_tick();
}

} // namespace starspeed::sim
