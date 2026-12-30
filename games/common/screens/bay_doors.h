#pragma once
/// The doors of the bay, closed over the cockpit's view and drawn apart a step a tick of the PC's clock: on
/// leaving the bay, and before the opening's credits.

#include "content/content.h"
#include "games/common/screens/cockpit_layout.h"

#include <cstddef>
#include <cstdint>
#include <iterator>
#include <span>
#include <vector>

namespace starspeed::games::screens {

/// The places the left panel's inner edge is at, tick by tick (read from the original's frames).
inline constexpr int bay_door_edges[] = {
    153, 149, 147, 145, 141, 139, 137, 135, 133, 131, 129, 127, 125, 123, 121, 117, 115, 113, 111,
    109, 107, 105, 103, 101, 99,  97,  95,  93,  91,  87,  85,  83,  81,  79,  77,  75,  73,  71,
    67,  67,  63,  61,  59,  57,  55,  53,  51,  49,  47,  43,  41,  39,  37,  35,  33,  31};

/// A panel of the doors: the columns of their picture from `first` for `columns` (to the end of it,
/// 0), moved `shift` to the right.
struct bay_door_panel {
    int first = 0, columns = 0, shift = 0;
};
/// The two panels as they are `tick` ticks after they appear; none once they are out of the view.
inline std::vector<bay_door_panel> bay_door_panels(int tick) {
    if (tick < 0 || tick >= static_cast<int>(std::size(bay_door_edges)))
        return {};
    const int moved = 153 - bay_door_edges[tick];
    return {{0, 154, -moved}, {166, 0, moved}};
}

/// Draws the doors as they are `tick` ticks after they appear over `screen` (a whole screen of
/// indices of `layout`'s space), their picture's corner at the layout's place for them and only
/// what falls in its window; nothing once they are out of the view.
inline void draw_bay_doors(std::span<std::uint8_t> screen, const content::image& doors, int tick,
                           const cockpit_layout& layout) {
    if (tick < 0 || tick >= static_cast<int>(std::size(bay_door_edges)))
        return;
    // The left panel is the picture's first 154 columns, the right one the rest from column 166
    // (between them it is black); each is moved so that its inner edge is at the gap.
    const int edge = bay_door_edges[tick];
    const int left_shift = edge - 153, right_shift = 153 - edge;
    const int wx = layout.window.x, wy = layout.window.y, ww = layout.window.w,
              wh = layout.window.h;
    const int ox = layout.doors_x, oy = layout.doors_y, across = layout.space.width;
    for (int y = wy; y < wy + wh && y - oy < doors.height; ++y) {
        if (y - oy < 0)
            continue;
        for (int x = 0; x < doors.width; ++x) {
            if (x >= 154 && x < 166)
                continue;
            const int fx = ox + x + (x < 154 ? left_shift : right_shift);
            if (fx < wx || fx >= wx + ww)
                continue;
            screen[static_cast<std::size_t>(y) * static_cast<std::size_t>(across) +
                   static_cast<std::size_t>(fx)] =
                doors.pixels[static_cast<std::size_t>(y - oy) * doors.width + x];
        }
    }
}

/// The same over the original games' cockpit.
inline void draw_bay_doors(std::span<std::uint8_t> screen, const content::image& doors, int tick) {
    draw_bay_doors(screen, doors, tick, original_cockpit_layout());
}

} // namespace starspeed::games::screens
