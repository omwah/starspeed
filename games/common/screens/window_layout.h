#pragma once
// Where the pages drawn in the cockpit's window put what they show: the menus, the file dialog,
// the status page, a mod's pages and the question asked before the game ends. Every value has the
// original games' own as its default, so a record left as it is lays the pages out as they are.

#include "core/layout.h"
#include "games/common/ui/control_schemes.h"
#include "games/common/ui/prompt_layout.h"
#include "render/renderer.h"

#include <array>
#include <cstddef>
#include <map>
#include <optional>
#include <string>
#include <string_view>

namespace starspeed::games::screens {

/// A place, in units of the pages' space.
struct layout_point {
    int x = 0, y = 0;
    friend constexpr bool operator==(const layout_point&, const layout_point&) = default;
};

/// A level line from `x0` to `x1` at `y`.
struct layout_rule {
    int x0 = 0, x1 = 0, y = 0;
    friend constexpr bool operator==(const layout_rule&, const layout_rule&) = default;
};

/// A colour given by its three levels (each 0 to 63, the six bits a VGA colour has).
struct layout_level {
    int r = 0, g = 0, b = 0;
    friend constexpr bool operator==(const layout_level&, const layout_level&) = default;
};

/// The menus (the first menus, the practice menus, Pause and Settings). Places are in the pages'
/// space, not the window's.
struct menu_layout {
    int text_x = 0x20,
        text_w = 0x108;     ///< the band the lines are centred in, and answer the pointer in
    int title_y = 0x18;     ///< the top of the title
    int rule_y = 0x23;      ///< the line under the title
    int rule_centre = 0xA3; ///< the middle of that line
    int rule_letter = 5;    ///< what each letter of the title makes the line longer by
    int rule_extra = 2;     ///< and what is added at either end
    int first_y = 0x28;     ///< the top of the first choice
    int line_step = 10;     ///< from one choice to the next
    int lines_a_page = 6;   ///< the choices shown at once
    int raised = 9;         ///< how much higher everything stands with one line more
    int capture_line = 1,
        capture_escape_line = 3;    ///< where the words asking for a key stand (lines)
    int line_room = 42;             ///< the letters a line of the settings holds
    int green = 0x13, white = 0x0F; ///< the colours of the words, and of the chosen one
    layout_level faint{0, 0x1A, 0}; ///< the colour of a choice not to be had
    int faint_from = 191; ///< the colours looked through (down) for one the picture leaves free
    friend constexpr bool operator==(const menu_layout&, const menu_layout&) = default;
};

/// The save and load dialog. Places are from the window's top left corner.
struct dialog_layout {
    int title_y = 2, title_w = 0x100; ///< the title's top, and the width it is centred in
    layout_point prompt{10, 8};       ///< the line asking for the file's name
    int typed_x = 0x4A;               ///< the name typed, on the prompt's row
    layout_point list{10, 0x18};      ///< the first file
    int rows = 10, columns = 4;       ///< files down a column, and columns
    int column_step = 0x40, row_step = 8;
    layout_point error{0x14, 0x10}; ///< what went wrong
    int longest_name = 0x2C;        ///< the letters a name typed may have
    /// 1: the name keeps the case typed (Shift for capitals; letters, digits, '-' and '_' only; a
    /// space is '_') and a new file is named so. 0: capitals only, as the original's.
    int case_names = 0;
    int fill = 0; ///< the colour the window is cleared to
    int green = 2, white = 0x0F, red = 4;
    friend constexpr bool operator==(const dialog_layout&, const dialog_layout&) = default;
};

/// The status page. `planet` and the icons are from the window's corner; the words and lines are
/// in the pages' space, as the original places them.
struct status_layout {
    int fill = 8;                     ///< the window's colour
    int shadow = 0x82, fore = 0x9C;   ///< the words' and lines' colours
    layout_point shadow_offset{1, 1}; ///< where the shadow is drawn from the words
    layout_point planet{0x7F, 0x3C};  ///< the middle of the planets settled
    int planet_radius = 0x1D;
    layout_point empty_offset{-1, -1}; ///< the empty circle's bright outline, from its shadow
    int planet_light = 0x4F00, planet_colour = 0x60; ///< the sphere's light, and its first colour
    /// The planet's colours, a ramp of 32 from the one to the other (each level 0 to 255, as the
    /// chart's ramps are given).
    std::array<int, 3> ramp_from{0, 0x48, 0}, ramp_to{0xFA, 0xFF, 0xFF};
    std::array<layout_point, 3> empty_words{{{0x9C, 0x32}, {0x94, 0x38}, {0x94, 0x3E}}};
    layout_point colonies_words{0x90, 0x5D};
    /// The four resources' icons (radioactives, water, organics, metals) and their words.
    std::array<layout_point, 4> icons{{{0x9F, 0x51}, {0x32, 0x51}, {0x9F, 0x20}, {0x32, 0x20}}};
    std::array<layout_point, 4> found_words{
        {{0xBF, 0x65}, {0x52, 0x65}, {0xBF, 0x34}, {0x52, 0x34}}};
    layout_point icon_step{2, -2};  ///< from one icon of a pile to the next
    int icons_most = 10;            ///< the most of a pile
    layout_point treaties{0x2A, 9}; ///< the heading
    layout_rule treaties_rule{0x2A, 0x46, 0xF};
    int treaties_x = 0x21, treaties_w = 0x30; ///< the band the names are centred in
    layout_point eliminated{0xF7, 9};
    layout_rule eliminated_rule{0xF7, 0x119, 0xF};
    int eliminated_x = 0xF3, eliminated_w = 0x2C;
    int names_y = 0x11, names_step = 6; ///< the first name of both lists, and the next
    int second_column_x = 0x109, column_w = 0x14,
        column_rows = 8; ///< nine or more gone: two columns
    layout_point time{0x102, 0x41};
    layout_rule time_rule{0x102, 0x110, 0x47};
    layout_point months{0xF5, 0x49};
    int months_long_x = 0xF0; ///< from a thousand months on
    layout_point cargo{0x2E, 0x41};
    layout_rule cargo_rule{0x2E, 0x40, 0x47};
    layout_point pods{0x22, 0x49};
    layout_point carried{0x22, 0x4F}; ///< the first line of what else is carried
    int carried_step = 6;
    layout_point rating{0x7D, 8};
    layout_point rating_value{0x99, 0xE};
    std::array<int, 5> congratulation_y{0x1A, 0x26, 0x2E, 0x36, 0x3E};
    friend constexpr bool operator==(const status_layout&, const status_layout&) = default;
};

/// A mod's page. Places are in the pages' space.
struct page_layout {
    int view_x = 0x28; ///< the left of the rows
    int title_y = 5, rule_y = 14, first_y = 18;
    int rule_extra = 2;                 ///< the rule's reach beyond the title, either way
    int cell_width = 6, row_height = 9; ///< a cell of the grid, and a row
    int columns = 40, rows = 9;         ///< cells across, and rows below the title
    int arrow_gap = 3;                  ///< from the rows' right end to the arrow heads' middle
    int arrow_reach = 4;                ///< how far beside a head's middle a click takes it
    int green = 0x13, white = 0x0F;
    /// The colours of red, yellow, blue and grey words.
    std::array<layout_level, 4> shades{{{63, 16, 16}, {63, 63, 16}, {24, 32, 63}, {32, 32, 32}}};
    int shades_from = 191; ///< the colours looked through (down) for those
    friend constexpr bool operator==(const page_layout&, const page_layout&) = default;
};

/// Where the lines of a page of controls stand in the room there is for them under its title.
enum class lines_place { top, middle };

/// The colours of the menus made of the interface's controls, and where their lines stand.
struct menu_controls_layout {
    std::string scheme{ui::default_scheme};    ///< a ready-made scheme
    std::optional<ui::scheme_colours> colours; ///< or the pack's own, in its place
    /// Single colours by name, over the scheme's: entries of the backdrop's palette, or -1 for
    /// what is not drawn (or as a layout holds others: ui/colour_places.h).
    std::map<std::string, int, std::less<>> theme;
    ui::toggle_style toggles = ui::toggle_style::check; ///< how on and off are drawn
    lines_place lines = lines_place::top;
    friend bool operator==(const menu_controls_layout&, const menu_controls_layout&) = default;
};

/// The layout of all the pages drawn in the cockpit's window. Its colours (`window_colours`) are as
/// a layout holds them (ui/colour_places.h): on a display of 256 colours
/// the screens put those that are no entries in some.
struct window_pages_layout {
    /// What is behind the pages: the cockpit (as the original games have it).
    static constexpr std::string_view cockpit = "cockpit";

    core::layout_space space{};             ///< the pages' space
    render::rect window{0x20, 1, 256, 106}; ///< the view the pages are drawn in
    /// "cockpit", the name of a picture drawn at the space's top left corner, or nothing.
    std::string backdrop{cockpit};
    /// The name of a picture in full colour drawn over the backdrop, as large as the space, where
    /// the game draws full colour (empty: none; never over the cockpit).
    std::string full_colour;
    int clear = 0; ///< the colour behind everything without the cockpit
    /// Whether the display is in full colour, on which colours that are no entries are drawn as
    /// they are (told by the game, not by the layout's file).
    bool in_full_colour = false;
    menu_layout menu;
    menu_controls_layout menu_controls;
    dialog_layout dialog;
    status_layout status;
    page_layout page;
    ui::prompt_layout prompt;

    bool over_cockpit() const { return backdrop == cockpit; }
    friend bool operator==(const window_pages_layout&, const window_pages_layout&) = default;
};

/// Every colour of `layout` that something is drawn in.
inline std::vector<int*> window_colours(window_pages_layout& layout) {
    auto& m = layout.menu;
    auto& d = layout.dialog;
    auto& s = layout.status;
    auto& p = layout.page;
    std::vector<int*> out{&layout.clear, &m.green, &m.white,  &d.fill, &d.green, &d.white,
                          &d.red,        &s.fill,  &s.shadow, &s.fore, &p.green, &p.white};
    for (auto& [name, colour] : layout.menu_controls.theme)
        out.push_back(&colour);
    return out;
}

} // namespace starspeed::games::screens
