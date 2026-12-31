#pragma once
#include <string_view>

namespace starspeed::games {

/// The modules of the original games. A game that runs on one shows that game's own models, which
/// true colour does not, so it stays on its palette unless it asks. (games/builtin_modules.cpp
/// holds the names to the modules'; they are here, as what the games share names none of them.)
inline constexpr std::string_view original_module_ids[] = {"starspeed.lightspeed",
                                                           "starspeed.hyperspeed"};

} // namespace starspeed::games
