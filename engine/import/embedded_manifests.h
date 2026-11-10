#pragma once

#include <string_view>

namespace starspeed::import {

/// The text of the manifest shipped for `build_id`, or empty if there is none.
/// The text is compiled in from games/<game>/manifest.toml by CMake.
std::string_view embedded_manifest_text(std::string_view build_id);

}  // namespace starspeed::import
