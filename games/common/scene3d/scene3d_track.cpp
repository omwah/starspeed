// The motions of a 3D scene's bodies, in whole numbers (see the header).
#include "games/common/scene3d/scene3d_track.h"

#include <algorithm>
#include <cstddef>

namespace starspeed::games::scene3d {

std::optional<ease> ease_named(std::string_view name) {
    if (name == "linear")
        return ease::linear;
    if (name == "in")
        return ease::in;
    if (name == "out")
        return ease::out;
    if (name == "in_out")
        return ease::in_out;
    return std::nullopt;
}

std::int64_t eased(ease e, std::int64_t share) {
    const std::int64_t s = std::clamp<std::int64_t>(share, 0, whole_share);
    switch (e) {
    case ease::linear:
        return s;
    case ease::in:
        return s * s >> 16;
    case ease::out: {
        const std::int64_t left = whole_share - s;
        return whole_share - (left * left >> 16);
    }
    case ease::in_out:
        // (3s^2 - 2s^3, worked out whole and cut once: a floor of a curve that only rises.)
        return (3 * s * s * whole_share - 2 * s * s * s) >> 32;
    }
    return s;
}

std::int64_t share_of_time(std::int64_t begun, std::int64_t ticks, std::int64_t now) {
    if (now <= begun)
        return ticks <= 0 ? whole_share : 0;
    if (ticks <= 0 || now - begun >= ticks)
        return whole_share;
    // (Both below 2^47 here: the product fits.)
    return (now - begun) * whole_share / ticks;
}

namespace {

std::int64_t lerp(std::int64_t a, std::int64_t b, std::int64_t s) {
    return a + ((b - a) * s >> 16);
}

/// One axis of a Catmull-Rom stretch from `p1` to `p2` (with `p0` before and `p3` after) at `s`
/// (Q16): exactly `p1` at 0 and `p2` at the whole.
std::int64_t curve(std::int64_t p0, std::int64_t p1, std::int64_t p2, std::int64_t p3,
                   std::int64_t s) {
    const std::int64_t s2 = s * s >> 16, s3 = s2 * s >> 16;
    const std::int64_t twice = 2 * p1 + ((p2 - p0) * s >> 16) +
                               ((2 * p0 - 5 * p1 + 4 * p2 - p3) * s2 >> 16) +
                               ((3 * p1 - p0 - 3 * p2 + p3) * s3 >> 16);
    return twice >> 1;
}

} // namespace

vec64 along(const std::vector<vec64>& points, bool smooth, std::int64_t share) {
    if (points.empty())
        return {};
    if (points.size() == 1)
        return points.front();
    const auto stretches = static_cast<std::int64_t>(points.size() - 1);
    const std::int64_t u = std::clamp<std::int64_t>(share, 0, whole_share) * stretches;
    std::int64_t i = u >> 16, s = u & 0xFFFF;
    if (i >= stretches)
        i = stretches - 1, s = whole_share;
    const auto at = [&](std::int64_t k) {
        return points[static_cast<std::size_t>(std::clamp<std::int64_t>(k, 0, stretches))];
    };
    const vec64 &p1 = at(i), &p2 = at(i + 1);
    if (!smooth)
        return {lerp(p1.x, p2.x, s), lerp(p1.y, p2.y, s), lerp(p1.z, p2.z, s)};
    const vec64 &p0 = at(i - 1), &p3 = at(i + 2);
    return {curve(p0.x, p1.x, p2.x, p3.x, s), curve(p0.y, p1.y, p2.y, p3.y, s),
            curve(p0.z, p1.z, p2.z, p3.z, s)};
}

angle angle_between(angle from, angle to, std::int64_t share) {
    const auto way = static_cast<std::int64_t>(static_cast<std::int32_t>(to - from));
    const std::int64_t s = std::clamp<std::int64_t>(share, 0, whole_share);
    if (s == whole_share)
        return to;
    return static_cast<angle>(static_cast<std::int64_t>(from) + (way * s >> 16));
}

angle angle_of_degrees(std::int64_t degrees) {
    std::int64_t d = degrees % 360;
    if (d < 0)
        d += 360;
    return static_cast<angle>(((d << 32) + 180) / 360);
}

std::optional<std::array<angle, 2>> facing_toward(const vec64& from, const vec64& to) {
    const vec64 d{to.x - from.x, to.y - from.y, to.z - from.z};
    if (d.x == 0 && d.y == 0 && d.z == 0)
        return std::nullopt;
    const angle heading = combat::wide::atan2_turn(d.y, d.x);
    const std::int64_t level = combat::wide::length({d.x, d.y, 0});
    const angle pitch = combat::wide::atan2_turn(level, d.z);
    return std::array<angle, 2>{heading, pitch};
}

vec64 in_axes_of(const vec64& leader_at, const mat& leader_facing, const vec64& offset) {
    const auto turned = combat::wide::rotate(leader_facing, offset);
    return {leader_at.x + turned.x, leader_at.y + turned.y, leader_at.z + turned.z};
}

bool place_track::done(std::int64_t now) const {
    switch (what) {
    case kind::none:
        return true;
    case kind::path:
        return now >= begun + ticks;
    case kind::velocity:
    case kind::follow:
        return false;
    }
    return true;
}

bool turn_track::done(std::int64_t now) const {
    switch (what) {
    case kind::none:
        return true;
    case kind::turn:
    case kind::face:
        return now >= begun + ticks;
    case kind::spin:
        return false;
    }
    return true;
}

std::array<angle, 3> spun(const turn_track& t, std::int64_t now, int ticks_per_second) {
    const std::int64_t rate = std::max(1, ticks_per_second);
    const std::int64_t gone = std::max<std::int64_t>(0, now - t.begun);
    const std::int64_t turn = 360 * rate; // (degree-ticks to the turn)
    std::array<angle, 3> out = t.from;
    for (std::size_t k = 0; k < 3; ++k) {
        // (Whole turns come round: what is left of one, in degree-ticks, then as an angle.)
        std::int64_t left = (t.per_second[k] % turn) * (gone % turn) % turn;
        if (left < 0)
            left += turn;
        out[k] = static_cast<angle>(t.from[k] + static_cast<angle>((left << 32) / turn));
    }
    return out;
}

} // namespace starspeed::games::scene3d
