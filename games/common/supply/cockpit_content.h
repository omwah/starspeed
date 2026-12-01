#pragma once
// What the cockpit is drawn from: its pictures' names, and the tables of its stars, radar, lights,
// gauges and blinking colours.

#include "games/common/flight/palette_cycle.h"
#include "games/common/flight/radar.h"
#include "games/common/flight/starfield.h"
#include "games/common/screens/screens.h"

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
};

} // namespace starspeed::games::supply
