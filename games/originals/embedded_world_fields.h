#pragma once
// The names the original games give places among their world's variables, embedded in the build.
#include <string_view>

namespace starspeed::games::originals {

/// The text of the embedded `world_fields.json` (`key` is "fields").
std::string_view embedded_world_fields(std::string_view key);

} // namespace starspeed::games::originals
