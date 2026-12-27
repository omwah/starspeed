#pragma once
// Reads a pack's `content/star_map.json`, how its star map in three dimensions looks.

#include "core/error.h"
#include "games/common/supply/star_map_look.h"

#include <string>
#include <string_view>

namespace starspeed::games::supply {

/// The path of the record in a pack. A pack without the file has the map its chart's layout says.
inline constexpr std::string_view star_map_path = "content/star_map.json";

/// Reads the look from `text` (the JSON of `file`, which errors name). `{}` is the usual look:
/// shaded balls in automatic colours. Refused: what is not of the file's form, with what is
/// accepted.
core::result<star_map_look> read_star_map_json(std::string_view text, const std::string& file);

} // namespace starspeed::games::supply
