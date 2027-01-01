#include "games/wide/scene3d/scene3d_poses.h"

#include "games/wide/present/mouth_pose.h"
#include "games/wide/scene3d/scene3d_director.h"

#include <algorithm>

namespace starspeed::games::scene3d {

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

} // namespace starspeed::games::scene3d
