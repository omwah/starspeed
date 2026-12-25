#pragma once
// The attitude of a system's body drawn as a model: its axes in the world, turned about its own
// axis, as the fight's whole numbers hold it (`scenery_facing`) and in real numbers (the reference
// it is held to, and what a mesh drawn straight ahead of a level camera needs to show them as the
// ship's camera sees them), and its light as the camera sees it. Square roots and products only,
// so that every machine gets the same numbers.

#include "games/common/flight/attitude.h"
#include "games/common/space3d/matrix.h"

#include <array>
#include <cstdint>
#include <optional>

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

/// The attitude (Q30, as the wide world keeps it: rows the world's x, y and z, columns the body's
/// right, nose and up) of a body of the fight's space that shows a mesh whose axes (as glTF has
/// them: +y up, +z the nose, +x the left) are those `axes_of_model(towards, axis)` gives, turned
/// about y by `turned_about_y(., sine, cosine)`: right is -x, the nose +z, up +y. Worked out in
/// whole numbers only (Q30 vectors, the wide maths' roots and its `orthonormal`), so that every
/// machine has the same attitude, which the fight's hash reads.
std::array<std::int32_t, 9> scenery_facing(const std::array<int, 3>& towards,
                                           const std::array<int, 3>& axis, int sine, int cosine);

/// The orientation (Q15) to give a mesh made by `make_mesh_model` and drawn straight ahead of a
/// level camera so that it shows `axes` of the world as the ship whose camera is `camera` sees
/// them.
space3d::mat3 mesh_orientation(const model_axes& axes, const flight::matrix& camera);

/// A direction of the world as `camera` sees it, in the axes the painter's light is given in (x
/// right, y up, z towards the ship) and of length 16384.
space3d::vec3 light_in_camera(const std::array<double, 3>& world, const flight::matrix& camera);

/// The light of a body drawn in the ships' own pass, which the painter turns by the body's attitude
/// in the world and not by the camera: the world's direction `light` as it is, whatever way the eye
/// is turned, or (none) from the eye that `camera` is of. In the axes and of the length above.
space3d::vec3 light_of_body(const std::optional<std::array<double, 3>>& light,
                            const flight::matrix& camera);

} // namespace starspeed::games::screens
