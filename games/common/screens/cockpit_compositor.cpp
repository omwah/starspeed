#include "games/common/screens/cockpit_compositor.h"

#include "games/common/screens/bay_doors.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <span>

namespace starspeed::games::screens {

cockpit_compositor::cockpit_compositor(const cockpit_layout& layout, bool cockpit)
    : layout_(layout), height_(cockpit ? layout.space.height : layout.plain.view_h),
      picture_(static_cast<std::size_t>(std::max(layout_.space.width, 0)) *
               static_cast<std::size_t>(std::max(height_, 0))) {}

void show_own_colours(render::renderer& r, const cockpit_layout& layout) {
    for (const auto& own : layout.own) {
        const content::rgb colour{own.rgb[0], own.rgb[1], own.rgb[2]};
        r.set_palette(own.entry, std::span<const content::rgb>(&colour, 1));
    }
}

// A piece of `from` put in at (x, y), colour 0 clear, nothing below `max_y`.
void cockpit_compositor::put(const content::image& from, int cut_x, int cut_y, int w, int h, int x,
                             int y, int max_y) {
    // (Only what is in `from` is cut, and only what falls in the picture is put.)
    for (int j = 0; j < h; ++j) {
        if (y + j < 0 || y + j > max_y || y + j >= height_ || cut_y + j < 0 ||
            cut_y + j >= from.height)
            continue;
        for (int i = 0; i < w; ++i) {
            if (x + i < 0 || x + i >= width() || cut_x + i < 0 || cut_x + i >= from.width)
                continue;
            const auto index =
                static_cast<std::size_t>(cut_y + j) * static_cast<std::size_t>(from.width) +
                static_cast<std::size_t>(cut_x + i);
            if (index >= from.pixels.size())
                continue;
            const auto c = from.pixels[index];
            if (c != 0)
                at(x + i, y + j) = c;
        }
    }
}

// Each pixel of the rectangle that is `from` becomes `to` (only what falls in the picture).
void cockpit_compositor::swap(int x, int y, int w, int h, std::uint8_t from, std::uint8_t to) {
    for (int j = std::max(0, -y); j < h && y + j < height_; ++j)
        for (int i = std::max(0, -x); i < w && x + i < width(); ++i) {
            auto& pixel = at(x + i, y + j);
            if (pixel == from)
                pixel = to;
        }
}

// The rectangle all one colour (only what falls in the picture).
void cockpit_compositor::fill(int x, int y, int w, int h, std::uint8_t colour) {
    const int left = std::max(x, 0), right = std::min(x + w, width());
    if (left >= right)
        return;
    for (int j = std::max(0, -y); j < h && y + j < height_; ++j)
        std::fill_n(picture_.begin() + static_cast<std::ptrdiff_t>(y + j) * width() + left,
                    right - left, colour);
}

void cockpit_compositor::compose_panel(std::span<const std::uint8_t> panel,
                                       const content::image& cockpit,
                                       const panel_readings& readings, const light_colours& lights,
                                       cockpit_view* full) {
    const auto& l = layout_;
    // (Of a cockpit in full colour alone the bytes hold only what is live.)
    const bool alone = full && full->alone();
    // (A panel of another size than the picture is copied only as far as the picture goes.)
    std::copy_n(panel.begin(), std::min(panel.size(), picture_.size()), picture_.begin());
    // The picture has the gauge parts in the place of the view: the view is cleared.
    fill(l.window.x, l.window.y, l.window.w, l.window.h, 0);
    if (alone) {
        // The dark rows of the meter, and a cell for each missile there is room for.
        if (l.meter_shown) {
            const int span = readings.gun_delay > 0 ? readings.gun_delay : l.meter_full;
            const long long wait = std::max(readings.gun_wait, 0);
            const long long rows =
                l.meter_full <= 0 ? (wait + 0x1F) >> 5 : (wait * l.meter.h + span - 1) / span;
            fill(l.meter.x, l.meter.y, l.meter.w,
                 static_cast<int>(std::min<long long>(rows, l.meter.h)), lights[0]);
        }
        for (int i = 0; l.crosses_shown && i < 2 * l.missiles_per_row; ++i)
            fill(l.crosses.x + l.crosses.w - 4 * (i % l.missiles_per_row + 1),
                 l.crosses.y + (i < l.missiles_per_row ? 6 : 0), 3, 4,
                 i < readings.missiles ? lights[2] : lights[0]);
    }
    // The gun's meter: the block goes bright, then dark from the top by what is still to wait.
    // (A meter, crosses or fuel gauge the layout leaves out leaves the picture as it is there.)
    if (!alone && l.meter_shown && l.meter_full > 0) {
        // (In proportion: all of it is dark at the shot's delay, or at the layout's wait where the
        // game does not say; any wait darkens a row, and more than there is darkens all of them.
        // The rows still lit keep the picture, its dark-light colour turned bright; the dark ones
        // are all of that colour.)
        const int span = readings.gun_delay > 0 ? readings.gun_delay : l.meter_full;
        const int wait = std::clamp(readings.gun_wait, 0, span);
        const int dark_rows =
            static_cast<int>((static_cast<long long>(wait) * l.meter.h + span - 1) / span);
        for (int y = 0; y < l.meter.h; ++y)
            for (int x = 0; x < l.meter.w; ++x) {
                if (!holds(l.meter.x + x, l.meter.y + y))
                    continue;
                auto& pixel = at(l.meter.x + x, l.meter.y + y);
                if (y < dark_rows)
                    pixel = lights[0];
                else if (pixel == lights[0])
                    pixel = lights[2];
            }
    } else if (!alone && l.meter_shown) {
        const int dark_rows = static_cast<int>(std::min<long long>(
            (static_cast<long long>(readings.gun_wait) + 0x1F) >> 5, l.meter.h));
        for (int y = 0; y < l.meter.h; ++y)
            for (int x = 0; x < l.meter.w; ++x) {
                if (!holds(l.meter.x + x, l.meter.y + y))
                    continue;
                auto& pixel = at(l.meter.x + x, l.meter.y + y);
                if (pixel == lights[0])
                    pixel = lights[2];
                if (y < dark_rows && pixel == lights[2])
                    pixel = lights[0];
            }
    }
    // The crosses: all dark, then lit by the missiles left in the store (four units to a missile,
    // five to a row, the rows four high and six apart; nothing lit outside the picture).
    const auto lit = lights[2], dark = lights[0];
    const int crosses_end = l.crosses.x + l.crosses.w;
    const bool crosses = l.crosses_shown && !alone;
    if (crosses)
        swap(l.crosses.x, l.crosses.y, l.crosses.w, l.crosses.h, lit, dark);
    if (const int carried = readings.missiles; crosses && carried > 0) {
        // (A row is as wide as its missiles, which the box of the crosses may exceed.)
        const int row = 4 * l.missiles_per_row;
        int w = std::min(carried, 2 * l.missiles_per_row) * 4;
        if (carried > l.missiles_per_row) {
            w -= row;
            swap(crosses_end - w, l.crosses.y, w, 4, dark, lit);
            w = row;
        }
        swap(crosses_end - w, l.crosses.y + 6, w, 4, dark, lit);
    }
    // The speed: the slider is at the bottom when stopped and at the top at the best engines'
    // speed, where it stays for anything faster.
    const auto& s = l.slider;
    const int best = s.full > 0 ? s.full : speed_range;
    const auto down_at = [&](int speed) {
        return (best - std::clamp(speed, 0, best)) * s.travel / best;
    };
    // (A slider of the true speed stands at the size of the velocity, with a mark across it at the
    // part along the nose.)
    const auto* const motion =
        s.true_speed.shown && readings.true_speed ? &*readings.true_speed : nullptr;
    const int down = down_at(motion ? motion->speed : readings.speed);
    if (alone) {
        full->lay_own_piece({s.cut_x, s.cut_y, s.w, s.h}, s.x, down + s.top,
                            {0, 0, width(), s.max_y + 1});
    } else {
        fill(s.x, s.top, s.w, s.h, 0);
        put(cockpit, s.cut_x, s.cut_y, s.w, s.h, s.x, down + s.top, s.max_y);
    }
    if (motion) {
        const auto& mark = s.true_speed;
        const int x = s.x - mark.overhang, across = s.w + 2 * mark.overhang;
        const int y = s.top + down_at(motion->ahead);
        fill(x, y - 1, across, 1, mark.edge);
        fill(x, y, across, 2, mark.colour);
        fill(x, y + 2, across, 1, mark.edge);
    }
    // The throttle's tick: a pointer beside the column, centred as the mark across it is, so that
    // the two are level when the speed along the nose is the one asked for.
    if (s.throttle_tick.shown && readings.throttle) {
        const auto& tick = s.throttle_tick;
        const int half = tick.length / 2;
        const int left = s.x - tick.gap - tick.length;
        const int first = s.top + down_at(readings.throttle->at) - (half - 1);
        const auto wide = [&](int row) {
            return tick.length - 2 * (row < half ? half - 1 - row : row - half);
        };
        // (The rim first, all round, then the triangle: solid, or its outline alone.)
        for (int row = 0; row < tick.length; ++row)
            fill(left - 1, first + row - 1, wide(row) + 2, 3, tick.edge);
        for (int row = 0; row < tick.length; ++row) {
            const int n = wide(row);
            fill(left, first + row, n, 1, tick.colour);
            if (readings.throttle->thrust && row > 0 && row < tick.length - 1 && n > 3)
                fill(left + 1, first + row, n - 3, 1, tick.edge);
        }
    }
    // The fuel: the gauge sinks as the tank empties; a line runs down the side of it.
    if (const auto& f = l.fuel; l.fuel_shown) {
        const int fuel = std::clamp(readings.fuel, 0, full_tank);
        if (!alone)
            fill(f.x, s.top, f.w, f.h, 0);
        for (int y = s.top; y <= f.max_y; ++y)
            if (holds(f.line_x, y))
                at(f.line_x, y) = f.line_colour;
        const int y = (full_tank - fuel) * f.travel / full_tank + s.top;
        if (alone)
            full->lay_own_piece({f.cut_x, s.cut_y, f.cut_w, f.h}, f.x, y,
                                {0, 0, width(), f.max_y + 1});
        else
            put(cockpit, f.cut_x, s.cut_y, f.cut_w, f.h, f.x, y, f.max_y);
    }
    if (alone)
        return;
    // The line the target's hull bar goes on, and the message bar under the view, are clear.
    fill(l.hull_bar.clear_from, l.hull_bar.y, l.hull_bar.clear_to - l.hull_bar.clear_from + 1, 1,
         0);
    fill(l.message.clear.x, l.message.clear.y, l.message.clear.w, l.message.clear.h, 0);
}

void cockpit_compositor::clear() {
    std::fill(picture_.begin(), picture_.end(), std::uint8_t{0});
}

void cockpit_compositor::paint_light(std::span<std::uint8_t> panel, int x, int y, int w, int h,
                                     std::uint8_t from, std::uint8_t to) const {
    const int across = layout_.space.width, down = layout_.space.height;
    for (int py = std::max(y, 0); py < y + h && py < down; ++py)
        for (int px = std::max(x, 0); px < x + w && px < across; ++px) {
            const auto index = static_cast<std::size_t>(py) * static_cast<std::size_t>(across) +
                               static_cast<std::size_t>(px);
            if (index >= panel.size()) // (a panel smaller than the layout's space)
                return;
            auto& pixel = panel[index];
            if (pixel == from)
                pixel = to;
        }
}

void cockpit_compositor::fill_light(std::span<std::uint8_t> panel, int x, int y, int w, int h,
                                    std::uint8_t colour) const {
    const int across = layout_.space.width, down = layout_.space.height;
    for (int py = std::max(y, 0); py < y + h && py < down; ++py)
        for (int px = std::max(x, 0); px < x + w && px < across; ++px) {
            const auto index = static_cast<std::size_t>(py) * static_cast<std::size_t>(across) +
                               static_cast<std::size_t>(px);
            if (index >= panel.size()) // (a panel smaller than the layout's space)
                return;
            panel[index] = colour;
        }
}

void cockpit_compositor::draw_bars(std::span<const int> readings, std::span<const int> overs) {
    for (int i = 0; i < layout_.bar_count && i < static_cast<int>(cockpit_bar::most); ++i) {
        const auto& bar = layout_.bars[static_cast<std::size_t>(i)];
        const auto& a = bar.area;
        fill(a.x, a.y, a.w, a.h, bar.frame.value_or(bar.back));
        const int border = bar.frame ? 1 : 0;
        const int inner_w = a.w - 2 * border, inner_h = a.h - 2 * border;
        if (bar.frame)
            fill(a.x + border, a.y + border, inner_w, inner_h, bar.back);
        const int value = static_cast<std::size_t>(i) < readings.size()
                              ? readings[static_cast<std::size_t>(i)]
                              : 0;
        const int length = bar.upright ? inner_h : inner_w;
        // (A bar that reads anything shows at least one unit; one that reads its full count, all.)
        const auto lay = [&](int reading, int full, std::uint8_t colour) {
            if (reading <= 0 || full <= 0)
                return;
            const int lit = reading >= full
                                ? length
                                : std::max(1, static_cast<int>(static_cast<long long>(length) *
                                                               reading / full));
            if (lit <= 0)
                return;
            if (bar.upright)
                fill(a.x + border, a.y + border + inner_h - lit, inner_w, lit, colour);
            else
                fill(a.x + border, a.y + border, lit, inner_h, colour);
        };
        lay(value, bar.full, bar.colour);
        if (static_cast<std::size_t>(i) < overs.size())
            lay(overs[static_cast<std::size_t>(i)], bar.over_full, bar.over_colour);
    }
}

void cockpit_compositor::draw_indicators(std::span<const int> readings) {
    for (int i = 0; i < layout_.indicator_count && i < static_cast<int>(cockpit_indicator::most);
         ++i) {
        const auto k = static_cast<std::size_t>(i);
        const auto& lamp = layout_.indicators[k];
        const bool lit = k < readings.size() && readings[k] != 0;
        fill(lamp.area.x, lamp.area.y, lamp.area.w, lamp.area.h, lit ? lamp.on : lamp.off);
    }
}

namespace {
/// `a` divided by `b` (more than 0), rounded down also below zero.
int floor_divide(int a, int b) {
    return a / b - ((a % b != 0) && (a < 0));
}
} // namespace

void cockpit_compositor::draw_dials(std::span<const std::shared_ptr<const content::image>> sheets,
                                    std::span<const dial_state> states, cockpit_view* full) {
    for (int i = 0; i < layout_.dial_count && i < static_cast<int>(cockpit_dial::most); ++i) {
        const auto k = static_cast<std::size_t>(i);
        if (k >= sheets.size() || k >= states.size() || !sheets[k])
            continue;
        const auto& d = layout_.dials[k];
        const auto& sheet = *sheets[k];
        const auto& s = states[k];
        const auto lay = [&](int cut_x, int cut_y, int w, int h, const cockpit_point& at) {
            if (sheet.format != content::pixel_format::rgba8) {
                put(sheet, cut_x, cut_y, w, h, at.x, at.y, height_ - 1);
                return;
            }
            // (A frame that is not wholly in the sheet is not there to be drawn.)
            if (full && cut_x >= 0 && cut_y >= 0 && cut_x + w <= sheet.width &&
                cut_y + h <= sheet.height)
                full->lay_piece({.from = sheets[k],
                                 .cut = {cut_x, cut_y, w, h},
                                 .at = {at.x, at.y, w, h},
                                 .over = true});
        };
        const auto frame = [&](const cockpit_point& cut, int step_x = 0, int step_y = 0) {
            lay(cut.x + step_x, cut.y + step_y, d.frame_w, d.frame_h, d.at);
        };
        const auto needle = [&](int number) {
            const int n = std::clamp(number, 0, d.needles - 1);
            frame(d.needle_cut, (n % d.needle_columns) * d.frame_w,
                  (n / d.needle_columns) * d.frame_h);
        };
        const auto plate = [&](bool lit) {
            if (d.plate.has && d.plate.laid)
                lay(lit ? d.plate.cut.x : d.plate.cut_dim.x,
                    lit ? d.plate.cut.y : d.plate.cut_dim.y, d.plate.w, d.plate.h, d.plate.at);
        };
        if (d.what == cockpit_dial::kind::plate) {
            plate(s.fitted);
            continue;
        }
        if (d.what == cockpit_dial::kind::gauge) {
            // (A gauge of a part that is not fitted and working shows its seat and a dark plate.)
            if (!s.fitted) {
                frame(d.socket.value_or(d.face));
                plate(false);
                continue;
            }
            frame(d.face);
            needle(gauge_needle_frame(s.reading, d.full, d.needles));
            if (s.in_sight && d.pip)
                frame(*d.pip);
            plate(true);
            continue;
        }
        if (!s.fitted) {
            frame(d.socket.value_or(d.face_dim.value_or(d.face)));
            plate(false);
        } else if (!s.chosen) {
            frame(d.face_dim.value_or(d.face));
            frame(d.stowed.value_or(d.face_dim.value_or(d.face)));
            plate(false);
        } else {
            frame(d.face);
            if (d.elevations > 0) {
                const int half = d.elevations / 2;
                const int place = half + std::clamp(floor_divide(s.elevation + d.elevation_step / 2,
                                                                 d.elevation_step),
                                                    -half, half);
                frame(d.elevation_cut, place * d.frame_w);
            }
            const int unit = std::max(1, 65536 / d.needles);
            needle(((s.bearing & 0xFFFF) + unit / 2) / unit % d.needles);
            if (s.in_sight && d.pip)
                frame(*d.pip);
            plate(true);
        }
    }
}

void cockpit_compositor::streaking_stars(const flight::starfield& stars, int left, int top,
                                         int width, int height, int percent) {
    // (The middle of the view is one column and row short of the window's.)
    const int mx = (width - 1) / 2, my = (height - 1) / 2;
    const auto plot = [&](int x, int y, int colour) {
        if (x >= 0 && x < width && y >= 0 && y < height)
            at(left + x, top + y) = static_cast<std::uint8_t>(colour);
    };
    // (Each star is as far from the middle as many times as the layout says: the field is small.)
    const int spread = layout_.star_spread;
    for (int i = 0; i < stars.size(); ++i) {
        const auto s = stars.at(i);
        auto l = stars.streak_of(i);
        if (percent < 100) {
            // (Only the end of the push that is drawn: the line is shortened from its start.)
            const int share = std::max(percent, 0);
            l.x0 = l.x1 - (l.x1 - l.x0) * share / 100;
            l.y0 = l.y1 - (l.y1 - l.y0) * share / 100;
        }
        if (l.x0 == l.x1 && l.y0 == l.y1) {
            plot(mx + s.x * spread, my + s.y * spread, s.colour);
            continue;
        }
        // A star pushed out leaves a line (from where the push began to where it ended).
        int x0 = mx + l.x0 * spread, y0 = my + l.y0 * spread;
        const int x1 = mx + l.x1 * spread, y1 = my + l.y1 * spread;
        const int dx = std::abs(x1 - x0), dy = -std::abs(y1 - y0), sx = x0 < x1 ? 1 : -1,
                  sy = y0 < y1 ? 1 : -1;
        int err = dx + dy;
        for (int guard = 0; guard < 400 * spread; ++guard) {
            plot(x0, y0, s.colour);
            if (x0 == x1 && y0 == y1)
                break;
            const int e2 = 2 * err;
            if (e2 >= dy)
                err += dy, x0 += sx;
            if (e2 <= dx)
                err += dx, y0 += sy;
        }
    }
}

namespace {
/// Calls `plot(x, y)` along the line from (x0, y0) to (x1, y1), both ends included.
template <class Plot> void walk_line(int x0, int y0, int x1, int y1, Plot&& plot) {
    const int dx = std::abs(x1 - x0), dy = -std::abs(y1 - y0), sx = x0 < x1 ? 1 : -1,
              sy = y0 < y1 ? 1 : -1;
    int err = dx + dy;
    for (int guard = 0; guard < 4000; ++guard) {
        plot(x0, y0);
        if (x0 == x1 && y0 == y1)
            break;
        const int e2 = 2 * err;
        if (e2 >= dy)
            err += dy, x0 += sx;
        if (e2 <= dx)
            err += dx, y0 += sy;
    }
}
} // namespace

void cockpit_compositor::sky_stars(std::span<const flight::sky::mark> marks,
                                   std::span<const std::uint8_t> colours, int left, int top,
                                   int width, int height, int drawn_out, int from_x, int from_y) {
    if (colours.empty())
        return;
    const int mx = (width - 1) / 2, my = (height - 1) / 2;
    const auto entry = [&](int level) {
        return colours[static_cast<std::size_t>(
            std::clamp(level, 0, static_cast<int>(colours.size()) - 1))];
    };
    const bool strokes = world_on();
    for (const auto& m : marks) {
        const auto plot = [&](int x, int y, std::uint8_t colour) {
            if (x >= 0 && x < width && y >= 0 && y < height)
                at(left + x, top + y) = colour;
        };
        const int x1 = mx + m.x, y1 = my + m.y;
        // (A star beyond the picture by more than a plus's arm, and not drawn in, is not seen.)
        if (drawn_out <= 0 && (x1 < -1 || x1 > width || y1 < -1 || y1 > height))
            continue;
        const auto colour = entry(m.level);
        if (drawn_out > 0) {
            // (A star that has its line's start from the sky has it already: the share is in it.)
            const int x0 = m.tail ? mx + m.tx : mx + m.x - (m.x - from_x) * drawn_out / 10000,
                      y0 = m.tail ? my + m.ty : my + m.y - (m.y - from_y) * drawn_out / 10000;
            walk_line(x0, y0, x1, y1, [&](int x, int y) { plot(x, y, colour); });
        }
        plot(x1, y1, colour);
        if (m.plus) {
            const auto arm = entry(m.level - 1);
            plot(x1 - 1, y1, arm), plot(x1 + 1, y1, arm), plot(x1, y1 - 1, arm),
                plot(x1, y1 + 1, arm);
        }
        if (!strokes)
            continue;
        // The same as strokes, at the star's finer place: its offset past (x, y) moves all of it,
        // its line's start too (taken the same share of the way, from the finer place).
        const std::int64_t fx = fine_offset(m.fx), fy = fine_offset(m.fy);
        const std::int64_t ex = std::int64_t{left + x1} * 256 + 128 + fx,
                           ey = std::int64_t{top + y1} * 256 + 128 + fy;
        if (drawn_out > 0) {
            std::int64_t sx = 0, sy = 0;
            if (m.tail) {
                sx = ex + std::int64_t{m.tx - m.x} * 256;
                sy = ey + std::int64_t{m.ty - m.y} * 256;
            } else {
                const std::int64_t rx = std::int64_t{m.x - from_x} * 256 + fx,
                                   ry = std::int64_t{m.y - from_y} * 256 + fy;
                sx = ex - rx * drawn_out / 10000;
                sy = ey - ry * drawn_out / 10000;
            }
            stroke(sx, sy, ex, ey, colour);
        } else {
            stroke(ex, ey, ex, ey, colour);
        }
        if (m.plus) {
            const auto arm = entry(m.level - 1);
            stroke(ex - 256, ey, ex - 256, ey, arm);
            stroke(ex + 256, ey, ex + 256, ey, arm);
            stroke(ex, ey - 256, ex, ey - 256, arm);
            stroke(ex, ey + 256, ex, ey + 256, arm);
        }
    }
}

void cockpit_compositor::dust_specks(std::span<const flight::dust::speck> specks,
                                     std::span<const std::uint8_t> colours, int left, int top,
                                     int width, int height) {
    if (colours.empty())
        return;
    const int mx = (width - 1) / 2, my = (height - 1) / 2;
    const bool strokes = world_on();
    for (const auto& s : specks) {
        const auto colour = colours[static_cast<std::size_t>(
            std::clamp(s.level, 0, static_cast<int>(colours.size()) - 1))];
        const auto plot = [&](int x, int y) {
            if (x >= 0 && x < width && y >= 0 && y < height)
                at(left + x, top + y) = colour;
        };
        if (s.tx == s.x && s.ty == s.y)
            plot(mx + s.x, my + s.y);
        else
            walk_line(mx + s.tx, my + s.ty, mx + s.x, my + s.y, plot);
        if (!strokes)
            continue;
        // (At the speck's finer place, its trail moved with it.)
        const std::int64_t fx = fine_offset(s.fx), fy = fine_offset(s.fy);
        const auto place = [](int origin, int middle, int n, std::int64_t offset) {
            return std::int64_t{origin + middle + n} * 256 + 128 + offset;
        };
        stroke(place(left, mx, s.tx, fx), place(top, my, s.ty, fy), place(left, mx, s.x, fx),
               place(top, my, s.y, fy), colour);
    }
}

void cockpit_compositor::points(const flight::starfield& stars, int view_h) {
    const int w = width();
    const int spread = layout_.star_spread;
    for (int i = 0; i < stars.size(); ++i) {
        const auto s = stars.at(i);
        const int x = (w - 1) / 2 + s.x * spread, y = (view_h - 1) / 2 + s.y * spread;
        if (x >= 0 && x < w && y >= 0 && y < view_h)
            at(x, y) = static_cast<std::uint8_t>(s.colour);
    }
}

void cockpit_compositor::start_missile_panel(std::span<const std::uint8_t> panel, bool turret,
                                             const cockpit_layout::missile_place* place,
                                             bool alone) {
    const auto& m = place ? *place : layout_.missile;
    const int view_h = turret ? height() : m.view_h;
    if (turret)
        clear();
    else
        std::copy_n(panel.begin(), std::min(panel.size(), picture_.size()), picture_.begin());
    fill(0, 0, width(), view_h, 0);
    // The radar's field is clear for the marks (a panel that shows none keeps its picture).
    if (m.show_radar && !alone)
        fill(m.radar_x, m.radar_y, m.radar_w > 0 ? m.radar_w : radar_drawing_w(layout_),
             m.radar_h > 0 ? m.radar_h : radar_drawing_h(layout_), 0);
}

void cockpit_compositor::missile_gauges(const content::image& picture,
                                        std::span<const dark_place> dark,
                                        const craft_readings& craft,
                                        const cockpit_layout::missile_place* place,
                                        cockpit_view* full) {
    const auto& m = place ? *place : layout_.missile;
    if (full && full->alone()) {
        if (m.show_bars)
            for (const auto& bar : dark)
                if (bar.w > 0 && bar.h > 0)
                    full->shade({bar.x, bar.y, bar.w, bar.h});
        const auto rise = [&](bool shown, const cockpit_cut& piece, int by) {
            if (shown)
                full->lay_own_piece({piece.cut_x, piece.cut_y, m.piece_w, m.piece_h}, piece.x,
                                    m.piece_base - by, {0, 0, width(), m.gauges_max_y + 1});
        };
        rise(m.show_hull, m.hull, craft.hull_rise);
        rise(m.show_speed, m.speed, craft.speed_rise);
        rise(m.show_charge, m.charge, craft.charge_rise);
        return;
    }
    const int down = height();
    for (const auto& bar : m.show_bars ? dark : std::span<const dark_place>{})
        for (const auto& colours : m.dark_bar)
            for (int j = std::max(0, -bar.y); j < bar.h && bar.y + j < down; ++j)
                for (int i = std::max(0, -bar.x); i < bar.w && bar.x + i < width(); ++i) {
                    auto& pixel = at(bar.x + i, bar.y + j);
                    if (pixel == colours.from)
                        pixel = colours.to;
                }
    // The three instruments at the right: the craft's hull, speed and charge.
    fill(m.gauges.x, m.gauges.y, m.gauges.w, m.gauges.h, 0);
    fill(m.filler.x, m.filler.y, m.filler.w, m.filler.h, m.filler_colour);
    if (m.show_hull)
        put(picture, m.hull.cut_x, m.hull.cut_y, m.piece_w, m.piece_h, m.hull.x,
            m.piece_base - craft.hull_rise, m.gauges_max_y);
    if (m.show_speed)
        put(picture, m.speed.cut_x, m.speed.cut_y, m.piece_w, m.piece_h, m.speed.x,
            m.piece_base - craft.speed_rise, m.gauges_max_y);
    if (m.show_charge)
        put(picture, m.charge.cut_x, m.charge.cut_y, m.piece_w, m.piece_h, m.charge.x,
            m.piece_base - craft.charge_rise, m.gauges_max_y);
}

void cockpit_compositor::doors(const content::image& doors, int tick) {
    draw_bay_doors(picture_, doors, tick, layout_);
}

void cockpit_compositor::begin_world(int left, int top, int width, int height) {
    brushes_.clear();
    // (The strokes are cut to the view; the open units are held to the picture.)
    const int x0 = std::clamp(left, 0, this->width()), y0 = std::clamp(top, 0, height_);
    const int x1 = std::clamp(left + width, x0, this->width());
    const int y1 = std::clamp(top + height, y0, height_);
    brushes_.units = {x0, y0, x1 - x0, y1 - y0};
    world_clip_ = {left, top, width, height};
    copy_world(before_);
    world_ = world_state::drawing;
}

void cockpit_compositor::end_world() {
    if (world_ != world_state::drawing)
        return;
    copy_world(after_);
    world_ = world_state::drawn;
}

void cockpit_compositor::copy_world(std::vector<std::uint8_t>& to) const {
    const auto& u = brushes_.units;
    const auto across = static_cast<std::size_t>(width());
    to.resize(static_cast<std::size_t>(u.w) * static_cast<std::size_t>(u.h));
    for (int y = 0; y < u.h; ++y)
        std::copy_n(picture_.begin() +
                        static_cast<std::ptrdiff_t>(static_cast<std::size_t>(u.y + y) * across +
                                                    static_cast<std::size_t>(u.x)),
                    u.w,
                    to.begin() + static_cast<std::ptrdiff_t>(static_cast<std::size_t>(y) *
                                                             static_cast<std::size_t>(u.w)));
}

std::int64_t cockpit_compositor::fine_offset(std::int32_t offset) {
    // (A finer place more than a few units from the whole one is not taken: where the whole
    // projection is held to its numbers, the two may be far apart, and the whole one is drawn.)
    return std::abs(offset) <= most_fine_offset ? offset : 0;
}

void cockpit_compositor::stroke(std::int64_t x0, std::int64_t y0, std::int64_t x1, std::int64_t y1,
                                std::uint8_t colour) {
    // (A stroke wholly outside the view, half a unit and more off it, would draw nothing: it is
    // not told. The streaks of stars off the picture are many where they are drawn out.)
    const auto& c = world_clip_;
    const auto off = [](std::int64_t lo, std::int64_t hi, int from, int to) {
        return hi + 128 <= std::int64_t{from} * 256 || lo - 128 >= std::int64_t{to} * 256;
    };
    if (off(std::min(x0, x1), std::max(x0, x1), c.x, c.x + c.w) ||
        off(std::min(y0, y1), std::max(y0, y1), c.y, c.y + c.h))
        return;
    const auto units = [](std::int64_t n) { return static_cast<float>(n) / 256.0f; };
    brushes_.strokes.add(world_clip_, {units(x0), units(y0), units(x1), units(y1), colour});
}

void cockpit_compositor::show(render::renderer& r, cockpit_view* under) {
    shown_.width = width();
    shown_.height = height();
    shown_.format = content::pixel_format::indexed8;
    shown_.pixels = picture_;
    if (under)
        under->lay_under(r, shown_);
    if (world_ != world_state::drawn) {
        world_ = world_state::none;
        r.draw_sprite({}, 0, 0, shown_);
        if (under)
            under->lay_over(r);
        return;
    }
    world_ = world_state::none;
    // A unit of the view that still holds what the brushes left is open to them, and shown as it
    // was before them: on the processor it takes what they left. (One whose brushes left 0 over
    // something else is shown as it is: 0 is clear in the picture shown.)
    auto& w = brushes_;
    const auto count = static_cast<std::size_t>(w.units.w) * static_cast<std::size_t>(w.units.h);
    const auto across = static_cast<std::size_t>(width());
    w.open.assign(count, 0);
    w.colours.assign(count, 0);
    for (int y = 0; y < w.units.h; ++y)
        for (int x = 0; x < w.units.w; ++x) {
            const auto u = static_cast<std::size_t>(y) * static_cast<std::size_t>(w.units.w) +
                           static_cast<std::size_t>(x);
            const auto i = static_cast<std::size_t>(w.units.y + y) * across +
                           static_cast<std::size_t>(w.units.x + x);
            const auto now = picture_[i], left = after_[u], was = before_[u];
            if (now != left || (left == 0 && was != 0))
                continue;
            w.open[u] = 1;
            w.colours[u] = left;
            shown_.pixels[i] = was;
        }
    r.draw_sprite({}, 0, 0, shown_);
    r.keep_world(w);
    w.clear();
    if (under)
        under->lay_over(r);
}

void cockpit_compositor::shake(render::renderer& r, const core::layout_space& space, int pixels) {
    const int w = space.width, h = space.height;
    const auto scratch = r.create_page();
    r.copy_rect({}, 0, 0, w, h, {scratch}, 0, 0);
    r.fill_rect({}, {0, render::color_op::replace}, {w - pixels, h - 1, pixels, 1});
    for (int y = 0; y < h; ++y) {
        r.copy_rect({scratch}, pixels, y, w - pixels, 1, {}, 0, y);
        if (y + 1 < h)
            r.copy_rect({scratch}, 0, y + 1, pixels, 1, {}, w - pixels, y);
    }
    r.destroy_page(scratch);
}

void cockpit_compositor::shake2d(render::renderer& r, const core::layout_space& space, int dx,
                                 int dy) {
    r.shift_screen(space.width, space.height, dx, dy);
}

// The pattern of a blow's shake, in quarters of the amplitude, read by the count of frames since
// the blow.
constexpr std::array<int, 4> shake_x_pattern{4, -3, -4, 3};
constexpr std::array<int, 6> shake_y_pattern{3, -4, 1, -3, 4, -1};

std::pair<int, int> cockpit_compositor::shake_offset(int step, int size, int sign_x, int sign_y) {
    const auto at = static_cast<std::size_t>(std::max(0, step));
    const auto x = shake_x_pattern[at % shake_x_pattern.size()];
    const auto y = shake_y_pattern[at % shake_y_pattern.size()];
    return {sign_x * size * x / 4, sign_y * size * y / 4};
}

} // namespace starspeed::games::screens
