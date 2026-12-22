#pragma once
/// A Lua mod's 3D scenes (experimental; docs/modding/experimental/scenes-3d.md):
///
/// - `ss.scene3d(name, [opts,] fn)` registers the scene `name` (main chunk only; a name no other
///   scene has, of 1 to 24 lower case letters, digits and `_`). Its options: `skip` ("escape", the
///   default, "any" or "none"), `music` ("keep", the default, "silence" or a cue), `music_after`
///   ("keep" or "stop"), `on_skip` and `on_end` (functions run once as the scene is skipped or
///   ends, each given `s` and the arguments; they cannot wait), `seed` (the scene's own random
///   numbers'), `set` (its set file's name in `scenes/3d/`, its own name by default; false: it has
///   none);
/// - `ss.play_scene3d(name, args, opts)` asks for the scene to be played (a request,
///   hooks/script_requests.h: at the next safe point, never over a fight), with `args` (a table of
///   plain values, copied), `opts.once` (true by default: not again in a game that has seen it,
///   kept as the variable `scene3d.<name>.seen`) and `opts.place` ("before", "after" or
///   "instead": in a moment's handler the first asked is placed at the moment, `instead` only
///   where the moment has a part of its own to replace, an error elsewhere; outside one it is
///   taken and does nothing). It answers whether it asked.
///
/// The scene's function runs as a thread of the mod's, `fn(s, args)`, resumed on the scene's
/// screen when what it waits for has come; `s` holds the scene's calls (`s.wait`, `s.body`,
/// `s.caption`...), its words and choices among them: `s.say` (words in a box, waiting for a key
/// with `key`), `s.unsay`, `s.choice` (answers in a box; it waits, and gives back the number of
/// the answer taken) and `s.wait_key`. An error in it ends the scene and leaves the mod on.
/// `ss.random` raises inside a scene (`s.random` is the scene's own).
#include "games/common/hooks/game_data.h"
#include "games/common/hooks/scene3d_scripts.h"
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

struct lua_scene3d;

/// What the scenes of every mod share: made once by the loader.
std::shared_ptr<lua_scene3d>
make_scene3d_state(starspeed::script::lua_runtime& runtime,
                   std::shared_ptr<hooks::script_requests> requests, const hooks::game_data* data,
                   std::function<std::map<std::string, std::int64_t>*()> variables,
                   std::weak_ptr<const void> there);

/// Gives a mod `ss.scene3d` and `ss.play_scene3d`, and the calls of its scenes. `unsettled` is
/// told of a part that is not settled as the mod uses it.
void give_scene3d(const std::shared_ptr<lua_scene3d>& state, starspeed::script::lua_mod& mod,
                  const std::function<void(std::string_view)>& unsettled);

/// Forgets the scenes `mod` registered (its loading failed, and nothing it registered is to run):
/// their names may be registered by another.
void forget_scenes(lua_scene3d& state, const starspeed::script::lua_mod& mod);

/// The scenes registered, as the game finds them.
std::unique_ptr<hooks::scene3d_scripts> scene3d_service(std::shared_ptr<lua_scene3d> state);

/// The part of the scripts' API that gives them (lua_parts.h): the wide side's.
std::unique_ptr<lua_part> make_lua_scene3d_part(const lua_part_sources& sources);

} // namespace starspeed::games::script
