#pragma once
/// A Lua mod's pages of controls (experimental; docs/modding/experimental/controls.md):
///
/// `ss.controls(name, [opts,] fn)` registers the page `name` (main chunk only; a name no other page
/// has, of 1 to 24 lower case letters, digits and `_`). What is on it is read from
/// `layouts/controls/<name>.json`; `opts` may name another file (`layout`; false: none) and give any
/// key of the file itself, which goes over the file's. It is the screen `controls.<name>`, opened as
/// any other (`ss.screen.open`), by a key (`ss.register_action`) or by a menu's line
/// (`ss.menu_line`).
///
/// `fn(p, args)` runs once as the page opens: it fills the page and says what is to be done as the
/// player works it. `p` holds the page's calls, by the ids of its controls: `p.get`, `p.set`,
/// `p.fill`, `p.enable`, `p.show`, `p.on`, `p.scheme` and `p.close`. An error in any of the page's
/// functions closes the page and leaves the mod on.
#include "games/common/script/lua_parts.h"

#include <memory>

namespace starspeed::games::script {

/// The part of the scripts' API that gives them (lua_parts.h): the wide side's.
std::unique_ptr<lua_part> make_lua_controls_part(const lua_part_sources& sources);

} // namespace starspeed::games::script
