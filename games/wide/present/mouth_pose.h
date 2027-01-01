#pragma once
// A speaking mouth put into the pose of the model that has it: the shapes of its face, or the turn
// of its jaw. For looks alone, and for anything that shows a model that speaks.

#include "games/common/animation/speech.h"
#include "games/common/present/model_pose.h"
#include "games/common/supply/model_moves.h"

namespace starspeed::games::present {

/// Adds to `pose` the mouth `mouth` of its model standing as `shape` says. A sound it has no shape
/// for is made with the one that opens it. A jaw that the pose turns already is turned from there.
void lay_mouth(model_pose& pose, const supply::model_mouth& mouth,
               const animation::mouth_shape& shape);

} // namespace starspeed::games::present
