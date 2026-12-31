#pragma once
// The ready-made colour schemes of the controls (controls.h): twelve, by name (a pack may
// write one of its own: `scheme_colours`). A scheme is written
// in the colours it means, and drawn in the entries of a page's own palette that come nearest to
// them, so that it works over any palette: where the nearest would leave words hard to read on what
// they are drawn on, the nearest that does not is taken.

#include "content/content.h"
#include "games/common/ui/control_skin.h"
#include "render/renderer.h"

#include <map>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace starspeed::games::ui {

/// The scheme a look has where none is asked for: the colours the controls have always had.
inline constexpr std::string_view default_scheme = "midnight";

/// The few colours all the names of a theme are made of.
struct scheme_colours {
    content::rgb ground{};  ///< the page's, and the wells: a track, a field, a pair's words
    content::rgb panel{};   ///< panels, tabs and greyed buttons
    content::rgb raised{};  ///< buttons, and the row with the focus
    content::rgb lit{};     ///< a button with the focus, the tab on show
    content::rgb edge{};    ///< round all of these
    content::rgb text{};    ///< words
    content::rgb dim{};     ///< greyed words
    content::rgb quiet{};   ///< the words of the other tabs, and the thumbs
    content::rgb heading{}; ///< a panel's title and a table's headings
    content::rgb accent{};  ///< round what has the focus, the mark at it, and what is held down
    content::rgb on{};      ///< the track of a switch that is on
    content::rgb danger{};  ///< a button of the look `danger`
    content::rgb risk{};    ///< and that one with the focus
    friend constexpr bool operator==(const scheme_colours&, const scheme_colours&) = default;
};

/// The names of those as a file writes them, in the order above.
struct scheme_colour_name {
    std::string_view name;
    content::rgb scheme_colours::* colour;
};
inline constexpr scheme_colour_name scheme_colour_names[] = {
    {"ground", &scheme_colours::ground},   {"panel", &scheme_colours::panel},
    {"raised", &scheme_colours::raised},   {"lit", &scheme_colours::lit},
    {"edge", &scheme_colours::edge},       {"text", &scheme_colours::text},
    {"dim", &scheme_colours::dim},         {"quiet", &scheme_colours::quiet},
    {"heading", &scheme_colours::heading}, {"accent", &scheme_colours::accent},
    {"on", &scheme_colours::on},           {"danger", &scheme_colours::danger},
    {"risk", &scheme_colours::risk}};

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
/// The same of a scheme a pack writes itself.
control_theme scheme_theme(const scheme_colours& colours, const content::palette& palette);

/// The colours `name` is made of (null for the default, which is its own theme, and for no scheme).
const scheme_colours* colours_of_scheme(std::string_view name);

/// The colours of the default scheme, which the default theme (`default_theme`) keeps in the
/// entries from `first_default_entry`.
inline constexpr int first_default_entry = 216;
std::span<const content::rgb> default_scheme_colours();

/// The scheme a game's menus of controls are in (its window pages' `menu_controls`), for a page
/// with a palette of its own.
struct page_scheme {
    std::string name{default_scheme};        ///< a ready-made scheme
    std::optional<scheme_colours> colours{}; ///< or the game's own, in its place
    /// Single colours over the scheme's, by the names of a theme: none, for one not drawn.
    std::map<std::string, std::optional<content::rgb>, std::less<>> own{};
    /// Those of `own` that were given as colours and not by entries: a page that has entries free
    /// puts them there, so that it is drawn in them and not in the nearest it has.
    std::vector<content::rgb> asked{};
};
/// Every colour of a theme in `scheme`, as entries of `palette`. (A menu over a picture always has
/// its panel; one of the scheme's own single colours that could not be read there is left out.)
control_theme theme_in(const page_scheme& scheme, const content::palette& palette);

/// The same on a display in full colour: every colour of the theme as it is (`own_colour`), with no
/// palette between. (Where one could not be read on another it is another of the scheme's, or one
/// of them lighter or darker.)
control_theme theme_as_it_is(const page_scheme& scheme);

/// Puts the colours of the scheme `name` (or `own`, in its place) into `palette`, each in an entry
/// that is not `used`, from the last down as far as there are any, and gives those entries: over a
/// picture that leaves entries free a theme is then of the scheme's very colours.
std::vector<int> put_scheme_colours(std::string_view name, const std::optional<scheme_colours>& own,
                                    std::span<const bool, 256> used, content::palette& palette);

/// `theme_in` for what is drawn again and again: found once for each palette.
class scheme_finder {
public:
    explicit scheme_finder(page_scheme scheme = {}) : scheme_(std::move(scheme)) {}
    const control_theme& in(const content::palette& palette);
    /// The theme `r` draws: in its palette, or as it is where it draws full colour.
    const control_theme& in(const render::renderer& r);

private:
    page_scheme scheme_;
    std::optional<content::palette> of_;
    control_theme theme_;
    std::optional<control_theme> as_it_is_;
};

/// How far apart two colours are in lightness, in hundredths: 100 (the same) to 2100 (black and
/// white), as the web's accessibility guidelines measure it. Words want 450, large marks 300.
int contrast(const content::rgb& a, const content::rgb& b);

/// The least of that for words, for marks (the thumb of a scroll bar too) and for that thumb from
/// the line it runs on, which is only to be seen beside it.
inline constexpr int words_apart = 450, marks_apart = 300, track_apart = 150;
/// The entry of `palette` nearest in colour to `wanted` of those at least `least` from the entry
/// `against` (with none that far, the one that comes furthest). A `wanted` that is no entry gives a
/// colour that is none either: itself, or as near it as can be read on `against`.
int legible_entry(const content::palette& palette, int wanted, int against, int least);

/// A colour of a theme that must be told from another it is drawn on, and how far apart they are
/// to be (`contrast`).
struct legible_colour {
    std::string_view mark, ground;
    int least = 0;
};
/// All of those, which every scheme keeps to where the palette has the colours for it.
std::span<const legible_colour> legible_colours();

} // namespace starspeed::games::ui
