#pragma once

#include <string_view>

namespace starspeed::games::dialogs {

/// The conversation graph (or list of graphs) the build ships under `key`, such as "fel" or "hs_species"; empty if
/// there is none. Each game's graphs are in its own `dialog/` folder.
std::string_view shipped(std::string_view key);

} // namespace starspeed::games::dialogs
