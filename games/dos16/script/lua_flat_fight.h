#pragma once
// The original games' flat world as a mod's species functions fly it (lua_species_binding.h).

#include "games/common/script/lua_species_binding.h"

#include <string_view>
#include <vector>

namespace starspeed::games::script {

/// The flat world, given to the loader of the scripts by the top level.
const lua_world& flat_lua_world();

/// The names of the fields of one of the flat world's objects, as a species' functions find them.
std::vector<std::string_view> object_field_names();

} // namespace starspeed::games::script
