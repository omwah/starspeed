#include "games/common/screens/cockpit_instruments.h"

#include "games/common/flight/projection.h"

#include <algorithm>
#include <cstddef>
#include <vector>

namespace starspeed::games::screens {
namespace {
std::int16_t w16(int v) { return static_cast<std::int16_t>(v); }
} // namespace

bool sight_shows_box(int gap, int range, bool fought_unseen) {
    return static_cast<std::uint16_t>(gap) < range && !fought_unseen;
}

void draw_sight(render::renderer& r, const render::view& window, int mx, int my, bool box,
                int frames, std::uint8_t colour) {
    const auto line = [&](int x0, int y0, int x1, int y1) {
        r.line(window, {colour, render::color_op::replace}, x0, y0, x1, y1);
    };
    if (box) {
        if ((frames & 1) == 0)
            return;
        line(mx - 11, my - 11, mx + 9, my - 11);
        line(mx + 9, my - 11, mx + 9, my + 9);
        line(mx + 9, my + 9, mx - 11, my + 9);
        line(mx - 11, my + 9, mx - 11, my - 11);
        return;
    }
    line(mx - 11, my - 1, mx - 5, my - 1);
    line(mx + 9, my - 1, mx + 3, my - 1);
    line(mx - 1, my - 11, mx - 1, my - 5);
    line(mx - 1, my + 9, mx - 1, my + 3);
}

void draw_hull_bar(render::renderer& r, int hull, int damage_taken,
                   const cockpit_layout::hull_bar_place& place) {
    if (hull == 0)
        return;
    const int whole = (hull >> 5) + 5;
    const int left = hull - (damage_taken >> 1);
    const int bar = left < 0x191 ? w16(whole * left) / hull : w16((left >> 3) * whole) / (hull >> 3);
    if (bar < 0)
        return;
    const auto line = [&](int x0, int x1, int colour) {
        r.line({}, {static_cast<render::color_index>(colour), render::color_op::replace}, x0,
               place.y, x1, place.y);
    };
    // (Both run from `whole` or `bar` before the middle to one short of as far after it.)
    line(place.middle - whole, place.middle + whole - 1, place.whole_colour);
    line(place.middle - bar, place.middle + bar - 1, place.left_colour);
}

void draw_bracket(render::renderer& r, const render::view& window, const content::image& bracket,
                  const flight::flight_math& math, std::uint16_t heading, std::uint16_t pitch,
                  std::uint16_t roll, std::int16_t dx, std::int16_t dy, std::int16_t dz, int cx,
                  int cy, int focal) {
    const auto camera = flight::matrix_from_angles(math, heading, static_cast<std::uint16_t>(0 - pitch),
                                                   static_cast<std::uint16_t>(0 - roll));
    const auto at = flight::project_point(camera, dx, dy, dz, cx, cy, focal);
    r.draw_sprite(window, w16(at.x - 8), w16(at.y - 5), bracket);
}

void draw_bracket_wide(render::renderer& r, const render::view& window,
                       const content::image& bracket, const flight::flight_math& math,
                       std::uint16_t heading, std::uint16_t pitch, std::uint16_t roll,
                       std::int32_t dx, std::int32_t dy, std::int32_t dz, int cx, int cy,
                       int focal) {
    const auto camera = flight::matrix_from_angles(
        math, heading, static_cast<std::uint16_t>(0 - pitch), static_cast<std::uint16_t>(0 - roll));
    const auto at = flight::project_point_wide(camera, dx, dy, dz, cx, cy, focal);
    r.draw_sprite(window, w16(at.x - 8), w16(at.y - 5), bracket);
}

std::vector<dark_bar> dark_bars(const std::array<std::uint8_t, 29>& table,
                                const combat::ship_model& ship) {
    std::vector<dark_bar> out;
    for (int i = 0; i < 5; ++i) {
        const auto k = static_cast<std::size_t>(i);
        const int top = static_cast<std::int8_t>(table[24 + k]);
        const int w = static_cast<std::int8_t>(table[12 + k]);
        const int h = static_cast<std::int8_t>(table[18 + k]);
        if (top == 0)
            continue;
        const auto total = ship.gauge_total(i);
        if (!total)
            continue;
        const int n = ((top - *total) * (i < 2 ? h : w)) / top;
        if (n > 0)
            out.push_back({table[k], table[6 + k], i < 2 ? w : n, i < 2 ? n : h});
    }
    return out;
}

std::vector<dark_bar> dark_bars(const std::array<std::uint8_t, 29>& table,
                                const combat::ship_systems& ship) {
    return dark_bars(table, combat::original_ship_model(ship));
}

std::vector<int> bar_readings(const cockpit_layout& layout, const combat::ship_model& ship,
                              int fuel) {
    std::vector<int> out;
    bar_readings(layout, ship, fuel, out);
    return out;
}

void bar_readings(const cockpit_layout& layout, const combat::ship_model& ship, int fuel,
                  std::vector<int>& out) {
    out.clear();
    const auto* const declared = ship.declared();
    for (int i = 0; i < layout.bar_count; ++i) {
        const auto& bar = layout.bars[static_cast<std::size_t>(i)];
        int value = 0;
        switch (bar.from) {
        case bar_source::gauge:
            value = ship.gauge_total(bar.index).value_or(0);
            break;
        case bar_source::power:
            value = ship.power_capacity();
            break;
        case bar_source::shield_front:
            value = ship.shield_front();
            break;
        case bar_source::shield_back:
            value = ship.shield_back();
            break;
        case bar_source::drive:
            value = ship.drive_working();
            break;
        case bar_source::plating:
            value = ship.plating();
            break;
        case bar_source::fuel:
            value = fuel;
            break;
        case bar_source::item:
            if (declared && declared->layout) {
                const auto& ids = declared->layout->item_ids;
                const auto at = std::ranges::find(ids, bar.item_id());
                const auto number = static_cast<std::size_t>(at - ids.begin());
                if (at != ids.end() && number < declared->spares.size())
                    value = declared->spares[number];
            }
            break;
        }
        out.push_back(value);
    }
}

void draw_system_name(render::renderer& r, const render::view& window, const content::font& font,
                      std::string_view name, const cockpit_layout::missile_place& place) {
    const int x = place.system_name.x, y = place.system_name.y, width = place.system_name.w;
    r.fill_rect(window, {0, render::color_op::replace}, {x, y, width + 1, place.system_name.h});
    const int left = x + (width - r.text_width(font, name)) / 2;
    render::text_style style;
    style.fg = place.name_colour;
    r.draw_text(window, font, style, left + 1, y, name);
    style.fg = place.name_shadow;
    r.draw_text(window, font, style, left, y + 1, name);
}

} // namespace starspeed::games::screens
