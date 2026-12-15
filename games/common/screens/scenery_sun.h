#pragma once
// Where a system's sun stands in the sky beside its world, worked out in whole numbers only, so
// that every machine gets the same direction (no library sine, cosine or root).

#include <array>
#include <cstdint>

namespace starspeed::games::screens {

/// The sine of `degrees` (0 to 90, clamped) as a whole number of 32768ths, from a table of the
/// whole degrees.
int sun_sine(int degrees);

/// The cosine of `degrees` (0 to 90, clamped) as a whole number of 32768ths.
int sun_cosine(int degrees);

/// The direction of a sun that stands `degrees` (1 to 89) from a world in the sky, on the side
/// `side` gives. `world` is the world's direction in the world's axes (x across, y ahead of a ship
/// at heading 0, z up; only its direction counts, not all zero) and `side` is the way from the
/// world to its sun as a ship that is level and faces the world sees it (x to its right, y up; not
/// both zero). The result is in the same axes, its largest part 30000. With `right` the ship's
/// right and `up` the ship's up when it is level and faces the world, the sun is `cos(degrees)` of
/// the world's direction and `sin(degrees)` of `side.x * right + side.y * up`, both made of length
/// 1.
std::array<std::int32_t, 3> sun_direction(const std::array<int, 3>& world,
                                          const std::array<int, 2>& side, int degrees);

} // namespace starspeed::games::screens
