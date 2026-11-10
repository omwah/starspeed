#pragma once

#include <string>
#include <string_view>

#include "input/input.h"

namespace starspeed::platform {

/// Builds an input code from a device prefix and the platform's name for a
/// key or button: lower-cased, with spaces and dashes turned into '_'.
/// make_code("key", "Left Shift") == "key:left_shift".
input::input_code make_code(std::string_view device, std::string_view name);

}  // namespace starspeed::platform
