#pragma once
#include "core/error.h"
#include "games/common/supply/place_encounter.h"

#include <string>
#include <string_view>

namespace starspeed::games::supply {

/// Reads `encounters/<name>.json` (docs/modding/schemas/encounter.schema.json). `path` is named in
/// an error's message.
core::result<place_encounter> read_place_encounter(std::string_view text, std::string name,
                                                   const std::string& path);

} // namespace starspeed::games::supply
