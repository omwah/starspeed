#include "games/common/screens/smoothed_places.h"

#include "games/common/combat/wide/wide_math.h"

#include <algorithm>
#include <utility>

namespace starspeed::games::screens {

namespace {
using combat::wide::mat;
using combat::wide::vec;

/// `from` and `to` as `part` 65536ths of the way, each part cut towards `from` (whole numbers).
std::int32_t part_of(std::int32_t from, std::int32_t to, std::int32_t part) {
    const std::int64_t gap = std::int64_t{to} - from;
    return static_cast<std::int32_t>(from + gap * part / render_clock::one);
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
    std::swap(kept_[0], kept_[1]);
    auto& kept = kept_[0];
    kept.resize(static_cast<std::size_t>(std::max(0, world.count)));
    for (std::size_t i = 0; i < kept.size(); ++i) {
        const auto& b = world.bodies[i];
        kept[i] = {b.state(), b.model, b.kind, b.set_downs, b.at, b.previous, b.facing};
    }
    held_ = std::min(held_ + 1, 2);
    ++frames_;
}

std::optional<smoothed_places::stood>
smoothed_places::at_frame(std::size_t index, const combat::wide::body& now,
                          std::int64_t frame) const {
    stood out;
    if (frame == frames_)
        out = {now.state(), now.model, now.kind, now.set_downs, now.at, now.previous, now.facing};
    else if (const auto back = frames_ - frame; back >= 1 && back <= held_ &&
                                                index < kept_[static_cast<std::size_t>(back - 1)].size())
        out = kept_[static_cast<std::size_t>(back - 1)][index];
    else
        return std::nullopt;
    // (Only the body that is there now: not an empty slot, nor another body in it.)
    if (out.state == 0 || out.state != now.state() || out.model != now.model ||
        out.kind != now.kind)
        return std::nullopt;
    return out;
}

std::optional<smoothed_places::shown> smoothed_places::blend(std::size_t index,
                                                             const combat::wide::body& now,
                                                             render_clock::place when) const {
    if (held_ == 0 || now.state() == 0 || when.to > frames_ ||
        (when.to == frames_ && when.part >= render_clock::one))
        return std::nullopt;
    const auto then = at_frame(index, now, when.from);
    const auto later = at_frame(index, now, when.to);
    // (Not there at the later frame: it came after it, and is drawn where it stands.)
    if (!later)
        return std::nullopt;
    const auto as_it_was = [&]() -> std::optional<shown> {
        if (when.to == frames_)
            return std::nullopt;
        return shown{later->at, later->previous, later->facing};
    };
    // (Not there at the earlier frame, or set down in the frame between: where the later one has
    // it. A body that moved began the frame where it stood at the one before: the world sets
    // `previous` as a frame begins.)
    if (!then || then->set_downs != later->set_downs)
        return as_it_was();
    const bool stayed = then->at == later->at;
    if (!stayed && then->at != later->previous)
        return as_it_was();
    const bool still = then->facing == later->facing;
    if ((stayed && still) || (!still && likeness(then->facing, later->facing) <= 0))
        return as_it_was(); // (a turn of that size is no small step to be blended)
    shown out;
    out.at = {part_of(then->at.x, later->at.x, when.part), part_of(then->at.y, later->at.y, when.part),
              part_of(then->at.z, later->at.z, when.part)};
    // (What the drawing reads of its velocity, the way it moved in the frame, stays what it is.)
    out.previous = {out.at.x - (later->at.x - later->previous.x),
                    out.at.y - (later->at.y - later->previous.y),
                    out.at.z - (later->at.z - later->previous.z)};
    if (still) {
        out.facing = later->facing;
    } else {
        mat blended;
        for (std::size_t i = 0; i < 9; ++i)
            blended[i] = part_of(then->facing[i], later->facing[i], when.part);
        out.facing = combat::wide::orthonormal(blended);
    }
    return out;
}

smoothed_places::scope::scope(combat::wide::wide_world& world, const smoothed_places& places,
                              render_clock::place when, bool angles)
    : world_(world) {
    if (places.empty())
        return;
    // (Room for all of them before the first is changed: nothing can fail half way, and nothing is
    // grown tick by tick.)
    changed_.reserve(static_cast<std::size_t>(std::max(0, world.count)));
    for (int i = 0; i < world.count; ++i) {
        auto& b = world.bodies[static_cast<std::size_t>(i)];
        const auto drawn = places.blend(static_cast<std::size_t>(i), b, when);
        if (!drawn)
            continue;
        changed_.push_back(
            {static_cast<std::size_t>(i), b.at, b.previous, b.facing, b.heading, b.pitch, b.roll});
        b.at = drawn->at, b.previous = drawn->previous, b.facing = drawn->facing;
        if (angles && !(drawn->facing == changed_.back().facing))
            combat::wide::angles_of(b.facing, b.heading, b.pitch, b.roll);
    }
}

smoothed_places::scope::~scope() {
    for (const auto& k : changed_) {
        auto& b = world_.bodies[k.index];
        b.at = k.at, b.previous = k.previous, b.facing = k.facing;
        b.heading = k.heading, b.pitch = k.pitch, b.roll = k.roll;
    }
}

} // namespace starspeed::games::screens
