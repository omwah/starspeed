#include "games/common/flight/starfield.h"

#include <algorithm>
#include <cstddef>

namespace starspeed::games::flight {

namespace {
using i16 = std::int16_t;

// A spot at random across `size` (at most the widest spread), centred, in 64ths of a pixel.
i16 random_spot(core::rng& rng, int size) {
    const i16 n = static_cast<i16>(std::min(size, starfield::most_spread));
    return static_cast<i16>((rng.below(n) - (n >> 1)) * 0x40);
}
bool outside(i16 v, int bound) {
    // The game's test: past the bound on either side.
    return bound < v || (static_cast<i16>(-v) != bound && v <= static_cast<i16>(-bound));
}
int pixels(i16 v) {
    const int magnitude = (v < 0 ? -v : v) >> 6;
    return v < 0 ? -magnitude : magnitude;
}
} // namespace

void starfield::scatter(core::rng& rng, const tables& t, int width, int height) {
    for (int i = 0; i < size_; ++i) {
        const auto k = static_cast<std::size_t>(i);
        x[k] = random_spot(rng, width);
        y[k] = random_spot(rng, height);
        depth[k] = rng.below(5);
        const int bright = depth[k] * 4 + rng.below(20);
        colour[k] = t.vga_ramp ? static_cast<std::int16_t>(bright + 0x24)
                               : t.colours[static_cast<std::size_t>((bright + 4) >> 3) % t.colours.size()];
    }
}

void starfield::step(const flight_math& math, core::rng& rng, const tables& t, const motion& m,
                     int window_width, int window_height) {
    const i16 push = t.speeds[static_cast<std::size_t>((m.speed + 9) / 10) % t.speeds.size()];
    const int field_width = std::min(m.field_width, most_field),
              field_height = std::min(m.field_height, most_field);
    const i16 across = static_cast<i16>(static_cast<i16>(field_width << 6) / 2);
    const i16 down = static_cast<i16>(static_cast<i16>(field_height << 6) / 2);
    const i16 sine = math.sin(static_cast<std::uint16_t>(m.roll));
    const i16 cosine = math.cos(static_cast<std::uint16_t>(m.roll));
    for (int i = 0; i < size_; ++i) {
        const auto k = static_cast<std::size_t>(i);
        if (m.odd_only && i % 2 == 0)
            continue;
        from_x[k] = to_x[k] = x[k];
        from_y[k] = to_y[k] = y[k];
        if (push != 0) {
            // Forward: out from the middle by a share that grows with the star's depth.
            const i16 share = static_cast<i16>(
                static_cast<i16>((push << (depth[k] & 0x1F)) * m.frame_ticks) / 12 + 1);
            x[k] = static_cast<i16>(x[k] + x[k] / share);
            y[k] = static_cast<i16>(y[k] + y[k] / share);
            if (outside(x[k], across) || outside(y[k], down)) {
                x[k] = random_spot(rng, (window_width + 1) >> 1);
                y[k] = random_spot(rng, (window_height + 1) >> 1);
                from_x[k] = x[k], from_y[k] = y[k]; // (the line starts at the new spot and is pushed from it)
                to_x[k] = static_cast<i16>(x[k] + x[k] / share);
                to_y[k] = static_cast<i16>(y[k] + y[k] / share);
            } else {
                to_x[k] = x[k], to_y[k] = y[k];
            }
        }
        y[k] = static_cast<i16>(y[k] + m.pitch);
        x[k] = static_cast<i16>(x[k] - m.yaw);
        if (m.roll != 0) {
            const i16 ry = y[k], rx = x[k];
            y[k] = static_cast<i16>(flight_math::mul(ry, cosine) + flight_math::mul(rx, sine));
            x[k] = static_cast<i16>(flight_math::mul(rx, cosine) - flight_math::mul(ry, sine));
        }
        // Across an edge of the field: round to the other side.
        if (down < y[k])
            y[k] = static_cast<i16>(y[k] - field_height * 0x40);
        else if (static_cast<i16>(-y[k]) == down || static_cast<i16>(-down) < y[k]) {
            if (across < x[k])
                x[k] = static_cast<i16>(x[k] - field_width * 0x40);
            else if (static_cast<i16>(-x[k]) != across && x[k] <= static_cast<i16>(-across))
                x[k] = static_cast<i16>(x[k] + field_width * 0x40);
        } else
            y[k] = static_cast<i16>(y[k] + field_height * 0x40);
    }
}

std::array<starfield::run, starfield::capacity>
starfield::run_out(core::rng& rng, const tables& t, int speed, int frame_ticks, int field_width,
                   int field_height, int window_width, int window_height) {
    const i16 push = t.speeds[static_cast<std::size_t>((speed + 9) / 10) % t.speeds.size()];
    field_width = std::min(field_width, most_field),
    field_height = std::min(field_height, most_field);
    const i16 across = static_cast<i16>(static_cast<i16>(field_width << 6) / 2);
    const i16 down = static_cast<i16>(static_cast<i16>(field_height << 6) / 2);
    std::array<run, capacity> out{};
    for (int i = 0; i < size_; ++i) {
        const auto k = static_cast<std::size_t>(i);
        auto& r = out[k];
        r.to_x = x[k], r.to_y = y[k];
        if (push != 0) {
            const auto go_out = [&] {
                const i16 share = static_cast<i16>(
                    static_cast<i16>((push << (depth[k] & 0x1F)) * frame_ticks) / 12 + 1);
                r.to_x = static_cast<i16>(x[k] + x[k] / share);
                r.to_y = static_cast<i16>(y[k] + y[k] / share);
            };
            go_out();
            if (outside(x[k], across) || outside(y[k], down)) {
                x[k] = random_spot(rng, (window_width + 1) >> 1);
                y[k] = random_spot(rng, (window_height + 1) >> 1);
                go_out();
            }
        }
        r.from_x = x[k], r.from_y = y[k];
        x[k] = r.to_x, y[k] = r.to_y;
        from_x[k] = r.from_x, from_y[k] = r.from_y;
        to_x[k] = r.to_x, to_y[k] = r.to_y;
    }
    return out;
}

starfield::streak starfield::streak_of(int i) const {
    const auto k = static_cast<std::size_t>(i);
    return {pixels(from_x[k]), pixels(from_y[k]), pixels(to_x[k]), pixels(to_y[k])};
}

starfield::star starfield::at(int i) const {
    const auto k = static_cast<std::size_t>(i);
    return {pixels(x[k]), pixels(y[k]), colour[k]};
}

} // namespace starspeed::games::flight
