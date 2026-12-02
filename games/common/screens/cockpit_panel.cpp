#include "games/common/screens/cockpit_panel.h"

#include <algorithm>

namespace starspeed::games::screens {

namespace {
// The gun's charge meter on the right panel: a block of 12 x 21 that is bright when the gun is ready.
constexpr int meter_x = 0x12F, meter_y = 0x13, meter_w = 12, meter_h = 0x15;
// The crosses on the right panel: a grid of 20 x 10 that shows the unguided missiles still carried,
// four columns to a missile, the lower row first.
constexpr int crosses_x = 0x127, crosses_y = 0x31, crosses_w = 0x14, crosses_h = 10, crosses_end = 0x13B;
// The speed slider and the fuel gauge, both cut from the cockpit picture.
constexpr int slider_x = 0x127, slider_top = 0x3D, slider_w = 10, slider_h = 0x27, slider_cut_x = 0x23,
              slider_cut_y = 2, slider_range = cockpit_panel::speed_range, slider_max_y = 99;
constexpr int fuel_x = 0x132, fuel_w = 0xB, fuel_h = 0x28, fuel_cut_x = 0x32, fuel_cut_w = 13,
              fuel_line_x = 0x13E, fuel_line_colour = 0x81, fuel_max_y = 100, full_tank = 500;
constexpr int hull_bar_y = 0x78, hull_bar_clear_from = 0x57, hull_bar_clear_to = 0xE7;
constexpr int message_clear_y = 108, message_clear_x = 73, message_clear_w = 174, message_clear_h = 7;
} // namespace

cockpit_panel::cockpit_panel(assets a, const content::palette& palette)
    : assets_(std::move(a)), panel_(assets_.picture->pixels), picture_(panel_.size()),
      compositor_(assets_.layout) {
    auto at = [&](int entry) {
        const auto& c = palette.colors[static_cast<std::size_t>(entry)];
        return flight::palette_cycle::colour{c.r, c.g, c.b};
    };
    std::array<flight::palette_cycle::colour, flight::palette_cycle::length> start;
    std::array<flight::palette_cycle::colour, flight::palette_cycle::loop> shades;
    for (int i = 0; i < flight::palette_cycle::length; ++i)
        start[static_cast<std::size_t>(i)] = at(assets_.layout.glow_first + i);
    for (int i = 0; i < flight::palette_cycle::loop; ++i)
        shades[static_cast<std::size_t>(i)] = at(assets_.glow_shades[static_cast<std::size_t>(i)] & 0xFF);
    glow_ = flight::palette_cycle(start, shades);
    blink_ = flight::palette_blink(assets_.blink_tables);
    // Every light starts as the colour of an empty slot (the cockpit's picture has them so).
    light_now_.assign(assets_.lights.size(), assets_.light_colours[0]);
}

void cockpit_panel::refresh_lights(const combat::ship_systems& ship) {
    // Each fitted item has a light on the panels: dark when nothing is fitted there, dim when it is
    // fitted but not working, bright when it works, and another colour once it has been hit.
    if (assets_.lights.size() != 55)
        return;
    struct group {
        int count;
        std::uint16_t fitted, stamp, working;
    };
    static constexpr group groups[5] = {{13, 106, 132, 119},
                                        {13, 66, 92, 79},
                                        {10, 0, 20, 10},
                                        {7, 146, 160, 153},
                                        {12, 30, 54, 42}};
    std::size_t light = 0;
    for (const auto& g : groups) {
        for (int i = 0; i < g.count; ++i, ++light) {
            const auto at = [&](std::uint16_t base) { return ship.at(static_cast<std::uint16_t>(base + i)); };
            const int state = (at(g.fitted) != 0) + static_cast<std::int8_t>(at(g.stamp)) * 2;
            const int item = static_cast<std::int8_t>(at(g.working));
            const std::uint8_t colour = state == 0   ? assets_.light_colours[0]
                                        : state == 1 ? assets_.light_colours[item == 0 ? 1 : 2]
                                                     : assets_.light_colours[3];
            auto& now = light_now_[light];
            if (state == now)
                continue;
            const auto& rect = assets_.lights[light];
            compositor_.paint_light(panel_, rect.x, rect.y, rect.w, rect.h, now, colour);
            now = colour;
        }
    }
}

const std::vector<std::uint8_t>& cockpit_panel::compose(const instrument_readings& readings) {
    compositor_.compose_panel(panel_, *assets_.picture,
                              {.gun_wait = readings.gun_wait,
                               .missiles = readings.missiles,
                               .speed = readings.speed,
                               .fuel = readings.fuel},
                              assets_.light_colours);
    return compositor_.picture();
}

const std::vector<std::uint8_t>& cockpit_panel::old_compose(const instrument_readings& readings) {
    const auto& cockpit = *assets_.picture;
    picture_ = panel_;
    for (int y = window_y; y < window_y + window_h; ++y)
        std::fill_n(picture_.begin() + y * width + window_x, window_w, std::uint8_t{0});
    // The gun's meter: the block is bright, but dark from the top by what the gun has still to wait.
    const int dark_rows = std::min((readings.gun_wait + 0x1F) >> 5, meter_h);
    for (int y = 0; y < meter_h; ++y)
        for (int x = 0; x < meter_w; ++x) {
            auto& pixel = picture_[static_cast<std::size_t>(meter_y + y) * width + static_cast<std::size_t>(meter_x + x)];
            if (pixel == assets_.light_colours[0])
                pixel = assets_.light_colours[2];
            if (y < dark_rows && pixel == assets_.light_colours[2])
                pixel = assets_.light_colours[0];
        }
    // The crosses: all dark, then lit by the missiles left in the store.
    auto swap_colour = [&](int x, int y, int w, int h, std::uint8_t from, std::uint8_t to) {
        for (int j = 0; j < h; ++j)
            for (int i = 0; i < w; ++i) {
                auto& pixel = picture_[static_cast<std::size_t>(y + j) * width + static_cast<std::size_t>(x + i)];
                if (pixel == from)
                    pixel = to;
            }
    };
    const auto lit = assets_.light_colours[2], dark = assets_.light_colours[0];
    swap_colour(crosses_x, crosses_y, crosses_w, crosses_h, lit, dark);
    if (const int missiles = readings.missiles; missiles > 0) {
        int w = missiles * 4;
        if (missiles > 5) {
            w -= crosses_w;
            swap_colour(crosses_end - w, crosses_y, w, 4, dark, lit);
            w = crosses_w;
        }
        swap_colour(crosses_end - w, crosses_y + 6, w, 4, dark, lit);
    }
    // A piece of the picture put in at (x, y), colour 0 clear, nothing below `max_y`.
    auto put = [&](int cut_x, int cut_y, int w, int h, int x, int y, int max_y) {
        for (int j = 0; j < h; ++j) {
            if (y + j < 0 || y + j > max_y)
                continue;
            for (int i = 0; i < w; ++i) {
                const auto c = cockpit.pixels[static_cast<std::size_t>(cut_y + j) * static_cast<std::size_t>(cockpit.width) +
                                              static_cast<std::size_t>(cut_x + i)];
                if (c != 0)
                    picture_[static_cast<std::size_t>(y + j) * width + static_cast<std::size_t>(x + i)] = c;
            }
        }
    };
    auto clear = [&](int x, int y, int w, int h) {
        for (int j = 0; j < h; ++j)
            std::fill_n(picture_.begin() + (y + j) * width + x, w, std::uint8_t{0});
    };
    // The speed (the slider is at the bottom when the ship is stopped) and the fuel (the gauge sinks as
    // the tank empties; a line runs down the side of it).
    const int down = (slider_range - std::clamp(readings.speed, 0, slider_range)) * 0x25 / slider_range;
    clear(slider_x, slider_top, slider_w, slider_h);
    put(slider_cut_x, slider_cut_y, slider_w, slider_h, slider_x, down + slider_top, slider_max_y);
    const int f = std::clamp(readings.fuel, 0, full_tank);
    clear(fuel_x, slider_top, fuel_w, fuel_h);
    for (int y = slider_top; y <= fuel_max_y; ++y)
        picture_[static_cast<std::size_t>(y) * width + fuel_line_x] = fuel_line_colour;
    put(fuel_cut_x, slider_cut_y, fuel_cut_w, fuel_h, fuel_x, (full_tank - f) * 0x26 / full_tank + slider_top, fuel_max_y);
    // The line a target's hull bar goes on, and the bar under the view, are clear.
    std::fill_n(picture_.begin() + hull_bar_y * width + hull_bar_clear_from, hull_bar_clear_to - hull_bar_clear_from + 1, std::uint8_t{0});
    for (int y = message_clear_y; y < message_clear_y + message_clear_h; ++y)
        std::fill_n(picture_.begin() + y * width + message_clear_x, message_clear_w, std::uint8_t{0});
    return picture_;
}

void cockpit_panel::apply_colours(render::renderer& r) const {
    std::array<content::rgb, flight::palette_cycle::length> glow;
    for (std::size_t i = 0; i < glow.size(); ++i)
        glow[i] = {glow_.entries()[i][0], glow_.entries()[i][1], glow_.entries()[i][2]};
    r.set_palette(assets_.layout.glow_first, glow);
    for (const int entry : {flight::palette_blink::flash_entry, flight::palette_blink::pulse_entry,
                            flight::palette_blink::amber_entry, flight::palette_blink::blue_entry}) {
        if (!blink_.has(entry))
            continue;
        const auto c = blink_.at(entry);
        const content::rgb colour = content::palette::from_vga6(c[0], c[1], c[2]);
        r.set_palette(entry, std::span<const content::rgb>(&colour, 1));
    }
}

} // namespace starspeed::games::screens
