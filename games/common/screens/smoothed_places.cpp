#include "games/common/screens/smoothed_places.h"

#include "games/common/combat/wide/wide_math.h"

#include <algorithm>

namespace starspeed::games::screens {

namespace {
using combat::wide::mat;
using combat::wide::vec;

/// `from` and `to` as `ticks` of `span` of the way, each part cut towards `from` (whole numbers).
std::int32_t part_of(std::int32_t from, std::int32_t to, frame_fraction f) {
    const std::int64_t gap = std::int64_t{to} - from;
    return static_cast<std::int32_t>(from + gap * f.ticks / f.span);
}

/// The turn from `a` to `b` as the sum of the products of their parts, in Q30: 3 for none, 0 at a
/// third of a turn, below it for more (the trace of one against the other turned back).
std::int64_t likeness(const mat& a, const mat& b) {
    std::int64_t sum = 0;
    for (std::size_t i = 0; i < 9; ++i)
        sum += combat::wide::mul30(a[i], b[i]);
    return sum;
}
} // namespace

void smoothed_places::keep(const combat::wide::wide_world& world) {
    kept_.resize(static_cast<std::size_t>(std::max(0, world.count)));
    for (std::size_t i = 0; i < kept_.size(); ++i) {
        const auto& b = world.bodies[i];
        kept_[i] = {b.state(), b.model, b.kind, b.at, b.facing};
    }
}

std::optional<smoothed_places::shown> smoothed_places::blend(std::size_t index,
                                                             const combat::wide::body& now,
                                                             frame_fraction how_far) const {
    if (index >= kept_.size() || how_far.span <= 0 || how_far.ticks >= how_far.span)
        return std::nullopt;
    const auto& then = kept_[index];
    if (then.state == 0 || then.state != now.state() || then.model != now.model ||
        then.kind != now.kind)
        return std::nullopt; // (not there, or another body in that place)
    // (A body that moved in the frame began it where it stood: the world sets `previous` as a
    // frame begins. One that stands elsewhere than it began was put there, not moved.)
    const bool stayed = then.at == now.at;
    if (!stayed && then.at != now.previous)
        return std::nullopt;
    const bool still = then.facing == now.facing;
    if (stayed && still)
        return std::nullopt;
    if (!still && likeness(then.facing, now.facing) <= 0)
        return std::nullopt; // (a turn of that size is no small step to be blended)
    shown out;
    out.at = {part_of(then.at.x, now.at.x, how_far), part_of(then.at.y, now.at.y, how_far),
              part_of(then.at.z, now.at.z, how_far)};
    // (What the drawing reads of its velocity, the way it moved in the frame, stays what it is.)
    out.previous = {out.at.x - (now.at.x - now.previous.x), out.at.y - (now.at.y - now.previous.y),
                    out.at.z - (now.at.z - now.previous.z)};
    if (still) {
        out.facing = now.facing;
    } else {
        mat blended;
        for (std::size_t i = 0; i < 9; ++i)
            blended[i] = part_of(then.facing[i], now.facing[i], how_far);
        out.facing = combat::wide::orthonormal(blended);
    }
    return out;
}

smoothed_places::scope::scope(combat::wide::wide_world& world, const smoothed_places& places,
                              frame_fraction how_far)
    : world_(world) {
    if (places.empty())
        return;
    // (Room for all of them before the first is changed: nothing can fail half way, and nothing is
    // grown tick by tick.)
    changed_.reserve(static_cast<std::size_t>(std::max(0, world.count)));
    for (int i = 0; i < world.count; ++i) {
        auto& b = world.bodies[static_cast<std::size_t>(i)];
        const auto drawn = places.blend(static_cast<std::size_t>(i), b, how_far);
        if (!drawn)
            continue;
        changed_.push_back({static_cast<std::size_t>(i), b.at, b.previous, b.facing});
        b.at = drawn->at, b.previous = drawn->previous, b.facing = drawn->facing;
    }
}

smoothed_places::scope::~scope() {
    for (const auto& k : changed_) {
        auto& b = world_.bodies[k.index];
        b.at = k.at, b.previous = k.previous, b.facing = k.facing;
    }
}

} // namespace starspeed::games::screens
