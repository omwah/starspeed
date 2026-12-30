#pragma once
/// A Lua mod's pages (not settled yet): `ss.page`, the menu lines and keys that open them, and what
/// a page's function returns.
///
/// A page's function is given the value the page was opened with (or nil), each time the page is
/// shown, and returns `"close"` (the page closes at once, and what the function asked for with a
/// request, such as a room, is opened over the screen the page was over) or a table:
///
/// - `title`, a string, and `kind`: `"text"` (the default), `"list"`, `"table"`, `"free"` or
///   `"form"`;
/// - `"text"`: `lines`, each a string or words `{text=, bold=, colour=}`;
/// - `"list"`: `lines` as above, each of which may have `choose`, a function run when the player
/// takes the line.
///   It returns nothing (the page is made anew), `"close"`, or `{open=<page>, arg=<value>}`;
/// - `"table"`: `columns`, each `{title=, width=}` (in cells), and `rows`, each a list of strings
/// or words;
/// - `"free"`: `cells`, each words with `row` and `column`, from 1;
/// - `"form"`: `items`, the interface's controls (screens/form_json.h), with functions `change` and
///   `choose` that return what a line's `choose` does. Its function only says what is on the page:
///   it draws no random number (the items' functions may).
///
/// The colours are `"green"` (the default), `"white"`, `"red"`, `"yellow"`, `"blue"` and `"grey"`.
/// The lettering has plain ASCII: any other byte shows as `?`.
#include "games/common/hooks/mod_host.h"
#include "script/lua_runtime.h"

#include <functional>
#include <map>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace starspeed::games::script {

/// What one mod has registered about pages.
struct lua_pages {
    starspeed::script::lua_mod* mod = nullptr;
    const starspeed::script::lua_runtime* runtime = nullptr;
    std::weak_ptr<const void> there; ///< gone with the loader, and the mod's state with it
    std::map<std::string, int, std::less<>>
        functions;                   ///< the pages by their whole names, in the registry
    std::vector<std::string> opened; ///< the names the menu lines and actions open
};

/// A page's whole name, `mod.<id>.<name>`, from the name the mod wrote (given the beginning if it
/// has none). Raises a Lua error for another mod's.
std::string own_page(lua_State* l, const std::string& mod, int argument);

/// `ss.menu_line`: lays a line that opens `page` under the lines of the menu `menu`.
void lay_menu_line(hooks::mod_host& host, std::shared_ptr<lua_pages> pages, std::string menu,
                   std::string label, std::string page);
/// `ss.menu_line` for `system_view`: lays a line that enters the room `room` by `entry` on the
/// page of the system numbered `system` (-1: of every system), while the ship is at it.
void lay_room_line(hooks::mod_host& host, std::shared_ptr<lua_pages> pages, std::string label,
                   std::string room, std::string entry, int system);
/// Has the key action `action` open `page` while a game is played.
void lay_page_key(hooks::mod_host& host, std::shared_ptr<lua_pages> pages, std::string action,
                  std::string page);

/// `ss.page_open`: what makes `page`, given the value at `argument` of the stack (kept until what
/// this returns is gone).
std::function<std::unique_ptr<ui::screen>(hooks::campaign_view&)>
page_to_open(lua_State* l, std::shared_ptr<lua_pages> pages, std::string page, int argument);

} // namespace starspeed::games::script
