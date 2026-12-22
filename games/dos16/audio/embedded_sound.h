#pragma once

#include <string_view>

namespace starspeed::games::sound_data {

/// A sound description shipped with the program, by its game's key (with "_mt32" added, the one of
/// its MT-32 driver); empty for any other key.
std::string_view embedded(std::string_view game);

} // namespace starspeed::games::sound_data
