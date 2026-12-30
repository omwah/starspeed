#pragma once
// The pack's palette, as the game and the pack tool both take it: the colours the pack states in
// its colours file, over the palette of the picture it shows behind its menus, over a built-in set;
// and which entries of two palettes differ.

#include "content/content.h"
#include "core/error.h"
#include "games/wide/supply/pack_colours.h"
#include "vfs/vfs.h"

#include <bitset>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace starspeed::games::supply {

/// The picture a pack shows behind its menus, from the text of its `menus.json`: as a path in the
/// pack (`pictures/title.png`) and where that is told (`menus.json: page 'main_menu'
/// background`): the background of the page `first` names, else of the first page that has one.
/// None if the text is not a menus file or no page has a background.
struct menu_background {
    std::string path;
    std::string said_by;
};
std::optional<menu_background> menu_background_in(std::string_view menus_json);

/// The entries (0 to 255) in which `a` and `b` have a different colour, as runs `{first, last}`.
std::vector<std::pair<int, int>> differing_entries(const content::palette& a,
                                                   const content::palette& b);

/// Runs as text: `216-239` or `3, 7-9`.
std::string runs_text(const std::vector<std::pair<int, int>>& runs);

/// The palette a pack's pictures share, and where it is taken from, in words ("that of
/// pictures/title.png, behind the menus").
struct game_palette {
    content::palette colours;
    std::string from;
    /// The entries whose colour the pack states: all of them with a palette picture behind the
    /// menus, else those its colours file names. The others are the built-in set's.
    std::bitset<256> stated = std::bitset<256>().set();
    /// The entry of each colour the colours file names; one that has none is left out.
    std::map<std::string, int, std::less<>> named = {};
};

/// The colours the game falls back on for what a pack does not state: entry 0 black (it is clear in
/// a picture), 1 to 15 plain colours, 16 to 231 a cube of six steps of red, green and blue, 232 to
/// 239 greys, and the interface's own from 240.
const content::palette& built_in_palette();

/// The palette of a pack that states `colours`, over that of the picture behind its menus (`menu`,
/// null where it has none on a palette) or else over the built-in set. A colour takes the entry it
/// states. One that states none takes an entry that is its colour already; over the built-in set,
/// where no picture is drawn by the numbers, it is else given the last entry below 240 that is
/// free, down to 16.
game_palette palette_with(const pack_colours& colours, const game_palette* menu);

/// The game's palette in the pack's files `files` (as the game mounts them: a bundled mod's
/// pictures and menus over the pack's): `palette_with` its colours file, or without one the palette
/// of the picture behind the menus. None where there is neither, as where that picture is full
/// colour or grey (an Aseprite sprite then keeps its own palette). It fails where the colours file
/// cannot be read.
core::result<std::optional<game_palette>> game_palette_in(const vfs::vfs& files);

/// The entries `pack` states in which `own` has another colour, as `differing_entries`.
std::vector<std::pair<int, int>> differing_entries(const content::palette& own,
                                                   const game_palette& pack);

} // namespace starspeed::games::supply
