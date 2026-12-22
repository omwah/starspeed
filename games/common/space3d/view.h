#pragma once
/// What a 3D view is drawn into and through, for every painter: the picture's pixels, the window
/// the view is clipped to, and the rotations the games build from three angles.

#include "games/common/space3d/matrix.h"
#include "games/common/space3d/trig.h"

#include <cstdint>

namespace starspeed::games::space3d {

/// The drawing area: 8-bit pixels, `pitch` bytes per row.
struct frame_surface {
    std::uint8_t* pixels = nullptr;
    int pitch = 320;
};

/// The window the 3D view is clipped to (inclusive), and where its centre is.
struct view_window {
    int left = 0, top = 0, right = 319, bottom = 199;
    int centre_x = 160, centre_y = 100;
    /// How far the picture plane is from the eye, in the units the window is told in (256 in the
    /// original games): a point `x` to the side of the view's axis and `z` ahead lands `focal / 2 *
    /// x / z` from the centre. A wider window wants a longer one, or the view becomes a fisheye.
    /// Only the painter of new models (meshes) and the target bracket read it.
    int focal = 256;
};

/// Rotation matrices from three angles, as the original builds them (the two axis orders).
mat3 rotation_zyx(const trig& t, std::uint16_t a, std::uint16_t b, std::uint16_t c);
mat3 rotation_xyz(const trig& t, std::uint16_t a, std::uint16_t b, std::uint16_t c);

/// The orientation the game hands the renderer for an object. It is given three angles, builds the
/// rotation they make (as it does for the camera, from their negatives for the first two) and then
/// turns that matrix round (transposes it). For a ship whose heading, pitch and roll are known the
/// angles are the negated heading, the pitch and the roll.
mat3 object_orientation(const trig& t, std::uint16_t turn, std::uint16_t pitch, std::uint16_t roll);

} // namespace starspeed::games::space3d
