// The cameras of a 3D scene at a tick (see the header).
#include "games/common/scene3d/scene3d_camera.h"

#include "games/common/scene3d/scene3d_track.h"

namespace starspeed::games::scene3d {

namespace {

combat::wide::vec narrowed(const vec64& v) {
    // (A body's place is held within the world's range: it fits.)
    return {static_cast<std::int32_t>(v.x), static_cast<std::int32_t>(v.y),
            static_cast<std::int32_t>(v.z)};
}

} // namespace

screens::camera_snapshot camera_snapshot_of(const camera_record& camera, const world& w,
                                            std::int64_t now, int blow,
                                            std::vector<screens::camera_hull>& hulls) {
    screens::camera_snapshot s;
    s.tick = static_cast<int>(now);
    s.viewer = 0;
    s.blow = blow;
    const int of = camera.of.empty() ? -1 : w.slot_of(camera.of);
    if (of >= 0) {
        s.at = narrowed(w.at(of));
        s.facing = w.facing(of);
    }
    if (!camera.target.empty())
        if (const int target = w.slot_of(camera.target); target >= 0 && w.shown(target))
            s.target = narrowed(w.at(target));
    if (!camera.look.empty())
        if (const int look = w.slot_of(camera.look); look >= 0)
            s.aim = narrowed(w.at(look));
    hulls.clear();
    if (camera.view.avoid_hulls && of >= 0) {
        for (int i = 0; i < w.slots(); ++i) {
            const bool own = i == of;
            if (!own && (!w.solid(i) || !w.shown(i)))
                continue;
            hulls.push_back({narrowed(w.at(i)), w.facing(i), w.hull(i), w.radius(i), own});
        }
        s.hulls = hulls;
    }
    return s;
}

combat::wide::free_eye blended_eye(const combat::wide::free_eye& from,
                                   const combat::wide::free_eye& to, std::int64_t share) {
    if (share <= 0)
        return from;
    if (share >= whole_share)
        return to;
    const auto part = [share](std::int32_t a, std::int32_t b) {
        return static_cast<std::int32_t>(a +
                                         (static_cast<std::int64_t>(b) - a) * share / whole_share);
    };
    combat::wide::free_eye out = to;
    out.at = {part(from.at.x, to.at.x), part(from.at.y, to.at.y), part(from.at.z, to.at.z)};
    angle h0 = 0, p0 = 0, r0 = 0, h1 = 0, p1 = 0, r1 = 0;
    combat::wide::angles_of(from.facing, h0, p0, r0);
    combat::wide::angles_of(to.facing, h1, p1, r1);
    out.facing = combat::wide::from_angles(
        angle_between(h0, h1, share), angle_between(p0, p1, share), angle_between(r0, r1, share));
    return out;
}

} // namespace starspeed::games::scene3d
