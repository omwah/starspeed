#pragma once
// The attitude of a far-off body drawn as a model: its axes in the world, turned about its own
// axis, and what a mesh drawn straight ahead of the view needs to show them as the ship's camera
// sees them. Square roots and products only, so that every machine gets the same numbers.

#include "games/common/flight/attitude.h"
#include "games/common/space3d/matrix.h"

#include <array>
#include <cstdint>

namespace starspeed::games::screens {

/// A model's three axes (its x, its y, its z) in the world's axes (x across, y ahead of a ship at
/// heading 0, z up), each of length 1.
using model_axes = std::array<std::array<double, 3>, 3>;

/// A direction `seen` as a level ship that faces the body in the world direction `towards` sees
/// it (x to the ship's right, y up, z towards the ship), as a vector of length 1 in the world's
/// axes. With the ship's right `towards x up` and its up `right x towards` for the world's up
/// (0, 0, 1) ((1, 0, 0) and (0, 1, 0) at the poles). `seen` is not all zero.
std::array<double, 3> world_direction(const std::array<int, 3>& towards,
                                      const std::array<int, 3>& seen);

/// The axes of a model whose +y points the way `axis` is seen (as in `world_direction`) and whose
/// +z faces the ship as far as the axis allows (a model whose axis points at the ship has its +z
/// the ship's up). Its +x is +y x +z.
model_axes axes_of_model(const std::array<int, 3>& towards, const std::array<int, 3>& axis);

/// `axes` turned about their y by an angle whose sine and cosine (Q15, 32767 is 1) are given, so
/// that what faces the ship goes to the ship's right.
model_axes turned_about_y(const model_axes& axes, int sine, int cosine);

/// The orientation (Q15) to give a mesh made by `make_mesh_model` and drawn straight ahead of a
/// level camera so that it shows `axes` of the world as the ship whose camera is `camera` sees
/// them.
space3d::mat3 mesh_orientation(const model_axes& axes, const flight::matrix& camera);

/// A direction of the world as `camera` sees it, in the axes the painter's light is given in (x
/// right, y up, z towards the ship) and of length 16384.
space3d::vec3 light_in_camera(const std::array<double, 3>& world, const flight::matrix& camera);

} // namespace starspeed::games::screens
