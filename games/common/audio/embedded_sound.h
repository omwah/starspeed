#pragma once

#include <string_view>

namespace starspeed::games::sound_data {

/// The sound description shipped for a game: "lightspeed" or "hyperspeed" (empty for any other key).
std::string_view embedded(std::string_view game);

} // namespace starspeed::games::sound_data
