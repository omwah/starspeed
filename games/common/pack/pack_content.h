#pragma once
// The content of a pack: what its files give, in the forms of a game's content.

#include "core/error.h"
#include "games/common/supply/content_source.h"
#include "vfs/vfs.h"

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
///  - `layouts/engine_room.json`: the engine room's layout record (see `read_engine_room_layout`).
///
/// What a pack does not give is left out, and so are the screens that need it.
core::result<std::unique_ptr<supply::content_source>> read_pack_content(const vfs::vfs& files);

} // namespace starspeed::games::pack
