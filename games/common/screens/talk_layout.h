#pragma once
// Where the translator display of a conversation puts its parts: the record the screen is drawn and
// hit-tested from. A game's content gives it (the original games' own values, or a pack's
// `layouts/talk.json`); every position is in the units of its space.

#include "core/layout.h"
#include "render/renderer.h"

#include <array>
#include <vector>

namespace starspeed::games::screens {

struct talk_layout {
    /// The number of the panel's places: 1 and 2 scroll the words up and down, 3 to 8 are the
    /// choices of the left-hand list (two columns), 9 and 10 the right-hand buttons.
    static constexpr int place_count = 10;
    /// The ways a key moves the pointer, in the order of a place's moves.
    enum direction { up, down, right, left };

    struct point {
        int x = 0, y = 0;
        friend constexpr bool operator==(const point&, const point&) = default;
    };
    /// A rectangle filled with one palette entry.
    struct fill {
        render::rect area;
        int colour = 0;
        friend constexpr bool operator==(const fill&, const fill&) = default;
    };
    /// A rectangle in which one palette entry is drawn as another (a light that flashes).
    struct swap {
        render::rect area;
        int from = 0, to = 0;
        friend constexpr bool operator==(const swap&, const swap&) = default;
    };
    /// A place of the panel: the pointer is in it when it is strictly inside the bounds; its
    /// button's sprite is drawn at `corner`.
    struct place {
        int left = 0, right = 0, top = 0, bottom = 0;
        point corner;
        friend constexpr bool operator==(const place&, const place&) = default;
    };
    /// A run of palette entries that turn one place a step (`way` 1 or -1).
    struct colour_turn {
        int first = 0, count = 1, way = 1;
        friend constexpr bool operator==(const colour_turn&, const colour_turn&) = default;
    };
    /// The colours of a kind of terrain that turn: at every step, or (`flickers`) in bursts that
    /// start at random.
    struct terrain_colours {
        int terrain = 0;
        bool flickers = false;
        std::vector<colour_turn> turns;
        friend bool operator==(const terrain_colours&, const terrain_colours&) = default;
    };
    /// Where each key leads from each place, for one arrangement of the panel: the place's number
    /// (1 to 10), or 0 for nowhere.
    using moves_of_arrangement = std::array<std::array<int, 4>, place_count>;

    core::layout_space space;

    // The scene: the terrain picture with the species' animation over it, which draws the panel.
    point scene;
    int clear_colour = 0;
    /// How many of the palette's first entries the animation's own colours may take.
    int scene_colours = 256;
    std::vector<terrain_colours> terrains;

    // The panel's places and the keys' moves between them.
    std::array<place, place_count> places{};
    /// Where in a place a key's move looks for the place it lands in (from the place's corner).
    point probe;
    /// The arrangement of a node's choices, by left-hand count times three plus right-hand count.
    std::vector<int> arrangements;
    /// The keys' moves, by arrangement.
    std::vector<moves_of_arrangement> moves;

    // The sprites, cut from the buttons' picture.
    render::rect scroll_up_cut, scroll_down_cut, scroll_up_lit_cut, scroll_down_lit_cut, button_cut,
        button_lit_cut;

    // The bar under the window, drawn afresh with each node's choices.
    fill bar, button_area;
    point scroll_up_at, scroll_down_at;

    // The window the alien's words are in.
    render::rect window;
    int window_colour = 0;
    int text_x = 0;        ///< where a line starts
    int text_depth = 0;    ///< a line that starts below this (from the window's top) is not drawn
    int centred_width = 0; ///< the width lines are centred in, from `text_x`
    int text_colour = 0;

    // The choices' labels.
    point left_label;       ///< from the corner of its place
    int right_label_x = 0;  ///< across the screen
    int right_label_dy = 0; ///< from the corner of its place
    point shadow;           ///< from the label
    int label_colour = 0, label_shadow = 0;

    // The lit place's flash, and the scroll arrows' lights.
    point lit_inset; ///< the flash's area within a place, from its left and top
    int choice_colour = 0, choice_flash = 0, arrow_colour = 0, arrow_flash = 0;
    swap more_above, more_below;

    friend bool operator==(const talk_layout&, const talk_layout&) = default;
};

} // namespace starspeed::games::screens
