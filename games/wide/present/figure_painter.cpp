#include "games/wide/present/figure_painter.h"

#include "render/surface.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <numbers>

#if defined(__SSE2__) || defined(_M_X64)
#include <emmintrin.h>
#endif

namespace starspeed::games::present {

namespace {

/// Where in a pixel it is looked at, from its middle: no two in a row or a column.
constexpr std::array<float, 4> looks_x{-0.125f, 0.375f, -0.375f, 0.125f};
constexpr std::array<float, 4> looks_y{-0.375f, -0.125f, 0.125f, 0.375f};
constexpr float never = -std::numeric_limits<float>::infinity();

std::uint32_t packed(const std::array<float, 3>& c) {
    const auto of = [](float v) {
        return static_cast<std::uint32_t>(std::clamp(v, 0.0f, 1.0f) * 255.0f + 0.5f);
    };
    return of(c[0]) | of(c[1]) << 8 | of(c[2]) << 16;
}

std::uint32_t packed(const std::array<std::uint8_t, 3>& c) {
    return static_cast<std::uint32_t>(c[0] | c[1] << 8 | c[2] << 16);
}

using four = std::array<float, 4>;

/// Which of a pixel's four places (a bit each) a triangle covers and is nearer in than what is
/// `there`: how far the pixel's middle is toward its second corner and its third, how near it is,
/// and what each place adds to that. Most of a picture's time goes here.
unsigned nearest(float to_b, const four& more_b, float to_c, const four& more_c, float nearness,
                 const four& more_near, const float* there) {
#if defined(__SSE2__) || defined(_M_X64)
    const __m128 b = _mm_add_ps(_mm_set1_ps(to_b), _mm_loadu_ps(more_b.data())),
                 c = _mm_add_ps(_mm_set1_ps(to_c), _mm_loadu_ps(more_c.data())),
                 here = _mm_add_ps(_mm_set1_ps(nearness), _mm_loadu_ps(more_near.data()));
    const __m128 within = _mm_and_ps(_mm_cmpge_ps(_mm_min_ps(b, c), _mm_setzero_ps()),
                                     _mm_cmple_ps(_mm_add_ps(b, c), _mm_set1_ps(1)));
    return static_cast<unsigned>(
        _mm_movemask_ps(_mm_and_ps(within, _mm_cmpgt_ps(here, _mm_loadu_ps(there)))));
#else
    unsigned out = 0;
    for (std::size_t k = 0; k < 4; ++k) {
        const float b = to_b + more_b[k], c = to_c + more_c[k];
        out |= static_cast<unsigned>((b >= 0) & (c >= 0) & (b + c <= 1) &
                                     (nearness + more_near[k] > there[k]))
               << k;
    }
    return out;
#endif
}

/// The sine and the cosine of an angle in degrees, exact at the quarter turns.
std::pair<double, double> sine_of(double degrees) {
    const double radians = std::remainder(degrees, 360.0) * std::numbers::pi / 180;
    const auto even = [](double v) {
        return std::abs(v) < 1e-15                 ? 0.0
               : std::abs(std::abs(v) - 1) < 1e-15 ? std::copysign(1.0, v)
                                                   : v;
    };
    return {even(std::sin(radians)), even(std::cos(radians))};
}

} // namespace

void figure_painter::paint(const std::vector<figure_piece>& pieces, const figure_view& view,
                           const figure_lighting& light, int grid, figure_picture& out) {
    out.picture.format = content::pixel_format::rgba8;
    out.picture.width = out.picture.height = 0;
    out.picture.pixels.clear();
    out.left = out.top = 0;
    out.cut = false;
    corners_.clear();
    surfaces_.clear();

    const auto [turn_sin, turn_cos] = sine_of(view.turn);
    const auto [down_sin, down_cos] = sine_of(view.down);
    const auto [round_sin, round_cos] = sine_of(light.round);
    const auto [up_sin, up_cos] = sine_of(light.up);
    // (The light, in the axes of the ground: right, up, and to the viewer's side.)
    const std::array<double, 3> lamp{round_sin * up_cos, up_sin, round_cos * up_cos};
    // (A way of the model to the picture's right, up, and the viewer's side: its front is -z.)
    const std::array<std::array<double, 3>, 3> ground{
        {{-turn_cos, 0, -turn_sin}, {0, 1, 0}, {turn_sin, 0, -turn_cos}}};
    const double s = view.scale;
    const bool deep = view.focal > 0 && s > 0;
    // (So far is the origin from the eye that a unit there is `scale` pixels.)
    const double away = deep ? view.focal / s : 0;

    float least_x = std::numeric_limits<float>::infinity(), least_y = least_x, most_x = -least_x,
          most_y = -least_x;
    for (const auto& piece : pieces) {
        // (The point's whole way to the ground's axes, in one matrix.)
        std::array<std::array<double, 3>, 3> m{};
        std::array<double, 3> move{};
        for (std::size_t r = 0; r < 3; ++r) {
            for (std::size_t c = 0; c < 3; ++c)
                for (std::size_t k = 0; k < 3; ++k)
                    m[r][c] += ground[r][k] * piece.carry.turn[k][c];
            for (std::size_t k = 0; k < 3; ++k)
                move[r] += ground[r][k] * (piece.carry.move[k] - view.origin[k]);
        }
        for (std::size_t n = 0; n < piece.points->parts.size(); ++n) {
            const auto& part = piece.points->parts[n];
            auto& drawn = surfaces_.emplace_back();
            drawn.part = &part;
            drawn.first = corners_.size();
            if (piece.pictures && part.texture >= 0 &&
                static_cast<std::size_t>(part.texture) < piece.pictures->size())
                drawn.picture = &(*piece.pictures)[static_cast<std::size_t>(part.texture)];
            for (const auto& p : part.points) {
                const double x = static_cast<double>(p.x), y = static_cast<double>(p.y),
                             z = static_cast<double>(p.z);
                const double gx = m[0][0] * x + m[0][1] * y + m[0][2] * z + move[0];
                const double gy = m[1][0] * x + m[1][1] * y + m[1][2] * z + move[1];
                const double gz = m[2][0] * x + m[2][1] * y + m[2][2] * z + move[2];
                const double below = gz * down_sin - gy * down_cos;
                const double toward = gy * down_sin + gz * down_cos;
                auto& c = corners_.emplace_back();
                if (deep) {
                    // (From the eye: what is within a hundredth of the origin's distance, or behind
                    // it, is taken as being there.)
                    const double far = std::max(away - toward, away * 0.01);
                    c.x =
                        static_cast<float>((view.across / s + gx) * view.focal / far - view.across);
                    c.y = static_cast<float>((view.below / s + below) * view.focal / far -
                                             view.below);
                    c.nearness = static_cast<float>(away / far);
                } else {
                    c.x = static_cast<float>(gx * s);
                    c.y = static_cast<float>(below * s);
                    c.nearness = static_cast<float>(toward * s);
                }
                c.u = p.u, c.v = p.v;
                const double nx = static_cast<double>(p.nx), ny = static_cast<double>(p.ny),
                             nz = static_cast<double>(p.nz);
                std::array<double, 3> way{};
                for (std::size_t r = 0; r < 3; ++r)
                    way[r] = m[r][0] * nx + m[r][1] * ny + m[r][2] * nz;
                const double length =
                    std::sqrt(way[0] * way[0] + way[1] * way[1] + way[2] * way[2]);
                c.towards =
                    length > 0 && std::isfinite(length)
                        ? static_cast<float>(
                              (way[0] * lamp[0] + way[1] * lamp[1] + way[2] * lamp[2]) / length)
                        : 0.0f;
                if (!std::isfinite(c.x) || !std::isfinite(c.y) || !std::isfinite(c.nearness))
                    c.x = std::numeric_limits<float>::quiet_NaN(); // (its triangles are left out)
                else {
                    least_x = std::min(least_x, c.x), most_x = std::max(most_x, c.x);
                    least_y = std::min(least_y, c.y), most_y = std::max(most_y, c.y);
                }
            }
        }
    }
    if (view.wanted) {
        const auto of = [&](std::size_t side) { return static_cast<float>((*view.wanted)[side]); };
        least_x = std::max(least_x, of(0)), least_y = std::max(least_y, of(1));
        most_x = std::min(most_x, of(2)), most_y = std::min(most_y, of(3));
    }
    if (view.within) {
        const auto of = [&](std::size_t side) { return static_cast<float>((*view.within)[side]); };
        out.cut = most_x - least_x > of(2) - of(0) || most_y - least_y > of(3) - of(1);
        if (out.cut) {
            least_x = std::max(least_x, of(0)), least_y = std::max(least_y, of(1));
            most_x = std::min(most_x, of(2)), most_y = std::min(most_y, of(3));
        }
    }
    if (!(most_x > least_x) || !(most_y > least_y))
        return;
    grid = std::max(grid, 1);
    const auto side = static_cast<double>(most_side);
    const auto low = [&](float v) {
        return static_cast<int>(
                   std::floor(std::max<double>(static_cast<double>(v), -side) / grid)) *
               grid;
    };
    const auto high = [&](float v) {
        return static_cast<int>(std::ceil(std::min<double>(static_cast<double>(v), side) / grid)) *
               grid;
    };
    out.left = low(least_x), out.top = low(least_y);
    width_ = high(most_x) - out.left, height_ = high(most_y) - out.top;
    if (width_ <= 0 || height_ <= 0)
        return;
    const auto pixels = static_cast<std::size_t>(width_) * static_cast<std::size_t>(height_);
    depth_.assign(pixels * 4, never);
    seen_.resize(pixels * 4);
    for (auto& c : corners_)
        c.x -= static_cast<float>(out.left), c.y -= static_cast<float>(out.top);
    faces_.clear();
    for (std::size_t n = 0; n < surfaces_.size(); ++n) {
        const auto& part = *surfaces_[n].part;
        const auto count = part.points.size();
        for (std::size_t t = 0; t + 2 < part.indices.size(); t += 3) {
            const auto i = part.indices[t], j = part.indices[t + 1], k = part.indices[t + 2];
            if (std::max({i, j, k}) >= count)
                continue;
            const auto first = static_cast<std::uint32_t>(surfaces_[n].first);
            faces_.push_back({static_cast<std::uint32_t>(n), {first + i, first + j, first + k}});
            cover(static_cast<std::uint32_t>(faces_.size() - 1));
        }
    }

    auto& picture = out.picture;
    picture.width = width_, picture.height = height_;
    picture.pixels.assign(pixels * 4, 0);
    const auto across = static_cast<std::size_t>(width_);
    for (std::size_t i = 0; i < pixels; ++i) {
        std::uint32_t there = 0, red = 0, green = 0, blue = 0, colour = 0;
        std::optional<std::uint32_t> last;
        for (std::size_t k = i * 4; k < i * 4 + 4; ++k) {
            if (!(depth_[k] > never))
                continue;
            if (last != seen_[k]) {
                last = seen_[k];
                colour = colour_in(faces_[seen_[k]], static_cast<int>(i % across),
                                   static_cast<int>(i / across), light)
                             .value_or(0);
            }
            ++there;
            red += colour & 255, green += colour >> 8 & 255, blue += colour >> 16;
        }
        if (there == 0)
            continue;
        auto* const to = &picture.pixels[i * 4];
        to[0] = static_cast<std::uint8_t>((red + there / 2) / there);
        to[1] = static_cast<std::uint8_t>((green + there / 2) / there);
        to[2] = static_cast<std::uint8_t>((blue + there / 2) / there);
        to[3] = static_cast<std::uint8_t>((there * 255 + 2) / 4);
    }
}

figure_painter::lie::lie(const corner& a, const corner& b, const corner& c) {
    const float abx = b.x - a.x, aby = b.y - a.y, acx = c.x - a.x, acy = c.y - a.y;
    area = abx * acy - aby * acx;
    over = 1 / area;
    bx = acy * over, by = -acx * over, cx = -aby * over, cy = abx * over;
}

std::array<float, 2> figure_painter::lie::row(const corner& a, int y) const {
    const float py = static_cast<float>(y) + 0.5f - a.y;
    return {bx * (0.5f - a.x) + by * py, cx * (0.5f - a.x) + cy * py};
}

void figure_painter::cover(std::uint32_t number) {
    const auto& of = faces_[number];
    const auto &a = corners_[of.corners[0]], &b = corners_[of.corners[1]],
               &c = corners_[of.corners[2]];
    const float least_x = std::min({a.x, b.x, c.x}), most_x = std::max({a.x, b.x, c.x}),
                least_y = std::min({a.y, b.y, c.y}), most_y = std::max({a.y, b.y, c.y});
    // (Where only a part of the picture is wanted, most of the model may lie beside it.)
    if (!(most_x >= 0) || !(most_y >= 0) || !(least_x < static_cast<float>(width_)) ||
        !(least_y < static_cast<float>(height_)))
        return;
    // (Many a triangle of a detailed model lies between the places looked at, which are at an
    // eighth of a pixel and every quarter on from there, both ways. `near` is more than rounding
    // may make.)
    const auto between = [](float least, float most) {
        constexpr float near = 0.01f;
        const float last = most * 4 - 0.5f + near;
        return static_cast<float>(static_cast<int>(last + 1) - 1) < least * 4 - 0.5f - near;
    };
    if (!(most_x < 1e6f) || !(most_y < 1e6f) || between(least_x, most_x) ||
        between(least_y, most_y))
        return;
    const lie on(a, b, c);
    if (!(std::abs(on.area) > 1e-12f) || !std::isfinite(on.area))
        return;
    const auto within = [](float v, int size) {
        return static_cast<int>(std::clamp(v, 0.0f, static_cast<float>(size - 1)));
    };
    const int x0 = within(least_x, width_), x1 = within(most_x, width_),
              y0 = within(least_y, height_), y1 = within(most_y, height_);
    std::array<float, 4> look_b{}, look_c{}, look_n{};
    const float near_b = b.nearness - a.nearness, near_c = c.nearness - a.nearness;
    const float near_x = near_b * on.bx + near_c * on.cx, near_y = near_b * on.by + near_c * on.cy;
    for (std::size_t k = 0; k < 4; ++k) {
        look_b[k] = on.bx * looks_x[k] + on.by * looks_y[k];
        look_c[k] = on.cx * looks_x[k] + on.cy * looks_y[k];
        look_n[k] = near_x * looks_x[k] + near_y * looks_y[k];
    }
    const auto& surface = surfaces_[of.surface];
    const bool holed = surface.picture && surface.part->cutoff > 0;
    for (int y = y0; y <= y1; ++y) {
        const auto [row_b, row_c] = on.row(a, y);
        // (Where along the row all three sides may be met: most of the box of a thin one is not.)
        float from = static_cast<float>(x0), to = static_cast<float>(x1);
        const auto cut = [&](float at0, float step) { // at0 + step * x >= -slack
            const float slack = 0.5f * (std::abs(step) + 1e-6f);
            if (step > 1e-20f)
                from = std::max(from, (-at0 - slack) / step - 1);
            else if (step < -1e-20f)
                to = std::min(to, (-at0 - slack) / step + 1);
        };
        if (x1 - x0 > 3) { // (fewer are as soon looked at)
            cut(row_b + 0.5f * std::abs(on.by), on.bx);
            cut(row_c + 0.5f * std::abs(on.cy), on.cx);
            cut(1 - row_b - row_c + 0.5f * std::abs(on.by + on.cy), -on.bx - on.cx);
            if (!(from <= to))
                continue;
        }
        for (int x = static_cast<int>(from), last = static_cast<int>(to); x <= last; ++x) {
            const float to_b = row_b + on.bx * static_cast<float>(x),
                        to_c = row_c + on.cx * static_cast<float>(x);
            const float nearness = a.nearness + near_b * to_b + near_c * to_c;
            const auto i = (static_cast<std::size_t>(y) * static_cast<std::size_t>(width_) +
                            static_cast<std::size_t>(x)) *
                           4;
            const unsigned seen = nearest(to_b, look_b, to_c, look_c, nearness, look_n, &depth_[i]);
            if (seen == 0 || (holed && !colour_in(of, x, y, {})))
                continue;
            for (std::size_t k = 0; k < 4; ++k)
                if (seen >> k & 1) {
                    depth_[i + k] = nearness + look_n[k];
                    seen_[i + k] = number;
                }
        }
    }
}

std::optional<std::uint32_t> figure_painter::colour_in(const face& of, int x, int y,
                                                       const figure_lighting& light) const {
    const auto& surface = surfaces_[of.surface];
    const auto& part = *surface.part;
    const auto &a = corners_[of.corners[0]], &b = corners_[of.corners[1]],
               &c = corners_[of.corners[2]];
    const bool stepped = part.stepped(true);
    const auto coloured = [&](float towards, float red, float green, float blue) {
        if (stepped)
            return packed(render::face_colour(part, true, static_cast<double>(towards)));
        const float lit =
            part.lamp
                ? 1.0f
                : std::min(1.0f, static_cast<float>(light.everywhere) +
                                     static_cast<float>(light.strength) * std::max(0.0f, towards));
        return packed(std::array<float, 3>{red * part.colour[0] * lit, green * part.colour[1] * lit,
                                           blue * part.colour[2] * lit});
    };
    if (!surface.picture && a.towards == b.towards && b.towards == c.towards)
        return coloured(a.towards, 1, 1, 1);
    // (At the pixel's middle, or as near to it as the triangle goes.)
    const lie on(a, b, c);
    const auto [row_b, row_c] = on.row(a, y);
    float in_b = std::clamp(row_b + on.bx * static_cast<float>(x), 0.0f, 1.0f),
          in_c = std::clamp(row_c + on.cx * static_cast<float>(x), 0.0f, 1.0f);
    if (const float all = in_b + in_c; all > 1)
        in_b /= all, in_c /= all;
    const auto mix = [&](float of_a, float of_b, float of_c) {
        return of_a + (of_b - of_a) * in_b + (of_c - of_a) * in_c;
    };
    const float towards = mix(a.towards, b.towards, c.towards);
    if (!surface.picture)
        return coloured(towards, 1, 1, 1);
    const auto spread = static_cast<double>(
        std::abs(((b.u - a.u) * (c.v - a.v) - (b.v - a.v) * (c.u - a.u)) * on.over));
    const auto painted = surface.picture->at(static_cast<double>(mix(a.u, b.u, c.u)),
                                             static_cast<double>(mix(a.v, b.v, c.v)), spread);
    if (part.cutoff > 0 && painted[3] * part.colour[3] < part.cutoff)
        return std::nullopt;
    return coloured(towards, painted[0], painted[1], painted[2]);
}

} // namespace starspeed::games::present
