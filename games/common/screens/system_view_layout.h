#pragma once
// Where the system view puts what it shows: its layout record. The original games' record is
// `original_system_view_layout()`; a pack gives its own in `layouts/system_view.json`.

#include "core/layout.h"
#include "render/renderer.h"

#include <optional>

namespace starspeed::games::screens {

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
    /// Palette entries by what they colour; one not given is the toolkit's own.
    struct colour_roles {
        std::optional<render::color_index> background; ///< the page behind everything
        std::optional<render::color_index> text;       ///< owner, status, deposits, menu lines
        std::optional<render::color_index> dim;        ///< position, "nothing", lines not open
        std::optional<render::color_index> highlight;  ///< the name, the message, the menu's bar
        std::optional<render::color_index> highlight_text; ///< the chosen menu line's words
        std::optional<render::color_index> frame;          ///< the frame round the system's facts
        friend constexpr bool operator==(const colour_roles&, const colour_roles&) = default;
    };

    core::layout_space space{};
    centred_line title;
    render::rect frame{};
    place owner, status, position, deposits_heading;
    deposit_grid deposits;
    place nothing; ///< what is written when there are no deposits
    place message; ///< what mining said
    menu_lines menu;
    colour_roles colours;
};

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

} // namespace starspeed::games::screens
