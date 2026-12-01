#pragma once
// `ss.species` and `ss.species_maker`: how a species' ships think and set their fights up, in Lua.

#include <memory>
#include <string>
#include <string_view>
#include <vector>

struct lua_State;

namespace starspeed::script {
class lua_mod;
}

namespace starspeed::games::hooks {
class mod_host;
}

namespace starspeed::games::script {

/// Whose ships a mod's functions fly: the species of a number, or every species whose data names
/// the maker.
struct lua_species_key {
    int number = 0;    ///< the species' number (0: it is the maker's name that says)
    std::string maker; ///< the name its data's `fight` selects
};

/// The names a species' functions find in `fight`, and the fields of one of its objects.
std::vector<std::string_view> fight_names();
std::vector<std::string_view> object_field_names();

/// Lays a mod's functions over the species' rules. The table at `table` on the mod's stack has
/// `think`, `spawn` or both. Raises a Lua error for a table that will not do.
void lay_species(hooks::mod_host& host, starspeed::script::lua_mod& mod,
                 std::weak_ptr<const void> there, lua_species_key key, int table);

} // namespace starspeed::games::script
