#include "games/common/screens/cockpit_instruments.h"

#include "games/common/combat/wide/wide_math.h"
#include "games/common/flight/projection.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <vector>

namespace starspeed::games::screens {

radar_field::radar_field(render::renderer& target, int x0, int y0, int drawn_w, int drawn_h, int w,
                         int h)
    : r_(target), drawn_w_(drawn_w), drawn_h_(drawn_h), w_(w), h_(h) {
    view_.origin_x = x0, view_.origin_y = y0;
    view_.max_x = w - 1, view_.max_y = h - 1;
}

void radar_field::plot(int x, int y, int colour) {
    const render::pen op{static_cast<render::color_index>(colour), render::color_op::replace};
    if (!scaled()) {
        r_.plot(view_, op, x, y);
        return;
    }
    const int left = across(x), right = across(x + 1) - 1, top = down(y), bottom = down(y + 1) - 1;
    for (int j = top; j <= std::max(top, bottom); ++j)
        for (int i = left; i <= std::max(left, right); ++i)
            r_.plot(view_, op, i, j);
}

void radar_field::line(int x0, int y0, int x1, int y1, int colour) {
    const render::pen op{static_cast<render::color_index>(colour), render::color_op::replace};
    if (!scaled()) {
        r_.line(view_, op, x0, y0, x1, y1);
        return;
    }
    r_.line(view_, op, middle_across(x0), middle_down(y0), middle_across(x1), middle_down(y1));
}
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

target_mark_place place_target_mark(const flight::camera_point& seen, int radius,
                                    const std::optional<present::seen_extent>& drawn, int width,
                                    int height, int focal, bool square_pixels,
                                    const cockpit_layout::target_mark_style& style) {
    target_mark_place out;
    const int cx = (width - 1) / 2, cy = (height - 1) / 2;
    // The way to it across and down the view, in the picture's own proportions.
    std::int64_t across = seen.right, down = -seen.up;
    if (!square_pixels)
        down = down * 3 / 4;
    // (One unit ahead is 65536 of the camera's sums.)
    if (seen.ahead >= 0x10000) {
        const auto inside = [&](std::int64_t x, std::int64_t y) {
            return x >= 0 && x < width && y >= 0 && y < height;
        };
        const std::int64_t own_x = cx + across * focal / (2 * seen.ahead);
        const std::int64_t own_y = cy + down * focal / (2 * seen.ahead);
        const std::int64_t x = drawn ? drawn->x : own_x, y = drawn ? drawn->y : own_y;
        if (inside(x, y)) {
            const std::int64_t size = drawn
                                          ? std::max(drawn->half_w, drawn->half_h)
                                          : std::int64_t{radius} * focal / (2 * (seen.ahead >> 16));
            const int most =
                std::max(style.least, std::min(style.most, std::min(width, height) / 2 - 4));
            out.in_view = true;
            out.x = static_cast<int>(x), out.y = static_cast<int>(y);
            out.half =
                static_cast<int>(std::clamp<std::int64_t>(size + style.padding, style.least, most));
            // (The sides stay open however long the arms are asked to be.)
            out.stroke = std::min(style.stroke, out.half * 2 / 3);
            return out;
        }
        // (The target's own middle is in the view and the middle of what is seen is not: the
        // arrow is on the side of the latter.)
        if (inside(own_x, own_y))
            across = x - cx, down = y - cy;
    }
    // (Only the proportion counts: brought down to numbers whose squares add up.)
    const std::int64_t behind = seen.ahead < 0 ? -seen.ahead : 0;
    std::int64_t most = std::max({std::abs(across), std::abs(down), behind});
    while (most >= (std::int64_t{1} << 20))
        across /= 2, down /= 2, most /= 2;
    if (std::abs(across) <= most / 1024 && std::abs(down) <= most / 1024)
        across = 1, down = 0; // (dead astern: either way will do, and it is always the same)
    const std::int64_t inset_x = cx - 2, inset_y = cy - 2;
    std::int64_t x = 0, y = 0;
    if (std::abs(across) * inset_y >= std::abs(down) * inset_x) {
        x = across > 0 ? inset_x : -inset_x;
        y = down * inset_x / std::abs(across);
    } else {
        y = down > 0 ? inset_y : -inset_y;
        x = across * inset_y / std::abs(down);
    }
    out.x = static_cast<int>(cx + x), out.y = static_cast<int>(cy + y);
    // (In 1024ths of a unit's length, from the larger numbers so that the root is a fine one.)
    const std::int64_t a = across * 1024, d = down * 1024;
    const auto length = std::max<std::int64_t>(1, static_cast<std::int64_t>(combat::wide::isqrt64(
                                                      static_cast<std::uint64_t>(a * a + d * d))));
    out.way_x = static_cast<int>(a * 1024 / length);
    out.way_y = static_cast<int>(d * 1024 / length);
    return out;
}

void draw_target_mark(render::renderer& r, const render::view& window, const target_mark_place& at,
                      std::uint8_t colour, int arrow) {
    const render::pen pen{colour, render::color_op::replace};
    // (The mark is cut to the view, so that nothing of it goes over the panel round it.)
    auto cut = window;
    cut.clip_lines = true;
    const auto put = [&](int x, int y) { r.plot(cut, pen, x, y); };
    if (at.in_view) {
        // Four corners, two units thick (the second outside the first), open between.
        for (int thick = 0; thick < 2; ++thick)
            for (const int sx : {-1, 1})
                for (const int sy : {-1, 1}) {
                    const int side_x = at.x + sx * (at.half + thick);
                    const int side_y = at.y + sy * (at.half + thick);
                    for (int back = 0; back <= at.stroke + thick; ++back) {
                        put(side_x - sx * back, side_y);
                        put(side_x, side_y - sy * back);
                    }
                }
        return;
    }
    // A filled arrow head with its tip at the place: every unit inside the three corners.
    const int back_x = at.x - at.way_x * arrow / 1024, back_y = at.y - at.way_y * arrow / 1024;
    const int wide_x = -at.way_y * arrow / 1536, wide_y = at.way_x * arrow / 1536;
    const std::array<std::array<int, 2>, 3> corner{
        {{at.x, at.y}, {back_x + wide_x, back_y + wide_y}, {back_x - wide_x, back_y - wide_y}}};
    for (int y = at.y - 2 * arrow; y <= at.y + 2 * arrow; ++y)
        for (int x = at.x - 2 * arrow; x <= at.x + 2 * arrow; ++x) {
            int left = 0, right = 0;
            for (std::size_t k = 0; k < 3; ++k) {
                const auto &p = corner[k], &q = corner[(k + 1) % 3];
                const int side = (q[0] - p[0]) * (y - p[1]) - (q[1] - p[1]) * (x - p[0]);
                left += side > 0, right += side < 0;
            }
            if (left == 0 || right == 0)
                put(x, y);
        }
}

flight_path_place place_flight_path(const flight::camera_point& going, int width, int height,
                                    int focal, bool square_pixels, int inset) {
    flight_path_place out;
    const int cx = (width - 1) / 2, cy = (height - 1) / 2;
    std::int64_t across = going.right, down = -going.up;
    if (!square_pixels)
        down = down * 3 / 4;
    if (going.ahead >= 0x10000) {
        // (To the nearest unit, the same either side of the middle.)
        const auto nearest = [](std::int64_t n, std::int64_t d) {
            return (n < 0 ? n - d / 2 : n + d / 2) / d;
        };
        const std::int64_t x = cx + nearest(across * focal, 2 * going.ahead);
        const std::int64_t y = cy + nearest(down * focal, 2 * going.ahead);
        if (x >= 0 && x < width && y >= 0 && y < height) {
            out.in_view = true;
            out.x = static_cast<int>(x), out.y = static_cast<int>(y);
            return out;
        }
    }
    // (Only the proportion counts: brought down to numbers whose squares add up.)
    const std::int64_t behind = going.ahead < 0 ? -going.ahead : 0;
    std::int64_t most = std::max({std::abs(across), std::abs(down), behind});
    while (most >= (std::int64_t{1} << 20))
        across /= 2, down /= 2, most /= 2;
    // (Near dead astern the side the velocity is on is down to its last units: the arrow stays at
    // the view's foot.)
    const std::int64_t aft = going.ahead < 0 ? most / 16 : 0;
    if (std::abs(across) <= aft && std::abs(down) <= aft)
        across = 0, down = 1;
    const std::int64_t inset_x = std::max(0, cx - inset), inset_y = std::max(0, cy - inset);
    std::int64_t x = 0, y = 0;
    if (std::abs(across) * inset_y >= std::abs(down) * inset_x) {
        x = across > 0 ? inset_x : -inset_x;
        y = across != 0 ? down * inset_x / std::abs(across) : 0;
    } else {
        y = down > 0 ? inset_y : -inset_y;
        x = across * inset_y / std::abs(down);
    }
    out.x = static_cast<int>(cx + x), out.y = static_cast<int>(cy + y);
    const std::int64_t a = across * 1024, d = down * 1024;
    const auto length = std::max<std::int64_t>(1, static_cast<std::int64_t>(combat::wide::isqrt64(
                                                      static_cast<std::uint64_t>(a * a + d * d))));
    out.way_x = static_cast<int>(a * 1024 / length);
    out.way_y = static_cast<int>(d * 1024 / length);
    return out;
}

void draw_flight_path(render::renderer& r, const render::view& window, const flight_path_place& at,
                      const cockpit_layout::flight_path_style& style) {
    const render::pen pen{style.colour, render::color_op::replace};
    auto cut = window;
    cut.clip_lines = true;
    const auto put = [&](int x, int y) { r.plot(cut, pen, x, y); };
    if (at.in_view) {
        // The ring: the units whose middles are within half a unit of the radius.
        const int n = style.radius;
        for (int y = -n; y <= n; ++y)
            for (int x = -n; x <= n; ++x)
                if (const int square = x * x + y * y; square > n * n - n && square <= n * n + n)
                    put(at.x + x, at.y + y);
        for (int out = n + 1; out <= n + style.wing; ++out) {
            put(at.x - out, at.y);
            put(at.x + out, at.y);
        }
        for (int out = n + 1; out <= n + style.fin; ++out)
            put(at.x, at.y - out);
        return;
    }
    // Two open chevrons, one behind the other, each two units thick.
    const auto along = [](int way, int length) {
        const int n = way * length;
        return (n < 0 ? n - 512 : n + 512) / 1024;
    };
    const int arm = style.arrow;
    for (const int back : {0, 1, arm - 1, arm}) {
        const int tip_x = at.x - along(at.way_x, back), tip_y = at.y - along(at.way_y, back);
        for (const int side : {-1, 1}) {
            const int end_x = tip_x - along(at.way_x, arm) - side * along(at.way_y, arm);
            const int end_y = tip_y - along(at.way_y, arm) + side * along(at.way_x, arm);
            const int steps = std::max({1, std::abs(end_x - tip_x), std::abs(end_y - tip_y)});
            for (int k = 0; k <= steps; ++k)
                put(tip_x + (end_x - tip_x) * k / steps, tip_y + (end_y - tip_y) * k / steps);
        }
    }
}

void draw_bracket(render::renderer& r, const render::view& window, const content::image& bracket,
                  const flight::flight_math& math, std::uint16_t heading, std::uint16_t pitch,
                  std::uint16_t roll, std::int16_t dx, std::int16_t dy, std::int16_t dz, int cx,
                  int cy, int focal, bool square_pixels) {
    const auto camera = flight::matrix_from_angles(math, heading, static_cast<std::uint16_t>(0 - pitch),
                                                   static_cast<std::uint16_t>(0 - roll));
    const auto at = flight::project_point(camera, dx, dy, dz, cx, cy, focal, square_pixels);
    r.draw_sprite(window, w16(at.x - 8), w16(at.y - 5), bracket);
}

void draw_bracket_wide(render::renderer& r, const render::view& window,
                       const content::image& bracket, const flight::flight_math& math,
                       std::uint16_t heading, std::uint16_t pitch, std::uint16_t roll,
                       std::int32_t dx, std::int32_t dy, std::int32_t dz, int cx, int cy, int focal,
                       bool square_pixels) {
    const auto camera = flight::matrix_from_angles(
        math, heading, static_cast<std::uint16_t>(0 - pitch), static_cast<std::uint16_t>(0 - roll));
    const auto at = flight::project_point_wide(camera, dx, dy, dz, cx, cy, focal, square_pixels);
    r.draw_sprite(window, w16(at.x - 8), w16(at.y - 5), bracket);
}

void draw_bracket_wide(render::renderer& r, const render::view& window,
                       const content::image& bracket, const flight::matrix& camera, std::int32_t dx,
                       std::int32_t dy, std::int32_t dz, int cx, int cy, int focal,
                       bool square_pixels) {
    const auto at = flight::project_point_wide(camera, dx, dy, dz, cx, cy, focal, square_pixels);
    if (at.in_front)
        r.draw_sprite(window, w16(at.x - 8), w16(at.y - 5), bracket);
}

void bar_overs(const cockpit_layout& layout, const combat::ship_model& ship,
               std::vector<int>& out) {
    out.clear();
    for (int i = 0; i < layout.bar_count; ++i) {
        const auto& bar = layout.bars[static_cast<std::size_t>(i)];
        int over = 0;
        if (bar.over_full > 0)
            over = bar.from == bar_source::shield_front  ? ship.shield_front_extra()
                   : bar.from == bar_source::shield_back ? ship.shield_back_extra()
                                                         : 0;
        out.push_back(over);
    }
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

namespace {
/// What `source` reads of `ship`, the tank and the speed (`index` is the gauge's, `item` the id of
/// the item a bar of that source counts).
int reading_of(bar_source source, int index, std::string_view item, const combat::ship_model& ship,
               int fuel, int speed, int days, int thrust_use) {
    const auto* const declared = ship.declared();
    switch (source) {
    case bar_source::gauge:
        return ship.gauge_total(index).value_or(0);
    case bar_source::power:
        return ship.power_capacity();
    case bar_source::shield_front:
        return ship.shield_front();
    case bar_source::shield_back:
        return ship.shield_back();
    case bar_source::drive:
        return ship.drive_working();
    case bar_source::plating:
        return ship.plating();
    case bar_source::fuel:
        return fuel;
    case bar_source::speed:
        return speed;
    case bar_source::ebb_days:
        return days;
    case bar_source::thrusters:
        return thrust_use;
    case bar_source::hull:
        return declared && declared->layout && declared->layout->hull ? declared->hull : 0;
    case bar_source::integrity: {
        int working = 0;
        if (declared)
            for (const auto& bay : declared->bays)
                for (const auto& socket : bay)
                    working += socket.working && socket.part >= 0;
        return working;
    }
    case bar_source::item:
        if (declared && declared->layout) {
            const auto& ids = declared->layout->item_ids;
            const auto at = std::ranges::find(ids, item);
            const auto number = static_cast<std::size_t>(at - ids.begin());
            if (at != ids.end() && number < declared->spares.size())
                return declared->spares[number];
        }
        return 0;
    }
    return 0;
}
} // namespace

std::vector<int> bar_readings(const cockpit_layout& layout, const combat::ship_model& ship,
                              int fuel, int speed, int days, int thrust_use) {
    std::vector<int> out;
    bar_readings(layout, ship, fuel, out, speed, days, thrust_use);
    return out;
}

void bar_readings(const cockpit_layout& layout, const combat::ship_model& ship, int fuel,
                  std::vector<int>& out, int speed, int days, int thrust_use) {
    out.clear();
    for (int i = 0; i < layout.bar_count; ++i) {
        const auto& bar = layout.bars[static_cast<std::size_t>(i)];
        out.push_back(
            reading_of(bar.from, bar.index, bar.item_id(), ship, fuel, speed, days, thrust_use));
    }
}

int working_parts_of(const combat::ship_model& ship, std::string_view item) {
    const auto* const declared = ship.declared();
    if (!declared || !declared->layout)
        return 0;
    const auto& ids = declared->layout->item_ids;
    int found = 0;
    for (const auto& bay : declared->bays)
        for (const auto& socket : bay)
            if (socket.working && socket.part >= 0 &&
                static_cast<std::size_t>(socket.part) < ids.size() &&
                ids[static_cast<std::size_t>(socket.part)] == item)
                ++found;
    return found;
}

std::vector<cockpit_compositor::dial_state>
dial_states(const cockpit_layout& layout, const combat::ship_model* ship, int fuel, int speed,
            const compass_reading& compass, const clock_reading& clock, int thrust_use) {
    std::vector<cockpit_compositor::dial_state> out;
    for (int i = 0; i < layout.dial_count; ++i) {
        const auto& d = layout.dials[static_cast<std::size_t>(i)];
        cockpit_compositor::dial_state s;
        s.fitted = d.item_id().empty() || (ship && working_parts_of(*ship, d.item_id()) > 0);
        if (d.what != cockpit_dial::kind::compass) {
            s.reading =
                ship ? reading_of(d.source, d.index, {}, *ship, fuel, speed, clock.day, thrust_use)
                     : 0;
            s.in_sight = clock.warning && d.source == bar_source::ebb_days;
        } else {
            s.chosen = compass.chosen;
            s.bearing = compass.bearing, s.elevation = compass.elevation;
            s.in_sight = compass.in_sight;
        }
        out.push_back(s);
    }
    return out;
}

std::string gauge_plate_words(const cockpit_dial& dial, int reading) {
    std::string words(dial.plate_format());
    const auto put = [&](std::string_view mark, int number) {
        for (auto at = words.find(mark); at != std::string::npos; at = words.find(mark, at))
            words.replace(at, mark.size(), std::to_string(number));
    };
    put("{full}", dial.full);
    put("{}", std::clamp(reading, 0, dial.full));
    return words;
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
