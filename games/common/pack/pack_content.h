#pragma once
// The content of a pack: what its files give, in the forms of a game's content.

#include "core/error.h"
#include "games/common/supply/content_source.h"
#include "games/common/trade/item_table.h"
#include "vfs/vfs.h"

#include <cstddef>
#include <memory>

namespace starspeed::games::pack {

/// The content of the pack mounted in `files` (with any mods over it), which must outlive what is
/// returned.
///
/// What a pack's files hold, by path:
///
///  - `content/fight_words.json`, `content/world_names.json` and `content/screen_words.json`: the
///  words of the game,
///    in the forms the schemas in `docs/modding/schemas` describe (as a mod changes them);
///  - `clusters/<n>.json`: the systems of cluster `n`, as `{"systems": [{"name", "position": [x, y,
///  z], "species",
///    "kind": "home" | "colony" | "empty", "surveyed", "visited", "taken", "deposits": [11 items,
///    each null or
///    {"type": 0 to 4, "mined"}]}]}` (every field but `name` and `position` may be left out);
///  - `fonts/<name>.json`: a list of the measures of fonts, each with its `atlas`, the name of its
///  picture in `fonts`
///    (see `read_font_atlas`);
///  - `pictures/<name>.png`: a picture, with its own palette if it is a palette picture;
///  - `layouts/<screen>.json`: the layout records of its screens, each read by its own reader:
///    `layouts/chart.json` (the star chart, see `read_chart_layout`), `layouts/cockpit.json` (the
///    cockpit, see `read_cockpit_layout`), `layouts/engine_room.json` (the engine room, see
///    `read_engine_room_layout`), `layouts/ending.json` (the ending, see `read_ending_layout`),
///    `layouts/system_view.json` (the system view, see `read_system_view_layout`),
///    `layouts/talk.json` (the translator, see `read_talk_layout`), `layouts/trade.json` (the
///    trading page, see `read_trade_page_record`) and `layouts/window_pages.json` (the pages drawn
///    in the cockpit's window, see `read_window_pages_layout`).
///
/// What a pack does not give is left out, and so are the screens that need it.
core::result<std::unique_ptr<supply::content_source>>
read_pack_content(const vfs::vfs& files, std::size_t items = trade::item_table::original()->size());

/// The content of the pack in `files` with none of the words or layout records read yet: what is
/// read on asking (clusters, fonts and pictures) can be asked for, one file at a time, which is
/// how a tool judges the files a failed `read_pack_content` never reached.
std::unique_ptr<supply::content_source>
open_pack_content(const vfs::vfs& files, std::size_t items = trade::item_table::original()->size());

} // namespace starspeed::games::pack
