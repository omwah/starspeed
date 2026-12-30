#pragma once
// The content of a pack: what its files give, in the forms of a game's content.

#include "core/error.h"
#include "games/common/supply/content_source.h"
#include "games/common/trade/item_table.h"
#include "games/common/world/system_layout.h"
#include "vfs/vfs.h"

#include <cstddef>
#include <memory>
#include <string_view>

namespace starspeed::games::combat {
struct ship_layout;
}

namespace starspeed::games::pack {

/// Whether `name` is one plain part of a path the pack's files are read at: 1 to 64 letters
/// (ASCII), digits, '.', '-' and '_', not beginning with '.'.
bool plain_pack_name(std::string_view name);
/// Whether `path` is plain parts joined by '/', 128 bytes at most: the only paths a pack's
/// pictures, scenes and the like are read at (any other is as a file the pack has not).
bool plain_pack_path(std::string_view path);

/// The layout of the pack's systems (`rules/systems.json` in the pack itself, not a mod's over it):
/// the places a system has for deposits, the kinds of deposit and the fields a system keeps. A pack
/// without one has the original games'.
core::result<system_layout> read_pack_system_layout(const vfs::vfs& files);

/// The content of the pack mounted in `files` (with any mods over it), which must outlive what is
/// returned.
///
/// What a pack's files hold, by path:
///
///  - `content/fight_words.json`, `content/world_names.json` and `content/screen_words.json`: the
///  words of the game,
///    in the forms the schemas in `docs/modding/schemas` describe (as a mod changes them);
///  - `colours.json`: the colours the pack names (see `read_pack_colours`);
///  - `clusters/<n>.json`: the systems of cluster `n`, as `{"systems": [{"name", "position": [x, y,
///  z], "species",
///    "kind": "home" | "colony" | "empty", "surveyed", "visited", "taken", "deposits": [11 items,
///    each null or
///    {"type": 0 to 4, "mined"}]}]}` (every field but `name` and `position` may be left out); a
///    pack with `rules/systems.json` gives instead a list of at most its places, each
///    `{"type": a kind's name, "mined"}`, and the fields it declares in "fields";
///  - `fonts/<name>.json`: a list of the measures of fonts, each with its `atlas`, the name of its
///  picture in `fonts`
///    (see `read_font_atlas`);
///  - `content/starting_goods.json`: what a new game's ship carries, by the ids of the game's items
///    (see `read_starting_goods_json`);
///  - `rules/trade_refusals.json`: what the species will not give while something else is on the
///    trading table (see `read_trade_refusals_json`);
///  - `content/cockpit.json`: the cockpit's pictures' names and tables (see
///    `read_cockpit_content_json`);
///  - `content/hit_boxes.json`: the boxes shots are tested against, as lists (see
///    `read_hit_boxes_json`);
///  - `models/<set>.json` and the `.glb` files it lists: the meshes of a set of models (see
///    `read_mesh_list_json`), standing in the catalogue of models as `stand_in_catalog` says;
///  - `words/<speaker>.json`: what a speaker says, asked for by a conversation graph's `bin` (see
///    `read_dialogue_json`);
///  - `pictures/<name>.png`: a picture, with its own palette if it is a palette picture;
///  - `layouts/<screen>.json`: the layout records of its screens, each read by its own reader:
///    `layouts/chart.json` (the star chart, see `read_chart_layout`), `layouts/cockpit.json` (the
///    cockpit, see `read_cockpit_layout`), `layouts/engine_room.json` (the engine room, see
///    `read_engine_room_layout`), `layouts/ending.json` (the ending, see `read_ending_layout`),
///    `layouts/system_view.json` (the system view, see `read_system_view_layout`),
///    `layouts/cinematic.json` (the cinematic views of the fights, see `read_cinematic_layout`),
///    `layouts/talk.json` (the translator, see `read_talk_layout`), `layouts/trade.json` (the
///    trading page, see `read_trade_page_record`) and `layouts/window_pages.json` (the pages drawn
///    in the cockpit's window, see `read_window_pages_layout`), and `layouts/boxes.json` (the words
///    and choice boxes of its 3D scenes, see `read_boxes_layout`);
///  - `rules/ports.json`: the terms of the docking ports of the cockpit's bodies (see
///    `read_ports_json`).
///
/// What a pack does not give is left out, and so are the screens that need it.
core::result<std::unique_ptr<supply::content_source>>
read_pack_content(const vfs::vfs& files, std::size_t items = trade::item_table::original()->size());
/// The same for a game whose list of items is `items`: the files that name items (a ship's
/// starting goods) are read by their ids. Given only how many items there are, the list is known
/// only if it is the original games'. `launch_kinds` is how many kinds of craft the game launches
/// (0: not known, the most a game can have): the cockpit's `crafts` name no other.
core::result<std::unique_ptr<supply::content_source>>
read_pack_content(const vfs::vfs& files, std::shared_ptr<const trade::item_table> items,
                  std::shared_ptr<const combat::ship_layout> ship = nullptr,
                  std::size_t launch_kinds = 0);

/// The content of the pack in `files` with none of the words or layout records read yet: what is
/// read on asking (clusters, fonts and pictures) can be asked for, one file at a time, which is
/// how a tool judges the files a failed `read_pack_content` never reached. `items` 0 is a game
/// whose list of items could not be read: its trading page's record is left unread.
std::unique_ptr<supply::content_source>
open_pack_content(const vfs::vfs& files, std::size_t items = trade::item_table::original()->size());
std::unique_ptr<supply::content_source>
open_pack_content(const vfs::vfs& files, std::shared_ptr<const trade::item_table> items);

} // namespace starspeed::games::pack
