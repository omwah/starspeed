#include "games/common/screens/chart_view.h"

#include <cmath>

namespace starspeed::games::screens::chart {

namespace {
// The projection's divide: a quotient that does not fit in 16 bits is taken again from the
// dividend shifted right 8 and shifted back left.
std::int32_t divide(std::int32_t dividend, std::int16_t divisor) {
    if (divisor == 0)
        return 0;
    const std::int32_t q = dividend / divisor;
    if (q >= -32768 && q <= 32767)
        return q;
    return static_cast<std::int16_t>((dividend >> 8) / divisor) * 256;
}

std::int32_t isqrt(std::uint32_t v) {
    return static_cast<std::int32_t>(std::sqrt(static_cast<double>(v)));
}
std::int32_t mul32(std::int32_t a, std::int32_t b) {
    return static_cast<std::int32_t>(static_cast<std::uint32_t>(a) * static_cast<std::uint32_t>(b));
}
std::int32_t add32(std::int32_t a, std::int32_t b) {
    return static_cast<std::int32_t>(static_cast<std::uint32_t>(a) + static_cast<std::uint32_t>(b));
}
std::int32_t shl32(std::int32_t a, int n) {
    return static_cast<std::int32_t>(static_cast<std::uint32_t>(a) << n);
}
} // namespace

point project(const flight::matrix& m, int zoom, int x, int y, int z, int centre_x, int centre_y) {
    // Each column of the matrix takes the point as (x, z, y); the products are doubled and summed
    // in 32 bits.
    const std::int16_t v[3] = {static_cast<std::int16_t>(x), static_cast<std::int16_t>(z),
                               static_cast<std::int16_t>(y)};
    std::int32_t p[3];
    for (int c = 0; c < 3; ++c) {
        std::uint32_t sum = 0;
        for (int r = 0; r < 3; ++r)
            sum += static_cast<std::uint32_t>(std::int32_t{v[r]} *
                                              m[static_cast<std::size_t>(3 * r + c)])
                   << 1;
        p[c] = static_cast<std::int32_t>(sum);
    }
    // The eye is pulled back by taking the zoom from the depth (the high word of the product).
    p[2] = static_cast<std::int32_t>(static_cast<std::uint32_t>(p[2]) -
                                     (static_cast<std::uint32_t>(static_cast<std::int32_t>(zoom)) << 16));
    const auto depth = static_cast<std::int16_t>(p[2] >> 16);
    if (depth < 1)
        return {-1000, -1000, false};
    const auto d = static_cast<std::int16_t>(static_cast<std::int16_t>(depth) << 1);
    if (d <= 0)
        return {-32768, -32768, false};
    point out;
    out.visible = true;
    out.x = static_cast<std::int16_t>(divide(p[0] >> 8, d) + centre_x);
    const std::int32_t y24 = p[1] >> 8;
    out.y = static_cast<std::int16_t>(divide((y24 >> 2) - y24, d) + centre_y);
    return out;
}

namespace {
struct kind_colours {
    std::array<std::uint8_t, 3> a, b, c;
    int count;
};
constexpr kind_colours kinds[7] = {
    {{0x44, 0x00, 0x44}, {0x9c, 0x00, 0x44}, {0xfc, 0xfc, 0xfc}, 0x20},
    {{0x00, 0x00, 0x50}, {0x58, 0x58, 0xa8}, {0xff, 0xff, 0xff}, 0x20},
    {{0x20, 0x20, 0x20}, {0x90, 0x90, 0x90}, {0xff, 0xff, 0xff}, 0x10},
    {{0x00, 0x48, 0x00}, {0x54, 0xa4, 0x54}, {0xfa, 0xff, 0xff}, 0x20},
    {{0x50, 0x00, 0x00}, {0xd0, 0xa0, 0x38}, {0xfc, 0xfc, 0x50}, 0x10},
    {{0x50, 0x1f, 0x00}, {0xa8, 0x70, 0x38}, {0xfc, 0xfc, 0xfc}, 0x10},
    {{0x40, 0x00, 0x00}, {0xa0, 0x54, 0x54}, {0xfc, 0xfc, 0xfc}, 0x10},
};

// A run of `count` palette entries from one colour towards another, a whole step each (and for a
// channel whose step is nothing, a step now and then): the game's own sums, quirks and all (the
// green's slow step comes from the blue's difference and the blue's from the green's).
void gradient(std::array<std::array<std::uint8_t, 3>, 32>& out, int first, int count,
              std::array<std::uint8_t, 3> from, std::array<std::uint8_t, 3> to) {
    std::uint16_t d[3];
    std::int8_t step[3];
    for (std::size_t c = 0; c < 3; ++c) {
        d[c] = static_cast<std::uint16_t>(to[c] - from[c]);
        step[c] = static_cast<std::int8_t>(d[c] / static_cast<std::uint16_t>(count));
    }
    std::uint8_t period[3] = {0, 0, 0};
    if (step[0] == 0 && d[0] != 0)
        period[0] = static_cast<std::uint8_t>(count / d[0]);
    if (step[2] == 0 && d[1] != 0)
        period[2] = static_cast<std::uint8_t>(count / d[1]);
    if (step[1] == 0 && d[2] != 0)
        period[1] = static_cast<std::uint8_t>(count / d[2]);
    std::uint8_t value[3] = {from[0], from[1], from[2]};
    std::uint8_t counted[3] = {0, 0, 0};
    for (int i = 0; i < count; ++i) {
        for (std::size_t c = 0; c < 3; ++c)
            out[static_cast<std::size_t>(first + i)][c] = static_cast<std::uint8_t>(value[c] >> 2);
        for (std::size_t c = 0; c < 3; ++c) {
            if (step[c] == 0) {
                if (period[c] != 0 && i / period[c] != counted[c]) {
                    ++value[c];
                    ++counted[c];
                }
            } else {
                value[c] = static_cast<std::uint8_t>(value[c] + step[c]);
            }
        }
    }
}
} // namespace

std::array<std::array<std::uint8_t, 3>, 32> gradient_colours(std::array<std::uint8_t, 3> from,
                                                            std::array<std::uint8_t, 3> to) {
    std::array<std::array<std::uint8_t, 3>, 32> out{};
    gradient(out, 0, 32, from, to);
    return out;
}

std::array<std::array<std::uint8_t, 3>, 32> star_colours(const chart_layout::star_look& look) {
    std::array<std::array<std::uint8_t, 3>, 32> out{};
    if (look.middle) {
        gradient(out, 0, 0x10, look.from, *look.middle);
        gradient(out, 0x10, 0x10, *look.middle, look.to);
    } else {
        gradient(out, 0, 0x20, look.from, look.to);
    }
    return out;
}

std::array<std::array<std::uint8_t, 3>, 32> old_star_colours(int kind) {
    std::array<std::array<std::uint8_t, 3>, 32> out{};
    if (kind < 0 || kind > 6)
        kind = 0;
    const auto& k = kinds[kind];
    if (k.count == 0x10) {
        gradient(out, 0, 0x10, k.a, k.b);
        gradient(out, 0x10, 0x10, k.b, k.c);
    } else {
        gradient(out, 0, 0x20, k.a, k.c);
    }
    return out;
}

sphere_shader::sphere_shader(const flight::flight_math& math, std::uint16_t angle, int radius,
                             int base, std::optional<int> upper)
    : radius_(radius), base_(base), lower_(base), upper_(upper), sin_(math.sin(angle)),
      cos_(math.cos(angle)) {}

int sphere_shader::colour(int px, int py) {
    // How far the point is from the edge, as a square (16-bit sums), lit from the side and from the
    // front, and what that comes to as a number of shades.
    const auto s16 = static_cast<std::int16_t>(radius_ * radius_ - px * px - py * py);
    std::int32_t s = s16;
    if (s < 0)
        s = 0;
    const auto rr = static_cast<std::int16_t>(radius_ * radius_);
    s = rr == 0 ? 0 : mul32(sin_, s) / rr;
    s = add32(s, radius_ == 0 ? 0 : mul32(px, cos_) / radius_);
    int shade = static_cast<std::int16_t>((static_cast<std::uint32_t>(shl32(s, 5)) >> 15) & 0xFFFF);
    if (dither_)
        shade += dither_() % 2 - 1;
    if (shade < 0)
        shade = 0;
    if (shade > 0x1f)
        shade = 0x1f;
    if (upper_) {
        if (base_ == lower_ && shade > 0xf)
            base_ = *upper_;
        else if (base_ == *upper_ && shade < 0x10)
            base_ = lower_;
    }
    return base_ + shade;
}

namespace {
// The shader as it was, for the old drawing.
class old_sphere_shader {
public:
    old_sphere_shader(const flight::flight_math& math, std::uint16_t angle, int radius, int base)
        : radius_(radius), base_(base), sin_(math.sin(angle)), cos_(math.cos(angle)) {}
    int colour(int px, int py) {
        const auto s16 = static_cast<std::int16_t>(radius_ * radius_ - px * px - py * py);
        std::int32_t s = s16;
        if (s < 0)
            s = 0;
        const auto rr = static_cast<std::int16_t>(radius_ * radius_);
        s = rr == 0 ? 0 : mul32(sin_, s) / rr;
        s = add32(s, radius_ == 0 ? 0 : mul32(px, cos_) / radius_);
        int shade =
            static_cast<std::int16_t>((static_cast<std::uint32_t>(shl32(s, 5)) >> 15) & 0xFFFF);
        if (shade < 0)
            shade = 0;
        if (shade > 0x1f)
            shade = 0x1f;
        if (base_ == 0x50 && shade > 0xf)
            base_ = 0x80;
        else if (base_ == 0x80 && shade < 0x10)
            base_ = 0x50;
        return base_ + shade;
    }

private:
    int radius_;
    int base_;
    std::int32_t sin_, cos_;
};
} // namespace

void draw_sphere(render::renderer& r, const render::view& view, int cx, int cy, int radius,
                 const flight::flight_math& math, std::uint16_t angle, int base,
                 std::function<int()> dither, std::optional<int> upper) {
    sphere_shader shader(math, angle, radius, base, upper);
    if (dither)
        shader.set_dither(std::move(dither));
    auto row = [&](int y, int half) {
        // A row of the sphere: from the middle out to `half` each way.
        for (int k = 0; k <= half; ++k) {
            r.plot(view,
                   {static_cast<render::color_index>(shader.colour(-k, y - cy)),
                    render::color_op::replace},
                   cx - k, y);
            r.plot(view,
                   {static_cast<render::color_index>(shader.colour(k, y - cy)),
                    render::color_op::replace},
                   cx + k, y);
        }
    };
    const std::int32_t a = radius, b = radius;
    const std::int32_t a2 = mul32(a, a), b2 = mul32(b, b);
    const std::int32_t four_a2 = shl32(a2, 2), four_b2 = shl32(b2, 2);
    const std::int32_t six_a2 = mul32(a2, 6), six_b2 = mul32(b2, 6);
    {
        std::int32_t x = 0, y = b;
        const std::int32_t limit = a2 / isqrt(static_cast<std::uint32_t>(add32(a2, b2)));
        std::int32_t d = b2 - mul32(b, a2);
        d = add32(a2, shl32(d, 1));
        while (x <= limit) {
            if (d < 0) {
                d = add32(add32(mul32(x, four_b2), six_b2), d);
                ++x;
            } else {
                row(cy + y, x);
                row(cy - y, x);
                d = add32(add32(add32(mul32(x, four_b2) - mul32(y, four_a2), six_b2), four_a2), d);
                ++x;
                --y;
            }
        }
    }
    {
        std::int32_t x = a, y = 0, run = 0;
        const std::int32_t limit = b2 / isqrt(static_cast<std::uint32_t>(add32(a2, b2)));
        std::int32_t d = a2 - mul32(a, b2);
        d = add32(b2, shl32(d, 1));
        while (y <= limit) {
            ++run;
            if (d < 0) {
                d = add32(add32(mul32(y, four_a2), six_a2), d);
                ++y;
            } else {
                // The rows between the last stop and here, the middle one only once.
                std::int32_t n = run, yy = y - (run - 1);
                while (n > 0) {
                    row(cy + yy, x);
                    if (yy != 0)
                        row(cy - yy, x);
                    ++yy;
                    --n;
                }
                d = add32(add32(add32(mul32(y, four_a2) - mul32(x, four_b2), six_a2), four_b2), d);
                ++y;
                --x;
                run = 0;
            }
        }
    }
}

void old_draw_sphere(render::renderer& r, const render::view& view, int cx, int cy, int radius,
                     const flight::flight_math& math, std::uint16_t angle, int base) {
    old_sphere_shader shader(math, angle, radius, base);
    auto row = [&](int y, int half) {
        // A row of the sphere: from the middle out to `half` each way.
        for (int k = 0; k <= half; ++k) {
            r.plot(view, {static_cast<render::color_index>(shader.colour(-k, y - cy)), render::color_op::replace},
                   cx - k, y);
            r.plot(view, {static_cast<render::color_index>(shader.colour(k, y - cy)), render::color_op::replace},
                   cx + k, y);
        }
    };
    const std::int32_t a = radius, b = radius;
    const std::int32_t a2 = mul32(a, a), b2 = mul32(b, b);
    const std::int32_t four_a2 = shl32(a2, 2), four_b2 = shl32(b2, 2);
    const std::int32_t six_a2 = mul32(a2, 6), six_b2 = mul32(b2, 6);
    {
        std::int32_t x = 0, y = b;
        const std::int32_t limit = a2 / isqrt(static_cast<std::uint32_t>(add32(a2, b2)));
        std::int32_t d = b2 - mul32(b, a2);
        d = add32(a2, shl32(d, 1));
        while (x <= limit) {
            if (d < 0) {
                d = add32(add32(mul32(x, four_b2), six_b2), d);
                ++x;
            } else {
                row(cy + y, x);
                row(cy - y, x);
                d = add32(add32(add32(mul32(x, four_b2) - mul32(y, four_a2), six_b2), four_a2), d);
                ++x;
                --y;
            }
        }
    }
    {
        std::int32_t x = a, y = 0, run = 0;
        const std::int32_t limit = b2 / isqrt(static_cast<std::uint32_t>(add32(a2, b2)));
        std::int32_t d = a2 - mul32(a, b2);
        d = add32(b2, shl32(d, 1));
        while (y <= limit) {
            ++run;
            if (d < 0) {
                d = add32(add32(mul32(y, four_a2), six_a2), d);
                ++y;
            } else {
                // The rows between the last stop and here, the middle one only once.
                std::int32_t n = run, yy = y - (run - 1);
                while (n > 0) {
                    row(cy + yy, x);
                    if (yy != 0)
                        row(cy - yy, x);
                    ++yy;
                    --n;
                }
                d = add32(add32(add32(mul32(y, four_a2) - mul32(x, four_b2), six_a2), four_b2), d);
                ++y;
                --x;
                run = 0;
            }
        }
    }
}

} // namespace starspeed::games::screens::chart
