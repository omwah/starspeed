#pragma once
// What a game shows in place of a picture, a talk's terrain or a body's model as the game goes on:
// a variable of the game says which.

#include <cstdint>
#include <map>
#include <string>
#include <string_view>
#include <vector>

namespace starspeed::games::supply {

/// The stand-ins of one name: the one shown is `of` at the place the variable `var` holds, from 0.
struct stand_in_list {
    std::string var;
    std::vector<std::string> of;
};

/// A game's stand-ins, by the name each list stands in for.
struct stand_ins {
    using by_name = std::map<std::string, stand_in_list, std::less<>>;
    by_name pictures; ///< a system's picture (`systems/harbour`)
    by_name terrains; ///< a conversation's terrain scene
    by_name models;   ///< the model of a system's second body, a mesh of the scenery's set
};

/// What is shown for `name`: its stand-in at the place its variable holds in `vars` (a variable
/// that is not there holds 0), or `name` itself where it has no stand-ins, the variable's value
/// names none, or there are no variables (null: no game is being played).
inline std::string stand_in_for(const stand_ins::by_name& lists, const std::string& name,
                                const std::map<std::string, std::int64_t>* vars) {
    const auto list = lists.find(name);
    if (list == lists.end() || !vars)
        return name;
    const auto held = vars->find(list->second.var);
    const std::int64_t at = held == vars->end() ? 0 : held->second;
    if (at < 0 || at >= static_cast<std::int64_t>(list->second.of.size()))
        return name;
    return list->second.of[static_cast<std::size_t>(at)];
}

} // namespace starspeed::games::supply
