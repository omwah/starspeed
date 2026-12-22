#pragma once
// The original games' flat world as a mod's species functions fly it (lua_species_binding.h).

#include "games/common/script/lua_species_binding.h"

namespace starspeed::games::script {

/// The flat world, given to the loader of the scripts by the top level.
const lua_world& flat_lua_world();

} // namespace starspeed::games::script
