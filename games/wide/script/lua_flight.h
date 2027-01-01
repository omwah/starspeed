#pragma once
// What a pack's scripts have the models of the cockpit's world do (`starspeed.flight`, see
// docs/modding/experimental/ship-content.md): clips played over whatever a model does, parts turned
// and slid, and the movements its set leaves to the scripts. For looks alone.

#include "games/common/script/lua_parts.h"

#include <memory>

namespace starspeed::games::script {

/// The part of the scripts' API that gives them (lua_parts.h): the wide side's.
std::unique_ptr<lua_part> make_lua_flight_part(const lua_part_sources& sources);

} // namespace starspeed::games::script
