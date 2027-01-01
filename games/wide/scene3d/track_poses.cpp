#include "games/wide/scene3d/track_poses.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>

namespace starspeed::games::scene3d {

double seconds_into(const clip_track& t, double now, int ticks_per_second) {
    const double length = static_cast<double>(t.length) / 1e6;
    const double gone = std::max(0.0, now - static_cast<double>(t.begun)) / ticks_per_second;
    const double at = static_cast<double>(t.from) / 1e6 + gone * t.speed / 100;
    if (!t.loop || length <= 0)
        return std::clamp(at, 0.0, std::max(0.0, length));
    const double turns = std::fmod(at, length);
    return turns < 0 ? turns + length : turns;
}

double share_of(const clip_track& t, double now) {
    if (t.blend <= 0)
        return 1;
    const double s =
        std::clamp((now - static_cast<double>(t.begun)) / static_cast<double>(t.blend), 0.0, 1.0);
    return s * s * (3 - 2 * s);
}

std::array<std::array<double, 3>, 3> turn_of(const mat& facing) {
    constexpr std::int32_t one = 1 << 24;
    const std::array<vec64, 3> axes{{{one, 0, 0}, {0, one, 0}, {0, 0, one}}};
    std::array<std::array<double, 3>, 3> out{};
    for (std::size_t axis = 0; axis < 3; ++axis) {
        const auto to = combat::wide::rotate(facing, axes[axis]);
        out[0][axis] = static_cast<double>(to.x) / one;
        out[1][axis] = static_cast<double>(to.y) / one;
        out[2][axis] = static_cast<double>(to.z) / one;
    }
    return out;
}

present::model_pose::part_pose laid(const part_track& t, double now, int ticks_per_second) {
    present::model_pose::part_pose out;
    out.part = t.part;
    // (Between two ticks, as far between where it is at each.)
    const double whole = std::floor(now);
    const auto before = static_cast<std::int64_t>(whole);
    const auto share = static_cast<std::int64_t>((now - whole) * static_cast<double>(whole_share));
    const auto a = turned_by(t.turn, before, ticks_per_second);
    const auto b = turned_by(t.turn, before + 1, ticks_per_second);
    const auto facing = combat::wide::from_angles(angle_between(a[0], b[0], share),
                                                  angle_between(a[1], b[1], share),
                                                  angle_between(a[2], b[2], share));
    out.turn = turn_of(facing);
    const auto from = slid_by(t, before), to = slid_by(t, before + 1);
    const auto slid = [&](std::int64_t x, std::int64_t y) {
        return (static_cast<double>(x) + static_cast<double>(y - x) * (now - whole)) / 256;
    };
    out.slide = {slid(from.x, to.x), slid(from.y, to.y), slid(from.z, to.z)};
    return out;
}

void lay_shapes(present::model_pose& out, const std::vector<shape_track>& shapes, double now) {
    const double whole = std::floor(now);
    for (const auto& shape : shapes) {
        const auto before = static_cast<double>(shaped_by(shape, static_cast<std::int64_t>(whole))),
                   after =
                       static_cast<double>(shaped_by(shape, static_cast<std::int64_t>(whole) + 1));
        const double level = (before + (after - before) * (now - whole)) / 25600;
        if (level != 0)
            out.shapes.push_back({shape.shape, level});
    }
}

std::vector<supply::model_light> carried_lamps(const std::vector<supply::model_light>& lamps,
                                               const present::carried_parts& parts) {
    auto out = lamps;
    for (auto& lamp : out) {
        if (lamp.node.empty())
            continue;
        if (const auto carry = parts.of(lamp.node)) {
            lamp.at = carry->place(lamp.at);
            lamp.facing = carry->way(lamp.facing);
        }
    }
    return out;
}

} // namespace starspeed::games::scene3d
