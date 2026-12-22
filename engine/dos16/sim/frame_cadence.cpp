#include "dos16/sim/frame_cadence.h"

#include <algorithm>

namespace starspeed::sim {

int held_refreshes(std::uint64_t period) {
    // (59.5 to 60.5 refreshes a second.)
    constexpr std::uint64_t shortest = 1'000'000'000ull * 2 / 121;
    constexpr std::uint64_t longest = 1'000'000'000ull * 2 / 119;
    return period >= shortest && period <= longest ? 4 : 0;
}

void frame_cadence::reset() {
    started_ = false;
    waiting_ = false;
    last_ = released_ = due_ = 0;
    shown_ = 0;
    screen_ = 0;
}

bool frame_cadence::draws_new(std::int64_t refresh, std::uint64_t frames, std::uint64_t screen) {
    if (started_ && refresh <= last_)
        refresh = last_ + 1;
    last_ = refresh;
    // (The first picture, another screen, or one that started counting again: shown as it is.)
    if (!started_ || screen != screen_ || frames < shown_) {
        started_ = true;
        screen_ = screen;
        waiting_ = false;
        shown_ = frames;
        released_ = refresh;
        return true;
    }
    if (frames == shown_)
        return true;
    if (!waiting_) {
        waiting_ = true;
        due_ = released_ + per_;
        if (due_ < refresh)
            due_ = refresh; // (it came late: shown at once)
        else if (due_ - refresh >= most_wait)
            due_ = std::max(refresh, due_ - 1); // (the display fell behind: a refresh sooner)
    }
    if (refresh < due_)
        return false;
    waiting_ = false;
    shown_ = frames;
    released_ = refresh;
    return true;
}

} // namespace starspeed::sim
