#pragma once
// What the cockpit is drawn from: its pictures' names, and the tables of its stars, radar, lights,
// gauges and blinking colours.

#include "games/common/flight/palette_cycle.h"
#include "games/common/flight/radar.h"
#include "games/common/flight/starfield.h"
#include "games/common/screens/screens.h"

#include <array>
#include <optional>
#include <string>
#include <vector>

namespace starspeed::games::supply {

/// Content a game does not have is empty: a name, a list, or a table without a value.
struct cockpit_content {
    std::string picture;         ///< the cockpit's picture file
    std::string bracket_picture; ///< the picture the target bracket is cut from
    std::optional<flight::starfield::tables> stars;
    std::optional<flight::radar::tables> radar;
    std::optional<flight::palette_blink::tables> blink;
    std::vector<screens::combat_screen::assets::light_rect> lights;
    std::vector<int> gauge_bars;           ///< the width of each of the gauges' bars
    std::vector<std::string> system_names; ///< the ship's systems as the cockpit names them
    std::vector<int> glow_shades;          ///< palette entries
    /// A far-off body drawn in the view of a system the ship has come to: the picture
    /// `pictures/<folder>/<the system's name in lower case>.png` as a disc of `radius` pixels, its
    /// middle `dx` across and `dy` down from the middle of the view. Without a `folder` there is
    /// none.
    struct scenery_look {
        std::string folder;
        int radius = 0, dx = 0, dy = 0;
        /// The pack's world directions for the body (a system takes one by its name), the
        /// distances of its apparent size and whether it fades: see `scenery_view` of the
        /// combat screen's assets. No directions: the fixed disc.
        std::vector<std::array<int, 3>> directions;
        screens::combat_screen::assets::scenery_placing view;
    } scenery;
};

} // namespace starspeed::games::supply
