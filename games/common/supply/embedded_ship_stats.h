#pragma once
// The book of the original games' ships' numbers, embedded in the build.
#include <string_view>

namespace starspeed::games::supply {

/// The text of the embedded `ship_stats.json` (`key` is "ship_stats").
std::string_view embedded_ship_stats(std::string_view key);

} // namespace starspeed::games::supply
