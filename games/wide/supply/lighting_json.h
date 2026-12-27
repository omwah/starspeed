#pragma once
// Reads a pack's `content/lighting.json`, by which it asks for lighting.

#include "core/error.h"
#include "games/common/supply/lighting.h"

#include <string>
#include <string_view>

namespace starspeed::games::supply {

/// The path of the record in a pack. A pack without the file is drawn without lighting.
inline constexpr std::string_view lighting_path = "content/lighting.json";

/// Reads the lighting from `text` (the JSON of `file`, which errors name). `{}` is the usual look.
/// Refused: text that is not a JSON object, keys the file does not know, strengths that are not
/// whole numbers from 0 to 200, and an `own_light` that is not a list of `<set>:<mesh>` names, and a `sun_from` that is not three whole numbers, not all
/// zero.
core::result<pack_lighting> read_lighting_json(std::string_view text, const std::string& file);

} // namespace starspeed::games::supply
