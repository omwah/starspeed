#pragma once

#include "games/common/combat/wide/wide_math.h"

#include <cstdint>

/// The torque-free turning of a body whose inertia is not the same about every axis: its spin is
/// not constant, it precesses. With the principal moments `K_x`, `K_y`, `K_z` (here the squared
/// radii of gyration about the body's own axes: the mass divides out) and the right-handed angular
/// velocity `w` in the body's axes, Euler's equations are `K_x dw_x = (K_y - K_z) w_y w_z` and the
/// cyclic others. A spin about the longest or the shortest axis is steady; one about the middle
/// axis is not: a little off it, the body flips over and over. The energy `sum K_i w_i^2` and the
/// size of the angular momentum `sum K_i^2 w_i^2` do not change.
///
/// The equations are integrated by the implicit midpoint rule, which keeps both of those for the
/// equations as they are written, worked out in whole numbers with sixteen more bits below the
/// whole units of the spin (`spin_fraction_bits`), so that the rounding of a frame is 2^-16 of a
/// spin unit. Whole numbers only.
namespace starspeed::games::combat::wide {

/// The bits below the whole units that a spin keeps while it precesses.
constexpr int spin_fraction_bits = 16;

/// Whether a body of these squared radii of gyration (about its x, y and z) has any gyroscopic
/// term: two of the radii differ.
bool is_anisotropic(const vec64& radius2);

/// What a frame of precession comes to for a body with a spin (turn units a frame about the
/// body's own axes, as `body::spin` is: x pitch, y roll, z yaw, the yaw's sign the flat world's,
/// opposite to a right-handed turn about the up axis) and the part of it below its whole units
/// (0 to 65535 on each axis).
struct precession {
    vec64 mid;         ///< the spin averaged over the frame, whole units (what turns the attitude)
    vec spin;          ///< the spin at the end of the frame, whole units
    vec fraction;      ///< and what lies below them
    bool done = false; ///< false: nothing changed (no term, a spin too great, or a step refused)
};

/// The spin after one frame and the mean spin over it. `radius2` are the squared radii of
/// gyration (each at least 1). A frame is cut into as many steps as the spin needs to turn by
/// about a sixteenth of a radian at most in each (up to 64). A spin of 2^30 or more on an axis
/// (a quarter of a turn a frame) is left as it is, and so is a frame whose result would have more
/// energy than it began with (by more than a millionth).
precession precess(const vec64& radius2, const vec& spin, const vec& fraction);

/// `m` (a body's attitude) turned by the vector `turn` in the body's own axes: the right-handed
/// turn about `turn`'s direction by its length, in 2^32 to the turn (x and y as `body::spin`'s, z
/// the right-handed turn about the up axis, which is minus the yaw). Exact up to the rounding of
/// Q30; the result is not made orthonormal (see `orthonormal`).
mat rotated_by(const mat& m, const vec64& turn);

} // namespace starspeed::games::combat::wide
