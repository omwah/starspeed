#pragma once
// The engine room's layout record: everything the screen places, draws and hit-tests, told in its
// own units, with the names of the pictures and the font it is drawn with.

#include "core/error.h"
#include "core/layout.h"
#include "games/common/combat/ship_shape.h"
#include "games/common/ui/colour_places.h"

#include <array>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace starspeed::games::screens {

/// Where everything of the engine room is and what it is drawn with. The original games' record
/// is made by their content's provider from the program's tables; a pack gives its own in
/// `layouts/engine_room.json` (read by `read_engine_room_layout`).
///
/// The five groups of fittings, the eleven columns of spares with three rows each and the eight
/// places that can be lit up are the original games' model, and what a record has when it is not
/// laid out for a ship of the game's own shape: the record says where they are, not how many. For
/// a ship of the game's own shape (`rules/ship.json`) the record has a group for each of the
/// ship's bays, a column of spares for each of its parts that the room shows (up to
/// `most_columns`), and `rows` rows of spares in each (one: a ship's parts have no tiers); `fits`
/// says whether it does.
struct engine_room_layout {
    static constexpr int groups = 5, spare_columns = 11, spare_rows = 3, flash_places = 8;
    /// What bounds a record laid out for a ship of the game's own shape (it is untrusted input).
    static constexpr int most_groups = 16, most_slots = 64, most_columns = 64, most_rack_cells = 32,
                         most_fans = 8, most_fan_frames = 64;

    struct point {
        int x = 0, y = 0;
        friend bool operator==(const point&, const point&) = default;
    };
    /// A box, both corners inside it.
    struct box {
        int x0 = 0, y0 = 0, x1 = 0, y1 = 0;
        friend bool operator==(const box&, const box&) = default;
    };
    /// A picture cut from a sheet: its corner on the sheet and its size.
    struct cut {
        int x = 0, y = 0, w = 0, h = 0;
        friend bool operator==(const cut&, const cut&) = default;
    };
    /// A list of pictures (of the first sheet) a piece moves through, one a frame: the picture it
    /// stands at while it is not working, the frame it starts at, and the frames in turn.
    struct frame_list {
        int still = 0;
        int start = 0;
        std::vector<int> frames;
        friend bool operator==(const frame_list&, const frame_list&) = default;
    };
    /// How a place on the board shows its fitting: moving through a list of frames, through the
    /// list of the kind fitted (1 to 3), or as one picture.
    enum class style { animated, kinds, fixed };
    /// A line drawn across, from `x0` to `x1` at `y`, in a palette entry.
    struct line {
        int x0 = 0, x1 = 0, y = 0, colour = 0;
        friend bool operator==(const line&, const line&) = default;
    };
    /// One place on the board: which fitting (group and slot) is drawn there, and how.
    struct place {
        int group = 0, slot = 0;
        point at;
        int ghost = 0; ///< the picture (second sheet) left where a fitting was knocked out
        /// The pictures (first sheet) of the fitting broken, one for each kind (1 to 3): where
        /// the fitting was knocked out the one of the kind that was lost is drawn in place of
        /// `ghost` (of kind 1, when the ship does not say which was lost). -1: none, `ghost` is
        /// drawn, as it is by a record without them.
        std::array<int, 3> broken{-1, -1, -1};
        /// The picture (second sheet) of an empty socket that no hit emptied: the faint shape of
        /// what it takes (-1: none, only the socket is seen).
        int empty = -1;
        /// What the tip says of this socket while it is empty (empty: the tip's `empty_about`).
        std::string empty_about;
        style how = style::animated;
        bool checked = false;  ///< stands at its still picture while it is not working
        bool only_one = false; ///< shown only while the fitting is of kind 1
        int flash = -1;        ///< the place that can be lit up there (-1: none)
        std::array<int, 3> lists{-1, -1, -1}; ///< the frame lists: one, or one for each kind
        /// Whose the pictures of a `kinds` place are, one part for each of its `lists`, by their
        /// ids (empty: they go by the order the socket takes its parts in). A part is then drawn
        /// with its own pictures whatever the order, also in a socket where another place names
        /// it; `empty` and `empty_about` are of the first part named.
        std::vector<std::string> parts = {};
        std::vector<int> part_columns = {}; ///< their columns (`take_items` finds them)
        int fixed = 0;                      ///< the picture of a `fixed` place (first sheet)
        std::optional<line> rule;           ///< a line drawn after the place
        /// The socket's outline: a picture of the second sheet drawn at `outline_at` whatever is
        /// fitted there or not, under every place's fitting (-1: none, as in a record without
        /// them). A game gives the sockets of one kind of part one outline, in a colour of its
        /// own, so that a socket says which part it is for.
        int outline = -1;
        point outline_at;
        friend bool operator==(const place&, const place&) = default;
    };
    /// The lights: each place shows the `off` picture, and one of `lit` shows `on` at a time, in
    /// turn, a step each frame drawn; the turn is `cycle` frames long (the steps past the end of
    /// `lit` show none).
    struct lights_layout {
        std::vector<point> places, lit;
        int off = 0, on = 0, cycle = 1;
        friend bool operator==(const lights_layout&, const lights_layout&) = default;
    };
    /// Where a row of a column of spares shows what is in it, and with which picture (first sheet).
    struct cell {
        point at;
        int picture = 0;
        friend bool operator==(const cell&, const cell&) = default;
    };
    /// What a kind of spare part is called, one of it and more.
    struct tier {
        std::string one, many;
        friend bool operator==(const tier&, const tier&) = default;
    };
    /// A column of spares: where it is clicked to turn it to its next row, where each row is shown,
    /// and how it is listed: one line for each tier, or, when it `follows_row`, the count of the
    /// row it is turned to.
    struct spare_column {
        std::optional<box> area;
        std::vector<std::optional<cell>> cells = std::vector<std::optional<cell>>(spare_rows);
        std::vector<tier> tiers;
        bool follows_row = false;
        std::string about;  ///< what the part is and does, shown by `tip` while it is pointed at
        bool plain = false; ///< its cell was given the plain picture (see `unpictured_parts`)
        friend bool operator==(const spare_column&, const spare_column&) = default;
    };
    /// Where a fitting of a group is picked: its box, its slot and the column of spares it takes
    /// from (-1, in a record for a ship of the game's own shape: the first part the socket takes
    /// that the hold has).
    struct pick {
        box area;
        int slot = 0, column = 0;
        friend bool operator==(const pick&, const pick&) = default;
    };
    /// A part of the board that is named while the pointer is on it.
    struct zone {
        box area;
        std::string name;
        friend bool operator==(const zone&, const zone&) = default;
    };
    /// Words centred across `width` from `x`, their top at `y`.
    struct centred_text {
        int x = 0, width = 0, y = 0, colour = 0;
        friend bool operator==(const centred_text&, const centred_text&) = default;
    };
    /// The lines a column of spares is listed in: the first at `at`, each next `step` down, in
    /// `colour`, or `shown_colour` for the tier of the row the column is turned to; a line is the
    /// count, the `separator` and the name.
    struct listing_text {
        point at;
        int step = 0, colour = 0, shown_colour = 0;
        std::string separator;
        friend bool operator==(const listing_text&, const listing_text&) = default;
    };
    /// The tip: what the pointer is on, in words. A part pointed at (a fitting in its socket, or a
    /// column of spares) is named and told of in its column's `about`, the lines wrapped to
    /// `width` (at most `lines` of them); an empty socket says `empty` and `empty_about`. The name
    /// is written at `x`, `y` (after its bay's name and `joiner`), the lines under it a `step`
    /// each. A record without a tip (`present` false) names only the bay, as it always did.
    struct tip_text {
        bool present = false;
        int x = 0, y = 0, width = 0, step = 0, lines = 0, name_colour = 0, colour = 0;
        std::string joiner = " - ", empty, empty_about;
        /// Written after what an empty socket says when it takes more parts than its first, for a
        /// ship of the game's own shape: the names of those others (by their columns) are put in
        /// place of "{}", with ", " between two (empty: nothing is written).
        std::string also_takes;
        /// Said of an empty socket that takes none of the parts the places have words for, in
        /// place of "{}" the names of those it takes (empty: only `empty_about` is said).
        std::string takes = {};
        friend bool operator==(const tip_text&, const tip_text&) = default;
    };
    /// A keepsake: an item the ship holds that is no part of it (a loan, a token) shown in the room
    /// while it is held, so that the player sees it is aboard. It is display only: the room never
    /// fits, sells or drops it. `item` is its id in the game's items; `area` the box it is drawn in
    /// (and pointed at); `picture`, when it is not -1, a picture of the first sheet drawn in the
    /// box's left square in place of the room's own drawing of `glyph`; `name` and `about` are what
    /// the tip says while it is pointed at.
    struct keepsake {
        std::string item;
        box area;
        int picture = -1;
        std::string glyph; ///< "plain", "chart", "weld", "line" or "ice" (empty: plain)
        std::string name, about;
        bool count = false; ///< the name is followed by how many are held ("Ice x3")
        bool plain = false; ///< it was given the plain picture (see `unpictured_parts`)
        friend bool operator==(const keepsake&, const keepsake&) = default;
    };
    /// The keepsakes and the colours they are drawn in (palette entries): the box's `frame` and
    /// `fill`, the `glyph`'s and the `text` of the name.
    struct keepsakes_layout {
        std::vector<keepsake> slots;
        int frame = 0, fill = 0, glyph = 0, text = 0;
        friend bool operator==(const keepsakes_layout&, const keepsakes_layout&) = default;
    };
    /// What stands for a part without a picture of its own, for a ship of the game's own shape:
    /// pictures of the first sheet (`present` false: the record has none, and such a part is not
    /// seen). `fitted` is drawn in the socket of a `kinds` place that has no list for the part
    /// fitted, whatever its place among those the socket takes; `broken` where a hit knocked out
    /// a part the place has no `broken` of, and in a place with one picture for whatever is fitted
    /// they stand for every part but the first the socket takes; and in the rack `spare` is given,
    /// as the record is read, to a column of spares that has a name (`tiers`) but no cell, and to a
    /// keepsake with neither a picture nor a glyph but "plain".
    ///
    /// The pictures may come in several `outlines`, by name; an item that names one in the game's
    /// list has that one's in place of these (`take_items`). `bays` are the bays whose sockets
    /// have an outline's shape, which says only what a part made for them is given first.
    struct unpictured_parts {
        struct outline {
            std::string name;
            int fitted = 0, spare = 0, broken = 0;
            std::vector<int> bays = {};
            friend bool operator==(const outline&, const outline&) = default;
        };
        bool present = false;
        int fitted = 0, spare = 0, broken = 0;
        std::vector<outline> outlines = {};
        /// Which of the outlines each of the ship's parts has, in the columns' order (-1, or
        /// beyond the list: the usual pictures).
        std::vector<int> outline_of = {};
        friend bool operator==(const unpictured_parts&, const unpictured_parts&) = default;
    };
    /// How many spares a cell holds, written over its bottom right corner in `colour` on `fill`
    /// (`present` false: a cell shows only its picture, as the original games' rooms do).
    struct spare_count_text {
        bool present = false;
        int colour = 0, fill = 0;
        friend bool operator==(const spare_count_text&, const spare_count_text&) = default;
    };
    /// The rack: one column of places that the loose things stand in, in place of places of their
    /// own (`cells` empty: the record has none, as the original games' rooms do not). What stands
    /// in it is every column of spares that has a cell and has something, in the columns' order,
    /// and then every keepsake that is held, in theirs; each takes the next place from the top,
    /// its picture in the middle and how many in its bottom right corner (for a column the
    /// record's `spare_count` says that; for a keepsake its `count`). A column and a keepsake of
    /// such a record have no `area`, and a column's cell no `at`. When more stand in it than it
    /// has places it scrolls, a place at a time, and `up` and `down` are the boxes of its arrows,
    /// drawn only then: in `arrow`, or in `dim` when it can go no further that way. The place the
    /// pointer is on is outlined in `arrow`. With `choose` (a colour; -1: the record has none) a
    /// click on a part some socket takes chooses it, outlined in that colour, and an empty socket
    /// that takes it is then given that part.
    struct rack_layout {
        std::vector<box> cells;
        box up, down;
        int arrow = 0, dim = 0;
        int choose = -1;
        friend bool operator==(const rack_layout&, const rack_layout&) = default;
    };
    /// A button that fits the ship as a new one is (`present` false: the record has none). It is
    /// drawn, and takes a click, only in a room that is told what it does: a practice fight's. Its
    /// `label` is written in the middle of `area` in `colour` over `fill`, inside a `frame` a unit
    /// or two wide; while it is pointed at the frame is `colour` and the tip says `label` and
    /// `about`.
    struct refit_button {
        bool present = false;
        box area;
        std::string label, about;
        int colour = 0, fill = 0, frame = 0;
        friend bool operator==(const refit_button&, const refit_button&) = default;
    };
    /// The hull's gauge: how sound the ship's hull is, from 100 down to 0 in a hundred, shown as a
    /// row of `segments` lamps in `bar` (`gap` units between two) and as the number with a "%"
    /// centred across `number`. As many lamps are lit as the hundredths come to (rounded up, so
    /// that any hull at all lights one), in `fill`, the rest `dim`; at `low` and under the lit
    /// lamps and the number are `warn`, and so is the frame, two units wide round `area`, which
    /// is `frame` otherwise; at 0 no lamp is lit. `area` is also where it is pointed at and
    /// clicked: pointed at, the frame is `point` and the tip says `label`, the number and
    /// `about`; while the room is told a click would mend the hull (it is `armed`) the frame is
    /// `armed`. The room itself knows no hull: it shows 100 until it is told a number, and a
    /// click does what the room is told. A record without one (`present` false) has no gauge.
    struct hull_gauge {
        bool present = false;
        box area, bar;
        int segments = 10, gap = 2, low = 30;
        centred_text number; ///< its colour is the number's while the hull is over `low`
        std::string label, about;
        int fill = 0, warn = 0, dim = 0, frame = 0, point = 0, armed = 0;
        friend bool operator==(const hull_gauge&, const hull_gauge&) = default;
    };
    /// A fan: a piece of the backdrop that turns by itself, whatever the ship does. Its pictures
    /// are cut from the picture `pictures.fans` names and drawn at `at`, over the backdrop and
    /// under everything else, each for `hold` ticks of the game's clock, in turn from `start`. A
    /// record without fans (the original games' have none) draws nothing more than it did.
    struct fan {
        point at;
        std::vector<cut> frames;
        int hold = 1, start = 0;
        friend bool operator==(const fan&, const fan&) = default;
    };
    /// A font by the name it is kept under, and which of the fonts kept there.
    struct font_ref {
        std::string name;
        int index = 0;
        friend bool operator==(const font_ref&, const font_ref&) = default;
    };
    /// The pictures by name: the backdrop and the two sheets the others are cut from, and the
    /// sheet of the fans' frames (empty: the record has no fans). `full_colour` is a picture in
    /// full colour drawn over the backdrop, as large and in its place (empty: none).
    struct picture_names {
        std::string backdrop, sheet_a, sheet_b, fans, full_colour{};
        friend bool operator==(const picture_names&, const picture_names&) = default;
    };

    core::layout_space space;
    picture_names pictures;
    font_ref text_font;
    int clear = 0;                   ///< the palette entry the page is cleared to
    point backdrop_at;               ///< where the backdrop's corner goes
    std::vector<cut> cuts_a, cuts_b; ///< the pictures of each sheet
    point offset_a, offset_b;        ///< where a sheet's picture goes from the place it is drawn at
    std::vector<frame_list> lists;
    std::vector<place> board; ///< drawn in this order
    int flash_lit = 0;        ///< the picture (second sheet) of a place lit up
    int flash_hit = 0;        ///< and of a place that can be lit up, knocked out
    lights_layout lights;
    int rows = spare_rows; ///< how many rows of spares each column has
    std::vector<spare_column> columns = std::vector<spare_column>(spare_columns);
    std::vector<std::vector<pick>> picks = std::vector<std::vector<pick>>(groups);
    std::vector<int> pick_order{0, 1, 2, 3, 4}; ///< the groups' picks are tried in this order
    std::vector<zone> zones;
    centred_text zone_name;
    listing_text listing;
    tip_text tip;
    keepsakes_layout keepsakes; ///< none in a record that has none
    spare_count_text spare_count;
    unpictured_parts unpictured;
    rack_layout rack; ///< no places in a record that has none
    refit_button refit;
    std::vector<fan> fans; ///< none in a record that has none
    hull_gauge hull;
    /// Actions that leave the room as the back key does (none in the originals' records).
    std::vector<std::string> leave_actions;
    int key_step = 8;    ///< how far a key moves the pointer
    point pointer_start; ///< where the pointer is when the room opens

    /// Why this record cannot be the room of a ship of this layout (empty: it can). It checks
    /// that `rows` is 1, that there are no more columns than the ship has parts (the fitted items
    /// less the currency), that there are picks for exactly as many groups as the ship has bays and
    /// no pick's slot is beyond its bay's sockets, and that no place of the board is of a group or
    /// slot the ship lacks. It does not check which part a pick's column is: a pick from a column
    /// whose part its socket does not take is allowed, and the click is refused.
    std::string fits(const combat::ship_layout& ship) const;

    /// Finds the parts that the board's places name, and gives what has a plain picture the one of
    /// the outline its item names, where the record has outlines. Returns why it cannot (empty: it
    /// has): a place names no part of the ship, or an item an outline that is not one of them.
    std::string take_items(const trade::item_table& items, const combat::ship_layout& ship);

    friend bool operator==(const engine_room_layout&, const engine_room_layout&) = default;
};

/// The engine room's record from the JSON text of `file` (`layouts/engine_room.json`): unknown
/// keys, values of the wrong kind and numbers out of range are refused, naming the file and the
/// place. A record for a ship of the game's own shape (`own_ship`) may have any number of groups
/// (up to `most_groups`), of slots and of columns of spares (the numbers are then checked against
/// the ship by `engine_room_layout::fits`); the original games' record has their five groups of
/// 10, 12, 13, 13 and 7 slots, eleven columns of three rows and the picks' columns of 0 to 10.
/// `names` are the colours the pack names (null: any name is taken for one, unseen).
core::result<engine_room_layout> read_engine_room_layout(std::string_view text,
                                                         const std::string& file,
                                                         bool own_ship = false,
                                                         const ui::colour_names* names = nullptr);

/// Every colour of `layout`.
inline std::vector<int*> engine_room_colours(engine_room_layout& layout) {
    auto& l = layout;
    std::vector<int*> out{
        &l.clear,           &l.zone_name.colour, &l.listing.colour,     &l.listing.shown_colour,
        &l.tip.name_colour, &l.tip.colour,       &l.keepsakes.frame,    &l.keepsakes.fill,
        &l.keepsakes.glyph, &l.keepsakes.text,   &l.spare_count.colour, &l.spare_count.fill,
        &l.rack.arrow,      &l.rack.dim,         &l.rack.choose,        &l.refit.colour,
        &l.refit.fill,      &l.refit.frame,      &l.hull.number.colour, &l.hull.fill,
        &l.hull.warn,       &l.hull.dim,         &l.hull.frame,         &l.hull.point,
        &l.hull.armed};
    for (auto& place : l.board)
        if (place.rule)
            out.push_back(&place.rule->colour);
    return out;
}

} // namespace starspeed::games::screens
