#pragma once
// The pack's palette, as the game and the pack tool both take it: the palette of the picture the
// pack shows behind its menus, and which entries of two palettes differ.

#include "content/content.h"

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
};

} // namespace starspeed::games::supply
