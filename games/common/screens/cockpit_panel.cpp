#include "games/common/screens/cockpit_panel.h"

#include "games/common/screens/cockpit_instruments.h"
#include "games/common/ui/colour_places.h"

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
    blink_.set_entries(assets_.layout.blink);
    if (assets_.layout.lights.colours)
        assets_.light_colours = *assets_.layout.lights.colours;
    // Every light starts as the colour of an empty slot (the cockpit's picture has them so).
    light_now_.assign(assets_.lights.size(), assets_.light_colours[0]);
    if (assets_.view)
        view_ =
            cockpit_view(assets_.view, assets_.picture, assets_.layout.window, written_entries());
    view_.keep_from(changing_entries(assets_.layout));
    if (!assets_.layout.glows.empty())
        view_.set_glows(assets_.layout, std::move(assets_.glow_pictures));
}

void cockpit_panel::refresh_lights(const combat::ship_model& ship) {
    // Each fitted item has a light on the panels: dark when nothing is fitted there, dim when it is
    // fitted but not working, bright when it works, and another colour once it has been hit. The
    // ship says which socket each light shows (the original games' has 55).
    const int driven = ship.light_count(assets_.lights.size());
    for (int light = 0; light < driven; ++light) {
        const auto shown = ship.light_at(light);
        const int state = shown.state;
        const std::uint8_t colour = state == 0   ? assets_.light_colours[0]
                                    : state == 1 ? assets_.light_colours[shown.item == 0 ? 1 : 2]
                                                 : assets_.light_colours[3];
        const auto& rect = assets_.lights[static_cast<std::size_t>(light)];
        // (A picture in full colour has no cells of an unlit colour to find.)
        if (assets_.layout.lights.fill || view_.alone()) {
            compositor_.fill_light(panel_, rect.x, rect.y, rect.w, rect.h, colour);
            continue;
        }
        auto& now = light_now_[static_cast<std::size_t>(light)];
        if (state == now)
            continue;
        compositor_.paint_light(panel_, rect.x, rect.y, rect.w, rect.h, now, colour);
        now = colour;
    }
}

const std::vector<std::uint8_t>& cockpit_panel::compose(const instrument_readings& readings) {
    return compose(readings, {});
}

const std::vector<std::uint8_t>& cockpit_panel::compose(const instrument_readings& readings,
                                                        const shown_instead& instead) {
    view_.begin();
    view_.set_glow_levels(glow_levels(assets_.layout, glow_, blink_));
    compositor_.compose_panel(panel_, *assets_.picture,
                              {.gun_wait = readings.gun_wait,
                               .missiles = readings.missiles,
                               .speed = readings.speed,
                               .fuel = readings.fuel,
                               .gun_delay = readings.gun_delay,
                               .true_speed = readings.true_speed,
                               .throttle = readings.throttle},
                              assets_.light_colours, &view_);
    if (assets_.layout.bar_count > 0 && readings.model) {
        std::vector<int> overs;
        bar_overs(assets_.layout, *readings.model, overs);
        auto bars = bar_readings(assets_.layout, *readings.model, readings.fuel, readings.speed,
                                 readings.clock.day, readings.thrust_use, readings.variable);
        for (std::size_t i = 0; i < bars.size(); ++i)
            bars[i] =
                instead.reading(assets_.layout.bars[i].from, assets_.layout.bars[i].full, bars[i]);
        compositor_.draw_bars(bars, overs);
    }
    if (instead.lamps && assets_.layout.indicator_count > 0) {
        std::vector<int> lit(static_cast<std::size_t>(assets_.layout.indicator_count), 0);
        for (std::size_t i = 0; i < lit.size() && i < instead.lamps->size(); ++i)
            lit[i] = (*instead.lamps)[i];
        compositor_.draw_indicators(lit);
    }
    if (assets_.layout.dial_count > 0) {
        auto states =
            dial_states(assets_.layout, readings.model, readings.fuel, readings.speed,
                        readings.compass, readings.clock, readings.thrust_use, readings.variable);
        for (std::size_t i = 0; i < states.size(); ++i)
            if (const auto& dial = assets_.layout.dials[i];
                dial.what != cockpit_dial::kind::compass)
                states[i].reading = instead.reading(dial.source, dial.full, states[i].reading);
        compositor_.draw_dials(assets_.dial_sheets, states, &view_);
    }
    return compositor_.picture();
}

int cockpit_panel::shown_instead::reading(bar_source from, int full, int otherwise) const {
    const auto& shown = from == bar_source::hull           ? hull
                        : from == bar_source::shield_front ? shield_front
                        : from == bar_source::shield_back  ? shield_back
                                                           : std::optional<int>{};
    return shown ? static_cast<int>(static_cast<long long>(full) * std::clamp(*shown, 0, 100) / 100)
                 : otherwise;
}

void cockpit_panel::apply_colours(render::renderer& r) const {
    std::array<content::rgb, flight::palette_cycle::length> glow;
    for (std::size_t i = 0; i < glow.size(); ++i)
        glow[i] = {glow_.entries()[i][0], glow_.entries()[i][1], glow_.entries()[i][2]};
    r.set_palette(assets_.layout.glow_first, glow);
    for (const int entry : blink_.entries()) {
        if (!blink_.has(entry))
            continue;
        const auto c = blink_.at(entry);
        const content::rgb colour = content::palette::from_vga6(c[0], c[1], c[2]);
        r.set_palette(entry, std::span<const content::rgb>(&colour, 1));
    }
    show_own_colours(r, assets_.layout);
}

void cockpit_panel::show(render::renderer& r, const content::image& picture, int x, int y) {
    if (view_.plain()) {
        r.draw_sprite({}, x, y, picture);
        return;
    }
    // (A page may be shown again and again as it was composed once: the glows go on.)
    view_.set_glow_levels(glow_levels(assets_.layout, glow_, blink_));
    shown_ = picture;
    view_.lay_under(r, shown_, x, y);
    r.draw_sprite({}, x, y, shown_);
    view_.lay_over(r, x, y);
}

std::bitset<256> cockpit_panel::entries_drawn() const {
    std::bitset<256> out;
    if (assets_.picture)
        out |= ui::entries_used(*assets_.picture);
    for (const auto& sheet : assets_.dial_sheets)
        if (sheet)
            out |= ui::entries_used(*sheet);
    for (const auto colour : assets_.light_colours)
        out.set(colour);
    for (const auto shade : assets_.glow_shades)
        out.set(shade & 0xFF);
    return out;
}

std::vector<int> cockpit_panel::written_entries() const {
    std::vector<int> out(blink_.entries().begin(), blink_.entries().end());
    for (int i = 0; i < flight::palette_cycle::length; ++i)
        out.push_back(assets_.layout.glow_first + i);
    return out;
}

} // namespace starspeed::games::screens
