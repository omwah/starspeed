#pragma once
// The instruments a fight draws over the cockpit: the sight, the bracket on the chosen target, the bar of its
// hull, and the bars that show how much of the ship's systems still works.
#include <array>
#include <cstdint>
#include <string_view>
#include <vector>

#include "games/common/combat/ship_systems.h"
#include "games/common/flight/flight_math.h"
#include "render/renderer.h"

namespace starspeed::games::screens {

/// Whether the sight shows its box: what lies in it is nearer than the guns reach. (Before the later game's
/// species 19 the box never shows.)
bool sight_shows_box(int gap, int range, bool hyperspeed, int species);

/// The sight about (mx, my): four ticks, or with the box shown, the box on every other frame.
void draw_sight(render::renderer& r, const render::view& window, int mx, int my, bool box, int frames);

/// The target's hull as a bar: the whole hull in one colour with what is left of it over that.
void draw_hull_bar(render::renderer& r, int hull, int damage_taken);

/// The bracket on the chosen target, which lies (dx, dy, dz) from a viewer turned so, on a view with its
/// centre at (cx, cy).
void draw_bracket(render::renderer& r, const render::view& window, const content::image& bracket,
                  const flight::flight_math& math, std::uint16_t heading, std::uint16_t pitch, std::uint16_t roll,
                  std::int16_t dx, std::int16_t dy, std::int16_t dz, int cx, int cy);

/// The part of one of the five bars that goes dark.
struct dark_bar {
    int x = 0, y = 0, w = 0, h = 0;
    bool operator==(const dark_bar&) const = default;
};
/// What of the bars along the panel is dark: each shows how much of its group of the ship's systems works (two
/// stand upright, three lie across). `table` is the original's: five bars' places, sizes and full counts.
std::vector<dark_bar> dark_bars(const std::array<std::uint8_t, 29>& table, const combat::ship_systems& ship);

/// The name of the system a hit took, put up under the bars of the missile's panel: centred, in two colours a
/// pixel apart.
void draw_system_name(render::renderer& r, const render::view& window, const content::font& font,
                      std::string_view name);

} // namespace starspeed::games::screens
