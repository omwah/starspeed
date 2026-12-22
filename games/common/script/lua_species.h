#pragma once
// `ss.species` and `ss.species_maker`: how a species' ships think and set their fights up, in Lua.

#include <functional>
#include <memory>
#include <optional>
#include <span>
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

/// The effect a sound's name plays in the game being run; nothing for a name it has not, which the
/// one who answers reports.
using sound_numbers = std::function<std::optional<int>(std::string_view name)>;

class lua_world;

/// Lays a mod's functions over the species' rules, in each of `worlds` (lua_species_binding.h: the
/// worlds the program's sides give). The table at `table` on the mod's stack has `think`, `spawn`
/// or both. Raises a Lua error for a table that will not do.
void lay_species(hooks::mod_host& host, starspeed::script::lua_mod& mod,
                 std::weak_ptr<const void> there, lua_species_key key, int table,
                 sound_numbers sounds, std::span<const lua_world* const> worlds);

} // namespace starspeed::games::script
