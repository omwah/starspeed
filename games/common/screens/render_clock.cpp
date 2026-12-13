#include "games/common/screens/render_clock.h"

#include <algorithm>
#include <numeric>

namespace starspeed::games::screens {

namespace {
/// `a / b` rounded down (`b` above 0).
std::int64_t floor_div(std::int64_t a, std::int64_t b) {
    const std::int64_t q = a / b;
    return (a % b != 0 && a < 0) ? q - 1 : q;
}
} // namespace

render_clock::render_clock(int frames, int ticks)
    : frames_(std::max(1, frames)), ticks_(std::max(1, ticks)) {
    // (The frames' times repeat after as many frames as the rate has in its lowest terms.)
    period_ = std::clamp<std::int64_t>(frames_ / std::gcd(frames_, ticks_), 1,
                                       static_cast<std::int64_t>(wanted_.size()));
}

void render_clock::reset() {
    have_frame_ = read_ = false;
    newest_ = offset_ = target_ = now_ = before_ = 0;
    wanted_count_ = wanted_next_ = 0;
}

std::int64_t render_clock::steady(std::int64_t tick) const {
    return floor_div(tick * frames_ * one, ticks_);
}

void render_clock::frame_ran(std::int64_t index, std::int64_t tick) {
    const std::int64_t wanted = index * one - delay - steady(tick);
    const auto mean = [this] {
        std::int64_t sum = 0;
        for (std::int64_t i = 0; i < wanted_count_; ++i)
            sum += wanted_[static_cast<std::size_t>(i)];
        return floor_div(sum, wanted_count_);
    };
    // (Ahead of where the frames say by more than a quarter of a frame (frames that came late, or
    // ticks counted that ran none), or behind by more than a frame: set there at once.)
    const bool off = !have_frame_ || offset_ - wanted > snap_ahead || wanted - offset_ > one;
    if (off && have_frame_ && wanted_count_ == period_) {
        // (The frames' pattern goes on, moved: the last cycle is moved by as much as this frame,
        // against the one a cycle before it, and the clock is set to its mean.)
        const std::int64_t moved = wanted - wanted_[static_cast<std::size_t>(wanted_next_)];
        for (std::int64_t i = 0; i < wanted_count_; ++i)
            wanted_[static_cast<std::size_t>(i)] += moved;
        wanted_[static_cast<std::size_t>(wanted_next_)] = wanted;
        wanted_next_ = (wanted_next_ + 1) % period_;
        offset_ = target_ = mean();
    } else if (off) {
        // (The first frame: its own time, until the cycle is known.)
        offset_ = target_ = wanted;
        wanted_[0] = wanted;
        wanted_count_ = 1;
        wanted_next_ = 1 % period_;
    } else {
        wanted_[static_cast<std::size_t>(wanted_next_)] = wanted;
        wanted_next_ = (wanted_next_ + 1) % period_;
        wanted_count_ = std::min(wanted_count_ + 1, period_);
        target_ = mean();
    }
    have_frame_ = true;
    newest_ = index;
}

std::int64_t render_clock::step(std::int64_t tick) {
    if (!have_frame_)
        return 0;
    offset_ += std::clamp(target_ - offset_, -slew, slew);
    std::int64_t r = steady(tick) + offset_;
    if (read_)
        r = std::max(r, now_); // (it never goes back)
    r = std::clamp(r, (newest_ - 2) * one, newest_ * one);
    before_ = read_ ? now_ : r;
    now_ = r;
    read_ = true;
    return r;
}

std::int64_t render_clock::between(std::int32_t part) const {
    const std::int64_t p = std::clamp<std::int64_t>(part, 0, one);
    return before_ + floor_div((now_ - before_) * p, one);
}

render_clock::place render_clock::at(std::int64_t r) const {
    r = std::clamp(r, (newest_ - 2) * one, newest_ * one);
    place out;
    out.from = floor_div(r, one);
    if (out.from >= newest_) {
        out.from = newest_ - 1;
        out.part = static_cast<std::int32_t>(one);
    } else {
        out.part = static_cast<std::int32_t>(r - out.from * one);
    }
    out.to = out.from + 1;
    return out;
}

} // namespace starspeed::games::screens
