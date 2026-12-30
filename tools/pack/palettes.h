#pragma once
// What the pack tool knows of a picture's palette: whether a picture has one, which entries of two
// palettes differ, and which picture a pack takes its palette from. Shared by `starspeed-pack
// picture`, `starspeed-pack palette` and the checks.

#include "content/content.h"
#include "core/error.h"
#include "games/wide/supply/pack_palette.h"

#include <filesystem>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace starspeed::tools::pack {

/// What a picture file is, for the palette: a palette picture (8 bits to a pixel, with its own
/// colours), a grey picture (indices with no colours of their own), or full colour (red, green
/// and blue, with or without alpha).
enum class picture_kind { palette, grey, full_colour, rgba };

/// The kind of a decoded picture.
picture_kind kind_of(const content::image& image);

/// What the kind is called in a message: "a palette picture", "a grey picture without a palette",
/// "a full-colour picture" or "a full-colour picture with alpha".
std::string kind_words(picture_kind kind);

/// The entries (0 to 255) in which `a` and `b` have a different colour, as runs `{first, last}`.
std::vector<std::pair<int, int>> differing_entries(const content::palette& a,
                                                   const content::palette& b);

/// Runs as text: `216-239` or `3, 7-9`.
std::string runs_text(const std::vector<std::pair<int, int>>& runs);

/// The game's palette of the pack in `dir` (its colours file over the picture behind its menus),
/// found as the game finds it; none where the pack has neither.
core::result<std::optional<games::supply::game_palette>>
palette_of_pack(const std::filesystem::path& dir);

/// The 256 colours the file `path` gives: those of a palette picture, the list of `[red, green,
/// blue]` a `.json` file holds (entry 0 first; entries it does not list are black), or, of a pack's
/// `colours.json`, the palette of the pack it is in.
core::result<content::palette> read_palette(const std::filesystem::path& path);

/// The picture the pack in `dir` shows behind its menus, as a path in the pack
/// (`pictures/title.png`) and where that is told: the background of the page `first` names, else
/// of the first page that has one. None if the pack has no `menus.json` or no page has a
/// background.
struct menu_background {
    std::string path;
    std::string said_by; ///< "menus.json: page 'main_menu' background"
};
std::optional<menu_background> menu_background_of(const std::filesystem::path& dir);

/// Every picture file of the pack (the .png files of `pictures/` and `scenes/`, and the folders
/// below), as paths in the pack, sorted.
std::vector<std::string> picture_files(const std::filesystem::path& dir);

} // namespace starspeed::tools::pack
