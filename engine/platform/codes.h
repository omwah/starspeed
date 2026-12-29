#pragma once

#include "input/input.h"

#include <string>
#include <string_view>
#include <vector>

namespace starspeed::platform {

/// Builds an input code from a device prefix and the platform's name for a
/// key or button: lower-cased, with spaces and dashes turned into '_'.
/// make_code("key", "Left Shift") == "key:left_shift".
input::input_code make_code(std::string_view device, std::string_view name);

/// The name of a gamepad's button `n`, counted as SDL counts them ("south", "left_shoulder", "dpad_up"): what
/// follows "pad:" in a binding. The face buttons are named by where they are. Empty for a button without a name.
std::string_view pad_button_name(int n);

/// Whether `code` is written as a device gives it, so that something can press it: a key's name as
/// `make_code` makes it (which keys there are is not known here), a button of a gamepad's, or one
/// of the mouse's.
bool is_code(std::string_view code);

/// The pushes of a gamepad's right stick and triggers that count as held, for `axis_events`.
struct axis_pushes {
    bool left = false, right = false, up = false, down = false; ///< the right stick's
    bool left_trigger = false, right_trigger = false;
};

/// Turns the place `value` (-32768 to 32767) of a gamepad's axis `axis`, counted as SDL counts
/// them, into buttons: the right stick pushed half way or more is `pad:right_stick_left`, `_right`,
/// `_up` or `_down`, a trigger pulled as far `pad:left_trigger` or `pad:right_trigger`, held until
/// it is back within a third. Any other axis gives nothing.
void axis_events(axis_pushes& held, int axis, int value, std::vector<input::input_event>& out);

/// Turns the mouse's wheel by `steps` notches (positive: away from the player, up a page) into
/// `mouse:wheel_up` or `mouse:wheel_down` going down and up again for each whole notch, so that
/// each is seen as pressed for a tick. `rest` keeps a part of a notch (a smooth wheel or a touchpad
/// gives parts) until more turning the same way makes it whole; turning the other way forgets it.
void wheel_events(float& rest, float steps, std::vector<input::input_event>& out);

} // namespace starspeed::platform
