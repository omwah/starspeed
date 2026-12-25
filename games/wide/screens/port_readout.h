#pragma once
// The readout that guides the pilot into a docking port: how far off the mark is and which way,
// how far the ship is turned from it, how fast it closes, and a lamp for each of the three terms of
// docking. It only shows the fight.

#include "engine/content/content.h"
#include "engine/content/font.h"
#include "engine/render/renderer.h"
#include "games/common/screens/port_readout_layout.h"
#include "games/common/supply/fight_words.h"
#include "games/wide/combat/wide_world.h"

#include <array>
#include <string>

namespace starspeed::games::screens {

/// The readout's three rows of figures for `reading`, in `words` (`frames_a_second`: the fight's).
/// Distances are in metres (24 units to one), the angle off in whole degrees.
std::array<std::string, 3> port_readout_rows(const supply::port_readout_words& words,
                                             const combat::wide::wide_world::port_reading& reading,
                                             int frames_a_second);

/// The rows, and under them the three lamps, where `place` puts them.
void draw_port_readout(render::renderer& r, const content::font& font,
                       const port_readout_place& place, const supply::port_readout_words& words,
                       const combat::wide::wide_world::port_reading& reading, int frames_a_second);

} // namespace starspeed::games::screens
