#pragma once

#include "input/input.h"

#include <string>
#include <string_view>

namespace starspeed::platform {

/// Builds an input code from a device prefix and the platform's name for a
/// key or button: lower-cased, with spaces and dashes turned into '_'.
/// make_code("key", "Left Shift") == "key:left_shift".
input::input_code make_code(std::string_view device, std::string_view name);

/// The name of a gamepad's button `n`, counted as SDL counts them ("south", "left_shoulder", "dpad_up"): what
/// follows "pad:" in a binding. The face buttons are named by where they are. Empty for a button without a name.
std::string_view pad_button_name(int n);

} // namespace starspeed::platform
