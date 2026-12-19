#pragma once
// A conversation's action `room_state:<what>` (docs/modding/experimental/rooms.md, the room's
// state from a talk): what a talk shown in a room, or on its own page over one, changes of that
// room. It sets a variable of the room's (the game's variable `room.<room>.<name>`, which a
// graph's conditions read as any), or acts on an object of it: puts it in a state, shows or hides
// it, puts it at a place, walks an actor or turns it.

#include "core/error.h"
#include "games/common/room/room_set.h"

#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <string_view>

namespace starspeed::games::room {

class director;

struct room_state_action {
    enum class kind { set, state, show, hide, place, walk, face };
    kind what = kind::set;
    std::string name;  ///< the variable (set), or the object (the others)
    std::string value; ///< state: the state; walk: an object walked to (empty: a place)
    std::int64_t number = 0;
    int x = 0, y = 0;       ///< place, walk: the place
    facing way = facing::s; ///< face
};

/// The technical ceiling of a room variable's value either way (the game's variables' range a
/// conversation's effects keep).
inline constexpr std::int64_t room_variable_most = 2147483647;

/// Whether `name` is a room variable the program keeps itself (`entered`: how many times the
/// room has been entered, which seeds its numbers): a script or a talk reads it, and may not set
/// it.
bool reserved_room_variable(std::string_view name);

/// Reads what follows `room_state:`: `<variable>=<whole number>`, `state:<object>:<state>`,
/// `show:<object>`, `hide:<object>`, `place:<object>:<x>,<y>`, `walk:<actor>:<x>,<y>`,
/// `walk:<actor>:<object>` or `face:<actor>:<way>`. Why not, where it is none of them.
core::result<room_state_action> read_room_state(std::string_view arg);

/// The name of the game's variable that holds the room `room`'s variable `name`.
std::string room_variable(std::string_view room, std::string_view name);

/// Does the action in the room `room` played by `d`, its variables written to `vars` (null: no
/// game, and a variable is not set). Why not (an object the room has not, a state it has not, an
/// actor that cannot walk there): nothing is done.
core::result<void> apply_room_state(const room_state_action& action, director& d,
                                    std::string_view room,
                                    std::map<std::string, std::int64_t>* vars);

} // namespace starspeed::games::room
