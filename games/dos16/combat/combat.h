#pragma once

#include "core/bytes.h"
#include "core/rng.h"
#include "games/common/combat/hit_boxes.h"
#include "games/common/flight/attitude.h"
#include "games/common/flight/flight_math.h"
#include "games/common/space3d/trig.h"
#include "games/dos16/combat/flat_object.h"

#include <array>
#include <cstdint>
#include <functional>
#include <optional>
#include <span>
#include <vector>

namespace starspeed::games::combat {

/// How a ship sees its target.
struct aim {
    std::int16_t dx = 0, dy = 0, dz = 0;
    std::int16_t yaw_error = 0, pitch_error = 0; ///< how far to turn to point at it
    std::int16_t gap = 0;                        ///< distance between the surfaces
};
aim aim_at(const object& self, const object& target);

/// Can `self` (a turret, looking along its heading and pitch) reach `target`? The target must be
/// within `range` plus both radii, and the angle between the turret's line of sight and the target
/// must have a cosine above `cone` (a Q15 number: 0 is a quarter turn each way). The distances are
/// the game's estimates.
bool in_line_of_fire(const flight::flight_math& math, const object& self, const object& target,
                     std::int16_t range, std::int16_t cone);

/// One frame of turning toward `want_yaw` and `want_pitch`: at most `turn_rate` (spread over
/// `frame_ticks`) each.
void steer(object& o, std::int16_t frame_ticks);

/// Do the two objects' paths this frame come near each other (a box test of where each went, grown
/// by the radii)?
bool paths_cross(const object& a, const object& b);
/// Is `a` (a point with the radius and travelled distance of its own) inside any of `b`'s boxes?
bool touches(const flight::flight_math& math, const space3d::trig& trig, const object& a,
             const object& b, std::span<const hit_box> boxes, bool later_rounding = false);

/// A forward offset from a craft turned by `m` (`x` to its right, `y` ahead, `z` up).
struct offset {
    std::int16_t x = 0, y = 0, z = 0;
};
offset rotate_offset(const flight::matrix& m, std::int16_t x, std::int16_t y, std::int16_t z);

} // namespace starspeed::games::combat
