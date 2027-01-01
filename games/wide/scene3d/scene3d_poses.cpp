#include "games/wide/scene3d/scene3d_poses.h"

#include "games/wide/present/mouth_pose.h"
#include "games/wide/scene3d/scene3d_director.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

namespace starspeed::games::scene3d {

namespace {

/// Where in its clip a body is at the tick `now`, in seconds.
double seconds_into(const clip_track& t, double now, int ticks_per_second) {
    const double length = static_cast<double>(t.length) / 1e6;
    const double gone = std::max(0.0, now - static_cast<double>(t.begun)) / ticks_per_second;
    const double at = static_cast<double>(t.from) / 1e6 + gone * t.speed / 100;
    if (!t.loop || length <= 0)
        return std::clamp(at, 0.0, std::max(0.0, length));
    const double turns = std::fmod(at, length);
    return turns < 0 ? turns + length : turns;
}

/// How far a clip has been come to from those before it, setting off and arriving slowly.
double share_of(const clip_track& t, double now) {
    if (t.blend <= 0)
        return 1;
    const double s =
        std::clamp((now - static_cast<double>(t.begun)) / static_cast<double>(t.blend), 0.0, 1.0);
    return s * s * (3 - 2 * s);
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
    constexpr std::int32_t one = 1 << 24;
    const std::array<vec64, 3> axes{{{one, 0, 0}, {0, one, 0}, {0, 0, one}}};
    for (std::size_t axis = 0; axis < 3; ++axis) {
        const auto to = combat::wide::rotate(facing, axes[axis]);
        out.turn[0][axis] = static_cast<double>(to.x) / one;
        out.turn[1][axis] = static_cast<double>(to.y) / one;
        out.turn[2][axis] = static_cast<double>(to.z) / one;
    }
    const auto from = slid_by(t, before), to = slid_by(t, before + 1);
    const auto slid = [&](std::int64_t x, std::int64_t y) {
        return (static_cast<double>(x) + static_cast<double>(y - x) * (now - whole)) / 256;
    };
    out.slide = {slid(from.x, to.x), slid(from.y, to.y), slid(from.z, to.z)};
    return out;
}

} // namespace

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

std::optional<present::model_pose> pose_of(const world& bodies, int slot, double now) {
    const auto& clip = bodies.clip_of(slot);
    const auto& parts = bodies.parts_of(slot);
    const auto& fading = bodies.fading(slot);
    const auto& shapes = bodies.shapes_of(slot);
    const auto* const says = bodies.speech_of(slot);
    const auto mouth = says ? animation::mouth_at(says->line, now) : animation::mouth_shape{};
    if (clip.clip.empty() && parts.empty() && fading.empty() && shapes.empty() && mouth.shut())
        return std::nullopt;
    const int rate = std::max(1, bodies.ticks_per_second());
    present::model_pose out;
    out.clip = clip.clip;
    if (!clip.clip.empty())
        out.seconds = seconds_into(clip, now, rate);
    // (The moments of a clip that has come to its end, or has not begun, are worked out as any
    // other's: what is come from goes on moving as it is gone away from.)
    if (!fading.empty() && !(now >= static_cast<double>(clip.begun + clip.blend))) {
        for (const auto& from : fading)
            out.from.push_back({from.clip, from.clip.empty() ? 0 : seconds_into(from, now, rate),
                                share_of(from, now)});
        out.share = share_of(clip, now);
    }
    for (const auto& part : parts)
        out.parts.push_back(laid(part, now, rate));
    lay_shapes(out, shapes, now);
    if (says)
        present::lay_mouth(out, says->mouth, mouth);
    return out;
}

namespace {

std::unique_ptr<present::carried_parts> parts_in(const director& scene, int slot,
                                                 const present::model_pose& pose) {
    const auto moves = scene.moves_of(slot);
    if (!moves || !(*moves)->motion)
        return nullptr;
    auto parts = std::make_unique<present::carried_parts>(
        *(*moves)->motion, static_cast<float>((*moves)->scale), pose);
    parts->keep(*moves); // (it may have been made for this call alone)
    return parts;
}

} // namespace

std::unique_ptr<present::carried_parts> parts_of_model(const director& scene, int slot,
                                                       double now) {
    return parts_in(scene, slot,
                    pose_of(scene.bodies(), slot, now).value_or(present::model_pose{}));
}

std::unique_ptr<present::carried_parts> carried_of(const director& scene, int slot, double now) {
    const auto pose = pose_of(scene.bodies(), slot, now);
    return pose ? parts_in(scene, slot, *pose) : nullptr;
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
