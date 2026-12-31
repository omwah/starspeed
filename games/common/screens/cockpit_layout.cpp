#include "games/common/screens/cockpit_layout.h"

#include "games/common/flight/palette_cycle.h"
#include "games/common/ui/colour_places.h"

#include <algorithm>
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

std::bitset<256> changing_entries(const cockpit_layout& layout) {
    std::bitset<256> out;
    for (int i = 0; i < flight::palette_cycle::length; ++i)
        out.set(static_cast<std::size_t>(layout.glow_first + i));
    for (const int entry : layout.blink)
        out.set(static_cast<std::size_t>(entry));
    for (const auto& own : layout.own)
        out.set(static_cast<std::size_t>(own.entry));
    for (std::size_t i = first_ship_entry; i < out.size(); ++i)
        out.set(i);
    return out;
}

/// The palette entry nearest to the same colour at 55 per cent, among those darker than `entry`
/// (the glow's and the blinking lights' entries, which change colour, and entry 0 are left out).
int nearest_darker_entry(const content::palette& palette, int entry, int glow_from, int glow_to,
                         const std::array<int, 4>& blink) {
    if (ui::is_own_colour(entry)) { // (one of its own is darkened itself)
        const auto c = ui::rgb_of_own(entry);
        const auto dark = [](int part) { return static_cast<std::uint8_t>(part * 55 / 100); };
        return ui::own_colour({dark(c.r), dark(c.g), dark(c.b)});
    }
    const auto light = [](const content::rgb& c) { return 299 * c.r + 587 * c.g + 114 * c.b; };
    const auto& base = palette.colors[static_cast<std::size_t>(entry)];
    const int base_light = light(base);
    int best = entry, best_gap = -1;
    for (int i = 1; i < 192; ++i) {
        if (i == entry || (i >= glow_from && i < glow_to) ||
            std::find(blink.begin(), blink.end(), i) != blink.end())
            continue;
        const auto& c = palette.colors[static_cast<std::size_t>(i)];
        if (light(c) >= base_light)
            continue;
        const int dr = c.r - base.r * 55 / 100, dg = c.g - base.g * 55 / 100,
                  db = c.b - base.b * 55 / 100;
        const int gap = dr * dr + dg * dg + db * db;
        if (best_gap < 0 || gap < best_gap)
            best = i, best_gap = gap;
    }
    return best;
}

} // namespace starspeed::games::screens
