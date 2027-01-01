#pragma once
// How a model stands at a moment of the motions it makes (scene3d_track.h), in the numbers a
// picture is drawn with. For looks alone: what a 3D scene and a flight both draw their models by.

#include "games/common/present/model_pose.h"
#include "games/common/supply/lighting.h"
#include "games/wide/present/mesh_pose.h"
#include "games/wide/scene3d/scene3d_track.h"

#include <array>
#include <vector>

namespace starspeed::games::scene3d {

/// Where in its clip a model is at the tick `now`, which may lie between two, in seconds.
double seconds_into(const clip_track& t, double now, int ticks_per_second);

/// How far a clip has been come to from those before it, setting off and arriving slowly.
double share_of(const clip_track& t, double now);

/// A turn as a pose has it.
std::array<std::array<double, 3>, 3> turn_of(const mat& facing);

/// What a script's turns and moves of a part have made of it at the tick `now`.
present::model_pose::part_pose laid(const part_track& t, double now, int ticks_per_second);

/// Adds to `out` what `shapes` give the face of its model at the tick `now`.
void lay_shapes(present::model_pose& out, const std::vector<shape_track>& shapes, double now);

/// `lamps` with each that is fixed to a part of the model moved as `parts` says.
std::vector<supply::model_light> carried_lamps(const std::vector<supply::model_light>& lamps,
                                               const present::carried_parts& parts);

} // namespace starspeed::games::scene3d
