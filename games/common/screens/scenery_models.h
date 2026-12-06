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

/// How far ahead of a level camera whose picture plane is `focal` away a mesh of `radius_units`
/// stands to look `radius` pixels from its middle (the picture plane the painter has is twice as
/// far and meshes are projected at half of it); 0 where it cannot stand so: where the disc is
/// larger than the mesh can be made (the mesh cannot stand nearer than twice its radius, which
/// makes it `focal / 2` pixels), or the distance and the radius are not within the 65535 units
/// the painter's depths hold (the GPU cuts what lies further than 2^31 of 32767 to a unit).
std::int64_t scenery_mesh_distance(int radius_units, int radius, int focal);

/// What of a system's two bodies are drawn as meshes in place of their discs.
struct scenery_mesh_choice {
    bool world = false, sun = false;
};

/// One of the bodies as the choice sees it: its mesh (`has_mesh`: the presentation has the
/// meshes it needs), its radius in model units and its disc's radius in pixels, and whether it is
/// in front of the ship at all (`seen`).
struct scenery_mesh_body {
    bool seen = false, has_mesh = false;
    int radius_units = 0, radius = 0;
};

/// Decides both bodies together, before either is drawn: each is a mesh when it has its mesh and
/// can stand off (`scenery_mesh_distance`), and the sun, which the world is drawn over, is
/// a mesh only if the world is one too, unless the world is not drawn at all. (The meshes are on a
/// layer over the picture's discs: a sun that was a mesh over a world that is a disc would turn
/// them round.)
scenery_mesh_choice choose_scenery_meshes(const scenery_mesh_body& world,
                                          const scenery_mesh_body& sun, int focal);

} // namespace starspeed::games::screens
