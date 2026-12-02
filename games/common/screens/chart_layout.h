#pragma once
// Where the star chart puts what it shows: its layout record. The original games' chart is
// `original_chart_layout()`; a game of its own may lay the chart out otherwise.

#include "core/layout.h"

#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace starspeed::games::screens {

/// The star chart's layout: every place, size, colour (a palette entry) and step the chart draws
/// and reads by, in the units of its space.
struct chart_layout {
    struct point {
        int x = 0, y = 0;
        friend bool operator==(const point&, const point&) = default;
    };
    struct area {
        int x = 0, y = 0, width = 0, height = 0;
        friend bool operator==(const area&, const area&) = default;
    };
    /// Words put somewhere, in a colour.
    struct label {
        point at;
        int colour = 0;
        friend bool operator==(const label&, const label&) = default;
    };
    /// A line of the information page: what it says of the body, and the answer.
    struct row {
        point label, value;
        friend bool operator==(const row&, const row&) = default;
    };
    /// How a planet of a temperature class is drawn: the first of its 32 shades, its radius, and
    /// the second range of 32 its sphere turns to as the light passes the middle (none: one range).
    struct planet_look {
        int colours = 0, radius = 0;
        std::optional<int> upper;
        friend bool operator==(const planet_look&, const planet_look&) = default;
    };
    /// The colours a star's sphere is shaded with: from one colour to another in 32 steps, or by
    /// way of a third in two runs of 16 (each channel 0 to 255).
    struct star_look {
        std::array<std::uint8_t, 3> from{}, to{};
        std::optional<std::array<std::uint8_t, 3>> middle;
        friend bool operator==(const star_look&, const star_look&) = default;
    };

    core::layout_space space; ///< the chart's space

    point cockpit; ///< where the cockpit's picture is drawn (its top left)
    area view;     ///< the window the cluster turns in (the information page covers it too)
    point centre;  ///< the middle of the cluster's view, from the view's corner
    point
        bar; ///< the left and top of the bar the system's name, a refusal or the wait is centred in
    int bar_width = 0, bar_colour = 0;
    label fuel_required, fuel_onboard; ///< the fuel lines (their words are the game's)
    int clear_colour = 0;              ///< what the screen is cleared to under the cockpit

    /// The marks on the view: the course to the chosen system and the way come, the boxes round
    /// the ship, the system the journey began at and the chosen one, and a box's half width.
    int course_colour = 0, track_colour = 0, ship_box = 0, start_box = 0, chosen_box = 0;
    int box_half = 0;

    /// The piece under the view the chosen system's star and planets are drawn in: the row is
    /// centred on `middle` (from the piece's left) at `row_y`; a row of planets up to the last of
    /// them, `n`, spans `span + n * span_step`, the star sits `star_gap` before that and each
    /// planet `planet_step` after the one before, the first `planet_offset` in.
    struct below_piece {
        area at;
        int middle = 0, row_y = 0, span = 0, span_step = 0, star_gap = 0, planet_step = 0,
            planet_offset = 0;
        int star_radius = 0, star_colours = 0; ///< the star's radius and first of its 32 shades
        int light = 0;                         ///< where the light comes from (65536 to a turn)
        std::vector<planet_look> planets;      ///< by the planet's temperature class
        planet_look other_planet;              ///< a class past the list
        friend bool operator==(const below_piece&, const below_piece&) = default;
    } below;

    /// The star's colours by its kind (a kind past the list takes the first).
    std::vector<star_look> stars;

    /// The information page over the view: its colour, the words' colour and shadow, the
    /// picture's corner, and the lines on a star and on a planet.
    struct information_page {
        int clear_colour = 0, colour = 0, shadow_colour = 0;
        point shadow; ///< how far the shadow lies from the words
        point picture;
        row star_kind; ///< the star's kind
        point base;    ///< whether the system has a base
        row planet_kind, temperature, atmosphere, deposit;
        friend bool operator==(const information_page&, const information_page&) = default;
    } information;

    /// The chart without the cockpit (a game with no cockpit picture): a heading, the systems
    /// listed by distance from `list` down to above `list_bottom` a line apart (`list_step`, or
    /// the font's line height when 0), and a line of help, in the screen's own colours.
    struct plain_chart {
        point title, list, help;
        int list_bottom = 0, list_step = 0;
        std::string title_words, help_words, chosen_mark, other_mark;
        friend bool operator==(const plain_chart&, const plain_chart&) = default;
    } plain;

    /// Turning the view: by a turning key, by a zoom key, by a unit of the pointer's movement;
    /// and how far the pointer moves, at the least, to step through the information page's bodies.
    int key_turn = 0, key_zoom = 0, pointer_turn = 0, body_motion = 0;

    friend bool operator==(const chart_layout&, const chart_layout&) = default;
};

/// The chart as the original games lay it out, in the cockpit's window at 320 by 200.
const chart_layout& original_chart_layout();

} // namespace starspeed::games::screens
