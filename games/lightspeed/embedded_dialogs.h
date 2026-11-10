#pragma once

#include <string_view>

namespace starspeed::games::lightspeed {

/// The sample conversation graph shipped for `key` (a race name such as "fel"), or empty.
std::string_view embedded_dialog(std::string_view key);

}  // namespace starspeed::games::lightspeed
