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

/// The star chart's layout: every place, size, colour and step the chart draws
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
    /// The colour of the cross drawn at the ship when it is at no system (out of fuel part-way, or
    /// adrift); none: nothing but the ship's box marks it.
    std::optional<int> adrift_mark;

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
    /// the font's line height when 0), and a line of help, in the screen's own colours; and where
    /// the chosen system's journey is told, where the layout says.
    struct plain_chart {
        point title, list, help;
        int list_bottom = 0, list_step = 0;
        std::string title_words, help_words, chosen_mark, other_mark;
        /// Where the journey to the chosen system is told: the fuel it needs, the fuel aboard and
        /// how far it is (none: not told). Nothing is told while the ship is at the chosen system.
        std::optional<point> fuel_required, fuel_onboard, distance;
        /// The palette entry the fuel the journey needs is drawn in when the ship has less than it
        /// asks (none: the toolkit's warning colour).
        std::optional<int> warning_colour;
        friend bool operator==(const plain_chart&, const plain_chart&) = default;
    } plain;

    /// Whether the list of systems is moved with the menu's keys (up and down choose, left and right
    /// a page at a time, the choosing key travels, the back key leaves) and not with the chart's own
    /// (the comma and the period, S). False (the original games', and every layout a game gives).
    bool menu_keys = false;

    /// Turning the view: by a turning key, by a zoom key, by a unit of the pointer's movement;
    /// and how far the pointer moves, at the least, to step through the information page's bodies.
    int key_turn = 0, key_zoom = 0, pointer_turn = 0, body_motion = 0;
    /// How far the view turns by itself each time round the chart's loop (65536 to a turn).
    int spin = 0;

    /// Where the eye starts: the view's turn (65536 to a turn each), how far the eye is pulled
    /// back (unless given, by what the cluster's farthest system asks), by how many times what it
    /// sees is magnified, and the point of the cluster it turns about (the view's middle).
    struct eye_start {
        int yaw = 0, pitch = 0;
        std::optional<int> zoom;
        int lens = 1;
        std::array<int, 3> at{};
        friend bool operator==(const eye_start&, const eye_start&) = default;
    } eye;

    /// The chart drawn as a map, not in the cockpit: the game's picture `picture`, its top
    /// left at `at`, with the view's marks, the bar and the fuel lines over it; each system's
    /// name by its place if `names` is given; the plain chart's heading and help line in
    /// `title_colour` and `help_colour` (the screen's own colours where they are left out).
    struct map_look {
        std::string picture;
        /// A picture in full colour drawn over `picture`, as large and in its place (empty: none).
        std::string full_colour;
        point at;
        /// The systems' names: each centred `offset.x` across from its place, `offset.y` down,
        /// in `colour`, the chosen one's in `chosen_colour`.
        struct name_marks {
            point offset;
            int colour = 0, chosen_colour = 0;
            friend bool operator==(const name_marks&, const name_marks&) = default;
        };
        std::optional<name_marks> names;
        std::optional<int> title_colour, help_colour;
        /// A pointer that roams the whole map: the system nearest it, within `reach` units of the
        /// view, is marked and chosen as the pointer moves onto it; a click on the chosen one
        /// goes. The pointer is drawn as a cross `size` units each way, in `colour` (the
        /// screen's highlight colour where it is left out). A map without it chooses by keys only.
        struct free_pointer {
            std::optional<int> colour;
            int reach = 64, size = 12;
            friend bool operator==(const free_pointer&, const free_pointer&) = default;
        };
        std::optional<free_pointer> pointer;
        /// Each system drawn as a filled dot of `radius` units at its place in the view, in
        /// `colour` (the screen's text colour where it is left out), for a picture that does not
        /// show the systems itself. A map without it draws none.
        struct system_dots {
            std::optional<int> colour;
            int radius = 3;
            friend bool operator==(const system_dots&, const system_dots&) = default;
        };
        std::optional<system_dots> dots;
        /// The tide a game's rules raise over the view from its lower edge (see `chart_overlay`):
        /// lines `spacing` units apart, in `colour`, across the part of the view it covers; with
        /// `picture` (pictures/<name>.png, on the game's palette) the picture's lower part is
        /// drawn there instead. A map without it shows no tide.
        struct tide_look {
            int colour = 0, spacing = 8;
            std::string picture;
            friend bool operator==(const tide_look&, const tide_look&) = default;
        };
        std::optional<tide_look> tide;
        /// The map's picture with every star dimmed (pictures/<name>.png, the size of `picture`):
        /// where a mark says `dim`, the square of the picture `reach` units either side of the
        /// system's place is drawn from it over the map's own, before the tide.
        struct dim_look {
            std::string picture;
            int reach = 64;
            std::string full_colour{}; ///< the same of the map's `full_colour` (empty: none)
            friend bool operator==(const dim_look&, const dim_look&) = default;
        };
        std::optional<dim_look> dim;
        /// A dial the chart's map has over its picture: a sheet of needle frames
        /// (pictures/<sheet>.png, colour 0 clear), one frame of `frame_w` by `frame_h` laid with
        /// its top left at `at` (from the chart's top left), chosen as a gauge of the cockpit's
        /// chooses its needle: the reading `source` gives, out of `full`, over `frames` frames
        /// laid `columns` to a row. Without it the map shows no needle.
        struct dial_look {
            enum class source_kind { ebb_days }; ///< what the dial reads: the day of the run
            point at;
            std::string sheet;
            int frame_w = 0, frame_h = 0, frames = 0, columns = 0, full = 1;
            source_kind source = source_kind::ebb_days;
            friend bool operator==(const dial_look&, const dial_look&) = default;
        };
        std::optional<dial_look> dial;
        friend bool operator==(const map_look&, const map_look&) = default;
    };
    std::optional<map_look> map;

    /// Which chart draws. The names are the layout's own keys: `plain` (the systems listed), `map`
    /// (the game's picture; needs `map`), `space` (the cluster in three dimensions over that
    /// picture, turning slowly, star_map_view.h; needs `map`; `eye` and `steps` are not read) and
    /// `cockpit` (in the cockpit's window; needs the cockpit and four `chart.labels`). None: the
    /// one the game's parts allow, as ever (a map if it gives `map` and the picture is there, else
    /// the cockpit's if it has one and the four labels, else the list).
    enum class mode_kind { plain, map, space, cockpit };
    std::optional<mode_kind> mode;

    friend bool operator==(const chart_layout&, const chart_layout&) = default;
};

/// The chart as the original games lay it out, in the cockpit's window at 320 by 200.
const chart_layout& original_chart_layout();

/// Every colour of `layout` but the runs of 32 shades its star and planets are drawn in.
inline std::vector<int*> chart_colours(chart_layout& layout) {
    auto& i = layout.information;
    std::vector<int*> out{&layout.bar_colour,
                          &layout.fuel_required.colour,
                          &layout.fuel_onboard.colour,
                          &layout.clear_colour,
                          &layout.course_colour,
                          &layout.track_colour,
                          &layout.ship_box,
                          &layout.start_box,
                          &layout.chosen_box,
                          &i.clear_colour,
                          &i.colour,
                          &i.shadow_colour};
    const auto add = [&out](std::optional<int>& colour) {
        if (colour)
            out.push_back(&*colour);
    };
    add(layout.adrift_mark), add(layout.plain.warning_colour);
    if (!layout.map)
        return out;
    auto& m = *layout.map;
    add(m.title_colour), add(m.help_colour);
    if (m.names)
        out.insert(out.end(), {&m.names->colour, &m.names->chosen_colour});
    if (m.pointer)
        add(m.pointer->colour);
    if (m.dots)
        add(m.dots->colour);
    if (m.tide)
        out.push_back(&m.tide->colour);
    return out;
}

} // namespace starspeed::games::screens
