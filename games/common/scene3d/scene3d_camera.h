#pragma once
// The cameras of a 3D scene at a tick: what a camera of the set reads of the scene's world (the
// body it is of, the target it frames, the body it looks at, the hulls it is kept out of and the
// shake), and the eye between two cameras as the picture blends from one to the other. Whole
// numbers only (the wide world's own maths): the same scene gives the same eyes on every compiler
// and machine.

#include "games/common/combat/wide/wide_world.h"
#include "games/common/scene3d/scene3d_set.h"
#include "games/common/scene3d/scene3d_world.h"
#include "games/common/screens/cinematic_camera.h"

#include <cstdint>
#include <vector>

namespace starspeed::games::scene3d {

/// What `camera` reads of `w` at the tick `now`: the place and attitude of the body it is of (the
/// world's middle, square to its axes, for a camera of the world), the target it frames and the
/// body it looks at where they are in the world (and the target shown), and the hulls of the
/// world's ships and craft that are shown (and the body it is of, marked as its own) where it is
/// kept out of them and is of a body (a camera of the world has no body to keep in sight, and is
/// not moved). `hulls` holds what the snapshot's hulls point at. `blow` is the shake, 0 to 256.
screens::camera_snapshot camera_snapshot_of(const camera_record& camera, const world& w,
                                            std::int64_t now, int blow,
                                            std::vector<screens::camera_hull>& hulls);

/// The eye `share` (Q16) of the way from `from` to `to`: its place in a straight line, and each of
/// its heading, pitch and roll the short way round. Exactly `from` at 0 and `to` at the whole.
combat::wide::free_eye blended_eye(const combat::wide::free_eye& from,
                                   const combat::wide::free_eye& to, std::int64_t share);

} // namespace starspeed::games::scene3d
