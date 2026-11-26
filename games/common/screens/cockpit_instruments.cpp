#include "games/common/screens/cockpit_instruments.h"

#include "games/common/flight/projection.h"

namespace starspeed::games::screens {
namespace {
constexpr int sight_colour = 7, whole_colour = 13, left_colour = 4, hull_bar_y = 0x78;
std::int16_t w16(int v) { return static_cast<std::int16_t>(v); }
} // namespace

bool sight_shows_box(int gap, int range, bool hyperspeed, int race) {
    return static_cast<std::uint16_t>(gap) < range && !(hyperspeed && race == 19);
}

void draw_sight(render::renderer& r, const render::view& window, int mx, int my, bool box, int frames) {
    const auto line = [&](int x0, int y0, int x1, int y1) {
        r.line(window, {sight_colour, render::color_op::replace}, x0, y0, x1, y1);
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

void draw_hull_bar(render::renderer& r, int hull, int damage_taken) {
    if (hull == 0)
        return;
    const int whole = (hull >> 5) + 5;
    const int left = hull - (damage_taken >> 1);
    const int bar = left < 0x191 ? w16(whole * left) / hull : w16((left >> 3) * whole) / (hull >> 3);
    if (bar < 0)
        return;
    const auto line = [&](int x0, int x1, int colour) {
        r.line({}, {static_cast<render::color_index>(colour), render::color_op::replace}, x0, hull_bar_y, x1, hull_bar_y);
    };
    line(0xA0 - whole, (hull >> 5) + 0xA4, whole_colour);
    line(0xA0 - bar, bar + 0x9F, left_colour);
}

void draw_bracket(render::renderer& r, const render::view& window, const content::image& bracket,
                  const flight::flight_math& math, std::uint16_t heading, std::uint16_t pitch, std::uint16_t roll,
                  std::int16_t dx, std::int16_t dy, std::int16_t dz, int cx, int cy) {
    const auto camera = flight::matrix_from_angles(math, heading, static_cast<std::uint16_t>(0 - pitch),
                                                   static_cast<std::uint16_t>(0 - roll));
    const auto at = flight::project_point(camera, dx, dy, dz, cx, cy);
    r.draw_sprite(window, w16(at.x - 8), w16(at.y - 5), bracket);
}

std::vector<dark_bar> dark_bars(const std::array<std::uint8_t, 29>& table, const combat::ship_systems& ship) {
    static constexpr std::uint16_t groups[5][2] = {{0x4F, 13}, {0x99, 7}, {0x2A, 12}, {0x77, 13}, {0xA, 10}};
    std::vector<dark_bar> out;
    for (int i = 0; i < 5; ++i) {
        const auto k = static_cast<std::size_t>(i);
        int total = 0;
        for (int c = 0; c < groups[i][1]; ++c)
            total += static_cast<std::int8_t>(ship.at(static_cast<std::uint16_t>(groups[i][0] + c)));
        const int top = static_cast<std::int8_t>(table[24 + k]);
        const int w = static_cast<std::int8_t>(table[12 + k]);
        const int h = static_cast<std::int8_t>(table[18 + k]);
        if (top == 0)
            continue;
        const int n = ((top - total) * (i < 2 ? h : w)) / top;
        if (n > 0)
            out.push_back({table[k], table[6 + k], i < 2 ? w : n, i < 2 ? n : h});
    }
    return out;
}

void draw_system_name(render::renderer& r, const render::view& window, const content::font& font,
                      std::string_view name) {
    constexpr int x = 31, y = 174, width = 44;
    r.fill_rect(window, {0, render::color_op::replace}, {x, y, width + 1, 7});
    const int left = x + (width - r.text_width(font, name)) / 2;
    render::text_style style;
    style.fg = 0x1A;
    r.draw_text(window, font, style, left + 1, y, name);
    style.fg = 0x0C;
    r.draw_text(window, font, style, left, y + 1, name);
}

} // namespace starspeed::games::screens
