#include "games/common/flight/radar.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <utility>

namespace starspeed::games::flight {

namespace {
using i16 = std::int16_t;
using i32 = std::int32_t;
// The radar is looked at from above, tipped by this much.
constexpr std::uint16_t tilt = 0x1000;

i32 doubled_product(i16 a, i16 b) {
    return static_cast<i32>(static_cast<std::uint32_t>(i32{a} * b) << 1);
}
// The integer square root of a non-negative 32-bit value, rounded down.
int isqrt(i32 v) {
    if (v <= 0)
        return 0;
    auto root = static_cast<int>(std::sqrt(static_cast<double>(v)));
    while (static_cast<std::int64_t>(root) * root > v)
        --root;
    while (static_cast<std::int64_t>(root + 1) * (root + 1) <= v)
        ++root;
    return root;
}

// The estimate of the distance that `flight_math::distance` makes (the longer leg, a quarter of
// the shorter and a share of what the legs are alike in), in 64 bits, for offsets that are long.
std::int64_t long_distance(std::int64_t x, std::int64_t y) {
    std::int64_t a = std::abs(x), b = std::abs(y);
    if (a < b)
        std::swap(a, b);
    std::int64_t d = a + (b >> 2);
    if (2 * b > a)
        d += (3 * (2 * b - a)) >> 4;
    return d - (d >> 6);
}
} // namespace

int radar::range() const {
    const int base = tables_.range[static_cast<std::size_t>(level_ - lowest_level)];
    return static_cast<int>(
        std::min<std::int64_t>(std::int64_t{base} * seen_percent() / 100, 0x7FFFFFFF));
}

void radar::ellipse(radar_canvas& out, int a, int b, int cx, int cy) const {
    // The midpoint ellipse, in two stretches (where the curve is flatter than 45 degrees, then
    // steeper), four pixels at a time, with the game's integer steps.
    const auto four = [&](int x, int y) {
        out.plot(cx + x, cy + y, tables_.colours.rings);
        if (x != 0)
            out.plot(cx - x, cy + y, tables_.colours.rings);
        if (y != 0)
            out.plot(cx + x, cy - y, tables_.colours.rings);
        if (x != 0 && y != 0)
            out.plot(cx - x, cy - y, tables_.colours.rings);
    };
    const i32 a2 = a * a, b2 = b * b;
    const i32 root = isqrt(a2 + b2);
    {
        const int limit = static_cast<i16>(root ? a2 / root : 0);
        i32 d = a2 + 2 * (b2 - b * a2);
        int x = 0, y = b;
        while (x <= limit) {
            four(x, y);
            if (d < 0) {
                d += x * 4 * b2 + 6 * b2;
                ++x;
            } else {
                d += x * 4 * b2 - y * 4 * a2 + 6 * b2 + 4 * a2;
                ++x;
                --y;
            }
        }
    }
    {
        const int limit = static_cast<i16>(root ? b2 / root : 0);
        i32 d = b2 + 2 * (a2 - a * b2);
        int x = a, y = 0;
        while (y <= limit) {
            four(x, y);
            if (d < 0) {
                d += y * 4 * a2 + 6 * a2;
                ++y;
            } else {
                d += y * 4 * a2 - x * 4 * b2 + 6 * a2 + 4 * b2;
                ++y;
                --x;
            }
        }
    }
}

void radar::draw_rings(radar_canvas& out) const {
    // (The middle of the field: the game halves the last column and row.)
    const int cx = (field_w_ - 1) >> 1, cy = (field_h_ - 1) >> 1;
    if (level_ == 8) {
        ellipse(out, 0x28, 10, cx, cy + 4);
        ellipse(out, 0x10, 4, cx, cy + 1);
    } else if (level_ == 7) {
        ellipse(out, 0x2C, 0xB, cx, cy + 4);
        ellipse(out, 0x14, 5, cx, cy + 2);
        ellipse(out, 8, 2, cx, cy + 1);
    } else {
        ellipse(out, 0x30, 0xC, cx, cy + 4);
        ellipse(out, 0x18, 6, cx, cy + 2);
    }
    out.plot(cx, cy, tables_.colours.rings);
}

bool radar::sees(const contact_wide& c) const {
    // A thing past the range on any axis is out of sight, whatever its distance (a distance is
    // never shorter than its longest side), so only offsets that fit are narrowed.
    const std::int64_t reach_max = range();
    if (std::abs(c.dx) > reach_max || std::abs(c.dy) > reach_max || std::abs(c.dz) > reach_max ||
        std::abs(c.dx) > 0x7FFF || std::abs(c.dy) > 0x7FFF || std::abs(c.dz) > 0x7FFF)
        return false;
    // (The distance is estimated as the original's radar does, without a 16-bit limit, so that a
    // longer range keeps the same cut.)
    return long_distance(c.dx, long_distance(c.dy, c.dz)) <= reach_max;
}

bool radar::sees_at_longest(const contact_wide& c) const {
    radar longest = *this;
    longest.level_ = highest_level;
    return longest.sees(c);
}

void radar::draw_contact_wide(radar_canvas& out, const flight_math& math, const matrix& camera,
                              const contact_wide& far_c) const {
    contact_wide c = far_c;
    if (c.clamp) {
        // A thing that is out of the range is put at its edge on the line from the middle: the
        // offsets are cut in the ratio of the range (as the marks estimate a distance) to the
        // distance, and a little under it so that the rounding keeps it in. (A mark for the screen
        // only, so the cut is not an exact one.)
        const std::int64_t most = range();
        const std::int64_t away = long_distance(c.dx, long_distance(c.dy, c.dz));
        const std::int64_t rim = most - most / 64;
        if (away > rim && away > 0) {
            const auto cut = [&](std::int64_t v) {
                const auto cut_to = static_cast<std::int64_t>(
                    static_cast<double>(v) * static_cast<double>(rim) / static_cast<double>(away));
                // (An offset of a mark is 16 bits: at a long range the rim is past what they hold,
                // and the estimate of the distance reads short by a sixty-fourth.)
                return std::clamp<std::int64_t>(cut_to, -0x7FFE, 0x7FFE);
            };
            c.dx = cut(c.dx), c.dy = cut(c.dy), c.dz = cut(c.dz);
        }
    }
    if (!sees(c))
        return;
    place(out, math, camera,
          {static_cast<i16>(c.dx), static_cast<i16>(c.dy), static_cast<i16>(c.dz), c.category,
           c.chosen, c.colour, c.dot, c.box_colour});
}

void radar::draw_contact(radar_canvas& out, const flight_math& math, const matrix& camera,
                         const contact& c) const {
    const int level_index = level_ - lowest_level;
    const auto flat = static_cast<i16>(flight_math::distance(c.dz, c.dy));
    const auto reach = static_cast<i16>(flight_math::distance(c.dx, flat));
    if (tables_.range[static_cast<std::size_t>(level_index)] < reach)
        return;
    place(out, math, camera, c);
}

void radar::place(radar_canvas& out, const flight_math& math, const matrix& camera,
                  const contact& c) const {
    // The position through the camera, then tipped about the sideways axis.
    const i16 v[3] = {c.dx, c.dz, c.dy};
    // (The products are summed in 64 bits. The original's radar sums them in 32, which wraps for
    // a thing turned to a place past 32767 along an axis; that cannot happen at the usual reach,
    // where the wrap is kept as it was, but at a longer one it moved a mark to the far side.)
    std::int64_t p[3];
    for (int k = 0; k < 3; ++k) {
        std::int64_t sum = 0;
        for (int r = 0; r < 3; ++r)
            sum += 2 * std::int64_t{v[r]} * camera[static_cast<std::size_t>(3 * r + k)];
        p[k] = sum;
    }
    const auto hi = [](i32 v32) { return static_cast<i16>(static_cast<std::uint32_t>(v32) >> 16); };
    // (The place on an axis as a 16-bit number: as the original has it at the usual reach, and
    // where the ship's fittings lengthen the radar, that much nearer the middle.)
    const auto along = [this, &hi](std::int64_t sum) {
        if (seen_percent() == 100)
            return hi(static_cast<i32>(static_cast<std::uint32_t>(sum)));
        return static_cast<i16>((sum >> 16) * 100 / seen_percent());
    };
    const i16 across = along(p[0]), up = along(p[1]), depth = along(p[2]);
    const i32 rise = doubled_product(depth, math.sin(tilt));
    const i16 elevation = hi(rise);
    const i16 tipped =
        hi(static_cast<i32>(static_cast<std::uint32_t>(rise) +
                            static_cast<std::uint32_t>(doubled_product(up, math.cos(tilt)))));
    const int x = (across >> level_) + ((field_w_ - 1) >> 1);
    const int middle = (field_h_ - 1) >> 1;
    // A mark's height on the field: the position along the slant, less a quarter (the field is
    // squashed).
    const auto lower = [&](i16 v32hi) {
        const int shifted = (-v32hi) >> (((0 < v32hi) + level_) & 0x1F);
        return static_cast<int>(static_cast<i16>(shifted - ((shifted >> 2) - middle)));
    };
    int colour = (-tipped) >> (((0 < tipped) + level_) & 0x1F) < 1 ? tables_.colours.far_mark
                                                                   : tables_.colours.near_mark;
    const int y1 = lower(tipped), y2 = lower(elevation);
    if (c.dot) {
        // (A body is a dot of two by two, in its own colour, with no line below it.)
        const int own = c.colour >= 0 ? c.colour : tables_.colours.ship;
        for (int dy = 0; dy < 2; ++dy)
            for (int dx = 0; dx < 2; ++dx)
                out.plot(x + dx, y1 + dy, own);
        return;
    }
    bool mark = true;
    if (c.category == 1) {
        colour = tables_.colours.friendly;
    } else {
        out.line(x, y1, x, y2, colour);
        if (c.category == 2) {
            colour = tables_.colours.missile;
        } else if (c.category >= 3 && c.category <= 6) {
            // (A thing of its own colour has the blip of its kind in it.)
            const int blip = c.colour >= 0 ? c.colour : tables_.colours.ship;
            if (c.category == 6)
                out.plot(x + 1, y1 - 1, blip);
            if (c.category >= 5)
                out.plot(x, y1 - 1, blip);
            if (c.category >= 4)
                out.plot(x + 1, y1, blip);
            colour = blip;
        } else {
            mark = false; // nothing else is marked (but the box below)
        }
    }
    if (mark)
        out.plot(x, y1, colour);
    if (c.chosen) {
        const auto cat = static_cast<std::size_t>(c.category);
        const int left = x - 2, right = tables_.box_width[cat % 7] + x + 2;
        const int bottom = y1 + 2, top = (y1 - tables_.box_height[cat % 7]) - 2;
        const int box = c.box_colour >= 0 ? c.box_colour : tables_.colours.ship;
        out.line(left, top, right, top, box);
        out.line(right, top, right, bottom, box);
        out.line(right, bottom, left, bottom, box);
        out.line(left, bottom, left, top, box);
    }
}

} // namespace starspeed::games::flight
