#include "games/common/screens/cockpit_panel.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <utility>

namespace starspeed::games::screens {

// (The places the pages drawn in the cockpit's window take from here are the original cockpit's.)
static_assert(cockpit_layout{}.window ==
              cockpit_rect{cockpit_panel::window_x, cockpit_panel::window_y,
                           cockpit_panel::window_w, cockpit_panel::window_h});
static_assert(cockpit_layout{}.message.text_x == cockpit_panel::message_x &&
              cockpit_layout{}.message.text_y == cockpit_panel::message_y &&
              cockpit_layout{}.message.clear.w == cockpit_panel::message_w);
static_assert(cockpit_layout{}.space.width == cockpit_panel::width &&
              cockpit_layout{}.space.height == cockpit_panel::height);
static_assert(cockpit_compositor::speed_range == cockpit_panel::speed_range);

// A blank picture the size of `layout`'s space.
static std::shared_ptr<const content::image> blank_panel(const cockpit_layout& layout) {
    auto blank = std::make_shared<content::image>();
    blank->width = layout.space.width, blank->height = layout.space.height;
    blank->pixels.assign(static_cast<std::size_t>(std::max(blank->width, 0)) *
                             static_cast<std::size_t>(std::max(blank->height, 0)),
                         std::uint8_t{0});
    return blank;
}

// (A picture that is not the layout's size could not be drawn in it: it is refused.)
cockpit_panel::cockpit_panel(assets a, const content::palette& palette)
    : assets_(std::move(a)), compositor_(assets_.layout) {
    if (!assets_.picture || !fits(*assets_.picture, assets_.layout))
        assets_.picture = blank_panel(assets_.layout);
    panel_ = assets_.picture->pixels;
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
