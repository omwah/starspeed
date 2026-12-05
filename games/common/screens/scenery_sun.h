#pragma once
// Where the second body of a system's window stands: the sun beside the world, worked out in whole
// numbers only, so that every machine gets the same direction (no library sine, cosine or root).

#include <array>
#include <cstdint>

namespace starspeed::games::screens {

/// The sine of `degrees` (0 to 90, clamped) as a whole number of 32768ths, from a table of the
/// whole degrees.
int sun_sine(int degrees);

/// The cosine of `degrees` (0 to 90, clamped) as a whole number of 32768ths.
int sun_cosine(int degrees);

/// The direction of a sun that stands `degrees` (1 to 89) from a world in the sky, on the side its
/// picture's light comes from. `world` is the world's direction in the world's axes (x across, y
/// ahead of a ship at heading 0, z up; only its direction counts, not all zero) and `light` is the
/// way from the world to its sun on the world's picture (x to the right, y down; not both zero).
/// The result is in the same axes, its largest part 30000. With `right` the ship's right and `up`
/// the ship's up when it is level and faces the world, the sun is `cos(degrees)` of the world's
/// direction and `sin(degrees)` of `light.x * right - light.y * up`, both made of length 1.
std::array<std::int32_t, 3> sun_direction(const std::array<int, 3>& world,
                                          const std::array<int, 2>& light, int degrees);

/// For a body placed by a fixed offset instead of a direction: how far in pixels (across, down) the
/// sun's middle is from the world's, `focal / 2 * tan(degrees)` along `light`.
std::array<int, 2> sun_shift(int focal, const std::array<int, 2>& light, int degrees);

} // namespace starspeed::games::screens
