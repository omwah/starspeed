#pragma once
/// A Lua mod's rooms (experimental; docs/modding/experimental/rooms.md):
///
/// - `ss.room(name, [opts,] fn)` registers the room `name` (main chunk only; a name no other room
///   has, of 1 to 24 lower case letters, digits and `_`). Its options: `set` (its set file's name
///   in `rooms/`, its own name by default; false: it has none), `music` ("keep", the default,
///   "silence" or a cue), `music_after` ("keep" or "stop"), `seed` (its own random numbers'),
///   `leave` ("key", the default: the leave key leaves it; "script": only `r.leave` does) and
///   `on_leave` (a function run once as the room is left, given `r` and the arguments; it cannot
///   wait);
/// - `r.down(action)` says whether a key of an action is held now, `r.arrows("script")` gives the
///   script the arrows, and `r.point(object)` points at an object as the keys do;
/// - `r.on_key(action, fn)` has `fn(r)` run, as an `on_click` does, as the player presses the key
/// of
///   an action the mod registered for rooms (`ss.register_action(name, codes, "room")`);
/// - `r.action(name)` runs an action the mod registered for its conversations (`ss.action`);
/// - `ss.room_open(name, args)` asks for the room to be entered (a request,
///   hooks/script_requests.h: at the next safe point, never over a fight), with `args` (a table of
///   plain values, copied).
///
/// The room's function runs as a thread of the mod's, `fn(r, args)`, as the room is entered: it
/// blocks (the player's pointer and keys do nothing but leave) until it returns. `r` holds the
/// room's calls: `r.object` (an object of the set by its id, or one made from a table), `r.wait`,
/// `r.thread` (a thread that blocks nothing), `r.leave`, `r.random`, `r.caption`, `r.sound`... An
/// object's handle has its own calls (`o:set_state`, `o:wait_tag`...) and the script's handlers:
/// `on_click(o)`, run as the thread that blocks as the player clicks it or chooses it with the
/// keys, and `on_frame(o, name)`, called as its sprite's frames fire names. An error in any of them
/// ends the room and leaves the mod on. `ss.random` raises inside a room (`r.random` is the room's
/// own).
#include "games/common/hooks/campaign_view.h"
#include "games/common/hooks/game_data.h"
#include "games/common/hooks/room_scripts.h"
#include "games/common/hooks/script_requests.h"
#include "games/common/script/lua_parts.h"
#include "script/lua_runtime.h"

#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <string_view>

namespace starspeed::games::script {

struct lua_rooms;

/// What the rooms of every mod share: made once by the loader.
/// `variables` gives the game's variables (null: no game is being played), which a room's
/// variables (`r.var`, `r.set_var`) are kept among.
std::shared_ptr<lua_rooms> make_room_state(starspeed::script::lua_runtime& runtime,
                                           std::shared_ptr<hooks::script_requests> requests,
                                           const hooks::game_data* data,
                                           std::function<hooks::variable_map*()> variables,
                                           std::function<std::optional<int>()> ship_system,
                                           std::weak_ptr<const void> there);

/// Gives a mod `ss.room` and `ss.room_open`, and the calls of its rooms. `unsettled` is told of a
/// part that is not settled as the mod uses it.
void give_rooms(const std::shared_ptr<lua_rooms>& state, starspeed::script::lua_mod& mod,
                const std::function<void(std::string_view)>& unsettled);

/// Forgets the rooms `mod` registered (its loading failed, and nothing it registered is to run):
/// their names may be registered by another.
void forget_rooms(lua_rooms& state, const starspeed::script::lua_mod& mod);

/// The rooms registered, as the game finds them.
std::unique_ptr<hooks::room_scripts> room_service(std::shared_ptr<lua_rooms> state);

/// The part of the scripts' API that gives them (lua_parts.h): the wide side's.
std::unique_ptr<lua_part> make_lua_room_part(const lua_part_sources& sources);

} // namespace starspeed::games::script
