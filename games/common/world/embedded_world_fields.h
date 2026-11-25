#pragma once

#include <string_view>

namespace starspeed::games::common {

/// The layout of the world's variables (key "layout").
std::string_view embedded_world_fields(std::string_view key);

} // namespace starspeed::games::common
