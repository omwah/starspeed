#pragma once
// Where everything on the trading page goes: the page's layout record. A game's content gives it
// (the original games' is their own values); a pack gives its own in `layouts/trade.json`.

#include "core/layout.h"
#include "render/renderer.h"

#include <cstdint>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace starspeed::games::screens {

/// A rectangle by its corners, as the page's tables give it.
struct trade_page_cut {
    int x0 = 0, y0 = 0, x1 = 0, y1 = 0;
    friend constexpr bool operator==(const trade_page_cut&, const trade_page_cut&) = default;
};
/// A point.
struct trade_page_place {
    int x = 0, y = 0;
    friend constexpr bool operator==(const trade_page_place&, const trade_page_place&) = default;
};
/// A click area and the number the tables give it.
struct trade_page_button {
    trade_page_cut area;
    int number = 0;
};

/// A button a pack adds to the trading page: its words and what it does, which is to open a page of
/// the game (`page`, the catalogue's name of it) or to run an action a script handles (`action`);
/// exactly one of the two is given. A page's layout also places it (`at`, and `size` if it is not
/// the size of the page's button picture); the default page lays its own out.
struct trade_extra_button {
    std::string label;
    std::string page;
    std::string action;
    std::optional<trade_page_place> at, size;
    friend bool operator==(const trade_extra_button&, const trade_extra_button&) = default;
};

/// The trading page's layout record: every place, size, piece of the sheet and colour the page is
/// drawn and hit-tested with, in the units of its space.
struct trade_page_layout {
    /// A line from one end to the other.
    struct segment {
        int x0 = 0, y0 = 0, x1 = 0, y1 = 0;
    };
    /// Words centred across `width` from `x`, their top at `y`.
    struct centred {
        int x = 0, y = 0, width = 0;
    };
    /// One of a game's fonts: the `index`th of those kept under `name`.
    struct font_ref {
        std::string name;
        int index = 0;
    };
    /// Palette entries.
    struct colour_set {
        int background = 0;  ///< what the page is cleared to, and what a part of it is cleared to
        int text = 0;        ///< words, lines and the frame of the value bar
        int scroll_bar = 0;  ///< the filled part of a list's scroll bar
        int shadow = 0;      ///< the shadow of a button's words
        int button_text = 0; ///< a button's words
        int mark = 0;        ///< the mark on the resting row (and what the blink swaps in a button)
        int mark_alternate = 0; ///< the colour the mark blinks to
        int panel = 0;          ///< the panel under the buttons, cleared over the page
        int value_even = 0;     ///< the value marker's light when the two sides are worth the same
        int value_short = 0;    ///< its light when what is offered is worth less than what is asked
        int value_over = 0;     ///< its light when it is worth more
    };
    /// The pieces cut from the sheet (rectangles: x, y, width, height).
    struct sheet_pieces {
        render::rect button, marked_button, marker, bar;
        /// The marked button in its other colour. Without it, it is the marked button with the two
        /// mark colours swapped inside `blink_area` (a picture of palette entries); a sheet of RGBA
        /// art draws it and names it here.
        std::optional<render::rect> blinked_button;
        render::rect blink_area; ///< inside the marked button
    };
    /// One of the lists' columns.
    struct list_column {
        render::rect clear;      ///< cleared before the rows are drawn
        trade_page_place bar_at; ///< where the scroll bar's picture goes
        render::rect
            scroll; ///< the scroll bar's inside: filled from the top as far as the list is seen
    };
    /// A button's picture, words and their shadow, from the corner of its click area.
    struct button_face {
        trade_page_place picture, words, shadow;
        bool centre = false; ///< the words are centred on the button's picture, not set at `words`
    };

    core::layout_space space;
    std::string sheet, backdrop; ///< the pictures, by name
    font_ref label_font, button_font;
    colour_set colours;
    sheet_pieces pieces;

    /// What the page has: the tables of a deal, by the family of the items on each (the first is
    /// the components page, the second the resources page; one family leaves the page without the
    /// resources page and the button to it), and whether it has the values view. The original
    /// games' page has two tables and the values view.
    std::vector<std::string> tables{"components", "resources"};
    bool values_view = true;
    /// A page of one page, as the default page is (`"one_page"`): each list holds the items of
    /// every family of the game's list under a heading for the family, the table takes items of any
    /// family and settles them in one deal, and there is no second page, no button to it and no
    /// values view. The heading is drawn in the labels' font in `heading`, from the row's
    /// `list_text` place or (with `centred`) in the middle of the row.
    struct one_page_look {
        int heading = 0;
        bool centred = false;
        /// The size the pictures of items are drawn at on the table (their longer side; 0: as the
        /// pictures are), so that a table holds as many places as the rules allow.
        int table_tile = 0;
    };
    std::optional<one_page_look> one_page;
    /// The page's buttons, not counting the lists' four scroll arrows: the deal, the clear, the
    /// other table (only where the species has a second table's goods), the engine room, the values
    /// view (if the page has one) and the way out: six, or five without the values view. A page of
    /// one page has no other table and no values view: the deal, the clear, the engine room and the
    /// way out.
    std::size_t page_buttons() const { return one_page ? 4 : values_view ? 6 : 5; }
    /// How far from the middle place the value marker goes: the places of the marker are an odd
    /// number (13 in the original games' page, down to 3), the middle one for what is even.
    std::size_t marker_reach() const { return value_bar.marker_places.size() / 2; }
    /// How the player's lists show what the species does not buy: every item held is listed, the
    /// ones it buys first; the others are drawn greyed and cannot be offered. A picture's colours
    /// go, dark to light, to the entries of `ramp`; `text` is the colour of the row's words.
    /// Without it (the original games) the components' list leaves them out.
    struct unwanted_look {
        std::vector<int> ramp;
        int text = 0;
    };
    std::optional<unwanted_look> unwanted;
    /// Whether an entry of the table can be taken back: a click on its picture, or the keys walked
    /// onto it, takes that one unit off its side. Without it (the original games) only the clear
    /// button takes things off.
    bool table_takes_back = false;
    /// How the lists' scroll arrows are shown. With it, while a list holds more than its rows, an
    /// arrow's head is drawn in each of its two scroll areas (the last four of `buttons`): in
    /// `arrow` where there is more that way, else in `dim`, on `fill` if that is a colour, and
    /// with an outline of one unit round the head in `outline` if that is a colour. A click
    /// on an area then scrolls whatever the keys did last. Without it (the original games, whose
    /// picture has its own arrows) nothing is drawn. With it or without, the mouse's wheel over a
    /// list scrolls it a row a notch.
    struct arrow_look {
        int arrow = 0, dim = 0;
        int fill = -1; ///< -1: the picture shows through
        int outline = -1; ///< -1: the head has no outline
    };
    std::optional<arrow_look> arrows;

    /// Buttons a pack adds after the page's own (see `trade_extra_button`), each placed by `at`. They are
    /// drawn on both pages and reached by the keys after the way out. None in the original games.
    std::vector<trade_extra_button> extra_buttons;

    // The pictures of the items: one for each item of the game's list (the original games' 23).
    std::vector<render::rect> item_cuts; ///< where each picture is cut from the sheet
    std::vector<int> item_picture;       ///< which picture each item has
    /// The plain picture, that stands for an item without one of its own (-1: the record names
    /// none), and those of the outlines it comes in, by name (see `take_trade_outlines`).
    int plain_picture = -1;
    std::vector<std::pair<std::string, int>> plain_outlines;

    // The components page.
    trade_page_place backdrop_at, title, species;
    std::vector<segment> heading_lines;
    int list_rows = 0;                                   ///< the rows each list shows
    std::vector<trade_page_cut> left_slots, right_slots; ///< the lists' rows
    list_column left_list, right_list;
    trade_page_place list_text; ///< from a row's corner
    std::vector<trade_page_place> offer_slots, request_slots;
    segment table_line;
    std::vector<trade_page_button> buttons; ///< the page's six, then the lists' four scroll arrows
    std::vector<std::uint8_t>
        button_moves; ///< where the arrows move the mark (see trade_page::button_toward)
    button_face face;
    trade_page_cut mark; ///< the box round the resting row, from its corner
    centred caption;

    // The value bar under the table.
    struct value_bar_layout {
        render::rect clear;
        trade_page_cut frame; ///< its four sides
        int marker_y = 0;
        std::vector<int> marker_places; ///< across: 13 (or an odd number from 3 to 11), from more
                                        ///< offered to more asked
        render::rect light;             ///< the marker's light: x from the marker's place, y, size
    } value_bar;

    // The resources page, over the components page.
    struct resources_layout {
        render::rect clear, panel;
        std::vector<render::rect>
            clear_also; ///< more of the page cleared with `clear` (may be none)
        trade_page_place title, species;
        std::vector<segment> lines;
        render::rect left_clear, right_clear;
        trade_page_place text; ///< a row's number, from its corner
        int rows = 0;
        trade_page_place hit; ///< a row's area (width, height) where there are no click areas
        std::vector<trade_page_place> left_slots, right_slots, offer_slots, request_slots;
        /// The page's click areas: its buttons (as many as the components page has: 6 in the
        /// original games), then the rows of each list.
        std::vector<trade_page_button> hits;
    } resources;

    // The values view, over either page.
    struct values_layout {
        render::rect name_clear, clear, panel, inner_clear;
        std::vector<segment> lines, inner_lines;
        centred heading, other, valued, offered;
        trade_page_place picture, number; ///< an entry's, from its place
        std::vector<trade_page_place> component_valued, component_offered;
        std::vector<trade_page_place> resource_valued, resource_offered;
    } values;
};

/// Every colour of `layout`.
inline std::vector<int*> trade_colours(trade_page_layout& layout) {
    auto& c = layout.colours;
    std::vector<int*> out{&c.background,  &c.text,        &c.scroll_bar,     &c.shadow,
                          &c.button_text, &c.mark,        &c.mark_alternate, &c.panel,
                          &c.value_even,  &c.value_short, &c.value_over};
    if (layout.one_page)
        out.push_back(&layout.one_page->heading);
    if (layout.unwanted) {
        out.push_back(&layout.unwanted->text);
        for (int& shade : layout.unwanted->ramp)
            out.push_back(&shade);
    }
    if (auto& a = layout.arrows)
        out.insert(out.end(), {&a->arrow, &a->dim, &a->fill, &a->outline});
    return out;
}

} // namespace starspeed::games::screens
