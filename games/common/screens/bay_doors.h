#pragma once
/// The doors of the bay, closed over the cockpit's view and drawn apart a step a tick of the PC's clock: on
/// leaving the bay, and before the opening's credits.

#include "content/content.h"
#include "games/common/screens/cockpit_panel.h"

#include <cstddef>
#include <cstdint>
#include <iterator>
#include <span>

namespace starspeed::games::screens {

/// The places the left panel's inner edge is at, tick by tick (read from the original's frames).
inline constexpr int bay_door_edges[] = {
    153, 149, 147, 145, 141, 139, 137, 135, 133, 131, 129, 127, 125, 123, 121, 117, 115, 113, 111,
    109, 107, 105, 103, 101, 99,  97,  95,  93,  91,  87,  85,  83,  81,  79,  77,  75,  73,  71,
    67,  67,  63,  61,  59,  57,  55,  53,  51,  49,  47,  43,  41,  39,  37,  35,  33,  31};

/// Draws the doors as they are `tick` ticks after they appear over `screen` (a whole screen of indices,
/// `cockpit_panel::width` across); nothing once they are out of the view.
inline void draw_bay_doors(std::span<std::uint8_t> screen, const content::image& doors, int tick) {
    if (tick < 0 || tick >= static_cast<int>(std::size(bay_door_edges)))
        return;
    // The left panel is the picture's first 154 columns, the right one the rest from column 166
    // (between them it is black); each is moved so that its inner edge is at the gap.
    const int edge = bay_door_edges[tick];
    const int left_shift = edge - 153, right_shift = 153 - edge;
    constexpr int wx = cockpit_panel::window_x, wy = cockpit_panel::window_y;
    constexpr int ww = cockpit_panel::window_w, wh = cockpit_panel::window_h;
    for (int y = wy; y < wy + wh && y < doors.height; ++y)
        for (int x = 0; x < doors.width; ++x) {
            if (x >= 154 && x < 166)
                continue;
            const int fx = x + (x < 154 ? left_shift : right_shift);
            if (fx < wx || fx >= wx + ww)
                continue;
            screen[static_cast<std::size_t>(y) * cockpit_panel::width + static_cast<std::size_t>(fx)] =
                doors.pixels[static_cast<std::size_t>(y) * doors.width + x];
        }
}

} // namespace starspeed::games::screens
