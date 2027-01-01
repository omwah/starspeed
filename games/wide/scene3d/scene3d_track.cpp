// The motions of a 3D scene's bodies, in whole numbers (see the header).
#include "games/wide/scene3d/scene3d_track.h"

#include <algorithm>
#include <cstddef>
#include <cstdlib>
#include <utility>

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

namespace {

/// The most a curve's way and tangents may be on an axis, so that the sums below fit in 64 bits.
constexpr std::int64_t most_way = std::int64_t{1} << 31;
/// One whole of a curve's share (Q28: a long way is then placed to a small part of a unit).
constexpr std::int64_t whole_fine = std::int64_t{1} << 28;

/// The way from the start to the end, and the two velocities times the curve's time.
struct curve_axis {
    std::int64_t way, leave, arrive;
};

curve_axis axis_of(std::int64_t from, std::int64_t to, std::int64_t leaving, std::int64_t arriving,
                   std::int64_t ticks, std::int64_t rate) {
    const auto tangent = [&](std::int64_t v) {
        const std::int64_t most = most_way * rate / std::max<std::int64_t>(ticks, 1);
        return std::clamp(v, -most, most) * ticks / rate;
    };
    return {std::clamp(to - from, -most_way, most_way), tangent(leaving), tangent(arriving)};
}

} // namespace

vec64 curve_at(const place_track& t, std::int64_t now, int ticks_per_second) {
    const std::int64_t rate = std::max(1, ticks_per_second);
    const vec64 to = t.points.empty() ? t.from : t.points.front();
    const std::int64_t gone = std::max<std::int64_t>(0, now - t.begun);
    if (gone >= t.ticks) {
        const std::int64_t past = std::min<std::int64_t>(gone - t.ticks, std::int64_t{1} << 32);
        return {to.x + t.arriving.x * past / rate, to.y + t.arriving.y * past / rate,
                to.z + t.arriving.z * past / rate};
    }
    const std::int64_t s = gone * whole_fine / t.ticks;
    const std::int64_t s2 = s * s >> 28, s3 = s2 * s >> 28;
    const std::int64_t h01 = 3 * s2 - 2 * s3, h10 = s3 - 2 * s2 + s, h11 = s3 - s2;
    const auto one = [&](std::int64_t from, std::int64_t end, std::int64_t leaving,
                         std::int64_t arriving) {
        const curve_axis a = axis_of(from, end, leaving, arriving, t.ticks, rate);
        return from + ((a.way * h01 + a.leave * h10 + a.arrive * h11) >> 28);
    };
    return {one(t.from.x, to.x, t.leaving.x, t.arriving.x),
            one(t.from.y, to.y, t.leaving.y, t.arriving.y),
            one(t.from.z, to.z, t.leaving.z, t.arriving.z)};
}

vec64 curve_going(const place_track& t, std::int64_t now, int ticks_per_second) {
    const std::int64_t rate = std::max(1, ticks_per_second);
    const vec64 to = t.points.empty() ? t.from : t.points.front();
    const std::int64_t gone = std::max<std::int64_t>(0, now - t.begun);
    if (gone >= t.ticks)
        return t.arriving;
    if (gone == 0)
        return t.leaving;
    const std::int64_t s = gone * whole_fine / t.ticks;
    const std::int64_t s2 = s * s >> 28;
    const std::int64_t d01 = 6 * s - 6 * s2, d10 = 3 * s2 - 4 * s + whole_fine,
                       d11 = 3 * s2 - 2 * s;
    const auto one = [&](std::int64_t from, std::int64_t end, std::int64_t leaving,
                         std::int64_t arriving) {
        const curve_axis a = axis_of(from, end, leaving, arriving, t.ticks, rate);
        return ((a.way * d01 + a.leave * d10 + a.arrive * d11) >> 28) * rate / t.ticks;
    };
    return {one(t.from.x, to.x, t.leaving.x, t.arriving.x),
            one(t.from.y, to.y, t.leaving.y, t.arriving.y),
            one(t.from.z, to.z, t.leaving.z, t.arriving.z)};
}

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
    case kind::curve:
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

std::optional<std::int64_t> clip_track::ticks(int ticks_per_second) const {
    if (loop && length > 0)
        return std::nullopt;
    const std::int64_t left = speed > 0 ? length - from : from;
    const std::int64_t a_tick = std::int64_t{std::abs(speed)} * 1000000;
    return clip.empty() || left <= 0
               ? 0
               : (left * 100 * std::max(1, ticks_per_second) + a_tick - 1) / a_tick;
}

bool clip_track::done(std::int64_t now, int ticks_per_second) const {
    const auto lasts = ticks(ticks_per_second);
    return lasts && now >= begun + *lasts;
}

std::vector<const supply::clip_mark*> marks_reached(const clip_track& clip, std::int64_t before,
                                                    std::int64_t now, int ticks_per_second) {
    std::vector<const supply::clip_mark*> out;
    if (clip.clip.empty() || !clip.marks || clip.marks->empty() || now < clip.begun)
        return out;
    const auto& marks = *clip.marks;
    // The way along the clip is counted from where it began, in hundredths of a millionth of a
    // second times the ticks in a second: whole numbers, with no tick's share ever rounded.
    const std::int64_t rate = std::max(1, ticks_per_second);
    const std::int64_t unit = 100 * rate, pace = std::int64_t{std::abs(clip.speed)} * 1000000;
    const std::int64_t whole = clip.length * unit;
    const bool from_start = before < clip.begun, around = clip.loop && whole > 0;
    std::int64_t was = from_start ? 0 : before - clip.begun, gone = now - clip.begun;
    std::int64_t behind = 0; // (how far into its lap a loop was)
    if (around) {
        // (What is left of a product past 64 bits: the whole laps in it come off it exactly.)
        const auto laps =
            combat::wide::mul_div(static_cast<std::uint64_t>(was), static_cast<std::uint64_t>(pace),
                                  static_cast<std::uint64_t>(whole));
        behind = static_cast<std::int64_t>(static_cast<std::uint64_t>(was) *
                                               static_cast<std::uint64_t>(pace) -
                                           laps * static_cast<std::uint64_t>(whole));
        gone = std::min(gone - was, whole / pace + 1), was = 0;
    } else {
        was = std::min(was, whole / pace + 1), gone = std::min(gone, whole / pace + 1);
    }
    std::vector<std::pair<std::int64_t, std::size_t>> come;
    for (std::size_t i = 0; i < marks.size(); ++i) {
        const std::int64_t at = marks[i].at;
        std::int64_t where = (clip.speed > 0 ? at - clip.from : clip.from - at) * unit;
        where -= behind;
        while (around && (from_start ? where < 0 : where <= 0))
            where += whole;
        if (where <= gone * pace && (from_start ? where >= 0 : where > was * pace))
            come.emplace_back(where, i);
    }
    std::ranges::sort(come);
    for (const auto& [where, i] : come)
        out.push_back(&marks[i]);
    return out;
}

std::array<angle, 3> turned_by(const turn_track& t, std::int64_t now, int ticks_per_second) {
    if (t.what == turn_track::kind::spin)
        return spun(t, now, ticks_per_second);
    if (t.what != turn_track::kind::turn)
        return t.from;
    const auto share = eased(t.how, share_of_time(t.begun, t.ticks, now));
    return {angle_between(t.from[0], t.to[0], share), angle_between(t.from[1], t.to[1], share),
            angle_between(t.from[2], t.to[2], share)};
}

vec64 slid_by(const part_track& t, std::int64_t now) {
    const auto share = eased(t.how, share_of_time(t.begun, t.ticks, now));
    const auto one = [share](std::int64_t from, std::int64_t to) {
        return from + (to - from) * share / whole_share;
    };
    return {one(t.from.x, t.to.x), one(t.from.y, t.to.y), one(t.from.z, t.to.z)};
}

std::int64_t shaped_by(const shape_track& t, std::int64_t now) {
    const auto share = eased(t.how, share_of_time(t.begun, t.ticks, now));
    return t.from + (t.to - t.from) * share / whole_share;
}

void set_shape(std::vector<shape_track>& shapes, const std::string& shape, int level,
               std::int64_t ticks, ease how, std::int64_t now) {
    auto at = std::ranges::find(shapes, shape, &shape_track::shape);
    if (at == shapes.end())
        at = shapes.insert(at, {shape, 0, 0, now, 0, how});
    *at = {shape, shaped_by(*at, now), std::int64_t{256} * level, now, ticks, how};
}

void express(std::vector<shape_track>& shapes, const supply::face_expression& look, int level,
             std::int64_t ticks, ease how, std::int64_t now) {
    std::vector<std::string> gone;
    for (const auto& t : shapes)
        if (!std::ranges::contains(look.shapes, t.shape, &std::pair<std::string, int>::first))
            gone.push_back(t.shape);
    for (const auto& shape : gone)
        set_shape(shapes, shape, 0, ticks, how, now);
    for (const auto& [shape, whole] : look.shapes)
        set_shape(shapes, shape, static_cast<int>(std::int64_t{whole} * level / 100), ticks, how,
                  now);
}

} // namespace starspeed::games::scene3d
