#pragma once
// The sums of the encounter's layout views: a flat map seen from any angle, and the camera that
// orbits in the 3D view (which the game's star map looks through too:
// `games/common/space3d/orbit_camera.h`). The world's axes are the game's: x across to the right, y
// ahead, z up.

#include "games/common/space3d/orbit_camera.h"

namespace starspeed::studio::layout {

using games::orbit_view::dot;
using games::orbit_view::length;
using games::orbit_view::lens;
using games::orbit_view::nose;
using games::orbit_view::orbit;
using games::orbit_view::rad;
using games::orbit_view::vec3;

/// A flat map's plane: `turn` degrees about the up axis, then tipped `tilt` degrees from looking
/// straight down (0) to looking level (90).
struct plane {
    double turn = 0, tilt = 0;
    vec3 right() const { return {std::cos(rad(turn)), -std::sin(rad(turn)), 0}; }
    vec3 up() const {
        return {std::sin(rad(turn)) * std::cos(rad(tilt)),
                std::cos(rad(turn)) * std::cos(rad(tilt)), std::sin(rad(tilt))};
    }
};
inline constexpr plane from_above{0, 0}, from_side{-90, 90}, from_front{180, 90};

} // namespace starspeed::studio::layout
