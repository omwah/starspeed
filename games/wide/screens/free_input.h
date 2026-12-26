#pragma once
// The player's keys, mouse, wheel and stick as what a free camera is asked in one tick: the
// thruster keys move it, the turn keys, the mouse and the stick turn it, the roll thrusters (and
// Shift with the turn keys) tilt it, and the wheel or the pad's shoulders work its lens. It only
// reads the input.

#include "games/wide/screens/free_camera.h"
#include "input/input.h"

namespace starspeed::games::screens {

/// What is asked of a camera that shows `fov` degrees across, in one tick of `ticks_per_second`.
/// The mouse moves it at `mouse_speed` (1: its own); `inverted` turns the up and down of the mouse
/// and the stick round, as the airplane control does a ship's.
free_camera_input read_free_camera(const input::input_state& in, int fov, int ticks_per_second,
                                   double mouse_speed, bool inverted);

} // namespace starspeed::games::screens
