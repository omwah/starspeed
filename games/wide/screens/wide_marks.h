#pragma once

// Where the marks of a view of the wide world go: the mark on the chosen target and the flight
// path marker, placed by the wide world's whole-number maths (drawn by `draw_target_mark` and
// `draw_flight_path`).
#include "games/common/screens/cockpit_instruments.h"

#include <optional>

namespace starspeed::games::screens {

/// The mark's place for a target whose own middle is seen at `seen` (`flight::camera_vector`), in
/// a view `width` by `height` with a picture plane `focal` away, whose pixels are square or (as
/// the original games') taller than wide.
///
/// `drawn` is what its mesh covers of the view, from the view's top left corner (see
/// `present::model_painter::extent_of`). The mark's middle is the middle of that, and how large
/// the target is seen is the larger of its half width and half height. Without it (a target that
/// has no mesh) they are the target's own middle and what its `radius`, in units, shows.
///
/// The corners are the style's `padding` outside what is seen, never nearer the middle than
/// `least` and never further than `most`. A target behind the camera, or whose middle is out of
/// the view, has the arrow, which is on the side of the view the target is on; one dead astern, to
/// the right.
target_mark_place place_target_mark(const flight::camera_point& seen, int radius,
                                    const std::optional<present::seen_extent>& drawn, int width,
                                    int height, int focal, bool square_pixels,
                                    const cockpit_layout::target_mark_style& style);

/// The marker's place for a velocity seen at `going` (`flight::camera_vector` of the velocity), in
/// a view as `place_target_mark` has it. The place is the nearest unit, so that a ship that goes
/// where it points has it on the view's middle. A velocity out of the view, or behind the camera,
/// has the arrow on its side; one within a few degrees of dead astern, at the foot of the view.
flight_path_place place_flight_path(const flight::camera_point& going, int width, int height,
                                    int focal, bool square_pixels, int inset);

} // namespace starspeed::games::screens
