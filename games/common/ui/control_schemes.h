#pragma once
// The ready-made colour schemes of the controls (controls.h): twelve, by name. A scheme is written
// in the colours it means, and drawn in the entries of a page's own palette that come nearest to
// them, so that it works over any palette: where the nearest would leave words hard to read on what
// they are drawn on, the nearest that does not is taken.

#include "content/content.h"
#include "games/common/ui/control_skin.h"

#include <span>
#include <string>
#include <string_view>

namespace starspeed::games::ui {

/// The scheme a look has where none is asked for: the colours the controls have always had.
inline constexpr std::string_view default_scheme = "midnight";

struct control_scheme {
    std::string_view name;  ///< as a file and a script write it: "midnight"
    std::string_view label; ///< as a player reads it: "Midnight"
};

/// Every scheme, the default first.
std::span<const control_scheme> control_schemes();
/// The place of the scheme `name` among them, or -1.
int scheme_index(std::string_view name);
/// What is wrong with asking for `name`, which is no scheme: a sentence that names them all.
std::string no_such_scheme(std::string_view name);

/// Every colour of a theme in the scheme `name` (the default's for one there is not), as entries
/// of `palette`; entry 0, which a picture leaves clear, is not used.
control_theme scheme_theme(std::string_view name, const content::palette& palette);

/// The colours of the default scheme, which the default theme (`default_theme`) keeps in the
/// entries from `first_default_entry`.
inline constexpr int first_default_entry = 216;
std::span<const content::rgb> default_scheme_colours();

/// How far apart two colours are in lightness, in hundredths: 100 (the same) to 2100 (black and
/// white), as the web's accessibility guidelines measure it. Words want 450, large marks 300.
int contrast(const content::rgb& a, const content::rgb& b);

/// A colour of a theme that must be told from another it is drawn on, and how far apart they are
/// to be (`contrast`).
struct legible_colour {
    std::string_view mark, ground;
    int least = 0;
};
/// All of those, which every scheme keeps to where the palette has the colours for it.
std::span<const legible_colour> legible_colours();

} // namespace starspeed::games::ui
