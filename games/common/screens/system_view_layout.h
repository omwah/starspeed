#pragma once
// Where the system view puts what it shows: its layout record. The original games' record is
// `original_system_view_layout()`; a pack gives its own in `layouts/system_view.json`.

#include "core/layout.h"
#include "render/renderer.h"

#include <cctype>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace starspeed::games::screens {

/// The names a picture named after something (a system, a talk's speaker) is looked for by, in
/// this order: the name in lower case, and then, where it is another, its plain file name: the
/// name in lower case with each space turned to '-' and every other byte that is not a letter, a
/// digit, '.', '-' or '_' left out (an apostrophe, a letter beyond ASCII), and no '.' at its start
/// ("Hale's Reach" is `hales-reach`). The first is read only where it is itself a plain name, so
/// a name with spaces or apostrophes has its picture at the second. A name with no plain form
/// (no letter or digit of ASCII) has the first alone.
inline std::vector<std::string> picture_file_names(std::string_view name) {
    std::string lower(name), plain;
    for (auto& c : lower)
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    for (const char c : lower) {
        const auto u = static_cast<unsigned char>(c);
        if (u < 0x80 && (std::isalnum(u) || c == '.' || c == '-' || c == '_'))
            plain += c == '.' && plain.empty() ? std::string() : std::string(1, c);
        else if (c == ' ')
            plain += '-';
    }
    std::vector<std::string> names{lower};
    if (plain != lower && !plain.empty())
        names.push_back(plain);
    return names;
}

/// The names a system's picture is looked for by (`picture_file_names`).
inline std::vector<std::string> system_picture_names(std::string_view system_name) {
    return picture_file_names(system_name);
}

/// The picture named after `name` in `folder` of `content`'s pictures (a `content_source`), by
/// the first of `picture_file_names` it has, or null; `path` is set to the last name looked for
/// (`<folder>/<name>`), the plain form where none was found.
template <class Content>
auto find_named_picture(const Content& content, std::string_view folder, std::string_view name,
                        std::string* path = nullptr) {
    decltype(content.picture(std::string_view{})) found;
    for (const auto& one : picture_file_names(name)) {
        std::string at(folder);
        at += '/';
        at += one;
        found = content.picture(at);
        if (path)
            *path = at;
        if (found)
            break;
    }
    return found;
}

/// The picture of the system called `system` in `folder` (`find_named_picture`).
template <class Content>
auto find_system_picture(const Content& content, std::string_view folder, std::string_view system,
                         std::string* name = nullptr) {
    return find_named_picture(content, folder, system, name);
}

/// The system view's layout, in units of its own space.
struct system_view_layout {
    /// A place on the page: where a line of words starts (its top left).
    struct place {
        int x = 0, y = 0;
        friend constexpr bool operator==(const place&, const place&) = default;
    };
    /// The system's name, centred across `width` units from `x` (never left of `x`).
    struct centred_line {
        int x = 0, width = core::layout_space::default_width, y = 0;
        friend constexpr bool operator==(const centred_line&, const centred_line&) = default;
    };
    /// The list of deposits: the first at `first`, then `columns` to a row, `across` units apart,
    /// the rows `down` units apart.
    struct deposit_grid {
        place first;
        int columns = 1, across = 0, down = 0;
        friend constexpr bool operator==(const deposit_grid&, const deposit_grid&) = default;
    };
    /// The menu: its first line's words at `at`, each line `width` across (its bar starts two
    /// units left of the words and one up), the lines `step` apart (0: the font's line height).
    struct menu_lines {
        place at;
        int width = 0, step = 0;
        friend constexpr bool operator==(const menu_lines&, const menu_lines&) = default;
    };
    /// The places the pointer has on the menu: a row of lines whose areas start at `at` (their top
    /// left), each `width` across and `step` high (0: the font's line height), the lines one under
    /// another. Moving the pointer over a line chooses it, and a click on it takes it.
    using pointer_lines = menu_lines;
    /// The colours (palette entries, or others: ui/colour_places.h) by what they colour; one not
    /// given is the toolkit's own.
    struct colour_roles {
        std::optional<int> background;     ///< the page behind everything
        std::optional<int> text;           ///< owner, status, deposits, menu lines
        std::optional<int> dim;            ///< position, "nothing", lines not open
        std::optional<int> highlight;      ///< the name, the message, the menu's bar
        std::optional<int> highlight_text; ///< the chosen menu line's words
        std::optional<int> frame;          ///< the frame round the system's facts
        friend constexpr bool operator==(const colour_roles&, const colour_roles&) = default;
    };

    /// The picture of the system: a rectangle of the page in which the pack's picture
    /// `<folder>/<name>` is drawn, `name` the first of `system_picture_names` the pack has (as it
    /// is, a unit to a pixel of the picture's size; a picture that is not there is not drawn).
    struct picture_area {
        render::rect area{};
        std::string folder;
        /// The picture is scaled to lie inside the area, in proportion and in the middle of it,
        /// and a frame is drawn round the area (the default page's; false: as it is, no frame).
        bool fitted = false;
        friend bool operator==(const picture_area&, const picture_area&) = default;
    };
    /// The system's description: the game's line for the system, word-wrapped to `width` units from
    /// `at`, at most `lines` lines, `step` apart (0: the font's line height).
    struct description_lines {
        place at;
        int width = 0, lines = 1, step = 0;
        friend constexpr bool operator==(const description_lines&,
                                         const description_lines&) = default;
    };
    /// Which of the game's body fonts the page is set in: the large one (the original games') or
    /// the small one the cockpit's messages use.
    enum class body_font { large, small };

    core::layout_space space{};
    centred_line title;
    render::rect frame{};
    place owner, status, position, deposits_heading;
    deposit_grid deposits;
    place nothing; ///< what is written when there are no deposits
    /// Where the fuel aboard is told (`Fuel aboard: ` and the number), for a game that has fuel;
    /// none (the original games' and a layout that gives no place): not told.
    std::optional<place> fuel;
    place message; ///< what mining said
    menu_lines menu;
    /// Where the pointer is at home on the menu's lines; none (the original games'): the page is
    /// moved through with keys alone.
    std::optional<pointer_lines> pointer;
    colour_roles colours;
    bool panels = false; ///< the frames are filled panels, and the colours are the toolkit's (the default page's)
    std::optional<picture_area> picture;          ///< none (the original games'): no picture
    std::optional<description_lines> description; ///< none (the original games'): no description
    body_font font = body_font::large;
    /// Whether a system the ship has not yet been to (its `visited` mark is not set) shows only
    /// its name and position and a not-yet-surveyed word, and offers no talking, trading or
    /// mining. False (the original games'): every page shows everything.
    bool hide_unvisited = false;
    /// Whether the page hides a system's deposits (and closes its mining) until the system has been
    /// scanned (its third trailer byte is set), saying so where the deposits would be.
    bool hide_unscanned = false;
    /// How many probes a scan takes where the page hides what is not scanned: 2 (the default) has
    /// the first read who is there and the second the deposits, 1 has the first read both.
    int scan_probes = 2;
    /// Whether leaving the page, and the end of a conversation opened from it, take its place with
    /// the screen the game's flow names for flying (the page was brought up over nothing to go back
    /// to).
    bool leave_by_flow = false;
    /// The menu's lines the page leaves out (and closes up), by number: 0 talking, 1 trading,
    /// 2 mining, 3 flying, 4 viewing the ship. None (the original games'): all six lines.
    std::vector<int> left_out;
    /// A frame round the menu (none: the original games' page has none).
    std::optional<render::rect> menu_frame;
    /// A line of words in the dim colour at `hint_at`, such as the keys the page is moved with
    /// (empty: none).
    std::string hint;
    place hint_at;
    /// Whether the menu leaves out the lines that cannot come to apply to this system (nobody to
    /// talk to, nothing to trade, no flying or ship viewer in the game, no mining in the game)
    /// instead of showing them dimmed. False (the original games' and a pack's own layout): every
    /// line not in `left_out` is shown.
    bool hide_closed = false;
    /// Whether a pack's own layout keeps the lines its game cannot do (no talks, trade, mining,
    /// cockpit or ship in the game), shown dimmed. False: they are left out and closed up, as if
    /// listed in `left_out`. (The original games always keep theirs.)
    bool show_closed_lines = false;
};

/// The pointer's places that follow a menu's lines: each line's area is the bar drawn behind it
/// (two units left of the words and one up, `width` across, `step` high; a menu at the space's
/// left or top edge has its areas start at 0, so that no place is negative).
constexpr system_view_layout::pointer_lines
pointer_places_of(const system_view_layout::menu_lines& menu) {
    return {{menu.at.x < 2 ? 0 : menu.at.x - 2, menu.at.y < 1 ? 0 : menu.at.y - 1},
            menu.width,
            menu.step};
}

/// The original games' system view: 320 by 200 tall units, in the toolkit's colours.
constexpr system_view_layout original_system_view_layout() {
    system_view_layout l;
    l.title = {0, 320, 8};
    l.frame = {12, 20, 296, 120};
    l.owner = {20, 28};
    l.status = {20, 38};
    l.position = {20, 48};
    l.deposits_heading = {20, 62};
    l.deposits = {{26, 72}, 2, 140, 9};
    l.nothing = {26, 72};
    l.message = {20, 132};
    l.menu = {{30, 150}, 120, 0};
    return l;
}

/// The colours `layout` gives.
inline std::vector<int*> system_view_colours(system_view_layout& layout) {
    auto& c = layout.colours;
    std::vector<int*> out;
    for (auto* const colour :
         {&c.background, &c.text, &c.dim, &c.highlight, &c.highlight_text, &c.frame})
        if (*colour)
            out.push_back(&**colour);
    return out;
}

} // namespace starspeed::games::screens
