#pragma once
// How the models of a 3D scene's bodies stand at a moment, for its picture, its lamps and its
// particles: worked out from what the scene holds of their clips and parts in whole numbers
// (`clip_track`, `part_track`, `shape_track`, the line it says). For looks alone: the scene reads
// nothing back from it.

#include "games/common/present/model_pose.h"
#include "games/common/supply/lighting.h"
#include "games/common/supply/model_moves.h"
#include "games/wide/present/mesh_pose.h"
#include "games/wide/scene3d/scene3d_world.h"

#include <memory>
#include <optional>
#include <vector>

namespace starspeed::games::scene3d {

class director;

/// The pose of the model of the body in `slot` at the tick `now`, which may lie between two (none:
/// it stands as its file leaves it).
std::optional<present::model_pose> pose_of(const world& bodies, int slot, double now);

/// Adds to `out` what `shapes` give the face of its model at the tick `now`.
void lay_shapes(present::model_pose& out, const std::vector<shape_track>& shapes, double now);

/// Where the parts of the body's model are at the tick `now` (null: nothing of it can be moved).
std::unique_ptr<present::carried_parts> parts_of_model(const director& scene, int slot, double now);

/// Where a pose takes the parts of the body's model, for what is fixed to them (null: it stands as
/// its file leaves it).
std::unique_ptr<present::carried_parts> carried_of(const director& scene, int slot, double now);

/// `lamps` with each that is fixed to a part of the model moved as `parts` says.
std::vector<supply::model_light> carried_lamps(const std::vector<supply::model_light>& lamps,
                                               const present::carried_parts& parts);

} // namespace starspeed::games::scene3d
