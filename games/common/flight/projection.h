#pragma once

#include "games/common/flight/attitude.h"

#include <cstdint>

namespace starspeed::games::flight {

/// Where a point lies on the screen.
struct screen_point {
    std::int16_t x = 0, y = 0;
    bool in_front = false; ///< false: it is at or behind the camera (x and y are then -1000), or
                           ///< so far off that the game gives up on it (-32768)
};

/// Projects the point (dx, dy, dz) (the position of a thing relative to the camera, in the
/// game's axes: dz up) through `camera` (the same rotation the 3D drawing uses) onto a view whose
/// middle is (centre_x, centre_y), with the aspect correction for pixels taller than wide. This
/// is how the game puts the target bracket on a ship. `focal` is the picture plane's distance (256
/// in the original games; a view with a longer one shows a narrower field of view).
screen_point project_point(const matrix& camera, std::int16_t dx, std::int16_t dy, std::int16_t dz,
                           int centre_x, int centre_y, int focal = 256);

/// `project_point` for a point of any 32-bit offset: the sums are taken in 64 bits and there is no
/// cap at 16,383 units. A point whose depth is under a unit or behind the camera is not in front;
/// one that projects off by more than the 16-bit screen coordinates is held to them. For a point
/// that `project_point` takes, the two agree to a pixel at the original games' `focal` of 256 and
/// to two pixels at any other (the original rounds in 16 bits at each step, this one once).
screen_point project_point_wide(const matrix& camera, std::int32_t dx, std::int32_t dy,
                                std::int32_t dz, int centre_x, int centre_y, int focal = 256);

} // namespace starspeed::games::flight
