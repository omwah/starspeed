#include "games/common/screens/cockpit_layout.h"

#include <cstddef>
#include <cstdint>

namespace starspeed::games::screens {

flight::radar::tables with_layout_ranges(const cockpit_layout& layout,
                                         flight::radar::tables tables) {
    if (layout.radar_ranges)
        for (std::size_t i = 0; i < tables.range.size(); ++i)
            tables.range[i] = static_cast<std::int16_t>((*layout.radar_ranges)[i]);
    return tables;
}

view_direction window_direction(const cockpit_window& window) {
    // (A quarter turn is 16384; the yaw is taken to the nearest quarter.)
    const auto turn = static_cast<unsigned>(((window.yaw % 65536) + 65536) % 65536);
    switch (((turn + 8192) / 16384) % 4) {
    case 1:
        return view_direction::starboard;
    case 2:
        return view_direction::aft;
    case 3:
        return view_direction::port;
    default:
        return view_direction::fore;
    }
}

view_label_text view_label_for(const view_label_words& words, const cockpit_layout& layout,
                               int viewpoint, int window) {
    if (viewpoint == 1)
        return {words.turret, false};
    if (viewpoint != 0)
        return {};
    auto direction = view_direction::fore;
    if (window >= 0 && window < layout.window_count)
        direction = window_direction(layout.windows[static_cast<std::size_t>(window)]);
    switch (direction) {
    case view_direction::starboard:
        return {words.starboard, false};
    case view_direction::aft:
        return {words.aft, false};
    case view_direction::port:
        return {words.port, false};
    case view_direction::fore:
        break;
    }
    return {words.fore, true};
}

const cockpit_layout& original_cockpit_layout() {
    // (The record's own values are the original games'.)
    static const cockpit_layout original{};
    return original;
}

} // namespace starspeed::games::screens
