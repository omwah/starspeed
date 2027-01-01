#include "games/wide/present/mesh_painter.h"

#include "content/convert.h"
#include "core/frame_stages.h"
#include "core/words.h"
#include "core/work_pool.h"
#include "games/common/space3d/matrix.h"
#include "games/common/space3d/real_matrix.h"
#include "games/wide/present/ball_picture.h"
#include "games/wide/present/mesh_pose.h"
#include "games/wide/present/particles.h"
#include "render/light_seen.h"
#include "render/panes.h"
#include "render/two_plane_renderer.h"
#include "wide/formats/picture_read.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <bit>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <iterator>
#include <limits>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <tuple>
#include <unordered_map>
#include <utility>
#include <vector>

namespace starspeed::games::present {

namespace {

using i16 = std::int16_t;
using u16 = std::uint16_t;

/// The nearest depth the original draws (anything nearer is behind it). Nothing is too far: the
/// depth kept is near / z (see `screen_point`), which only nears 0.
constexpr double near_depth = 65536.0;
/// How far in front of its lamp's own plane a surface is to be to hide the lamp's glow, in times as
/// far as the glow reaches; and the steepest that plane is taken to be (the depth it gains for each
/// unit across).
constexpr double glow_clearance = 1.0, steepest_lamp = 8.0;
/// The light every face has, and the part that comes from facing the light.
constexpr float ambient = render::ambient_light, diffuse = render::diffuse_light;

/// `a * b` in Q15 as the original's renderer rounds it.
i16 q15(i16 a, i16 b) {
    return static_cast<i16>(
        static_cast<u16>(static_cast<std::uint32_t>(std::int32_t{a} * b) << 1 >> 16));
}

/// The camera matrix as the original's renderer makes it from the view: the depth column scaled
/// by the zoom, the others halved, and the vertical one turned over (with the correction for
/// pixels taller than wide).
space3d::mat3 view_matrix(const view3d& view) {
    const auto zoom2 = static_cast<i16>(view.zoom * 2);
    auto z = static_cast<u16>(zoom2 < 0 ? -zoom2 : zoom2);
    if (z < 0x100)
        z = 0x100;
    const auto zoom_limit = static_cast<std::int32_t>(0x7FFF00u / z);
    auto v = view.camera;
    const auto k = static_cast<i16>(-static_cast<i16>(zoom_limit));
    for (std::size_t r = 0; r < 3; ++r) {
        v[r][2] = q15(k, v[r][2]);
        v[r][0] = static_cast<i16>(v[r][0] >> 1);
        v[r][1] = static_cast<i16>(v[r][1] >> 1);
        auto up = static_cast<i16>(-v[r][1]);
        if (!view.wide_pixels)
            up = static_cast<i16>(up - (up >> 2));
        v[r][1] = up;
    }
    return v;
}

/// The zoom's factor on the depth column, as `view_matrix` takes it (a Q15 factor: the column is
/// multiplied by this over 32768).
std::int32_t zoom_factor(const view3d& view) {
    const auto zoom2 = static_cast<i16>(view.zoom * 2);
    auto z = static_cast<u16>(zoom2 < 0 ? -zoom2 : zoom2);
    if (z < 0x100)
        z = 0x100;
    return static_cast<i16>(-static_cast<i16>(static_cast<std::int32_t>(0x7FFF00u / z)));
}

/// A Q15 matrix in real numbers.
space3d::real_mat3 real_of(const space3d::mat3& m) {
    space3d::real_mat3 out{};
    for (std::size_t r = 0; r < 3; ++r)
        for (std::size_t c = 0; c < 3; ++c)
            out[r][c] = m[r][c] / 32768.0;
    return out;
}

/// `view_matrix` unrounded, from the view's real camera (or its Q15 one in real numbers): the
/// same matrix in the same units (a Q15 element's 32768ths), with nothing cut by the shifts and
/// roundings of the original's integers.
std::array<std::array<double, 3>, 3> real_view_matrix(const view3d& view) {
    const auto camera = view.real_camera ? *view.real_camera : real_of(view.camera);
    const double k = zoom_factor(view);
    std::array<std::array<double, 3>, 3> v{};
    for (std::size_t r = 0; r < 3; ++r) {
        v[r][2] = k * camera[r][2];
        v[r][0] = 16384.0 * camera[r][0];
        double up = -16384.0 * camera[r][1];
        if (!view.wide_pixels)
            up *= 0.75;
        v[r][1] = up;
    }
    return v;
}

/// The cross product of two vectors.
std::array<double, 3> cross(const std::array<double, 3>& a, const std::array<double, 3>& b) {
    return {a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]};
}

/// The pixels of the picture the view's window covers.
render::rect window_pixels(const view3d& view, const paint_target& target) {
    const int k = std::max(1, target.per_unit);
    const int left = std::max(0, view.window.left * k), top = std::max(0, view.window.top * k);
    const int right = std::min(target.width, (view.window.right + 1) * k);
    const int bottom = std::min(target.height, (view.window.bottom + 1) * k);
    return {left, top, std::max(0, right - left), std::max(0, bottom - top)};
}

/// The whole number `v` as an `int`: the farthest one its way where it is past all of them, as a
/// point right before the eye can be, and 0 for what is no number.
int whole_of(double v) {
    constexpr double most = std::numeric_limits<int>::max() / 2;
    return std::isnan(v) ? 0 : static_cast<int>(std::clamp(v, -most, most));
}

/// Calls `put(pixel, wa, wb, wc)` for each pixel of the triangle (see `fill_triangle`) nearer than
/// what `depth` has there, which then has it: the pixel's four bytes and the weights of the
/// corners, whose sum is `area` (for a triangle of a positive area; one of a negative one has `b`
/// and `c` the other way about).
template <class Put>
void scan_triangle(screen_point a, screen_point b, screen_point c, const paint_target& target,
                   const render::rect& cut, std::vector<float>& depth, triangle_scan scan,
                   Put&& put) {
    auto edge = [](const screen_point& p, const screen_point& q, double x, double y) {
        return (q.x - p.x) * (y - p.y) - (q.y - p.y) * (x - p.x);
    };
    double area = edge(a, b, c.x, c.y);
    if (area == 0)
        return;
    if (area < 0) {
        std::swap(b, c);
        area = -area;
    }
    // (With y down and the area positive, an edge going up is a left edge, and one going left a
    // top edge.)
    const auto owns = [](const screen_point& p, const screen_point& q) {
        return q.y < p.y || (q.y == p.y && q.x < p.x);
    };
    const bool own_ab = owns(a, b), own_bc = owns(b, c), own_ca = owns(c, a);
    const int x0 = std::max(cut.x, whole_of(std::floor(std::min({a.x, b.x, c.x}))));
    const int x1 = std::min(cut.x + cut.w - 1, whole_of(std::ceil(std::max({a.x, b.x, c.x}))));
    const int y0 = std::max(cut.y, whole_of(std::floor(std::min({a.y, b.y, c.y}))));
    const int y1 = std::min(cut.y + cut.h - 1, whole_of(std::ceil(std::max({a.y, b.y, c.y}))));
    // The columns of a row the pixels' centres can pass an edge's test in: the test is
    // `(q.x - p.x) * (y - p.y) - (q.y - p.y) * (x - p.x) >= 0`, which is linear in x, so it holds
    // on one side of one column. The columns are taken a pixel wider each way than that, so
    // that the rounding of the test itself (which is made, as before, at every pixel left) cannot
    // put a pixel that passes outside them; an edge that is level (or nearly) or whose terms are
    // so large that the rounding could reach a pixel is given no columns to cut, and a row where
    // none are left is empty.
    const double reach =
        std::max({std::abs(static_cast<double>(x0)), std::abs(static_cast<double>(x1)), 1.0}) + 1;
    const auto narrow = [&](const screen_point& p, const screen_point& q, double py, double& lo,
                            double& hi) {
        const double rise = q.y - p.y, run = q.x - p.x;
        const double slope = -rise;
        if (!(std::abs(slope) >= 1e-6))
            return;
        const double magnitude = std::abs(run) * (std::abs(py) + std::abs(p.y)) +
                                 std::abs(rise) * (reach + std::abs(p.x));
        if (!(magnitude * 1e-12 <= std::abs(slope)))
            return; // (also where a term is not finite)
        const double offset = run * (py - p.y) + rise * p.x;
        const double column = -offset / slope - 0.5; // (the column whose centre is on the edge)
        if (slope > 0)
            lo = std::max(lo, std::floor(column) - 1);
        else
            hi = std::min(hi, std::ceil(column) + 1);
    };
    for (int y = y0; y <= y1; ++y) {
        int from = x0, to = x1;
        if (scan == triangle_scan::by_rows) {
            const double py = y + 0.5;
            double lo = x0, hi = x1;
            narrow(b, c, py, lo, hi);
            narrow(c, a, py, lo, hi);
            narrow(a, b, py, lo, hi);
            if (!(lo <= hi))
                continue;
            from = static_cast<int>(std::max<double>(lo, x0));
            to = static_cast<int>(std::min<double>(hi, x1));
        }
        for (int x = from; x <= to; ++x) {
            const double px = x + 0.5, py = y + 0.5;
            const double wa = edge(b, c, px, py), wb = edge(c, a, px, py), wc = edge(a, b, px, py);
            if (wa < 0 || wb < 0 || wc < 0)
                continue;
            if ((wa == 0 && !own_bc) || (wb == 0 && !own_ca) || (wc == 0 && !own_ab))
                continue;
            // (Tested as it is kept, a float: a face drawn twice in one place, as one seen from
            // both sides is, ties with itself and the one drawn first stays, as on the GPU. Tested
            // before it was rounded, the second won wherever the first had been rounded down,
            // and which showed changed from pixel to pixel and from frame to frame.)
            const auto d = static_cast<float>((wa * a.depth + wb * b.depth + wc * c.depth) / area);
            const auto i = static_cast<std::size_t>(y) * static_cast<std::size_t>(target.width) +
                           static_cast<std::size_t>(x);
            if (d <= depth[i])
                continue;
            depth[i] = d;
            put(target.rgba + i * 4, wa, wb, wc);
        }
    }
}

/// About the binary logarithm of `v` (above 0, to a tenth), from the parts of the float.
float about_log2(float v) {
    const auto bits = std::bit_cast<std::uint32_t>(v);
    return static_cast<float>(static_cast<int>(bits >> 23) - 127) +
           static_cast<float>(bits & 0x7FFFFFu) / 8388608.0f;
}

} // namespace

void fill_triangle(screen_point a, screen_point b, screen_point c,
                   const std::array<std::uint8_t, 3>& colour, const paint_target& target,
                   const render::rect& cut, std::vector<float>& depth, triangle_scan scan) {
    scan_triangle(a, b, c, target, cut, depth, scan, [&](std::uint8_t* p, double, double, double) {
        p[0] = colour[0], p[1] = colour[1], p[2] = colour[2], p[3] = 255;
    });
}

namespace {

/// `of` with its base colour multiplied by `tint`.
render::surface tinted(render::surface of, const std::array<float, 3>& tint) {
    for (std::size_t ch = 0; ch < 3; ++ch)
        of.colour[ch] *= tint[ch];
    return of;
}

/// A triangle of an evenly lit part with no pattern and no marking: the colour runs from corner to
/// corner as they are turned to the light. (What `render::patterned_colour` gives, for less: most
/// of a world's pixels on a computer with no graphics card.)
void fill_even_triangle(const screen_point& a, const screen_point& b, const screen_point& c,
                        const std::array<laid_corner, 3>& corners, const render::surface& of,
                        const paint_target& target, const render::rect& cut,
                        std::vector<float>& depth) {
    const auto steps = std::min(of.run.size(), render::most_run_steps);
    // (The run with its last entry once more, so that the last place has one after it.)
    std::array<std::array<float, 3>, render::most_run_steps + 1> run{};
    for (std::size_t n = 0; n <= steps; ++n)
        for (std::size_t ch = 0; ch < 3; ++ch)
            run[n][ch] = of.run[std::min(n, steps - 1)][ch];
    std::array<double, 3> near{}, turned{};
    for (std::size_t n = 0; n < 3; ++n)
        near[n] = corners[n].nearness, turned[n] = corners[n].towards * corners[n].nearness;
    scan_triangle(a, b, c, target, cut, depth, triangle_scan::by_rows,
                  [&](std::uint8_t* p, double wa, double wb, double wc) {
                      const double towards = (wa * turned[0] + wb * turned[1] + wc * turned[2]) /
                                             (wa * near[0] + wb * near[1] + wc * near[2]);
                      const auto along = static_cast<float>(render::run_place(steps, towards));
                      const auto low = static_cast<std::size_t>(along);
                      const float share = along - static_cast<float>(low);
                      for (std::size_t ch = 0; ch < 3; ++ch)
                          p[ch] = static_cast<std::uint8_t>(
                              run[low][ch] + (run[low + 1][ch] - run[low][ch]) * share + 0.5f);
                      p[3] = 255;
                  });
}

} // namespace

void fill_laid_triangle(screen_point a, screen_point b, screen_point c,
                        const std::array<laid_corner, 3>& corners, const laid_paint& paint,
                        const paint_target& target, const render::rect& cut,
                        std::vector<float>& depth) {
    if (paint.tint != std::array<float, 3>{1, 1, 1}) {
        auto of = tinted(*paint.of, paint.tint);
        auto plain = paint;
        plain.of = &of;
        plain.tint = {1, 1, 1};
        fill_laid_triangle(a, b, c, corners, plain, target, cut, depth);
        return;
    }
    auto laid = corners;
    if ((b.x - a.x) * (c.y - a.y) - (b.y - a.y) * (c.x - a.x) < 0) {
        std::swap(b, c);
        std::swap(laid[1], laid[2]);
    }
    if (paint.from_corners && !paint.pattern && !paint.mark && paint.lit && !paint.of->lamp &&
        !paint.of->run.empty()) {
        fill_even_triangle(a, b, c, laid, *paint.of, target, cut, depth);
        return;
    }
    // What is in proportion on the picture: one over the depth, and each place times that. The
    // weights grow evenly across and down, so these do too.
    // (One over the depth, three places, two of the marking, how far it is turned to the light.)
    constexpr std::size_t values = 7;
    std::array<std::array<double, values>, 3> at{};
    for (std::size_t n = 0; n < 3; ++n) {
        const auto& k = laid[n];
        at[n] = {k.nearness,
                 k.on[0] * k.nearness,
                 k.on[1] * k.nearness,
                 k.on[2] * k.nearness,
                 k.mark[0] * k.nearness,
                 k.mark[1] * k.nearness,
                 k.towards * k.nearness};
    }
    const std::array<double, 3> across{b.y - c.y, c.y - a.y, a.y - b.y};
    const std::array<double, 3> down{c.x - b.x, a.x - c.x, b.x - a.x};
    std::array<double, values> by_x{}, by_y{};
    for (std::size_t n = 0; n < 3; ++n)
        for (std::size_t v = 0; v < values; ++v)
            by_x[v] += across[n] * at[n][v], by_y[v] += down[n] * at[n][v];
    const bool round = paint.lay != render::pattern_lay::faces;
    using what = render::pattern::kind;
    scan_triangle(
        a, b, c, target, cut, depth, triangle_scan::by_rows,
        [&](std::uint8_t* p, double wa, double wb, double wc) {
            const auto sum = [&](std::size_t v) {
                return wa * at[0][v] + wb * at[1][v] + wc * at[2][v];
            };
            const double whole = 1 / sum(0);
            const auto place = [&](std::size_t v) { return sum(v) * whole; };
            // (How far the place moves from a pixel to the next, across and down.)
            const auto moves = [&](std::size_t v, double here) {
                return std::array<double, 2>{(by_x[v] - here * by_x[0]) * whole,
                                             (by_y[v] - here * by_y[0]) * whole};
            };
            // The smaller copy that has about a pixel of its own to one of the picture.
            const auto level = [](double x2, double y2) {
                const auto most = static_cast<float>(std::max(x2, y2));
                return most > 1.0f ? about_log2(most) / 2 : 0.0f;
            };
            const auto towards = paint.from_corners ? std::optional(place(6)) : paint.towards;
            float detail = 0;
            render::pattern_value over{};
            if (paint.pattern) {
                const auto& pattern = *paint.pattern;
                const double wide = pattern.width(), high = pattern.height();
                render::pattern_value found{};
                const std::array<double, 3> on{place(1), place(2), round ? place(3) : 0};
                const auto mu = moves(1, on[0]), mv = moves(2, on[1]);
                if (round) {
                    const auto mw = moves(3, on[2]);
                    const double along =
                        std::max({std::abs(on[0]), std::abs(on[1]), std::abs(on[2]), 1e-9});
                    const double scale = wide / (2 * along);
                    const auto moved = [&](std::size_t k) {
                        return (mu[k] * mu[k] + mv[k] * mv[k] + mw[k] * mw[k]) * scale * scale;
                    };
                    found = render::sample_round(
                        pattern, static_cast<float>(on[0]), static_cast<float>(on[1]),
                        static_cast<float>(on[2]), level(moved(0), moved(1)));
                } else {
                    const auto moved = [&](std::size_t k) {
                        return mu[k] * mu[k] * wide * wide + mv[k] * mv[k] * high * high;
                    };
                    found = render::sample(pattern, static_cast<float>(on[0] - std::floor(on[0])),
                                           static_cast<float>(on[1] - std::floor(on[1])),
                                           level(moved(0), moved(1)));
                }
                if (pattern.what == what::detail)
                    detail = found[0] * paint.strength *
                             (paint.from_corners && paint.lay == render::pattern_lay::round
                                  ? static_cast<float>(std::clamp(*towards * 4, 0.0, 1.0))
                                  : 1.0f);
                else
                    over = found;
            }
            if (paint.mark) {
                const std::array<double, 2> on{place(4), place(5)};
                const auto mu = moves(4, on[0]), mv = moves(5, on[1]);
                const double wide = paint.mark->width(), high = paint.mark->height();
                const auto moved = [&](std::size_t k) {
                    return mu[k] * mu[k] * wide * wide + mv[k] * mv[k] * high * high;
                };
                const auto mark =
                    render::sample(*paint.mark, static_cast<float>(on[0]),
                                   static_cast<float>(on[1]), level(moved(0), moved(1)));
                for (std::size_t ch = 0; ch < 4; ++ch)
                    over[ch] =
                        mark[ch] * paint.mark_share + over[ch] * (1 - mark[3] * paint.mark_share);
            }
            const auto colour =
                render::patterned_colour(*paint.of, paint.lit, towards, detail, over);
            p[0] = colour[0], p[1] = colour[1], p[2] = colour[2], p[3] = 255;
        });
}

namespace {

/// Whether a part can be drawn: whole triangles, each index one of its points. Both painters
/// leave out a part that is not.
bool well_formed(const mesh_model::part& part) {
    if (part.points.empty() || part.indices.empty() || part.indices.size() % 3 != 0)
        return false;
    return std::all_of(part.indices.begin(), part.indices.end(),
                       [&](std::uint32_t i) { return i < part.points.size(); });
}

/// A fingerprint of a model: its sizes, colours and a sample of its points, enough to tell that
/// another model has taken the place of one uploaded (without reading every point each frame).
std::uint64_t shape_of(const mesh_model& model) {
    std::uint64_t h = 1469598103934665603ull;
    const auto mix = [&](std::uint64_t v) {
        for (int b = 0; b < 8; ++b) {
            h ^= (v >> (8 * b)) & 0xFF;
            h *= 1099511628211ull;
        }
    };
    const auto mix_float = [&](float f) {
        std::uint32_t bits = 0;
        std::memcpy(&bits, &f, sizeof bits);
        mix(bits);
    };
    mix(model.parts.size());
    mix(model.textures.size());
    mix(model.patterns.size());
    if (model.ball) {
        mix_float(*model.ball);
        mix_float(model.ball_night);
        // (A ball's picture may be all that another has changed.)
        // (One in full colour has four bytes to a pixel: as many of its pixels are looked at, in
        // every channel by turns, as this is done for each picture drawn.)
        const auto& front = model.textures.front();
        const std::size_t apart = ball_in_colour(front) ? 3989 : 997;
        for (std::size_t at = 0; at < front.pixels.size(); at += apart)
            mix(front.pixels[at]);
    }
    for (const auto& t : model.textures) {
        mix(static_cast<std::uint64_t>(t.width));
        mix(static_cast<std::uint64_t>(t.height));
    }
    for (const auto& part : model.parts) {
        mix(part.points.size());
        mix(part.indices.size());
        mix(static_cast<std::uint64_t>(part.texture + 1));
        mix(static_cast<std::uint64_t>(part.pattern + 1) << 32 |
            static_cast<std::uint64_t>(part.mark + 1));
        for (const float c : part.colour)
            mix_float(c);
        mix(part.run.size() << 1 | (part.smooth ? 1u : 0u));
        for (const auto& c : part.run)
            mix((std::uint64_t{c[0]} << 16) | (std::uint64_t{c[1]} << 8) | c[2]);
        for (const std::size_t at :
             {std::size_t{0}, part.points.size() / 2, part.points.size() - 1})
            if (at < part.points.size()) {
                const auto& v = part.points[at];
                for (const float f : {v.x, v.y, v.z, v.u, v.v, v.s, v.t})
                    mix_float(f);
            }
        for (const std::size_t at :
             {std::size_t{0}, part.indices.size() / 2, part.indices.size() - 1})
            if (at < part.indices.size())
                mix(part.indices[at]);
    }
    return h;
}

/// Whether a triangle (its corners `at`, its points' normals summed to `facing`, all in model
/// space) is turned to `eye`, as mesh.vert takes it; one with no normals is.
bool turned_to(const std::array<double, 3>& eye, const std::array<std::array<double, 3>, 3>& at,
               const std::array<double, 3>& facing) {
    double sum = 0;
    for (std::size_t c = 0; c < 3; ++c)
        sum += facing[c] * (eye[c] - (at[0][c] + at[1][c] + at[2][c]) / 3);
    return sum >= 0;
}

/// How far past the window's edges, in pixels, a model's box is still taken to reach into it.
constexpr double cut_margin = 2.0;

/// Each side of what can be seen of `cut` where `place` is, as `w . camera + w[3] >= 0`.
std::array<std::array<double, 4>, 5> sides_of(const mesh_placement& place,
                                              const render::rect& cut) {
    const double unit = place.per_unit, focal = place.focal;
    const double left = (cut.x - cut_margin) / unit, right = (cut.x + cut.w + cut_margin) / unit;
    const double top = (cut.y - cut_margin) / unit, bottom = (cut.y + cut.h + cut_margin) / unit;
    return {{
        {0, 0, 1, -near_depth},
        {focal, 0, place.centre_x - left, 0},
        {-focal, 0, right - place.centre_x, 0},
        {0, focal, place.centre_y - top, 0},
        {0, -focal, bottom - place.centre_y, 0},
    }};
}

/// Whether nothing of `model`, placed so, can fall inside `cut`: its box is wholly beyond one of
/// the window's edges, or wholly nearer than the original draws. A model with no box is never. (Its
/// lamps' glows need no margin of their own: a glow is drawn only for a lamp whose middle and
/// whose colour are inside `cut`: see `for_lamps` and `lamps_in_sight`.)
bool wholly_outside(const mesh_model& model, const mesh_placement& place, const render::rect& cut) {
    if (!model.box)
        return false;
    for (const auto& w : sides_of(place, cut)) {
        double most = w[3];
        for (std::size_t c = 0; c < 3; ++c)
            most += w[c] * place.centre[c];
        for (std::size_t r = 0; r < 3; ++r) {
            double rise = 0;
            for (std::size_t c = 0; c < 3; ++c)
                rise += place.axes[r][c] * w[c];
            most += rise * (rise > 0 ? model.box->hi[r] : model.box->lo[r]);
        }
        if (most < 0)
            return true;
    }
    return false;
}

/// Which way round the faces of `model`, placed so, are turned to the eye where its faces turned
/// away are left out: 1 where the placing keeps the model's hand, -1 where it mirrors it, 0 where
/// no face is left out (the model is not closed, some of its box is nearer than the original draws,
/// or it is placed flat).
int culled_hand(const mesh_model& model, const mesh_placement& place) {
    if (!model.closed || !model.box)
        return 0;
    double nearest = place.centre[2];
    for (std::size_t r = 0; r < 3; ++r)
        nearest +=
            std::min(place.axes[r][2] * model.box->lo[r], place.axes[r][2] * model.box->hi[r]);
    if (!(nearest >= near_depth))
        return 0;
    const auto side = cross(place.axes[1], place.axes[2]);
    const double volume =
        place.axes[0][0] * side[0] + place.axes[0][1] * side[1] + place.axes[0][2] * side[2];
    return volume > 0 ? 1 : volume < 0 ? -1 : 0;
}

/// Whether a face with the corners `at` (model space), anticlockwise as seen from its front, shows
/// its back to `eye`, or neither side.
bool turned_away(const std::array<double, 3>& eye, const std::array<std::array<double, 3>, 3>& at) {
    const auto normal = cross({at[1][0] - at[0][0], at[1][1] - at[0][1], at[1][2] - at[0][2]},
                              {at[2][0] - at[0][0], at[2][1] - at[0][1], at[2][2] - at[0][2]});
    return !(normal[0] * (eye[0] - at[0][0]) + normal[1] * (eye[1] - at[0][1]) +
                 normal[2] * (eye[2] - at[0][2]) >
             0);
}

/// The pattern of a part of `model` (null: none that can be drawn).
const render::pattern* pattern_of(const mesh_model& model, const mesh_model::part& part) {
    return part.pattern >= 0 && static_cast<std::size_t>(part.pattern) < model.patterns.size()
               ? model.patterns[static_cast<std::size_t>(part.pattern)].get()
               : nullptr;
}
/// And its marking.
const render::pattern* mark_of(const mesh_model& model, const mesh_model::part& part) {
    return part.mark >= 0 && static_cast<std::size_t>(part.mark) < model.patterns.size()
               ? model.patterns[static_cast<std::size_t>(part.mark)].get()
               : nullptr;
}

/// The strength of the pattern of `part` in a view that is `lit` or not: past 1 it goes over more
/// than one colour of a run, and where the plain colour is drawn there is no run to go along (it
/// would come out black and white).
float strength_of(const mesh_model::part& part, bool lit) {
    return part.stepped(lit) ? part.strength : std::min(part.strength, 1.0f);
}

/// How much of a world's pattern shows where it is turned `towards` its light: less and less
/// towards the night, as pattern.glsl has it.
float lit_share(double towards) {
    return static_cast<float>(std::clamp(towards * 4, 0.0, 1.0));
}

/// And of a sun's where it is turned to the eye by the cosine `turned`: less and less towards its
/// edge.
float sun_share(double turned) {
    return static_cast<float>(std::clamp(turned * 2 - 0.2, 0.0, 1.0));
}

/// The level of a ball's picture to draw it from, placed so: the smallest with two pixels of a
/// side to each pixel of the ball's radius on the picture (about one of the picture's to one of its
/// own at its middle), else the largest.
std::size_t ball_level(const mesh_model& model, const mesh_placement& place) {
    double across = 0;
    for (const auto& axis : place.axes)
        across += axis[0] * axis[0];
    const double radius = place.centre[2] > near_depth
                              ? static_cast<double>(place.focal) * place.per_unit * *model.ball *
                                    std::sqrt(across) / place.centre[2]
                              : std::numeric_limits<double>::infinity();
    std::size_t level = model.textures.size() - 1;
    while (level > 0 && ball_side_of(model.textures[level]) < 2 * radius)
        --level;
    return level;
}

/// Draws a ball (`mesh_model::ball`) placed so: at each pixel of `cut` whose ray meets it, the
/// colour its picture has there in the tone of how far it faces the light (or, of a picture in full
/// colour, as much of it as that light shows), where it is the nearest.
void paint_ball(const mesh_model& model, const mesh_placement& place, const paint_target& target,
                const render::rect& cut, std::vector<float>& depth) {
    using vec = std::array<double, 3>;
    const auto& a = place.axes;
    const std::array<vec, 3> minors{cross(a[1], a[2]), cross(a[2], a[0]), cross(a[0], a[1])};
    const double volume = a[0][0] * minors[0][0] + a[0][1] * minors[0][1] + a[0][2] * minors[0][2];
    if (volume == 0 || model.textures.empty())
        return;
    // (A ray from the eye through the camera's (x, y, 1) is, in model space, `x * of[0] + y * of[1]
    // + of[2]`: the rows of the axes' inverse; how far along it is the camera's depth.)
    std::array<vec, 3> of{};
    for (std::size_t c = 0; c < 3; ++c)
        for (std::size_t r = 0; r < 3; ++r)
            of[c][r] = minors[r][c] / volume;
    const auto dot = [](const vec& p, const vec& q) {
        return p[0] * q[0] + p[1] * q[1] + p[2] * q[2];
    };
    const double radius = *model.ball;
    const vec eye = place.eye;
    const double outside = dot(eye, eye) - radius * radius;
    if (!(outside > 0))
        return; // (the eye is inside it)
    const auto& level = model.textures[ball_level(model, place)];
    const bool in_colour = ball_in_colour(level);
    const bool lit = place.light != std::array<float, 3>{};
    const vec light{place.light[0], place.light[1], place.light[2]};
    const double step = 1.0 / (static_cast<double>(place.focal) * place.per_unit);
    vec across{};
    for (std::size_t k = 0; k < 3; ++k)
        across[k] = of[0][k] * step;
    const auto* const pattern = pattern_of(model, model.parts.front());
    const bool sun = model.parts.front().lay == render::pattern_lay::sun;
    const float strength =
        pattern ? model.parts.front().strength * static_cast<float>(place.patterned) : 0;
    for (int y = cut.y; y < cut.y + cut.h; ++y) {
        const double dy = ((y + 0.5) / place.per_unit - place.centre_y) / place.focal;
        const double dx = ((0.5) / place.per_unit - place.centre_x) / place.focal;
        // (The ray of the row's pixel `x` is `first + x * across`.)
        vec first{};
        for (std::size_t k = 0; k < 3; ++k)
            first[k] = dx * of[0][k] + dy * of[1][k] + of[2][k];
        // (It meets the ball where `(eye . ray)^2 - outside * ray . ray >= 0`, a quadratic in x.)
        const double b0 = dot(eye, first), b1 = dot(eye, across);
        const double qa = b1 * b1 - outside * dot(across, across);
        const double qb = b0 * b1 - outside * dot(first, across);
        const double qc = b0 * b0 - outside * dot(first, first);
        int from = cut.x, to = cut.x + cut.w - 1;
        if (qa < 0) {
            const double under = qb * qb - qa * qc;
            if (!(under >= 0))
                continue;
            const double root = std::sqrt(under);
            const double lo = (-qb + root) / qa, hi = (-qb - root) / qa;
            if (!(hi >= from && lo <= to))
                continue;
            from = std::max(from, static_cast<int>(std::floor(std::max(lo, 0.0))));
            to = std::min(to, static_cast<int>(std::ceil(std::min(hi, static_cast<double>(to)))));
        }
        for (int x = from; x <= to; ++x) {
            const vec ray{first[0] + x * across[0], first[1] + x * across[1],
                          first[2] + x * across[2]};
            const double length = dot(ray, ray), towards = dot(eye, ray);
            const double under = towards * towards - length * outside;
            if (!(under >= 0))
                continue;
            const double t = (-towards - std::sqrt(under)) / length;
            if (!(t >= near_depth))
                continue;
            const auto d = static_cast<float>(near_depth / t * place.nearer);
            const auto i = static_cast<std::size_t>(y) * static_cast<std::size_t>(target.width) +
                           static_cast<std::size_t>(x);
            if (d <= depth[i])
                continue;
            depth[i] = d;
            const vec at{eye[0] + t * ray[0], eye[1] + t * ray[1], eye[2] + t * ray[2]};
            const double facing = lit ? dot(at, light) / radius : 1;
            // (Evenly from tone to tone: a world's light has no bands.)
            auto along = static_cast<float>(lit ? render::run_place(ball_tones, facing)
                                                : static_cast<double>(ball_tones - 1));
            // (The picture's axes are the file's: half a turn about the up axis from the game's.)
            if (strength > 0 && along > 0) {
                // (A pixel's way along the ball, in pixels of the pattern: longer where the ball
                // turns away.)
                const double leans = -dot(at, ray) / (radius * std::sqrt(length));
                const double texels = t * std::sqrt(dot(across, across)) / radius /
                                      std::max(0.05, leans) * pattern->width() * 0.5;
                const float detail =
                    render::sample_round(*pattern, static_cast<float>(at[0]),
                                         static_cast<float>(at[1]), static_cast<float>(at[2]),
                                         texels > 1 ? about_log2(static_cast<float>(texels))
                                                    : 0)[0] *
                    strength * (sun ? sun_share(leans) : lit_share(facing));
                along = std::clamp(along + detail, std::min(1.0f, along),
                                   static_cast<float>(ball_tones - 1));
            }
            auto* p = target.rgba + i * 4;
            p[3] = 255;
            if (in_colour) {
                const auto full = ball_full_colour(level, -at[0], at[1], -at[2]);
                const float shown = ball_light(along, model.ball_night);
                for (std::size_t ch = 0; ch < 3; ++ch)
                    p[ch] = static_cast<std::uint8_t>(
                        std::lround(static_cast<float>(full[ch]) * shown));
                continue;
            }
            const auto low = static_cast<std::size_t>(along);
            const float share = along - static_cast<float>(low);
            auto colour = ball_colour(level, -at[0], at[1], -at[2], low);
            if (share > 0) {
                const auto next = ball_colour(level, -at[0], at[1], -at[2], low + 1);
                for (std::size_t ch = 0; ch < 3; ++ch)
                    colour[ch] = static_cast<std::uint8_t>(std::lround(
                        static_cast<float>(colour[ch]) +
                        (static_cast<float>(next[ch]) - static_cast<float>(colour[ch])) * share));
            }
            p[0] = colour[0], p[1] = colour[1], p[2] = colour[2];
        }
    }
}

/// What a triangle with a pattern or a marking is painted with, and its corners.
struct laid_piece {
    laid_paint paint;
    std::array<laid_corner, 3> corners{};
};

/// The corner `k` of the way from `a` to `b`.
laid_corner between(const laid_corner& a, const laid_corner& b, double k) {
    laid_corner out;
    for (std::size_t n = 0; n < out.on.size(); ++n)
        out.on[n] = a.on[n] + (b.on[n] - a.on[n]) * k;
    for (std::size_t n = 0; n < out.mark.size(); ++n)
        out.mark[n] = a.mark[n] + (b.mark[n] - a.mark[n]) * k;
    out.towards = a.towards + (b.towards - a.towards) * k;
    return out;
}

/// How much of a sun's pattern shows on the face with the corners `at`, seen from `eye` (all in
/// model space): less and less towards the edge of the sun, as pattern.glsl has it.
float edge_share(const std::array<double, 3>& eye, const std::array<std::array<double, 3>, 3>& at) {
    double turned = 0, out2 = 0, away2 = 0;
    for (std::size_t k = 0; k < 3; ++k) {
        const double middle = (at[0][k] + at[1][k] + at[2][k]) / 3, way = eye[k] - middle;
        turned += middle * way, out2 += middle * middle, away2 += way * way;
    }
    const double lengths = std::sqrt(out2 * away2);
    return lengths > 0 ? sun_share(turned / lengths) : 0;
}

/// The glass of a lamp turned down, as it is drawn.
struct dimmed_glass {
    render::surface of;
    /// The part of its light that is its own; the rest is what falls on it.
    float own = 0;
};

/// The part of its colour the glass of a lamp that is out has left.
constexpr float unlit_share = 0.25f;
/// The level, in per cent, from which a glass shines by itself alone.
constexpr int shining_from = 10;

/// `glass` at `level` per cent, under 100. Out, it is dark and shaded as the hull about it is. Up
/// to `shining_from` its own light takes the place of what falls on it; from there it shines
/// evenly, brighter with the level up to its full colour at 100. There is no step anywhere.
dimmed_glass glass_at(const render::surface& glass, int level) {
    dimmed_glass out;
    float share = unlit_share;
    if (level < shining_from) {
        out.own = static_cast<float>(std::max(level, 0)) / shining_from;
    } else {
        out.of.lamp = true;
        out.own = 1;
        share +=
            (1 - unlit_share) * static_cast<float>(level - shining_from) / (100 - shining_from);
    }
    for (std::size_t ch = 0; ch < 3; ++ch)
        out.of.colour[ch] = std::clamp(glass.colour[ch], 0.0f, 1.0f) * share;
    out.of.colour[3] = glass.colour[3];
    return out;
}

/// How the glow about a glass at `level` per cent is drawn, of a model whose glows are `look`: from
/// none where the glass begins to shine by itself to all of it at 100.
render::glow_look glow_at(render::glow_look look, int level) {
    if (level < 100)
        look.strength = look.strength * std::max(0, level - shining_from) / (100 - shining_from);
    return look;
}

/// Calls `fill(a, b, c, colour, laid)` for each triangle to be filled of the triangles `first` to
/// `last - 1` of `part` (a well formed one) of a model placed so, in their order: those turned
/// away left out where `cull` says, those reaching nearer than the original draws cut there.
/// `laid` is what one with a pattern or a marking is painted with (null: in its colour).
template <class Fill>
void part_triangles(const mesh_model& model, const mesh_model::part& part,
                    const mesh_placement& place, bool lit, bool cull, std::size_t first,
                    std::size_t last, Fill&& fill) {
    const int level = place.level_of(part);
    const bool dimmed = level < 100;
    const auto glass = dimmed ? glass_at(part, level) : dimmed_glass{};
    const render::surface& whole = dimmed ? glass.of : part;
    // (A part with a picture has a colour for each face: `mesh_model::part::faces`.)
    const bool by_face = part.faces.size() == part.indices.size() / 3;
    render::surface of_face = by_face ? whole : render::surface{};
    const render::surface& shown = by_face ? of_face : whole;
    laid_piece laid;
    laid.paint.of = &part;
    laid.paint.lay = part.lay;
    laid.paint.lit = lit;
    if (place.details && !dimmed) {
        laid.paint.pattern = pattern_of(model, part);
        if (laid.paint.pattern && laid.paint.pattern->what == render::pattern::kind::detail &&
            !(place.patterned > 0))
            laid.paint.pattern = nullptr;
        if (place.patterned > 0)
            laid.paint.mark = mark_of(model, part);
        laid.paint.mark_share = static_cast<float>(place.patterned);
    }
    // (Lit evenly, a face is painted pixel by pixel as one with a pattern is.)
    laid.paint.from_corners = shown.smooth && shown.stepped(lit);
    const bool wears = laid.paint.pattern || laid.paint.mark || laid.paint.from_corners;
    for (std::size_t t = first * 3; t < last * 3 && t + 2 < part.indices.size(); t += 3) {
        std::array<std::array<double, 3>, 3> cam{};
        std::array<std::array<double, 3>, 3> at{};
        std::array<double, 3> facing{};
        bool behind = false, ahead = false;
        if (by_face && part.faces[t / 3][3] < 0.5f)
            continue; // (cut out of it)
        for (std::size_t n = 0; n < 3; ++n) {
            const auto& p = part.points[part.indices[t + n]];
            at[n] = {p.x, p.y, p.z};
            facing = {facing[0] + p.nx, facing[1] + p.ny, facing[2] + p.nz};
        }
        if (cull && turned_away(place.eye, at))
            continue;
        for (std::size_t n = 0; n < 3; ++n) {
            const auto& p = part.points[part.indices[t + n]];
            cam[n] = place.camera_of({p.x, p.y, p.z});
            (cam[n][2] < near_depth ? behind : ahead) = true;
        }
        if (!ahead)
            continue; // (a triangle wholly nearer than the original draws is left out)
        // (The light amount: how far the face is turned to the light. Its colour follows from
        // that: see `render::surface`.)
        std::optional<double> towards;
        if (lit && !shown.lamp) {
            auto normal = cross({at[1][0] - at[0][0], at[1][1] - at[0][1], at[1][2] - at[0][2]},
                                {at[2][0] - at[0][0], at[2][1] - at[0][1], at[2][2] - at[0][2]});
            const double length =
                std::sqrt(normal[0] * normal[0] + normal[1] * normal[1] + normal[2] * normal[2]);
            if (length > 0) {
                // (Turned to face the way its points' normals do.)
                const double sense =
                    normal[0] * facing[0] + normal[1] * facing[1] + normal[2] * facing[2];
                towards = (normal[0] * place.light[0] + normal[1] * place.light[1] +
                           normal[2] * place.light[2]) /
                          length * (sense < 0 ? -1 : 1);
            }
        }
        if (by_face)
            for (std::size_t ch = 0; ch < 3; ++ch)
                of_face.colour[ch] = whole.colour[ch] * part.faces[t / 3][ch];
        std::array<std::uint8_t, 3> colour = render::face_colour(shown, lit, towards);
        if (dimmed && !shown.lamp) {
            const auto full = render::face_colour(shown, false, std::nullopt);
            for (std::size_t ch = 0; ch < 3; ++ch)
                colour[ch] = static_cast<std::uint8_t>(std::lround(
                    static_cast<float>(colour[ch]) +
                    (static_cast<float>(full[ch]) - static_cast<float>(colour[ch])) * glass.own));
        }
        std::array<laid_corner, 3> worn{};
        if (wears) {
            laid.paint.towards = towards;
            if (by_face)
                laid.paint.tint = {part.faces[t / 3][0], part.faces[t / 3][1],
                                   part.faces[t / 3][2]};
            laid.paint.strength = strength_of(part, lit) * static_cast<float>(place.patterned);
            if (part.lay == render::pattern_lay::round && towards && !laid.paint.from_corners)
                laid.paint.strength *= lit_share(*towards);
            if (part.lay == render::pattern_lay::sun)
                laid.paint.strength *= edge_share(place.eye, at);
            for (std::size_t n = 0; n < 3; ++n) {
                const auto& p = part.points[part.indices[t + n]];
                worn[n].on = part.lay == render::pattern_lay::faces
                                 ? std::array<double, 3>{p.s, p.t, 0}
                                 : at[n];
                worn[n].mark = {p.u, p.v};
                worn[n].towards =
                    p.nx * place.light[0] + p.ny * place.light[1] + p.nz * place.light[2];
            }
        }
        // (A triangle reaching nearer than the original draws is cut at that depth, so that
        // what is in front of it is still drawn.)
        std::array<std::array<double, 3>, 4> poly{cam[0], cam[1], cam[2]};
        std::array<laid_corner, 4> poly_worn{worn[0], worn[1], worn[2]};
        std::size_t sides = 3;
        if (behind) {
            std::array<std::array<double, 3>, 4> kept{};
            std::array<laid_corner, 4> kept_worn{};
            sides = 0;
            for (std::size_t n = 0; n < 3; ++n) {
                const auto& from = cam[n];
                const auto& to = cam[(n + 1) % 3];
                const bool from_in = from[2] >= near_depth, to_in = to[2] >= near_depth;
                if (from_in)
                    kept_worn[sides] = worn[n], kept[sides++] = from;
                if (from_in != to_in) {
                    const double k = (near_depth - from[2]) / (to[2] - from[2]);
                    if (wears)
                        kept_worn[sides] = between(worn[n], worn[(n + 1) % 3], k);
                    kept[sides++] = {from[0] + k * (to[0] - from[0]),
                                     from[1] + k * (to[1] - from[1]), near_depth};
                }
            }
            poly = kept;
            poly_worn = kept_worn;
        }
        std::array<screen_point, 4> corners{};
        // (A raised part is tested nearer by its layers: see `raised_depth`. The depth is 1 at
        // the nearest the original draws and 0 far away, kept so in a float whose steps are
        // as fine as the depth is small: see `screen_point`.)
        const double raise = part.raised != 0 && turned_to(place.eye, at, facing)
                                 ? std::min(part.raised, most_raised) * raised_depth
                                 : 0;
        for (std::size_t n = 0; n < sides; ++n) {
            const auto where = place.on_picture(poly[n]);
            const double z = where[2];
            corners[n] = {where[0], where[1], (near_depth / z + raise) * place.nearer};
            // (The true depth, not the raised one.)
            poly_worn[n].nearness = near_depth / z;
        }
        for (std::size_t n = 2; n < sides; ++n) {
            if (wears)
                laid.corners = {poly_worn[0], poly_worn[n - 1], poly_worn[n]};
            fill(corners[0], corners[n - 1], corners[n], colour, wears ? &laid : nullptr);
        }
    }
}

/// Whether the model's parts are lit, and whether its faces turned away are left out.
std::pair<bool, bool> lit_and_culled(const mesh_model& model, const mesh_placement& place) {
    return {place.light != std::array<float, 3>{}, culled_hand(model, place) != 0};
}

/// Draws `model` placed so on `target`'s RGBA picture, flat-shaded, inside `cut`.
void paint_flat(const mesh_model& model, const mesh_placement& place, const paint_target& target,
                const render::rect& cut, std::vector<float>& depth) {
    if (wholly_outside(model, place, cut))
        return;
    if (model.ball) {
        paint_ball(model, place, target, cut, depth);
        return;
    }
    const auto [lit, cull] = lit_and_culled(model, place);
    for (const auto& part : model.parts)
        if (well_formed(part))
            part_triangles(model, part, place, lit, cull, 0, part.indices.size() / 3,
                           [&](const screen_point& a, const screen_point& b, const screen_point& c,
                               const std::array<std::uint8_t, 3>& colour, const laid_piece* laid) {
                               if (laid)
                                   fill_laid_triangle(a, b, c, laid->corners, laid->paint, target,
                                                      cut, depth);
                               else
                                   fill_triangle(a, b, c, colour, target, cut, depth);
                           });
}

/// The four bytes of the pixel at `x`, `y` of the target's RGBA picture.
std::uint8_t* pixel_at(const paint_target& target, int x, int y) {
    return target.rgba + (static_cast<std::size_t>(y) * static_cast<std::size_t>(target.width) +
                          static_cast<std::size_t>(x)) *
                             4;
}

/// A lamp's size in whole pixels as its glow takes it: at least 2, and held to what a disc can
/// reach (a lamp at the eye can be projected as large as any number).
int glow_size(double size) {
    return static_cast<int>(std::clamp(std::lround(std::min(size, 1e9)), 2L,
                                       static_cast<long>(render::most_glow_radius)));
}

/// How fast the plane of a triangle comes toward the eye or goes from it on the picture: the change
/// of one over its depth in the camera's space for each pixel across it (which is the same all over
/// it), its corners `at` as `mesh_placement::project` gives them; and twice its area there. A
/// triangle seen edge on has none of either.
struct plane_slope {
    double slope = 0, area = 0;
};
plane_slope slope_of(const std::array<std::array<double, 3>, 3>& at) {
    const double ax = at[1][0] - at[0][0], ay = at[1][1] - at[0][1];
    const double bx = at[2][0] - at[0][0], by = at[2][1] - at[0][1];
    const double area = ax * by - ay * bx;
    if (area == 0)
        return {};
    const double a = 1 / at[1][2] - 1 / at[0][2], b = 1 / at[2][2] - 1 / at[0][2];
    return {std::hypot(a * by - b * ay, b * ax - a * bx) / std::abs(area), std::abs(area)};
}

/// The depth (as `screen_point` has it) of the glow of a lamp of `size` pixels, its middle at depth
/// `z` of the camera's space and its plane of `slope`: what is drawn on a pixel nearer than this
/// hides the glow there. It is the nearest the lamp's plane comes as far off as the glow reaches,
/// and `glow_clearance` times that reach nearer, so that the surface the lamp is on is lit all
/// about it and what stands in front of it is not.
float glow_depth(const mesh_placement& place, double z, double slope, double size,
                 const render::glow_look& look) {
    double across = 0, away = 0;
    for (const auto& axis : place.axes)
        across += axis[0] * axis[0], away += axis[2] * axis[2];
    if (!(across > 0))
        return 1;
    const double pixels = render::glow_disc(glow_size(size), 0, look)[0];
    const double reach =
        pixels * z / (static_cast<double>(place.focal) * place.per_unit) * std::sqrt(away / across);
    const double plane = std::min(pixels * slope * z * z, steepest_lamp * reach);
    const double front = z - plane - glow_clearance * reach;
    return front > near_depth ? static_cast<float>(near_depth / front * place.nearer) : 1.0f;
}

/// The pixels a lamp is looked for at: four of them.
using sight_pixels = std::array<std::array<int, 2>, 4>;

/// Calls `seen(colour, cx, cy, depth, size, sights, look)` for each lamp of `model` placed so whose
/// middle's pixel (`cx`, `cy`) is inside `cut`: the lamp's colour, the pixel, the depth of its glow
/// (see `glow_depth`), its size in pixels and the pixels it is in sight at where one of them shows
/// its colour. A lamp is a triangle of a lamp's part, its middle the mean of its corners (the pixel
/// it is in sight at), its size the farthest of them from it; or, where the part's triangles are
/// taken in lamps (`glow_each_lamp`), each of those, its middle the middle of the box about it, its
/// size the farthest of the box's corners from that, and the pixels it is in sight at those of the
/// points on its faces that land inside `cut` (its middle where none does). A lamp with a corner
/// nearer than the original draws is left out. The work is a lamp's, not its triangles', for a lamp
/// taken as one.
template <class Seen>
void for_lamps(const mesh_model& model, const mesh_placement& place, const render::rect& cut,
               Seen&& seen) {
    if (wholly_outside(model, place, cut))
        return;
    const auto inside = [&](int cx, int cy) {
        return cx >= cut.x && cy >= cut.y && cx < cut.x + cut.w && cy < cut.y + cut.h;
    };
    for (const auto& part : model.parts) {
        if (!part.lamp || !well_formed(part))
            continue;
        const int level = place.level_of(part);
        const auto look = glow_at(model.glows, level);
        if (look.strength <= 0)
            continue;
        const auto glass = level < 100 ? glass_at(part, level).of.colour : part.colour;
        std::array<std::uint8_t, 3> colour{};
        for (std::size_t ch = 0; ch < 3; ++ch)
            colour[ch] =
                static_cast<std::uint8_t>(std::lround(std::clamp(glass[ch], 0.0f, 1.0f) * 255.0f));
        if (!part.lamps.empty()) {
            // (One glow a lamp.)
            for (const auto& lamp : part.lamps) {
                const auto& lo = lamp.lo;
                const auto& hi = lamp.hi;
                const auto middle =
                    place.project({(lo[0] + hi[0]) / 2, (lo[1] + hi[1]) / 2, (lo[2] + hi[2]) / 2});
                if (!middle)
                    continue;
                double size = 0;
                bool shown = true;
                for (int corner = 0; corner < 8 && shown; ++corner) {
                    const auto where =
                        place.project({corner & 1 ? hi[0] : lo[0], corner & 2 ? hi[1] : lo[1],
                                       corner & 4 ? hi[2] : lo[2]});
                    shown = where.has_value();
                    if (shown)
                        size = std::max(size, std::hypot((*where)[0] - (*middle)[0],
                                                         (*where)[1] - (*middle)[1]));
                }
                const int cx = whole_of(std::floor((*middle)[0]));
                const int cy = whole_of(std::floor((*middle)[1]));
                if (!shown || !inside(cx, cy))
                    continue;
                std::vector<std::array<int, 2>> found;
                for (const auto& point : lamp.sights)
                    if (const auto where = place.project(point)) {
                        const double fx = std::floor((*where)[0]), fy = std::floor((*where)[1]);
                        if (fx >= cut.x && fy >= cut.y && fx < cut.x + cut.w && fy < cut.y + cut.h)
                            found.push_back({static_cast<int>(fx), static_cast<int>(fy)});
                    }
                if (found.empty())
                    found.push_back({cx, cy});
                sight_pixels sights{};
                for (std::size_t k = 0; k < sights.size(); ++k)
                    sights[k] = found[std::min(k, found.size() - 1)];
                // (Its plane is that of the largest on the picture of its first few triangles.)
                plane_slope plane;
                for (std::size_t k = 0; k < std::min<std::size_t>(lamp.triangles.size(), 4); ++k) {
                    std::array<std::array<double, 3>, 3> at{};
                    bool whole = true;
                    for (std::size_t n = 0; n < 3 && whole; ++n) {
                        const auto& p = part.points[part.indices[lamp.triangles[k] + n]];
                        const auto where = place.project({p.x, p.y, p.z});
                        whole = where.has_value();
                        if (whole)
                            at[n] = {(*where)[0], (*where)[1], (*where)[2]};
                    }
                    if (const auto of = slope_of(at); whole && of.area > plane.area)
                        plane = of;
                }
                seen(colour, cx, cy, glow_depth(place, (*middle)[2], plane.slope, size, look), size,
                     sights, look);
            }
            continue;
        }
        for (std::size_t t = 0; t + 2 < part.indices.size(); t += 3) {
            double x = 0, y = 0, z = 0, size = 0;
            std::array<std::array<double, 3>, 3> at{};
            bool shown = true;
            for (std::size_t n = 0; n < 3; ++n) {
                const auto& p = part.points[part.indices[t + n]];
                const auto where = place.project({p.x, p.y, p.z});
                if (!where) {
                    shown = false;
                    break;
                }
                at[n] = {(*where)[0], (*where)[1], (*where)[2]};
                x += at[n][0] / 3, y += at[n][1] / 3, z += at[n][2] / 3;
            }
            if (!shown)
                continue;
            for (std::size_t n = 0; n < 3; ++n)
                size = std::max(size, std::hypot(at[n][0] - x, at[n][1] - y));
            const int cx = whole_of(std::floor(x)), cy = whole_of(std::floor(y));
            if (!inside(cx, cy))
                continue;
            seen(colour, cx, cy, glow_depth(place, z, slope_of(at).slope, size, look), size,
                 sight_pixels{{{cx, cy}, {cx, cy}, {cx, cy}, {cx, cy}}}, look);
        }
    }
}

/// The glows of `model`'s lamps placed so, for a GPU to draw (see `add_glows`; whether each is in
/// sight is left to the GPU, by the colour at its sights, as `add_glows` takes it).
void glows_for_gpu(const mesh_model& model, const mesh_placement& place, const render::rect& cut,
                   std::vector<render::gpu_glow>& out) {
    if (model.glows.strength <= 0)
        return;
    for_lamps(model, place, cut,
              [&](const std::array<std::uint8_t, 3>& colour, int cx, int cy, float depth,
                  double size, const sight_pixels& sights, const render::glow_look& look) {
                  render::gpu_glow g;
                  g.x = cx, g.y = cy;
                  g.size = glow_size(size);
                  g.depth = depth;
                  g.colour = colour;
                  g.look = look;
                  g.own_sights = sights != sight_pixels{{{cx, cy}, {cx, cy}, {cx, cy}, {cx, cy}}};
                  if (g.own_sights)
                      g.sights = sights;
                  out.push_back(g);
              });
}

/// A lamp of a model in sight: its colour, the pixel at its middle, its size in pixels and how its
/// glow is drawn.
struct lamp_in_sight {
    std::array<std::uint8_t, 3> colour;
    int cx, cy;
    double size;
    render::glow_look look;
    float depth; ///< what is nearer than this hides the glow (see `glow_depth`)
};

/// A lamp that may be in sight, and the pixels it is in sight at where one shows its colour.
struct lamp_looked_for {
    lamp_in_sight lamp;
    sight_pixels sights;
};

/// The lamps of `model` (its parts whose material is emissive) that may be in sight inside `cut`,
/// added to `found`. Nothing of the picture is read.
void lamps_to_look_for(const mesh_model& model, const mesh_placement& place,
                       const render::rect& cut, std::vector<lamp_looked_for>& found) {
    if (model.glows.strength <= 0)
        return;
    for_lamps(model, place, cut,
              [&](const std::array<std::uint8_t, 3>& colour, int cx, int cy, float depth,
                  double size, const sight_pixels& sights, const render::glow_look& look) {
                  found.push_back({{colour, cx, cy, size, look, depth}, sights});
              });
}

/// Whether the lamp is in sight on `target`: the pixel at one of its sights shows the lamp's own
/// colour (nothing else is drawn over it there).
bool in_sight(const lamp_looked_for& looked, const paint_target& target) {
    bool shown = false;
    for (const auto& [sx, sy] : looked.sights) {
        const auto* at = pixel_at(target, sx, sy);
        bool here = true;
        for (std::size_t ch = 0; ch < 3; ++ch)
            here = here && std::abs(int{at[ch]} - int{looked.lamp.colour[ch]}) <= 4;
        shown = shown || here;
    }
    return shown;
}

/// The lamps of `model` in sight on `target` (see `for_lamps` and `in_sight`), added to `seen`.
void lamps_in_sight(const mesh_model& model, const mesh_placement& place,
                    const paint_target& target, const render::rect& cut,
                    std::vector<lamp_in_sight>& seen) {
    std::vector<lamp_looked_for> found;
    lamps_to_look_for(model, place, cut, found);
    for (const auto& looked : found)
        if (in_sight(looked, target))
            seen.push_back(looked.lamp);
}

/// A soft glow about each lamp of `seen`: a few concentric discs of the lamp's colour, each
/// blended over what is there by a little more than the one outside it (see `render::glow_disc`).
/// The discs' size is the lamp's own, so the glow is as many pixels as the lamp is, at whatever
/// scale the picture is. Where `depth` has what is drawn on a pixel nearer than the glow (see
/// `glow_depth`), the glow is not laid there; empty, it is laid everywhere.
void lay_glows(std::span<const lamp_in_sight> seen, const paint_target& target,
               const render::rect& cut, std::span<const float> depth) {
    for (const auto& [colour, cx, cy, size, look, front] : seen) {
        const int base = glow_size(size);
        for (std::size_t ring = 0; ring < render::glow_weight.size(); ++ring) {
            const auto [radius, weight] = render::glow_disc(base, ring, look);
            const int y0 = std::max(cut.y, cy - radius),
                      y1 = std::min(cut.y + cut.h - 1, cy + radius);
            const int x0 = std::max(cut.x, cx - radius),
                      x1 = std::min(cut.x + cut.w - 1, cx + radius);
            for (int py = y0; py <= y1; ++py)
                for (int px = x0; px <= x1; ++px) {
                    if ((px - cx) * (px - cx) + (py - cy) * (py - cy) > radius * radius)
                        continue;
                    if (!depth.empty() && depth[static_cast<std::size_t>(py) *
                                                    static_cast<std::size_t>(target.width) +
                                                static_cast<std::size_t>(px)] > front)
                        continue;
                    auto* to = pixel_at(target, px, py);
                    for (std::size_t ch = 0; ch < 3; ++ch)
                        to[ch] = static_cast<std::uint8_t>(
                            to[ch] + (int{colour[ch]} - int{to[ch]}) * weight / 256);
                    to[3] = 255;
                }
        }
    }
}

/// The glows of the lamps of `model` that are in sight (see `lamps_in_sight` and `lay_glows`).
/// Which are in sight is read from the picture as the model left it, before any of its glows is
/// laid on, as the GPU reads it: a glow over the middle of another lamp of the model does not hide
/// that lamp.
void add_glows(const mesh_model& model, const mesh_placement& place, const paint_target& target,
               const render::rect& cut, std::span<const float> depth) {
    std::vector<lamp_in_sight> seen;
    lamps_in_sight(model, place, target, cut, seen);
    lay_glows(seen, target, cut, depth);
}

/// The mesh drawn for `object`: the one it carries, else the one `meshes` has for its model (null:
/// none).
const mesh_model* mesh_of(const mesh_source& meshes, const draw_object& object) {
    if (object.mesh)
        return object.mesh;
    return meshes ? meshes(object.model) : nullptr;
}

/// What the mesh drawn for `object` covers in `view`, if there is one.
std::optional<seen_extent> extent_from(const mesh_source& meshes, const view3d& view,
                                       const draw_object& object) {
    const mesh_model* model = mesh_of(meshes, object);
    if (!model)
        return std::nullopt;
    // (The picture's size is only for the GPU's clip space, which is not used here.)
    return mesh_extent(*model, place_mesh(view, object, 1, 1, 1));
}

/// The meshes `placed` drawn on `target`'s RGBA picture inside `cut` as the GPU painter draws them:
/// `draws` on `gpu` laid over the picture, or where the GPU cannot draw them (lost, or refusing),
/// flat-shaded in software (`depth` is room for that); then the lamps' glows.
void lay_gpu_pass(render::gpu_surface& gpu, std::span<const render::gpu_draw> draws,
                  std::span<const std::pair<const mesh_model*, mesh_placement>> placed,
                  const paint_target& target, const render::rect& cut, std::vector<float>& depth) {
    const bool laid =
        !gpu.lost() && gpu.draw_layer_over(target.width, target.height, cut, draws, target.rgba);
    if (laid)
        depth.clear(); // (the device kept its depths)
    if (!laid) {
        gpu.note_fault();
        // (The GPU could not draw the layer, lost or refusing: the frame's meshes are drawn in
        // software.)
        const core::stage_scope painting(core::stage::mesh_paint);
        depth.assign(static_cast<std::size_t>(target.width) *
                         static_cast<std::size_t>(target.height),
                     -std::numeric_limits<float>::infinity());
        for (const auto& [model, place] : placed)
            paint_flat(*model, place, target, cut, depth);
    }
    // (Which lamps are in sight is read before any glow is laid on, as the GPU reads it from the
    // pass's colours.)
    const core::stage_scope glowing(core::stage::mesh_glows);
    std::vector<lamp_in_sight> seen;
    for (const auto& [model, place] : placed)
        lamps_in_sight(*model, place, target, cut, seen);
    // (What the GPU read back has no depths: its glows are laid over whatever is about the lamps.)
    lay_glows(seen, target, cut, laid ? std::span<const float>{} : depth);
}

/// The meshes placed for a pass, in the order drawn.
using placed_meshes = std::vector<std::pair<const mesh_model*, mesh_placement>>;
/// The posed meshes among them, which are to stay as they are until the pass is drawn.
using held_poses = std::vector<std::shared_ptr<const posed_mesh>>;

// The software painter shares a pass among threads so that its picture is byte for byte that of
// one thread. The triangles are worked out in runs, each into a list of its own; they are then
// filled in bands of rows, each band taking its triangles in the order drawn. A pixel is in one
// band, so it takes the same colours and depths in the same order. A model's lamps' glows read
// and blend what has been drawn: they are kept until something drawn later would fall on a pixel
// they read or blend (or the pass ends), and the bands are filled before they are laid.

/// Triangles worked out at a time by one thread.
constexpr std::size_t run_triangles = 2048;
/// The most triangles kept to be filled (which bounds the memory of a large pass).
constexpr std::size_t most_kept = 16 * run_triangles;
/// Under this much work (the pixels of the triangles' boxes, and some for each triangle) they are
/// filled on the calling thread: waking others would cost more than they save.
constexpr std::int64_t small_work = 40000, triangle_work = 32;

/// A triangle to be filled, or a ball to be drawn.
struct piece {
    screen_point a, b, c;
    std::array<std::uint8_t, 3> colour;
    const mesh_model* ball = nullptr;
    const mesh_placement* ball_place = nullptr;
    std::unique_ptr<const laid_piece> laid{}; ///< its pattern and marking, if it has any
};

/// A box of pixels, its last column and row among them (none where it is turned about).
struct pixel_box {
    int x0 = std::numeric_limits<int>::max(), y0 = std::numeric_limits<int>::max();
    int x1 = std::numeric_limits<int>::min(), y1 = std::numeric_limits<int>::min();

    bool empty() const { return x0 > x1 || y0 > y1; }
    void take(const pixel_box& o) {
        x0 = std::min(x0, o.x0), y0 = std::min(y0, o.y0);
        x1 = std::max(x1, o.x1), y1 = std::max(y1, o.y1);
    }
    bool meets(const pixel_box& o) const {
        return !empty() && !o.empty() && x0 <= o.x1 && o.x0 <= x1 && y0 <= o.y1 && o.y0 <= y1;
    }
};

pixel_box box_of(const render::rect& r) {
    return {r.x, r.y, r.x + r.w - 1, r.y + r.h - 1};
}

/// The pixels of `cut` that filling the piece may touch (as `fill_triangle` bounds them).
pixel_box box_of(const piece& p, const render::rect& cut) {
    if (p.ball)
        return box_of(cut);
    const auto& [a, b, c] = std::tie(p.a, p.b, p.c);
    return {std::max(cut.x, whole_of(std::floor(std::min({a.x, b.x, c.x})))),
            std::max(cut.y, whole_of(std::floor(std::min({a.y, b.y, c.y})))),
            std::min(cut.x + cut.w - 1, whole_of(std::ceil(std::max({a.x, b.x, c.x})))),
            std::min(cut.y + cut.h - 1, whole_of(std::ceil(std::max({a.y, b.y, c.y}))))};
}

/// A run of one part's triangles (none: a ball) of the pass's `model`th mesh, and what came of it.
struct triangle_run {
    std::size_t model = 0;
    const mesh_model::part* part = nullptr;
    std::size_t first = 0, last = 0;
    bool lit = false, cull = false;
};

/// The lists a pass is painted with, kept from one pass to the next so as not to be made anew.
struct band_scratch {
    std::vector<triangle_run> runs;
    std::vector<std::size_t> tasks;       ///< the first run of each task, and the end
    std::vector<std::vector<piece>> made; ///< the pieces of each run being worked out
    std::vector<piece> kept;              ///< to be filled, in the order drawn
    std::vector<std::vector<std::uint32_t>> bins;
    /// Lamps waiting, of each model that has some, and the pixels they read or blend.
    std::vector<std::vector<lamp_looked_for>> waiting;
    std::vector<pixel_box> waiting_on;
};

/// A set of lists for as long as a pass is painted: one a pass has had before, where one is free.
/// (As many are kept as passes have been painted at once, the samples of a layer at most, however
/// many threads there are.)
class borrowed_scratch {
public:
    borrowed_scratch() {
        const std::lock_guard lock(guard());
        if (!spare().empty()) {
            lists_ = std::move(spare().back());
            spare().pop_back();
        } else {
            lists_ = std::make_unique<band_scratch>();
        }
    }
    ~borrowed_scratch() {
        const std::lock_guard lock(guard());
        spare().push_back(std::move(lists_));
    }
    borrowed_scratch(const borrowed_scratch&) = delete;
    borrowed_scratch& operator=(const borrowed_scratch&) = delete;
    band_scratch& lists() { return *lists_; }

private:
    static std::mutex& guard() {
        static std::mutex m;
        return m;
    }
    static std::vector<std::unique_ptr<band_scratch>>& spare() {
        static std::vector<std::unique_ptr<band_scratch>> kept;
        return kept;
    }
    std::unique_ptr<band_scratch> lists_;
};

/// Fills the pieces kept, in bands of rows shared among the threads.
void fill_kept(band_scratch& s, const paint_target& target, const render::rect& cut,
               std::vector<float>& depth) {
    if (s.kept.empty())
        return;
    const auto fill = [&](const piece& p, const render::rect& within) {
        if (p.ball)
            paint_ball(*p.ball, *p.ball_place, target, within, depth);
        else if (p.laid)
            fill_laid_triangle(p.a, p.b, p.c, p.laid->corners, p.laid->paint, target, within,
                               depth);
        else
            fill_triangle(p.a, p.b, p.c, p.colour, target, within, depth);
    };
    std::int64_t work = 0;
    for (std::size_t n = 0; n < s.kept.size() && work < small_work; ++n) {
        const auto box = box_of(s.kept[n], cut);
        work += triangle_work;
        if (!box.empty())
            work += std::int64_t{box.x1 - box.x0 + 1} * (box.y1 - box.y0 + 1);
    }
    // (Several bands a thread, so that a thread done with an empty part of the picture takes more
    // of a crowded one.)
    const int threads = core::work_threads();
    const int tall = std::max(8, cut.h / (threads * 6));
    const int bands = (cut.h + tall - 1) / tall;
    if (work < small_work || bands < 2) {
        for (const auto& p : s.kept)
            fill(p, cut);
        s.kept.clear();
        return;
    }
    s.bins.resize(std::max(s.bins.size(), static_cast<std::size_t>(bands)));
    for (auto& bin : s.bins)
        bin.clear();
    for (std::size_t n = 0; n < s.kept.size(); ++n) {
        const auto box = box_of(s.kept[n], cut);
        if (box.empty())
            continue;
        for (int b = (box.y0 - cut.y) / tall; b <= (box.y1 - cut.y) / tall; ++b)
            s.bins[static_cast<std::size_t>(b)].push_back(static_cast<std::uint32_t>(n));
    }
    core::share_work(bands, [&](int b) {
        render::rect within = cut;
        within.y = cut.y + b * tall;
        within.h = std::min(tall, cut.y + cut.h - within.y);
        for (const auto n : s.bins[static_cast<std::size_t>(b)])
            fill(s.kept[n], within);
    });
    s.kept.clear();
}

/// Fills what is kept, then lays the glows waiting, a model's at a time in the order drawn.
void settle(band_scratch& s, const paint_target& target, const render::rect& cut,
            std::vector<float>& depth) {
    {
        const core::stage_scope painting(core::stage::mesh_paint);
        fill_kept(s, target, cut, depth);
    }
    const core::stage_scope glowing(core::stage::mesh_glows);
    std::vector<lamp_in_sight> seen;
    for (const auto& lamps : s.waiting) {
        // (Which of a model's lamps are in sight is read before any of its glows is laid on.)
        seen.clear();
        for (const auto& looked : lamps)
            if (in_sight(looked, target))
                seen.push_back(looked.lamp);
        lay_glows(seen, target, cut, depth);
    }
    s.waiting.clear();
    s.waiting_on.clear();
}

/// The pixels the lamps read and those their glows blend.
pixel_box box_of(std::span<const lamp_looked_for> lamps) {
    pixel_box box;
    for (const auto& [lamp, sights] : lamps) {
        for (const auto& [x, y] : sights)
            box.take({x, y, x, y});
        for (std::size_t ring = 0; ring < render::glow_weight.size(); ++ring) {
            const int r = render::glow_disc(glow_size(lamp.size), ring, lamp.look)[0];
            box.take({lamp.cx - r, lamp.cy - r, lamp.cx + r, lamp.cy + r});
        }
    }
    return box;
}

/// Each mesh of `placed` painted flat on `target` inside `cut` and then its lamps' glows added, in
/// the order given, shared among `core::work_threads` threads.
void paint_meshes(std::span<const std::pair<const mesh_model*, mesh_placement>> placed,
                  const paint_target& target, const render::rect& cut, std::vector<float>& depth) {
    if (core::work_threads() <= 1) {
        for (const auto& [model, place] : placed) {
            {
                const core::stage_scope painting(core::stage::mesh_paint);
                paint_flat(*model, place, target, cut, depth);
            }
            const core::stage_scope glowing(core::stage::mesh_glows);
            add_glows(*model, place, target, cut, depth);
        }
        return;
    }
    borrowed_scratch borrowed;
    band_scratch& s = borrowed.lists();
    s.runs.clear();
    s.kept.clear();
    s.waiting.clear();
    s.waiting_on.clear();
    core::stage_scope painting(core::stage::mesh_paint);
    for (std::size_t m = 0; m < placed.size(); ++m) {
        const auto& [model, place] = placed[m];
        if (wholly_outside(*model, place, cut))
            continue;
        if (model->ball) {
            s.runs.push_back({m});
            continue;
        }
        const auto [lit, cull] = lit_and_culled(*model, place);
        for (const auto& part : model->parts) {
            if (!well_formed(part))
                continue;
            const std::size_t triangles = part.indices.size() / 3;
            for (std::size_t at = 0; at < triangles; at += run_triangles)
                s.runs.push_back(
                    {m, &part, at, std::min(triangles, at + run_triangles), lit, cull});
        }
    }
    painting.end();

    // (The runs from `made_from` to `made_to` are worked out, each into its list of `made`.)
    std::size_t run = 0, made_from = 0, made_to = 0;
    const auto make = [&](std::size_t r) {
        const auto& run = s.runs[r];
        const auto& [model, place] = placed[run.model];
        auto& out = s.made[r - made_from];
        out.clear();
        if (!run.part) {
            out.push_back({{}, {}, {}, {}, model, &place});
            return;
        }
        part_triangles(*model, *run.part, place, run.lit, run.cull, run.first, run.last,
                       [&](const screen_point& a, const screen_point& b, const screen_point& c,
                           const std::array<std::uint8_t, 3>& colour, const laid_piece* laid) {
                           out.push_back({a, b, c, colour});
                           if (laid)
                               out.back().laid = std::make_unique<const laid_piece>(*laid);
                       });
    };

    // Model by model in order: its runs, then its lamps.
    std::vector<lamp_looked_for> lamps;
    for (std::size_t m = 0; m < placed.size(); ++m) {
        for (; run < s.runs.size() && s.runs[run].model == m; ++run) {
            if (run == made_to) {
                // The next runs' triangles, as many as may be kept, a few runs to a task (small
                // parts together).
                const core::stage_scope making(core::stage::mesh_paint);
                made_from = run;
                s.tasks.assign(1, run);
                std::size_t all = 0, in_task = 0;
                while (made_to < s.runs.size() && all < most_kept) {
                    const auto n =
                        std::max<std::size_t>(1, s.runs[made_to].last - s.runs[made_to].first);
                    all += n, in_task += n, ++made_to;
                    if (in_task >= run_triangles / 4) {
                        s.tasks.push_back(made_to);
                        in_task = 0;
                    }
                }
                if (s.tasks.back() != made_to)
                    s.tasks.push_back(made_to);
                s.made.resize(std::max(s.made.size(), made_to - made_from));
                const auto task = [&](int t) {
                    for (std::size_t r = s.tasks[static_cast<std::size_t>(t)];
                         r < s.tasks[static_cast<std::size_t>(t) + 1]; ++r)
                        make(r);
                };
                const int tasks = static_cast<int>(s.tasks.size()) - 1;
                if (all < run_triangles)
                    for (int t = 0; t < tasks; ++t)
                        task(t);
                else
                    core::share_work(tasks, task);
            }
            auto& out = s.made[run - made_from];
            if (out.empty())
                continue;
            if (!s.waiting_on.empty()) {
                // (What is drawn over a lamp waiting, or its glow, comes after the glow.)
                pixel_box box;
                for (const auto& p : out)
                    box.take(box_of(p, cut));
                if (std::ranges::any_of(s.waiting_on,
                                        [&](const pixel_box& w) { return w.meets(box); }))
                    settle(s, target, cut, depth);
            }
            s.kept.insert(s.kept.end(), std::move_iterator(out.begin()),
                          std::move_iterator(out.end()));
            if (s.kept.size() >= most_kept) {
                const core::stage_scope filling(core::stage::mesh_paint);
                fill_kept(s, target, cut, depth);
            }
        }
        const auto& [model, place] = placed[m];
        const core::stage_scope glowing(core::stage::mesh_glows);
        lamps.clear();
        lamps_to_look_for(*model, place, cut, lamps);
        if (!lamps.empty()) {
            s.waiting_on.push_back(box_of(lamps));
            s.waiting.push_back(lamps);
        }
    }
    settle(s, target, cut, depth);
}

/// Which form each model with coarser ones was last drawn in: by the model and by which of its
/// draws of a picture it is, so that two ships of a kind each keep their own (a ship that goes may
/// move the others' places, which matters only to one within the margin of a limit).
class detail_memory {
public:
    void begin() {
        for (auto& [model, kept] : kept_)
            kept.drawn = 0;
    }

    /// The form of `model`, placed so, to draw now.
    const mesh_model& choose(const mesh_model& model, const mesh_placement& place) {
        if (model.levels.empty())
            return model;
        auto& kept = kept_[&model];
        const auto n = kept.drawn++;
        if (n >= kept.was.size())
            kept.was.resize(n + 1, 0);
        const auto form = detail_of(model, radius_on_picture(model, place), kept.was[n]);
        kept.was[n] = form;
        return form == 0 ? model : model.levels[form - 1].model;
    }

private:
    struct kept_forms {
        std::vector<std::size_t> was;
        std::size_t drawn = 0;
    };
    std::map<const mesh_model*, kept_forms> kept_;
};

/// The samples a pixel of what a painter is given to draw on (one but on a layer of several).
std::size_t samples_of(const paint_target& target) {
    return target.layer ? static_cast<std::size_t>(std::max(1, target.layer->samples())) : 1;
}

/// Whether patterns and markings are drawn, by a painter `on_card` or on the processor.
bool details_shown(const detail_choice& choice, bool on_card) {
    const auto asked = choice ? *choice : surface_detail::automatic;
    return asked == surface_detail::automatic ? on_card : asked == surface_detail::on;
}

/// Has `model`, placed so, drawn with its patterns and markings where they are `shown`. A ball that
/// wears a sun's pattern is lit from the eye, shown or not: nothing shades a sun, which is
/// brightest in its middle from wherever it is looked at.
void show_details(const mesh_model& model, mesh_placement& place, bool shown) {
    if (model.ball && model.parts.front().lay == render::pattern_lay::sun &&
        place.light != std::array<float, 3>{}) {
        const double away = std::hypot(place.eye[0], place.eye[1], place.eye[2]);
        for (std::size_t c = 0; away > 0 && c < 3; ++c)
            place.light[c] = static_cast<float>(place.eye[c] / away);
    }
    place.details = shown && !model.patterns.empty();
    place.patterned = 0;
    if (!place.details)
        return;
    const bool round = model.ball || std::ranges::any_of(model.parts, [](const auto& part) {
                           return part.pattern >= 0 && part.lay != render::pattern_lay::faces;
                       });
    // (A ball's own radius: its box has corners.)
    place.patterned = pattern_share(radius_on_picture(model, place), round);
}

/// Adds the glass of `model`, drawn as `object` and placed so in a layer's last sample, to `out`.
void glass_of(const view3d& view, const draw_object& object, const paint_target& target,
              const mesh_model& model, const mesh_placement& place,
              std::vector<render::gpu_pane>& out) {
    if (model.panes.empty())
        return;
    auto light = place.light;
    float share = 1;
    // (By the sun of a lit view, where it has one and the object is lit by it.)
    if (view.sun && view.shaded && object.sunlit && light != std::array<float, 3>{}) {
        const auto o =
            object.real_orientation ? *object.real_orientation : real_of(object.orientation);
        for (std::size_t r = 0; r < 3; ++r) {
            double along = 0;
            for (std::size_t c = 0; c < 3; ++c)
                along += o[r][c] * view.sun->toward[c];
            light[r] = static_cast<float>(along);
        }
        share = std::clamp(object.sun_share, 0.0f, 1.0f);
    }
    add_panes(model, place, light, share, window_pixels(view, target), out);
}

/// The glass gathered in `panes` for a layer, which it leaves empty: the furthest first.
std::vector<render::gpu_pane> taken_far_to_near(std::vector<render::gpu_pane>& panes) {
    auto out = std::exchange(panes, {});
    render::far_to_near(out);
    return out;
}

/// The sample of its layer a pass is drawn in: `s` of `samples`, or each where there is one.
int sample_named(std::size_t s, std::size_t samples) {
    return samples > 1 ? static_cast<int>(s) : -1;
}

/// `object` placed on `target` as sample `s` of `samples` looks at it.
mesh_placement place_in_sample(const view3d& view, const draw_object& object,
                               const paint_target& target, std::size_t s, std::size_t samples) {
    return place_mesh(view, object, target.width, target.height, target.per_unit,
                      render::sample_place(static_cast<int>(s), static_cast<int>(samples)));
}

/// The layer's own pixels as a target of `per_unit` pixels to a unit.
paint_target layer_target(std::uint8_t* rgba, int width, int height, int per_unit) {
    paint_target t;
    t.rgba = rgba;
    t.width = width;
    t.height = height;
    t.per_unit = per_unit;
    return t;
}

/// The meshes of a view as they were placed, in the forms they were drawn in (see `mesh_depths`).
/// The depths are those the software painter keeps, of the middles of the picture's pixels.
class kept_depths final : public mesh_depths {
public:
    kept_depths(const view3d& view, const paint_target& target)
        : width_(target.width), height_(target.height), per_unit_(std::max(1, target.per_unit)),
          along_(std::abs(static_cast<double>(zoom_factor(view)))) {}

    void add(const mesh_model& model, const mesh_placement& place,
             const std::shared_ptr<const posed_mesh>& posed) {
        placed_.emplace_back(&model, place);
        if (posed)
            posed_.push_back(posed);
    }

    int width() const override { return width_; }
    int height() const override { return height_; }
    int per_unit() const override { return per_unit_; }
    float at(double ahead) const override {
        return static_cast<float>(near_depth / (along_ * ahead));
    }
    void over(const render::rect& pixels, std::vector<float>& depths) const override {
        const auto size = static_cast<std::size_t>(pixels.w) * static_cast<std::size_t>(pixels.h);
        depths.assign(size, -std::numeric_limits<float>::infinity());
        // (Drawn on a picture of those pixels alone, whose colours nobody looks at.)
        auto placed = placed_;
        for (auto& [model, place] : placed) {
            place.centre_x -= static_cast<double>(pixels.x) / per_unit_;
            place.centre_y -= static_cast<double>(pixels.y) / per_unit_;
        }
        std::vector<std::uint8_t> colours(size * 4);
        paint_meshes(placed, layer_target(colours.data(), pixels.w, pixels.h, per_unit_),
                     {0, 0, pixels.w, pixels.h}, depths);
    }

private:
    int width_, height_, per_unit_;
    double along_; ///< what the camera's depth column is scaled by (see `real_view_matrix`)
    placed_meshes placed_;
    held_poses posed_;
};

/// Has `kept` hold `model`, drawn as `object` in `view`, where the view's depths are kept.
void keep_place(const std::shared_ptr<kept_depths>& kept, const view3d& view,
                const draw_object& object, const paint_target& target, const mesh_model& model,
                const std::shared_ptr<const posed_mesh>& posed) {
    if (kept)
        kept->add(model, place_mesh(view, object, target.width, target.height, target.per_unit),
                  posed);
}

/// Whether `form`, a form of `model`, is drawn in a pose as `object` asks.
bool posed_as(const mesh_model& form, const draw_object& object) {
    return object.pose && form.rig && !object.pose->still();
}

/// Whether nothing of `form`, posed and placed so, can fall inside the picture's window: told
/// without posing its points.
bool posed_outside(const mesh_model& form, const formats::model_motion* clips,
                   const draw_object& object, const mesh_placement& place,
                   const render::rect& cut) {
    mesh_model about;
    about.box = posed_box(form, clips, *object.pose);
    return about.box && wholly_outside(about, place, cut);
}

/// What a painter that begins `view` keeps its depths in (null: it is not to).
std::shared_ptr<kept_depths> depths_to_keep(const view3d& view, const paint_target& target) {
    return view.keep_depths && target.layer ? std::make_shared<kept_depths>(view, target) : nullptr;
}

/// Flat-shaded triangles in software.
class software_painter final : public model_painter {
public:
    software_painter(mesh_source meshes, detail_choice detail, detail_choice glass)
        : meshes_(std::move(meshes)), choice_(std::move(detail)), glass_(std::move(glass)) {}

    void begin(const view3d& view, paint_target target) override {
        view_ = view;
        target_ = target;
        depth_ready_ = false;
        placed_.assign(samples_of(target), {});
        panes_.clear();
        detail_.begin();
        posed_.begin();
        held_.clear();
        kept_places_ = depths_to_keep(view, target);
    }

    void draw(const draw_object& object) override {
        // (A model the game has no mesh for is not drawn: a game of files' catalogues are stand-ins
        // for its meshes, whose shapes draw nothing.)
        const mesh_model* model = mesh_of(meshes_, object);
        if (!model || !target_.rgba || target_.width <= 0 || target_.height <= 0)
            return;
        core::stage_scope placing(core::stage::mesh_build);
        const auto* const clips = model->rig ? model->rig->motion.get() : nullptr;
        if (!model->levels.empty())
            model = &detail_.choose(
                *model, place_mesh(view_, object, target_.width, target_.height, target_.per_unit));
        std::shared_ptr<const posed_mesh> posed;
        const auto* const as_made = model;
        if (posed_as(*model, object)) {
            if (posed_outside(
                    *model, clips, object,
                    place_mesh(view_, object, target_.width, target_.height, target_.per_unit),
                    window_pixels(view_, target_)))
                return;
            if ((posed = posed_.take(*model, clips, *object.pose)))
                model = &posed->model;
        }
        const auto& drawn = count_of(*as_made);
        core::count_body(drawn.parts, drawn.triangles);
        if (target_.layer) {
            // (Drawn on the layer with the pass, at `end`.)
            keep_place(kept_places_, view_, object, target_, *model, posed);
            if (posed)
                held_.push_back(posed);
            for (std::size_t s = 0; s < placed_.size(); ++s) {
                placed_[s].emplace_back(model,
                                        place_in_sample(view_, object, target_, s, placed_.size()));
                show_details(*model, placed_[s].back().second, details_shown(choice_, false));
            }
            if (details_shown(glass_, false))
                glass_of(view_, object, target_, *model, placed_.back().back().second, panes_);
            return;
        }
        if (!depth_ready_) {
            depth_.assign(static_cast<std::size_t>(target_.width) *
                              static_cast<std::size_t>(target_.height),
                          -std::numeric_limits<float>::infinity());
            depth_ready_ = true;
        }
        auto place = place_mesh(view_, object, target_.width, target_.height, target_.per_unit);
        show_details(*model, place, details_shown(choice_, false));
        const auto cut = window_pixels(view_, target_);
        placing.end();
        const std::pair<const mesh_model*, mesh_placement> alone{model, place};
        paint_meshes({&alone, 1}, target_, cut, depth_);
    }

    void end() override {
        const auto cut = window_pixels(view_, target_);
        for (std::size_t s = 0; target_.layer && s < placed_.size(); ++s) {
            // (The view's particles go with the last sample: once, over the finished layer.)
            auto particles =
                s + 1 == placed_.size()
                    ? particle_marks(view_, target_,
                                     std::min(view_.most_particles, software_particles))
                    : std::vector<render::gpu_particle>{};
            if (placed_[s].empty() && particles.empty())
                continue;
            // The pass: each mesh painted and its lamps' glows added, in the order drawn, as they
            // are drawn at once.
            target_.layer->add({cut,
                                {},
                                [placed = std::move(placed_[s]), held = held_, cut,
                                 per_unit = target_.per_unit](
                                    const render::mesh_layer::pass&, std::uint8_t* rgba, int width,
                                    int height, std::vector<float>& depth) {
                                    const auto target = layer_target(rgba, width, height, per_unit);
                                    depth.assign(static_cast<std::size_t>(width) *
                                                     static_cast<std::size_t>(height),
                                                 -std::numeric_limits<float>::infinity());
                                    paint_meshes(placed, target, cut, depth);
                                },
                                false,
                                {},
                                false,
                                sample_named(s, placed_.size()),
                                std::move(particles),
                                s + 1 == placed_.size() ? taken_far_to_near(panes_)
                                                        : std::vector<render::gpu_pane>{}});
        }
        placed_.clear();
        held_.clear();
        target_ = {};
    }

    std::shared_ptr<const mesh_depths> take_depths() override {
        return std::exchange(kept_places_, nullptr);
    }

    /// Whether the game has a mesh for the model.
    bool has_model(const model_ref& ref) const override {
        return meshes_ && meshes_(ref) != nullptr;
    }

    std::optional<seen_extent> extent_of(const view3d& view,
                                         const draw_object& object) const override {
        return extent_from(meshes_, view, object);
    }

private:
    mesh_source meshes_;
    detail_choice choice_, glass_;
    view3d view_{};
    detail_memory detail_;
    std::shared_ptr<kept_depths> kept_places_; ///< of the view being drawn (null: not kept)
    std::vector<render::gpu_pane> panes_;      ///< for the pass of a layer's last sample
    /// The parts of a model that are drawn and their triangles, counted once for the model (and
    /// again where another has taken its place): telling which are reads every index.
    struct counted {
        std::uint64_t shape = 0, parts = 0, triangles = 0;
    };
    const counted& count_of(const mesh_model& model) {
        const auto shape = shape_of(model);
        const auto [it, added] = counted_.try_emplace(&model);
        auto& c = it->second;
        if (added || c.shape != shape) {
            c = {shape, 0, 0};
            for (const auto& part : model.parts)
                if (well_formed(part)) {
                    ++c.parts;
                    c.triangles += part.indices.size() / 3;
                }
        }
        return c;
    }

    std::map<const mesh_model*, counted> counted_;
    posed_meshes posed_;
    held_poses held_; ///< those in `placed_`
    paint_target target_{};
    std::vector<float> depth_;
    bool depth_ready_ = false;
    /// The meshes placed for a layer's pass: a list for each sample of the layer.
    std::vector<placed_meshes> placed_;
};

/// Meshes on the GPU.
class gpu_painter final : public model_painter {
public:
    gpu_painter(mesh_source meshes, std::shared_ptr<render::gpu_surface> gpu, detail_choice detail,
                detail_choice glass)
        : meshes_(std::move(meshes)), gpu_(std::move(gpu)), choice_(std::move(detail)),
          glass_(std::move(glass)) {}

    ~gpu_painter() override {
        for (auto& [model, kept] : uploaded_)
            release(kept);
        for (const auto& [posed, kept] : posed_on_card_)
            release_own(kept);
        for (const auto& [pattern, id] : patterns_)
            if (id >= 0 && !gpu_->lost())
                gpu_->release_pattern(id);
    }

    void begin(const view3d& view, paint_target target) override {
        view_ = view;
        target_ = target;
        samples_.assign(samples_of(target), {});
        panes_.clear();
        detail_.begin();
        posed_.begin([this](const posed_mesh& gone) {
            if (const auto at = posed_on_card_.find(&gone); at != posed_on_card_.end()) {
                release_own(at->second);
                posed_on_card_.erase(at);
            }
        });
        held_.clear();
        kept_places_ = depths_to_keep(view, target);
        sunlit_.clear();
    }

    void draw(const draw_object& object) override {
        const mesh_model* model = mesh_of(meshes_, object);
        if (!model || !target_.rgba || target_.width <= 0 || target_.height <= 0)
            return;
        const core::stage_scope building(core::stage::mesh_build);
        const auto* const clips = model->rig ? model->rig->motion.get() : nullptr;
        if (!model->levels.empty())
            model = &detail_.choose(
                *model, place_mesh(view_, object, target_.width, target_.height, target_.per_unit));
        std::shared_ptr<const posed_mesh> posed;
        if (posed_as(*model, object)) {
            // (One out of the picture is posed where it may throw a shadow into it.)
            const bool throws =
                (view_.sun || !view_.lamps.empty()) && view_.shaded && object.sunlit;
            if (!throws && posed_outside(*model, clips, object,
                                         place_mesh(view_, object, target_.width, target_.height,
                                                    target_.per_unit),
                                         window_pixels(view_, target_)))
                return;
            if ((posed = posed_.take(*model, clips, *object.pose))) {
                model = &posed->model;
                held_.push_back(posed);
            }
        }
        keep_place(kept_places_, view_, object, target_, *model, posed);
        for (std::size_t s = 0; s < samples_.size(); ++s) {
            samples_[s].placed.emplace_back(
                model, place_in_sample(view_, object, target_, s, samples_.size()));
            show_details(*model, samples_[s].placed.back().second,
                         details_shown(choice_, !gpu_->lost()));
        }
        if (target_.layer && details_shown(glass_, !gpu_->lost()))
            glass_of(view_, object, target_, *model, samples_.back().placed.back().second, panes_);
        const auto* kept = posed ? upload(*posed) : upload(*model);
        if (!kept)
            return;
        // (What the device took: a part it refused is not counted.)
        std::uint64_t parts = 0, triangles = 0;
        for (std::size_t p = 0; p < model->parts.size() && p < kept->meshes.size(); ++p)
            if (kept->meshes[p] >= 0) {
                ++parts;
                triangles += model->parts[p].indices.size() / 3;
            }
        core::count_body(parts, triangles);
        std::optional<std::size_t> body;
        // (A lit view only: an object given no light of its own to be drawn by stays so.)
        if ((view_.sun || !view_.lamps.empty()) && view_.shaded && object.sunlit && !model->ball &&
            model->box && !samples_.empty() &&
            samples_.front().placed.back().second.light != std::array<float, 3>{}) {
            body = sunlit_.size();
            sunlit_.push_back(
                sunlit_of(*model, *kept, object, samples_.front().placed.back().second));
            sunlit_.back().own_light = samples_.front().placed.back().second.light;
        }
        for (auto& sample : samples_)
            add_draws(*model, *kept, sample.placed.back().second, sample, body);
    }

    void end() override {
        const auto cut = window_pixels(view_, target_);
        send_moved();
        light_by_sun();
        for (std::size_t s = 0; target_.rgba && s < samples_.size(); ++s) {
            auto& sample = samples_[s];
            // (The view's particles go with the last sample: once, over the finished layer.)
            auto particles = target_.layer && s + 1 == samples_.size()
                                 ? particle_marks(view_, target_, view_.most_particles)
                                 : std::vector<render::gpu_particle>{};
            if (sample.placed.empty() && particles.empty())
                continue;
            if (target_.layer) {
                // The pass: its draws, laid over the layer as below when it is drawn.
                target_.layer->add(
                    {cut, std::move(sample.draws),
                     [gpu = gpu_, placed = std::move(sample.placed), held = held_,
                      per_unit = target_.per_unit](const render::mesh_layer::pass& self,
                                                   std::uint8_t* rgba, int width, int height,
                                                   std::vector<float>& depth) {
                         lay_gpu_pass(*gpu, self.draws, placed,
                                      layer_target(rgba, width, height, per_unit), self.scissor,
                                      depth);
                     },
                     true, std::move(sample.glows), false, sample_named(s, samples_.size()),
                     std::move(particles),
                     s + 1 == samples_.size() ? taken_far_to_near(panes_)
                                              : std::vector<render::gpu_pane>{}});
            } else {
                // (The layer is laid over the target straight from what the GPU read back.)
                std::vector<float> depth;
                lay_gpu_pass(*gpu_, sample.draws, sample.placed, target_, cut, depth);
            }
        }
        // (The layer is drawn whole by the device, where it can, so that its glows are hidden by
        // the depths of what is in front of them; and of several samples one picture is read back
        // in place of one a sample.)
        if (target_.layer)
            target_.layer->draw_whole_with(
                [gpu = gpu_](const render::mesh_layer& layer, std::uint8_t* rgba) {
                    if (gpu->lost())
                        return false;
                    const auto drawn = gpu->draw_samples(layer, rgba);
                    // (A device that draws no layer whole draws its passes one by one, as it
                    // always does: that is no fault. One that failed at it is.)
                    if (!drawn && drawn.error().code != core::errc::unsupported)
                        gpu->note_fault();
                    return drawn.has_value();
                });
        samples_.clear();
        held_.clear();
        sunlit_.clear();
        target_ = {};
    }

    std::shared_ptr<const mesh_depths> take_depths() override {
        return std::exchange(kept_places_, nullptr);
    }

    /// Whether the game has a mesh for the model.
    bool has_model(const model_ref& ref) const override {
        return meshes_ && meshes_(ref) != nullptr;
    }

    std::optional<seen_extent> extent_of(const view3d& view,
                                         const draw_object& object) const override {
        return extent_from(meshes_, view, object);
    }

private:
    struct kept_model {
        std::uint64_t shape = 0; ///< what the model looked like when it was uploaded
        std::vector<int> meshes, textures;
    };

    /// What is gathered between `begin` and `end` for one sample of the target.
    struct sample_draws {
        std::vector<render::gpu_draw> draws;
        std::vector<render::gpu_glow> glows; ///< for the layer's pass, where there is a layer
        placed_meshes placed;
        /// The draws the sun lights, each with its body in `sunlit_`.
        std::vector<std::pair<std::size_t, std::size_t>> in_sun;
    };

    /// A body the sun lights, placed as the maps take it: `turn`'s row r is the model's axis r
    /// times its size, in the axes places are given in, and `from` the model's origin from the
    /// eye.
    struct sunlit_body {
        std::array<std::array<double, 3>, 3> turn{};
        std::array<double, 3> from{};
        double size = 1;
        std::array<float, 3> lo{}, hi{}; ///< the model's box
        /// A part of it on the device, and what cuts holes in it (`sun_caster`).
        struct solid {
            int mesh = -1, texture = -1;
            float alpha = 1, cutoff = 0;
        };
        std::vector<solid> meshes;
        float share = 1;
        bool on_screen = false;
        std::array<float, 3> own_light{}; ///< towards the light it has without a sun (model axes)
        std::shared_ptr<const render::lamp_set> lamps;
    };

    /// The picture of `part` on the device (-1: none).
    static int texture_of(const mesh_model::part& part, const kept_model& kept) {
        return part.texture >= 0 && static_cast<std::size_t>(part.texture) < kept.textures.size()
                   ? kept.textures[static_cast<std::size_t>(part.texture)]
                   : -1;
    }

    sunlit_body sunlit_of(const mesh_model& model, const kept_model& kept,
                          const draw_object& object, const mesh_placement& place) const {
        sunlit_body out;
        const auto o =
            object.real_orientation ? *object.real_orientation : real_of(object.orientation);
        out.size = static_cast<double>(object.size);
        for (std::size_t r = 0; r < 3; ++r)
            for (std::size_t c = 0; c < 3; ++c)
                out.turn[r][c] = o[r][c] * out.size;
        out.from = {object.x + static_cast<double>(object.part[0]),
                    object.y + static_cast<double>(object.part[1]),
                    object.z + static_cast<double>(object.part[2])};
        out.lo = model.box->lo;
        out.hi = model.box->hi;
        for (std::size_t p = 0; p < kept.meshes.size(); ++p) {
            if (kept.meshes[p] < 0)
                continue;
            out.meshes.push_back({kept.meshes[p]});
            if (const auto& part = model.parts[p]; part.cutoff > 0)
                out.meshes.back() = {kept.meshes[p], texture_of(part, kept), part.colour[3],
                                     part.cutoff};
        }
        out.share = std::clamp(object.sun_share, 0.0f, 1.0f);
        out.on_screen = !wholly_outside(model, place, window_pixels(view_, target_));
        return out;
    }

    /// Whether all that `l` could light is outside the picture.
    bool out_of_sight(const render::lamp& l) const {
        draw_object at;
        const std::array<std::int32_t*, 3> whole{&at.x, &at.y, &at.z};
        for (std::size_t c = 0; c < 3; ++c) {
            const double down = std::floor(l.at[c]);
            *whole[c] = static_cast<std::int32_t>(down);
            at.part[c] = static_cast<float>(l.at[c] - down);
        }
        at.real_orientation = {{{1, 0, 0}, {0, 1, 0}, {0, 0, 1}}};
        const auto place = place_mesh(view_, at, target_.width, target_.height, target_.per_unit);
        return std::ranges::any_of(
            sides_of(place, window_pixels(view_, target_)), [&](const std::array<double, 4>& w) {
                double middle = w[3], rise = 0;
                for (std::size_t c = 0; c < 3; ++c)
                    middle += w[c] * place.centre[c];
                for (const auto& axis : place.axes)
                    rise = std::hypot(rise, axis[0] * w[0] + axis[1] * w[1] + axis[2] * w[2]);
                return middle + rise * l.reach < 0;
            });
    }

    /// The view's lamps that light it, the strongest `render::most_lamps` of them: each with how
    /// much of it is left (the weakest kept fades out before it is dropped), in the colour and the
    /// strength it acts with (`render::light_seen`).
    std::vector<render::lamp> strongest_lamps() const {
        std::vector<std::pair<double, std::size_t>> ranked;
        auto acting = view_.lamps;
        for (std::size_t i = 0; i < acting.size(); ++i) {
            auto& l = acting[i];
            const auto seen = render::light_seen(l.colour);
            l.colour = seen.colour;
            l.strength *= seen.strength;
            const double away = std::hypot(l.at[0], l.at[1], l.at[2]);
            if (l.reach > 0 && l.strength > 0 && !out_of_sight(l))
                ranked.emplace_back(l.strength * l.reach / (away + l.reach), i);
        }
        std::ranges::stable_sort(ranked, std::greater<>{}, [](const auto& r) { return r.first; });
        std::vector<render::lamp> out;
        const double next =
            ranked.size() > render::most_lamps ? ranked[render::most_lamps].first : 0;
        for (std::size_t k = 0; k < ranked.size() && k < render::most_lamps; ++k) {
            auto l = acting[ranked[k].second];
            l.strength *= left_of(ranked[k].first, next);
            out.push_back(l);
        }
        return out;
    }

    /// How much is left of one whose score is `score` where the first left out has `next`.
    static float left_of(double score, double next) {
        return next > 0 ? static_cast<float>(std::clamp((score - next) / (0.25 * score), 0.0, 1.0))
                        : 1.0f;
    }

    /// Where `l` is in the axes of `body` and its units, and how much of its reach is left at the
    /// body's box: 1 inside it, 0 or less where it does not reach it.
    static std::pair<std::array<double, 3>, double> reach_to(const render::lamp& l,
                                                             const sunlit_body& body) {
        const double size = body.size > 0 ? body.size : 1;
        std::array<double, 3> at{};
        double outside = 0;
        for (std::size_t r = 0; r < 3; ++r) {
            for (std::size_t c = 0; c < 3; ++c)
                at[r] += body.turn[r][c] * (l.at[c] - body.from[c]) / (size * size);
            const double past = std::max({body.lo[r] - at[r], at[r] - body.hi[r], 0.0});
            outside += past * past;
        }
        return {at, 1 - std::sqrt(outside) * size / l.reach};
    }

    /// A lamp that throws shadows: its place among the picture's lamps, how dark they are, and the
    /// axes of its map (across, up and the way it points), the tangent of half the map's angle and
    /// how far from the lamp the map begins.
    struct thrower {
        std::size_t lamp = 0;
        float dark = 1;
        std::array<std::array<double, 3>, 3> axes{};
        double half = 1, begins = 1;
    };

    /// Those of `lamps` that throw shadows: the strongest cones that reach a body, the view's
    /// `lamp_shadows` of them. (The weakest one's shadows fade out before another takes its map.)
    std::vector<thrower> throwers_of(const std::vector<render::lamp>& lamps) const {
        const auto most =
            static_cast<std::size_t>(std::clamp(view_.lamp_shadows, 0, render::lamp_maps));
        std::vector<std::pair<double, std::size_t>> ranked;
        for (std::size_t i = 0; most > 0 && i < lamps.size(); ++i) {
            const auto& l = lamps[i];
            if (l.cone_cos < render::widest_shadow_cone)
                continue;
            double near = 0;
            for (const auto& body : sunlit_)
                near = std::max(near, reach_to(l, body).second);
            const double away = std::hypot(l.at[0], l.at[1], l.at[2]);
            if (const double score = l.strength * l.reach / (away + l.reach) * near * near;
                score > 0)
                ranked.emplace_back(score, i);
        }
        std::ranges::stable_sort(ranked, std::greater<>{}, [](const auto& r) { return r.first; });
        std::vector<thrower> out;
        const double next = ranked.size() > most ? ranked[most].first : 0;
        for (std::size_t k = 0; k < ranked.size() && k < most; ++k) {
            const auto& l = lamps[ranked[k].second];
            thrower t;
            t.lamp = ranked[k].second;
            t.dark = left_of(ranked[k].first, next);
            const std::array<double, 3> ahead{l.facing[0], l.facing[1], l.facing[2]};
            auto across = cross(std::abs(ahead[1]) < 0.9 ? std::array<double, 3>{0, 1, 0}
                                                         : std::array<double, 3>{0, 0, 1},
                                ahead);
            const double length = std::hypot(across[0], across[1], across[2]);
            for (auto& part : across)
                part /= length > 0 ? length : 1;
            t.axes = {across, cross(ahead, across), ahead};
            const double cosine = std::min(1.0, static_cast<double>(l.cone_cos));
            // (A little wider than the cone, whose light is gone at its edge.)
            t.half = std::max(0.01, std::sqrt(1 - cosine * cosine) / cosine * 1.02);
            t.begins = std::max({l.clear, l.reach / 200, 0.01f});
            out.push_back(t);
        }
        return out;
    }

    /// Model to the clip space of the map of `t`, the lamp `l`, for `body`.
    static std::array<float, 16> to_lamp_map(const sunlit_body& body, const thrower& t,
                                             const render::lamp& l) {
        const auto along = [](const std::array<double, 3>& a, const std::array<double, 3>& b) {
            return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
        };
        const std::array<double, 3> from{body.from[0] - l.at[0], body.from[1] - l.at[1],
                                         body.from[2] - l.at[2]};
        std::array<float, 16> out{};
        for (std::size_t c = 0; c < 4; ++c) {
            const auto& of = c < 3 ? body.turn[c] : from;
            out[c * 4] = static_cast<float>(along(of, t.axes[0]) / t.half);
            out[c * 4 + 1] = static_cast<float>(along(of, t.axes[1]) / t.half);
            out[c * 4 + 3] = static_cast<float>(along(of, t.axes[2]));
        }
        out[14] = static_cast<float>(t.begins); // (the depth: where the map begins, over how far)
        return out;
    }

    /// Gives `pass` the maps of `throwers` and the bodies that fall in them: each mesh once, with
    /// the sun's maps it falls in, which are `in_sun` and `placed` by body (none: in no map).
    void add_casters(
        render::sun_pass& pass, const std::vector<thrower>& throwers,
        const std::vector<render::lamp>& lamps, const std::vector<unsigned>& in_sun,
        const std::vector<std::array<std::array<float, 16>, render::sun_maps>>& placed) const {
        pass.lamp_shadows = static_cast<int>(throwers.size());
        for (std::size_t k = 0; k < throwers.size(); ++k) {
            pass.lamp_texel[k] = static_cast<float>(2 * throwers[k].half / render::lamp_map_size);
            pass.lamp_dark[k] = throwers[k].dark;
        }
        for (std::size_t b = 0; b < sunlit_.size(); ++b) {
            const auto& body = sunlit_[b];
            render::sun_caster caster;
            caster.maps = b < in_sun.size() ? in_sun[b] : 0u;
            if (b < placed.size())
                caster.in_map = placed[b];
            for (std::size_t k = 0; k < throwers.size(); ++k)
                if (const auto& l = lamps[throwers[k].lamp]; reach_to(l, body).second > 0) {
                    caster.in_lamp_map[k] = to_lamp_map(body, throwers[k], l);
                    caster.maps |= 1u << (render::sun_maps + static_cast<int>(k));
                }
            if (caster.maps)
                for (const auto& solid : body.meshes) {
                    caster.mesh = solid.mesh;
                    caster.texture = solid.texture;
                    caster.alpha = solid.alpha, caster.cutoff = solid.cutoff;
                    pass.casters.push_back(caster);
                }
        }
    }

    /// The lamps of `lamps` that reach `body`, the strongest of them, in its own axes.
    std::shared_ptr<const render::lamp_set> lamps_of(const sunlit_body& body,
                                                     const std::vector<render::lamp>& lamps,
                                                     const std::vector<thrower>& throwers) const {
        const double size = body.size > 0 ? body.size : 1;
        const std::size_t most =
            static_cast<std::size_t>(std::clamp(view_.lamps_a_body, 0, render::lamps_a_body));
        struct reaching {
            double score;
            std::array<double, 3> at;
            const render::lamp* lamp;
        };
        std::vector<reaching> found;
        for (const auto& l : lamps) {
            if (const auto [at, near] = reach_to(l, body); near > 0)
                found.push_back({l.strength * near * near, at, &l});
        }
        if (found.empty() || most == 0)
            return nullptr;
        std::ranges::stable_sort(found, std::greater<>{}, [](const auto& r) { return r.score; });
        const double next = found.size() > most ? found[most].score : 0;
        auto out = std::make_shared<render::lamp_set>();
        for (std::size_t k = 0; k < found.size() && k < most; ++k) {
            const auto& l = *found[k].lamp;
            const auto n = static_cast<std::size_t>(out->count++);
            for (std::size_t r = 0; r < 3; ++r) {
                out->at_reach[n][r] = static_cast<float>(found[k].at[r]);
                out->colour_strength[n][r] = l.colour[r];
                double facing = 0;
                for (std::size_t c = 0; c < 3; ++c)
                    facing += body.turn[r][c] * l.facing[c] / size;
                out->facing_cone[n][r] = static_cast<float>(facing);
            }
            out->at_reach[n][3] = static_cast<float>(l.reach / size);
            out->colour_strength[n][3] = l.strength * left_of(found[k].score, next);
            out->facing_cone[n][3] = l.cone_cos;
            for (std::size_t t = 0; t < throwers.size(); ++t)
                if (&lamps[throwers[t].lamp] == &l) {
                    out->thrown[t] = static_cast<int>(n);
                    out->to_map[t] = to_lamp_map(body, throwers[t], l);
                }
        }
        return out;
    }

    /// Fits the shadow maps to the bodies gathered and gives their draws the sun and the lamps.
    void light_by_sun() {
        if (sunlit_.empty())
            return;
        const auto lamps = strongest_lamps();
        const auto throwers = throwers_of(lamps);
        for (auto& body : sunlit_)
            body.lamps = lamps_of(body, lamps, throwers);
        if (!view_.sun) {
            light_by_lamps(lamps, throwers);
            return;
        }
        const auto& sun = *view_.sun;
        using v3 = std::array<double, 3>;
        const auto dot = [](const v3& a, const v3& b) {
            return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
        };
        const auto unit = [&](v3 a) {
            const double length = std::sqrt(dot(a, a));
            if (length > 0)
                for (auto& part : a)
                    part /= length;
            return a;
        };
        // The maps' axes: across and up as seen from the sun, and the way to it.
        const v3 to = unit(sun.toward);
        const v3 across = unit(cross(std::abs(to[1]) < 0.9 ? v3{0, 1, 0} : v3{0, 0, 1}, to));
        const std::array<v3, 3> axes{across, cross(to, across), to};
        // The box about everything as the sun sees it; and the small craft the camera looks at:
        // the nearest of those in the picture.
        v3 lo{}, hi{};
        v3 craft{};
        double craft_radius = 0, craft_away = 0;
        for (std::size_t b = 0; b < sunlit_.size(); ++b) {
            const auto& body = sunlit_[b];
            const auto at = [&](const v3& p) {
                v3 out = body.from;
                for (std::size_t r = 0; r < 3; ++r)
                    for (std::size_t c = 0; c < 3; ++c)
                        out[c] += p[r] * body.turn[r][c];
                return out;
            };
            for (int corner = 0; corner < 8; ++corner) {
                const v3 p{(corner & 1) ? body.hi[0] : body.lo[0],
                           (corner & 2) ? body.hi[1] : body.lo[1],
                           (corner & 4) ? body.hi[2] : body.lo[2]};
                const auto world = at(p);
                for (std::size_t k = 0; k < 3; ++k) {
                    const double along = dot(world, axes[k]);
                    lo[k] = b || corner ? std::min(lo[k], along) : along;
                    hi[k] = b || corner ? std::max(hi[k], along) : along;
                }
            }
            if (!body.on_screen)
                continue;
            v3 middle{};
            double radius = 0;
            for (std::size_t k = 0; k < 3; ++k) {
                middle[k] = (body.lo[k] + static_cast<double>(body.hi[k])) / 2;
                const double half = (body.hi[k] - static_cast<double>(body.lo[k])) / 2;
                radius += half * half;
            }
            radius = std::sqrt(radius) * body.size;
            const v3 centre = at(middle);
            const double away = std::sqrt(dot(centre, centre));
            if (radius >= least_craft && radius <= largest_craft &&
                (craft_radius == 0 || away < craft_away)) {
                craft = centre;
                craft_radius = radius;
                craft_away = away;
            }
        }
        // A map's middle and half width: held to steps of a quarter of a doubling, its middle to
        // whole texels in the world, so that the edges of shadows do not crawl.
        struct map {
            double u = 0, v = 0, half = 1;
        };
        const int size = std::clamp(sun.map_size, 16, 4096);
        const auto fitted = [&](double u, double v, double half) {
            map m;
            m.half = std::exp2(std::ceil(std::log2(std::max(half, 1.0) * 1.02) * 4) / 4);
            const double texel = 2 * m.half / size;
            const double eu = dot(sun.eye, axes[0]), ev = dot(sun.eye, axes[1]);
            m.u = std::floor((u + eu) / texel + 0.5) * texel - eu;
            m.v = std::floor((v + ev) / texel + 0.5) * texel - ev;
            return m;
        };
        std::array<map, render::sun_maps> maps;
        // (All of it.)
        maps[2] = fitted((lo[0] + hi[0]) / 2, (lo[1] + hi[1]) / 2,
                         std::max(hi[0] - lo[0], hi[1] - lo[1]) / 2);
        // (What lies ahead of the eye, a quarter as wide: a large hull seen close.)
        maps[1] = maps[2];
        if (const double half = std::max(maps[2].half / 4, least_ahead); half < maps[2].half) {
            const auto view = real_view_matrix(view_);
            const v3 ahead = unit({view[0][2], view[1][2], view[2][2]});
            const v3 middle{ahead[0] * half * 0.8, ahead[1] * half * 0.8, ahead[2] * half * 0.8};
            maps[1] = fitted(dot(middle, axes[0]), dot(middle, axes[1]), half);
        }
        maps[0] = maps[1];
        if (craft_radius > 0)
            if (const auto tight =
                    fitted(dot(craft, axes[0]), dot(craft, axes[1]), craft_radius * 1.25);
                tight.half < maps[1].half)
                maps[0] = tight;
        const double margin = (hi[2] - lo[2]) * 0.01 + 16;
        const double lowest = lo[2] - margin, range = hi[2] + margin - lowest;

        auto pass = std::make_shared<render::sun_pass>();
        pass->number = next_pass();
        pass->map_size = size;
        pass->diffuse = sun.diffuse;
        pass->turned = sun.turned;
        pass->soft = sun.soft;
        pass->fill = sun.fill;
        pass->from_eye = sun.from_eye;
        // (The sun glints as strongly as it shines.)
        pass->sun_glint = view_.shine * sun.turned;
        pass->lamp_glint = view_.shine;
        for (std::size_t m = 1; m < maps.size(); ++m)
            if (maps[m].u == maps[m - 1].u && maps[m].v == maps[m - 1].v &&
                maps[m].half == maps[m - 1].half)
                pass->map_of[m] = pass->map_of[m - 1];
        std::array<double, render::sun_maps> texel{};
        for (std::size_t m = 0; m < maps.size(); ++m) {
            texel[m] = 2 * maps[m].half / size;
            pass->bias[m] = static_cast<float>(texel[m] / range);
        }
        const auto matrix = [&](const sunlit_body& body, const map& m) {
            std::array<float, 16> out{};
            for (std::size_t r = 0; r < 3; ++r) {
                out[r * 4] = static_cast<float>(dot(body.turn[r], axes[0]) / m.half);
                out[r * 4 + 1] = static_cast<float>(dot(body.turn[r], axes[1]) / m.half);
                out[r * 4 + 2] = static_cast<float>(dot(body.turn[r], axes[2]) / range);
            }
            out[12] = static_cast<float>((dot(body.from, axes[0]) - m.u) / m.half);
            out[13] = static_cast<float>((dot(body.from, axes[1]) - m.v) / m.half);
            out[14] = static_cast<float>((dot(body.from, axes[2]) - lowest) / range);
            out[15] = 1;
            return out;
        };
        std::vector<std::array<std::array<float, 16>, render::sun_maps>> placed;
        std::vector<unsigned> in_sun;
        for (const auto& body : sunlit_) {
            auto& in = placed.emplace_back();
            for (std::size_t m = 0; m < maps.size(); ++m)
                in[m] = matrix(body, maps[m]);
            // (A body wholly off a map to one side throws nothing into it.)
            unsigned falls_in = 0;
            for (std::size_t m = 0; m < maps.size(); ++m)
                if (pass->map_of[m] == static_cast<int>(m) && over_map(body, in[m]))
                    falls_in |= 1u << m;
            in_sun.push_back(falls_in);
        }
        add_casters(*pass, throwers, lamps, in_sun, placed);
        for (auto& sample : samples_)
            for (const auto& [draw, b] : sample.in_sun) {
                const auto& body = sunlit_[b];
                auto& d = sample.draws[draw];
                d.sun = pass;
                d.in_map = placed[b];
                const double grown = body.size > 0 ? body.size : 1;
                // (Farther out where the edges are softer than usual, which look farther aside.)
                const double out_by = 1.5 * std::max(1.0, static_cast<double>(sun.soft));
                for (std::size_t m = 0; m < maps.size(); ++m)
                    d.sun_offset[m] = static_cast<float>(out_by * texel[m] / grown);
                d.sun_share = body.share;
                d.lamps = body.lamps;
                // (The way to the sun in the model's own axes.)
                std::array<float, 4> light{0, 0, 0, sun.ambient};
                for (std::size_t r = 0; r < 3; ++r)
                    light[r] = static_cast<float>(dot(body.turn[r], to) / grown);
                d.light = light;
            }
    }

    /// Whether any of `body`'s box, taken by `to_map`, lies over the map.
    static bool over_map(const sunlit_body& body, const std::array<float, 16>& to_map) {
        for (std::size_t across = 0; across < 2; ++across) {
            float low = to_map[12 + across], high = low;
            for (std::size_t r = 0; r < 3; ++r) {
                const float a = body.lo[r] * to_map[r * 4 + across];
                const float b = body.hi[r] * to_map[r * 4 + across];
                low += std::min(a, b);
                high += std::max(a, b);
            }
            if (low > 1 || high < -1)
                return false;
        }
        return true;
    }

    /// Without a sun: the bodies a lamp reaches are lit as they are without lighting (the same way
    /// and strengths, no shadows of it), and by the lamps.
    void light_by_lamps(const std::vector<render::lamp>& lamps,
                        const std::vector<thrower>& throwers) {
        auto pass = std::make_shared<render::sun_pass>();
        pass->number = next_pass();
        pass->diffuse = diffuse;
        pass->sun_shadows = false;
        pass->soft = view_.lamp_soft;
        pass->lamp_glint = view_.shine;
        if (!throwers.empty())
            add_casters(*pass, throwers, lamps, {}, {});
        for (auto& sample : samples_)
            for (const auto& [draw, b] : sample.in_sun) {
                const auto& body = sunlit_[b];
                if (!body.lamps)
                    continue;
                auto& d = sample.draws[draw];
                d.sun = pass;
                d.in_map = {};
                d.lamps = body.lamps;
                d.light = {body.own_light[0], body.own_light[1], body.own_light[2], ambient};
            }
    }

    static std::uint64_t next_pass() {
        static std::atomic<std::uint64_t> passes{0};
        return ++passes;
    }

    /// Adds the draws and the glows of `model`, on the device as `kept`, placed so, to `sample`.
    void add_draws(const mesh_model& model, const kept_model& kept, const mesh_placement& place,
                   sample_draws& sample, const std::optional<std::size_t>& sun_body) {
        if (wholly_outside(model, place, window_pixels(view_, target_)))
            return;
        std::array<float, 4> light{0, 0, 0, 1};
        const bool lit = place.light != std::array<float, 3>{};
        if (lit)
            light = {place.light[0] * diffuse, place.light[1] * diffuse, place.light[2] * diffuse,
                     ambient};
        for (std::size_t p = 0; p < model.parts.size() && p < kept.meshes.size(); ++p) {
            const auto& part = model.parts[p];
            const int level = place.level_of(part);
            const bool dimmed = level < 100;
            const auto glass = dimmed ? glass_at(part, level) : dimmed_glass{};
            const bool lamp = dimmed ? glass.of.lamp : part.lamp;
            render::gpu_draw d;
            d.mesh = kept.meshes[p];
            d.texture = texture_of(part, kept);
            d.cutoff = part.cutoff;
            d.clip = place.clip;
            d.cull = culled_hand(model, place);
            if (model.ball) {
                const auto level = ball_level(model, place);
                if (level >= kept.textures.size() || kept.textures[level] < 0)
                    continue;
                d.texture = kept.textures[level];
                d.ball = ball_side_of(model.textures[level]);
                d.ball_in_colour = ball_in_colour(model.textures[level]);
                d.ball_night = model.ball_night;
                d.light =
                    lit ? std::array<float, 4>{place.light[0], place.light[1], place.light[2], 0}
                        : std::array<float, 4>{0, 0, 0, 1};
                give_details(model, part, place, d);
                sample.draws.push_back(d);
                continue;
            }
            // (A depth of 16 bits holds nothing of a body as far as one drawn nearer truly is: it
            // keeps the depth of where it is drawn.)
            if (gpu_->depth_bits() < 32 && place.nearer != 1)
                for (std::size_t c = 0; c < 4; ++c)
                    d.clip[c * 4 + 2] = static_cast<float>(d.clip[c * 4 + 2] / place.nearer);
            if (part.raised != 0 && gpu_->depth_bits() < 32) {
                // (A depth of 16 bits steps 256 times as far as `raised_depth`: nothing is raised,
                // and that is told once.)
                static bool told = false;
                if (!std::exchange(told, true))
                    std::fputs("graphics: the GPU's depth is 16 bits: faces laid over others "
                               "(decal_gap) are not raised and may show the face under them from "
                               "far off\n",
                               stderr);
            } else if (part.raised != 0) {
                // (Its depth, clip z over w, is taken `raised_depth` nearer a layer, where it is
                // turned to the eye.)
                d.raise = static_cast<float>(std::min(part.raised, most_raised) * raised_depth *
                                             place.nearer);
                for (std::size_t c = 0; c < 3; ++c)
                    d.eye[c] = static_cast<float>(place.eye[c]);
            }
            d.light = lamp ? std::array<float, 4>{0, 0, 0, 1} : light;
            d.colour = dimmed ? glass.of.colour : part.colour;
            d.own_light = dimmed && !lamp ? glass.own : 0;
            if (!dimmed && part.stepped(lit)) {
                // (A colour run: the shader is given the way to the light as it is, and picks.)
                d.light = {place.light[0], place.light[1], place.light[2], 0};
                d.steps = static_cast<int>(std::min<std::size_t>(part.run.size(), 8));
                d.smooth = part.smooth;
                for (std::size_t k = 0; k < static_cast<std::size_t>(d.steps); ++k)
                    d.run[k] = {part.run[k][0] / 255.0f, part.run[k][1] / 255.0f,
                                part.run[k][2] / 255.0f, 1.0f};
            }
            if (!dimmed)
                give_details(model, part, place, d);
            // (A lamp is never shaded, nor a sun.)
            if (sun_body && !lamp && !(part.gives_light && d.laid.any())) {
                sample.in_sun.emplace_back(sample.draws.size(), *sun_body);
                if (part.shine > 0 && view_.shine > 0)
                    d.shine = std::min(part.shine, 1.0f);
                if (d.shine > 0 || (view_.sun && view_.sun->from_eye > 0))
                    for (std::size_t c = 0; c < 3; ++c)
                        d.eye[c] = static_cast<float>(place.eye[c]);
            }
            sample.draws.push_back(d);
        }
        // (The lamps' glows of a model the GPU draws, for a GPU that draws the layer's pass.)
        if (target_.layer) {
            const core::stage_scope glowing(core::stage::mesh_glows);
            const auto had = sample.glows.size();
            glows_for_gpu(model, place, window_pixels(view_, target_), sample.glows);
            // (Too coarse a depth to hide a glow by.)
            if (gpu_->depth_bits() < 32)
                for (std::size_t g = had; g < sample.glows.size(); ++g)
                    sample.glows[g].depth = 1;
        }
    }

    /// Gives `d`, which draws `part` of `model` placed so, the part's pattern and marking.
    void give_details(const mesh_model& model, const mesh_model::part& part,
                      const mesh_placement& place, render::gpu_draw& d) {
        if (!place.details)
            return;
        const auto* const pattern = pattern_of(model, part);
        const bool detail = pattern && pattern->what == render::pattern::kind::detail;
        if (pattern && (!detail || place.patterned > 0))
            d.laid.pattern = device_pattern(model.patterns[static_cast<std::size_t>(part.pattern)]);
        if (mark_of(model, part) && place.patterned > 0 && !model.ball)
            d.laid.mark = device_pattern(model.patterns[static_cast<std::size_t>(part.mark)]);
        // (In a view that is not lit no side of a world is its night.)
        const bool lit = place.light != std::array<float, 3>{};
        d.laid.lay =
            part.lay == render::pattern_lay::round && !lit ? render::pattern_lay::whole : part.lay;
        d.laid.strength = detail ? (model.ball ? part.strength : strength_of(part, lit)) *
                                       static_cast<float>(place.patterned)
                                 : 0;
        d.laid.mark_share = static_cast<float>(place.patterned);
        d.laid.lowest = render::lowest_on_run(part);
        if (part.lay == render::pattern_lay::sun)
            for (std::size_t c = 0; c < 3; ++c)
                d.eye[c] = static_cast<float>(place.eye[c]);
    }

    /// A pattern on the device, uploaded the first time it is drawn (-1: the device refused it).
    int device_pattern(const std::shared_ptr<const render::pattern>& pattern) {
        const auto [at, added] = patterns_.try_emplace(pattern, -1);
        if (added && !gpu_->lost()) {
            const auto id = gpu_->upload_pattern(*pattern);
            at->second = id ? *id : -1;
            if (!id) {
                static bool told = false;
                if (!std::exchange(told, true))
                    std::fputs(core::tr("mesh_painter.warning_models_drawn_without_what",
                                        {id.error().message})
                                   .c_str(),
                               stderr);
            }
        }
        return at->second;
    }

    /// Lets go of a model's copy on the device.
    void release(const kept_model& kept) {
        if (gpu_->lost())
            return;
        for (const int mesh : kept.meshes)
            if (mesh >= 0)
                gpu_->release_mesh(mesh);
        for (const int texture : kept.textures)
            if (texture >= 0)
                gpu_->release_texture(texture);
    }

    /// A posed model on the device: the pictures and the parts that do not move are its model's,
    /// the others its own.
    struct kept_pose {
        kept_model seen;
        std::vector<int> own; ///< of each part, its own copy (-1: none yet)
        std::uint64_t version = 0;
    };

    void release_own(const kept_pose& kept) {
        for (const int mesh : kept.own)
            if (mesh >= 0 && !gpu_->lost())
                gpu_->release_mesh(mesh);
    }

    /// `posed` on the device, its points sent with the others' as the picture ends (`send_moved`).
    const kept_model* upload(const posed_mesh& posed) {
        const auto* const still = upload(*posed.of);
        if (!still)
            return nullptr;
        auto& kept = posed_on_card_[&posed];
        kept.seen.textures = still->textures;
        kept.seen.meshes = still->meshes;
        kept.own.resize(still->meshes.size(), -1);
        for (std::size_t p = 0; p < still->meshes.size(); ++p) {
            if (!posed.moved[p] || still->meshes[p] < 0)
                continue;
            const auto& part = posed.model.parts[p];
            if (kept.own[p] < 0) {
                const auto id = gpu_->upload_mesh(part.points, part.indices);
                kept.own[p] = id ? *id : -1;
            } else if (kept.version != posed.version) {
                moved_.push_back({kept.own[p], part.points});
                moved_in_.push_back({&kept, p, part.indices});
            }
            // (One the device refuses is drawn as its file leaves it.)
            if (kept.own[p] >= 0)
                kept.seen.meshes[p] = kept.own[p];
        }
        kept.version = posed.version;
        return gpu_->lost() ? nullptr : &kept.seen;
    }

    /// Sends the points of the parts posed anew for this picture, all at once.
    void send_moved() {
        if (!moved_.empty() && !gpu_->lost() && !gpu_->update_meshes(moved_)) {
            // (A device that cannot change a mesh is given each again, and the draws gathered are
            // told its new number.)
            std::map<int, int> again;
            for (std::size_t n = 0; n < moved_.size() && !gpu_->lost(); ++n) {
                const auto& whose = moved_in_[n];
                const auto id = gpu_->upload_mesh(moved_[n].points, whose.indices);
                gpu_->release_mesh(moved_[n].mesh);
                whose.kept->own[whose.part] = id ? *id : -1;
                again[moved_[n].mesh] = id ? *id : -1;
            }
            const auto told = [&again](int& mesh) {
                if (const auto at = again.find(mesh); at != again.end())
                    mesh = at->second;
            };
            for (auto& sample : samples_)
                for (auto& draw : sample.draws)
                    told(draw.mesh);
            for (auto& body : sunlit_)
                for (auto& solid : body.meshes)
                    told(solid.mesh);
        }
        moved_.clear();
        moved_in_.clear();
    }

    /// The model on the device, uploaded the first time it is drawn, and again if what is at its
    /// address is no longer the model uploaded; null once the device is lost. A part or picture
    /// the device refuses is left out (said once).
    const kept_model* upload(const mesh_model& model) {
        if (gpu_->lost())
            return nullptr;
        const auto shape = shape_of(model);
        if (const auto it = uploaded_.find(&model); it != uploaded_.end()) {
            if (it->second.shape == shape)
                return &it->second;
            release(it->second);
            uploaded_.erase(it);
        }
        kept_model kept;
        kept.shape = shape;
        std::string refused;
        for (const auto& texture : model.textures) {
            const auto id = gpu_->upload_texture(texture);
            kept.textures.push_back(id ? *id : -1);
            if (!id && refused.empty())
                refused = id.error().message;
        }
        for (const auto& part : model.parts) {
            if (!well_formed(part)) {
                kept.meshes.push_back(-1);
                continue;
            }
            const auto id = gpu_->upload_mesh(part.points, part.indices);
            kept.meshes.push_back(id ? *id : -1);
            if (!id && refused.empty())
                refused = id.error().message;
        }
        if (gpu_->lost())
            return nullptr;
        if (!refused.empty()) {
            gpu_->note_fault();
            std::fputs(core::tr("mesh_painter.warning_model_drawn_without_what", {refused}).c_str(),
                       stderr);
        }
        return &uploaded_.emplace(&model, std::move(kept)).first->second;
    }

    mesh_source meshes_;
    std::shared_ptr<render::gpu_surface> gpu_;
    detail_choice choice_, glass_;
    std::vector<render::gpu_pane> panes_; ///< for the pass of a layer's last sample
    std::map<std::shared_ptr<const render::pattern>, int> patterns_;
    view3d view_{};
    paint_target target_{};
    std::vector<sample_draws> samples_; ///< one, or one for each sample of the target's layer
    std::vector<sunlit_body> sunlit_;
    /// A body of a radius from `least_craft` up to `largest_craft` is a craft the sharpest
    /// shadow map may be fitted to (a smaller one is a piece of something); the map of what lies
    /// ahead is at least `least_ahead` each side of its middle.
    static constexpr double least_craft = 64, largest_craft = 3000, least_ahead = 2000;
    detail_memory detail_;
    std::shared_ptr<kept_depths> kept_places_; ///< of the view being drawn (null: not kept)
    std::map<const mesh_model*, kept_model> uploaded_;
    posed_meshes posed_;
    held_poses held_; ///< those placed in the picture being drawn
    std::map<const posed_mesh*, kept_pose> posed_on_card_;
    /// The points to be sent as the picture ends, and whose each of them are.
    struct moved_part {
        kept_pose* kept = nullptr;
        std::size_t part = 0;
        std::span<const std::uint32_t> indices;
    };
    std::vector<render::mesh_update> moved_;
    std::vector<moved_part> moved_in_;
};

/// Where a presentation's GPU is kept: it may be given after its first painters were made.
using gpu_slot = std::shared_ptr<std::shared_ptr<render::gpu_surface>>;

/// The GPU's painter once the presentation has a GPU, the software painter until then. A screen
/// made before the window (a fight asked for on the command line is made before the GPU is
/// opened) makes its painter before there is a GPU; this one takes the GPU's painter at the first
/// picture begun after the GPU came, and keeps it (a GPU lost later is drawn round by that painter
/// itself). Without a GPU it is the software painter all along.
class chosen_painter final : public model_painter {
public:
    chosen_painter(mesh_source meshes, gpu_slot gpu, detail_choice detail, detail_choice glass)
        : meshes_(std::move(meshes)), gpu_(std::move(gpu)), choice_(std::move(detail)),
          glass_(std::move(glass)) {}

    void begin(const view3d& view, paint_target target) override {
        if (!on_gpu_ && *gpu_ && !(*gpu_)->lost()) {
            painter_ = make_gpu_painter(meshes_, *gpu_, choice_, glass_);
            on_gpu_ = true;
        }
        chosen().begin(view, target);
    }
    void draw(const draw_object& object) override { chosen().draw(object); }
    void end() override { chosen().end(); }
    std::shared_ptr<const mesh_depths> take_depths() override { return chosen().take_depths(); }
    bool has_model(const model_ref& ref) const override {
        return meshes_ && meshes_(ref) != nullptr;
    }
    std::optional<seen_extent> extent_of(const view3d& view,
                                         const draw_object& object) const override {
        return extent_from(meshes_, view, object);
    }

private:
    model_painter& chosen() {
        if (!painter_)
            painter_ = make_software_painter(meshes_, choice_, glass_);
        return *painter_;
    }

    mesh_source meshes_;
    gpu_slot gpu_;
    detail_choice choice_, glass_;
    std::unique_ptr<model_painter> painter_;
    bool on_gpu_ = false;
};

/// The two-plane renderer and the mesh painters.
class truecolour_presentation final : public presentation {
public:
    bool meshes_on_gpu() const override { return *gpu_ && !(*gpu_)->lost(); }

    truecolour_presentation(int per_unit, mesh_source meshes,
                            std::shared_ptr<render::gpu_surface> gpu)
        : per_unit_(std::clamp(per_unit, 1, render::two_plane_renderer::max_pixels_per_unit)),
          meshes_(std::move(meshes)),
          gpu_(std::make_shared<std::shared_ptr<render::gpu_surface>>(std::move(gpu))) {}

    /// One that fills a frame of this size with each screen's space (see
    /// `make_framed_presentation`).
    truecolour_presentation(int frame_width, int frame_height, mesh_source meshes,
                            std::shared_ptr<render::gpu_surface> gpu, bool soft_text)
        : per_unit_(1), frame_width_(std::max(1, frame_width)),
          frame_height_(std::max(1, frame_height)), framed_(true), soft_text_(soft_text),
          meshes_(std::move(meshes)),
          gpu_(std::make_shared<std::shared_ptr<render::gpu_surface>>(std::move(gpu))) {}

    std::unique_ptr<render::renderer> make_renderer() override {
        auto drawn = std::make_unique<render::two_plane_renderer>(per_unit_);
        drawn->set_soft_text(soft_text_);
        if (framed_)
            drawn->set_unit_rule(
                [w = frame_width_, h = frame_height_](const core::layout_space& s) {
                    return pixels_per_unit_filling(w, h, s);
                });
        return drawn;
    }
    int pixels_per_unit(const core::layout_space& space) const override {
        return framed_ ? std::clamp(pixels_per_unit_filling(frame_width_, frame_height_, space), 1,
                                    render::two_plane_renderer::max_pixels_per_unit)
                       : per_unit_;
    }
    // (The painters of meshes need no angle tables: only the removed painter of the original
    // models used them.)
    std::unique_ptr<model_painter> make_painter(const space3d::trig& /*trig*/) override {
        if (*gpu_ && !(*gpu_)->lost())
            return make_gpu_painter(meshes_, *gpu_, detail_, glass_);
        // (Software until a GPU is given: see `chosen_painter`.)
        return std::make_unique<chosen_painter>(meshes_, gpu_, detail_, glass_);
    }
    bool wants_gpu() const override { return true; }
    bool draws_full_colour() const override { return true; }
    bool draws_meshes() const override { return static_cast<bool>(meshes_); }
    void use_gpu(std::shared_ptr<render::gpu_surface> gpu) override { *gpu_ = std::move(gpu); }
    void show_surface_detail(std::optional<bool> shown) override { *detail_ = as_choice(shown); }
    void show_glass(std::optional<bool> shown) override { *glass_ = as_choice(shown); }

private:
    static surface_detail as_choice(std::optional<bool> shown) {
        return !shown ? surface_detail::automatic
                      : (*shown ? surface_detail::on : surface_detail::off);
    }

    int per_unit_;
    int frame_width_ = 0, frame_height_ = 0;
    bool framed_ = false;
    bool soft_text_ = true;
    mesh_source meshes_;
    gpu_slot gpu_;
    std::shared_ptr<surface_detail> detail_ =
        std::make_shared<surface_detail>(surface_detail::automatic);
    std::shared_ptr<surface_detail> glass_ =
        std::make_shared<surface_detail>(surface_detail::automatic);
};

} // namespace

std::array<double, 3> mesh_placement::camera_of(const std::array<float, 3>& point) const {
    std::array<double, 3> c = centre;
    for (std::size_t col = 0; col < 3; ++col)
        for (std::size_t r = 0; r < 3; ++r)
            c[col] += point[r] * axes[r][col];
    return c;
}

std::array<double, 3> mesh_placement::on_picture(const std::array<double, 3>& c) const {
    return {per_unit * (centre_x + focal * c[0] / c[2]),
            per_unit * (centre_y + focal * c[1] / c[2]), c[2]};
}

std::optional<seen_extent> mesh_extent(const mesh_model& model, const mesh_placement& place) {
    // (Held to what the whole numbers of the answer take: a point at the least depth can land very
    // far off.)
    constexpr double reach = 1 << 20;
    double left = reach, top = reach, right = -reach, bottom = -reach;
    bool any = false;
    const auto take = [&](const std::array<double, 3>& camera) {
        const auto at = place.on_picture(camera);
        const double x = std::clamp(at[0] / place.per_unit, -reach, reach);
        const double y = std::clamp(at[1] / place.per_unit, -reach, reach);
        left = std::min(left, x), right = std::max(right, x);
        top = std::min(top, y), bottom = std::max(bottom, y);
        any = true;
    };
    for (const auto& part : model.parts) {
        if (!well_formed(part))
            continue;
        for (std::size_t t = 0; t + 2 < part.indices.size(); t += 3) {
            std::array<std::array<double, 3>, 3> cam{};
            for (std::size_t n = 0; n < 3; ++n) {
                const auto& p = part.points[part.indices[t + n]];
                cam[n] = place.camera_of({p.x, p.y, p.z});
            }
            for (std::size_t n = 0; n < 3; ++n) {
                const auto &from = cam[n], &to = cam[(n + 1) % 3];
                const bool from_in = from[2] >= near_depth, to_in = to[2] >= near_depth;
                if (from_in)
                    take(from);
                if (from_in != to_in) {
                    const double k = (near_depth - from[2]) / (to[2] - from[2]);
                    take({from[0] + k * (to[0] - from[0]), from[1] + k * (to[1] - from[1]),
                          near_depth});
                }
            }
        }
    }
    if (!any)
        return std::nullopt;
    // (A little over, so that a middle that falls on the line between two units, as a symmetric
    // ship's dead ahead does, is not moved from one to the other by the last bit of a sum.)
    seen_extent out;
    out.x = whole_of(std::floor((left + right) / 2 + 1.0 / 256));
    out.y = whole_of(std::floor((top + bottom) / 2 + 1.0 / 256));
    out.half_w = whole_of(std::ceil((right - left) / 2));
    out.half_h = whole_of(std::ceil((bottom - top) / 2));
    return out;
}

std::optional<std::array<double, 3>>
mesh_placement::project(const std::array<float, 3>& point) const {
    const auto c = camera_of(point);
    if (c[2] < near_depth)
        return std::nullopt;
    return on_picture(c);
}

namespace {

/// The eye (the camera's 0, 0, 0) in the model space of `place`, by Cramer's rule; where its axes
/// are flat (drawn at no size), the middle of the model.
std::array<double, 3> eye_of(const mesh_placement& place) {
    const auto& a = place.axes;
    // (`sum over r of eye[r] * axes[r][c] = -centre[c]`.)
    const auto of = [](const std::array<double, 3>& x, const std::array<double, 3>& y,
                       const std::array<double, 3>& z) {
        return x[0] * (y[1] * z[2] - y[2] * z[1]) - x[1] * (y[0] * z[2] - y[2] * z[0]) +
               x[2] * (y[0] * z[1] - y[1] * z[0]);
    };
    const double whole = of(a[0], a[1], a[2]);
    if (whole == 0)
        return {};
    const std::array<double, 3> to{-place.centre[0], -place.centre[1], -place.centre[2]};
    return {of(to, a[1], a[2]) / whole, of(a[0], to, a[2]) / whole, of(a[0], a[1], to) / whole};
}

} // namespace

mesh_placement place_mesh(const view3d& view, const draw_object& object, int width, int height,
                          int per_unit, const std::array<double, 2>& looked_at) {
    mesh_placement out;
    out.per_unit = std::max(1, per_unit);
    out.centre_x = view.window.centre_x - looked_at[0] / out.per_unit;
    out.centre_y = view.window.centre_y - looked_at[1] / out.per_unit;
    out.focal = std::max(1, view.window.focal);
    // The orientation the light is turned by (in Q15's units: 32768 is 1).
    std::array<std::array<double, 3>, 3> turn{};
    if (view.real_camera || object.real_orientation) {
        // A game of files' rotations, unrounded: the camera's matrix and the object's axes in real
        // numbers, the place's sums in double precision.
        const auto v = real_view_matrix(view);
        const auto o =
            object.real_orientation ? *object.real_orientation : real_of(object.orientation);
        for (std::size_t r = 0; r < 3; ++r)
            for (std::size_t c = 0; c < 3; ++c) {
                double sum = 0;
                for (std::size_t k = 0; k < 3; ++k)
                    sum += o[r][k] * v[k][c];
                out.axes[r][c] = sum * static_cast<double>(object.size);
                turn[r][c] = 32768.0 * o[r][c];
            }
        const std::array<double, 3> from{object.x + static_cast<double>(object.part[0]),
                                         object.y + static_cast<double>(object.part[1]),
                                         object.z + static_cast<double>(object.part[2])};
        for (std::size_t c = 0; c < 3; ++c) {
            out.centre[c] = 0;
            for (std::size_t r = 0; r < 3; ++r)
                out.centre[c] += from[r] * v[r][c];
        }
    } else {
        const auto v = view_matrix(view);
        const auto axes = space3d::multiply(object.orientation, v);
        // (The point's coordinates may be wider than 16 bits: the sums are taken in 64.)
        const std::array<std::int64_t, 3> from{object.x, object.y, object.z};
        std::array<std::int64_t, 3> centre{};
        for (std::size_t c = 0; c < 3; ++c)
            for (std::size_t r = 0; r < 3; ++r)
                centre[c] += from[r] * v[r][c];
        for (std::size_t r = 0; r < 3; ++r)
            for (std::size_t c = 0; c < 3; ++c) {
                out.axes[r][c] = axes[r][c] * static_cast<double>(object.size);
                turn[r][c] = object.orientation[r][c];
            }
        for (std::size_t c = 0; c < 3; ++c)
            out.centre[c] = static_cast<double>(centre[c]);
        // (The parts of a unit past the whole ones, where there are any: none leaves the sums as
        // the whole numbers give them.)
        if (object.part[0] != 0 || object.part[1] != 0 || object.part[2] != 0)
            for (std::size_t c = 0; c < 3; ++c)
                for (std::size_t r = 0; r < 3; ++r)
                    out.centre[c] += static_cast<double>(object.part[r]) * v[r][c];
    }

    out.nearer = std::clamp(object.nearer, 1e-9, 1.0);
    out.eye = eye_of(out);
    out.lamps = object.lamps;

    // Clip space from the camera's: x = s(cx z + f x) - z, y = z - s(cy z + f y), the depth
    // from 1 at the nearest the original draws toward 0 far off, and w = z (the depth is near / z,
    // as the software painter's: see `screen_point`; with no far plane nothing is cut for being
    // far).
    const double sx = 2.0 * out.per_unit / std::max(1, width),
                 sy = 2.0 * out.per_unit / std::max(1, height);
    const std::array<std::array<double, 4>, 4> rows = {{
        {out.focal * sx, 0.0, sx * out.centre_x - 1.0, 0.0},
        {0.0, -out.focal * sy, 1.0 - sy * out.centre_y, 0.0},
        {0.0, 0.0, 0.0, near_depth * out.nearer},
        {0.0, 0.0, 1.0, 0.0},
    }};
    for (std::size_t row = 0; row < 4; ++row) {
        const auto& f = rows[row];
        for (std::size_t r = 0; r < 3; ++r)
            out.clip[r * 4 + row] = static_cast<float>(
                f[0] * out.axes[r][0] + f[1] * out.axes[r][1] + f[2] * out.axes[r][2]);
        out.clip[12 + row] = static_cast<float>(f[0] * out.centre[0] + f[1] * out.centre[1] +
                                                f[2] * out.centre[2] + f[3]);
    }

    if (view.shaded) {
        // The light through the object's own turn only, as the original lights a model's faces.
        const auto& light = object.light ? *object.light : view.light;
        std::array<double, 3> l{};
        for (std::size_t c = 0; c < 3; ++c)
            for (std::size_t r = 0; r < 3; ++r)
                l[c] += light[r] * turn[c][r];
        const double length = std::sqrt(l[0] * l[0] + l[1] * l[1] + l[2] * l[2]);
        if (length > 0)
            for (std::size_t c = 0; c < 3; ++c)
                out.light[c] = static_cast<float>(l[c] / length);
    }
    return out;
}

namespace {

using vec3_of_ball = std::array<double, 3>;

/// How much more a pane covers along its face than straight on, of what it leaves there.
constexpr float glass_edge = 0.4f;
/// The colour of the sun on glass.
constexpr std::array<double, 3> glass_glint{255, 250, 238};

} // namespace

void glaze(mesh_model& model, const std::string& material, float cover, float shine) {
    std::vector<mesh_model::part> solid;
    for (auto& part : model.parts) {
        if (part.material != material || part.lamp) {
            solid.push_back(std::move(part));
            continue;
        }
        part.glass = std::clamp(cover, 0.0f, 1.0f);
        part.shine = std::clamp(shine, 0.0f, 1.0f);
        model.panes.push_back(std::move(part));
    }
    model.parts = std::move(solid);
}

float glass_cover(float cover, float facing) {
    const float along = 1 - std::clamp(facing, 0.0f, 1.0f);
    return cover + (1 - cover) * glass_edge * along * along * along;
}

void add_panes(const mesh_model& model, const mesh_placement& place,
               const std::array<float, 3>& light, float share, const render::rect& cut,
               std::vector<render::gpu_pane>& out) {
    if (model.panes.empty() || wholly_outside(model, place, cut))
        return;
    using vec3 = std::array<double, 3>;
    const auto dot = [](const vec3& a, const vec3& b) {
        return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
    };
    const vec3 sun{light[0], light[1], light[2]};
    const bool lit = dot(sun, sun) > 0;
    const std::array<double, 4> edges{static_cast<double>(cut.x), static_cast<double>(cut.y),
                                      static_cast<double>(cut.x) + cut.w,
                                      static_cast<double>(cut.y) + cut.h};
    for (const auto& part : model.panes) {
        if (!well_formed(part))
            continue;
        for (std::size_t t = 0; t + 2 < part.indices.size(); t += 3) {
            std::array<vec3, 3> at{}, cam{};
            bool behind = false, ahead = false;
            for (std::size_t n = 0; n < 3; ++n) {
                const auto& p = part.points[part.indices[t + n]];
                at[n] = {p.x, p.y, p.z};
                cam[n] = place.camera_of({p.x, p.y, p.z});
                (cam[n][2] < near_depth ? behind : ahead) = true;
            }
            if (!ahead)
                continue;
            // (Cut at the nearest the original draws, as a solid face is.)
            std::array<vec3, 4> poly{cam[0], cam[1], cam[2]};
            std::size_t sides = 3;
            if (behind) {
                sides = 0;
                for (std::size_t n = 0; n < 3; ++n) {
                    const auto &from = cam[n], &to = cam[(n + 1) % 3];
                    const bool from_in = from[2] >= near_depth, to_in = to[2] >= near_depth;
                    if (from_in)
                        poly[sides++] = from;
                    if (from_in != to_in) {
                        const double k = (near_depth - from[2]) / (to[2] - from[2]);
                        poly[sides++] = {from[0] + k * (to[0] - from[0]),
                                         from[1] + k * (to[1] - from[1]), near_depth};
                    }
                }
            }
            std::array<std::array<float, 3>, 4> corners{};
            std::array<double, 4> reach{edges[2], edges[3], edges[0], edges[1]};
            for (std::size_t n = 0; n < sides; ++n) {
                const auto on = place.on_picture(poly[n]);
                corners[n] = {static_cast<float>(on[0]), static_cast<float>(on[1]),
                              static_cast<float>(near_depth / on[2] * place.nearer)};
                reach = {std::min(reach[0], on[0]), std::min(reach[1], on[1]),
                         std::max(reach[2], on[0]), std::max(reach[3], on[1])};
            }
            if (reach[0] >= edges[2] || reach[1] >= edges[3] || reach[2] <= edges[0] ||
                reach[3] <= edges[1])
                continue;
            auto normal = cross({at[1][0] - at[0][0], at[1][1] - at[0][1], at[1][2] - at[0][2]},
                                {at[2][0] - at[0][0], at[2][1] - at[0][1], at[2][2] - at[0][2]});
            const double length = std::sqrt(dot(normal, normal));
            if (!(length > 0))
                continue;
            vec3 look{};
            for (std::size_t k = 0; k < 3; ++k) {
                normal[k] /= length;
                look[k] = place.eye[k] - (at[0][k] + at[1][k] + at[2][k]) / 3;
            }
            const double away = std::sqrt(dot(look, look));
            const double facing = away > 0 ? dot(normal, look) / away : 1;
            const double cover = glass_cover(part.glass, static_cast<float>(std::abs(facing)));
            double bright = 1, glint = 0;
            if (lit) {
                const double turned = dot(normal, sun);
                bright = 0.55 + 0.45 * std::abs(turned) * share;
                // (The sun thrown at the eye: it and the eye on one side of the pane.)
                if (away > 0 && turned * facing > 0 && part.shine > 0) {
                    const double thrown = 2 * turned * facing - dot(look, sun) / away;
                    if (thrown > 0)
                        glint = 0.6 * part.shine * share * std::pow(thrown, 140);
                }
            }
            // The glint laid over the tint, as one colour and one coverage.
            const double under = cover * (1 - glint), whole = under + glint;
            render::gpu_pane pane;
            for (std::size_t k = 0; k < 3; ++k) {
                const double colour = 255.0 * std::clamp(part.colour[k], 0.0f, 1.0f) * bright;
                pane.rgba[k] = static_cast<std::uint8_t>(
                    std::clamp(whole > 0 ? (colour * under + glass_glint[k] * glint) / whole : 0.0,
                               0.0, 255.0) +
                    0.5);
            }
            pane.rgba[3] = static_cast<std::uint8_t>(std::clamp(whole, 0.0, 1.0) * 255 + 0.5);
            for (std::size_t n = 2; n < sides; ++n) {
                pane.corners = {corners[0], corners[n - 1], corners[n]};
                out.push_back(pane);
            }
        }
    }
}

namespace {

/// The colour the stretch of `picture` on each triangle of `part` comes to (see
/// `mesh_model::part::faces`): the mean of sixteen places spread evenly over the triangle, of those
/// of them that are not cut out of it.
std::vector<std::array<float, 4>> face_colours(const mesh_model::part& part,
                                               const content::image& picture) {
    std::vector<std::array<float, 4>> out;
    if (!well_formed(part) || picture.width <= 0 || picture.height <= 0)
        return out;
    // (The middles of the triangles it falls into with each side cut in four.)
    constexpr int cuts = 4;
    std::vector<std::array<float, 2>> spots;
    for (int row = 0; row < cuts; ++row)
        for (int at = 0; at < cuts - row; ++at) {
            const auto x = static_cast<float>(at), y = static_cast<float>(row);
            spots.push_back({(x + 1.0f / 3) / cuts, (y + 1.0f / 3) / cuts});
            if (at + 1 < cuts - row)
                spots.push_back({(x + 2.0f / 3) / cuts, (y + 2.0f / 3) / cuts});
        }
    // (The picture is repeated past its edges, as the GPU has it.)
    const auto pixel = [](float place, int size) {
        // (Places far enough apart have none between them that is a number.)
        const float part_of = std::isfinite(place) ? place - std::floor(place) : 0.0f;
        return static_cast<std::size_t>(
            std::clamp(static_cast<int>(part_of * static_cast<float>(size)), 0, size - 1));
    };
    out.reserve(part.indices.size() / 3);
    for (std::size_t t = 0; t < part.indices.size(); t += 3) {
        const auto& a = part.points[part.indices[t]];
        const auto& b = part.points[part.indices[t + 1]];
        const auto& c = part.points[part.indices[t + 2]];
        std::array<float, 4> sum{};
        for (const auto& [to_b, to_c] : spots) {
            const auto x = pixel(a.u + (b.u - a.u) * to_b + (c.u - a.u) * to_c, picture.width);
            const auto y = pixel(a.v + (b.v - a.v) * to_b + (c.v - a.v) * to_c, picture.height);
            const auto* const p =
                &picture.pixels[(y * static_cast<std::size_t>(picture.width) + x) * 4];
            if (part.cutoff > 0 && static_cast<float>(p[3]) / 255.0f * part.colour[3] < part.cutoff)
                continue;
            for (std::size_t ch = 0; ch < 3; ++ch)
                sum[ch] += static_cast<float>(p[ch]);
            sum[3] += 1;
        }
        for (std::size_t ch = 0; ch < 3; ++ch)
            sum[ch] /= 255.0f * std::max(sum[3], 1.0f);
        sum[3] /= static_cast<float>(spots.size());
        out.push_back(sum);
    }
    return out;
}

} // namespace

model_pictures pictures_of(const formats::gltf_model& model) {
    model_pictures out;
    out.of.resize(model.images.size());
    out.cutting.resize(model.images.size());
    for (std::size_t i = 0; i < model.images.size(); ++i) {
        // (A file may hold pictures of other things, as of how rough a surface is.)
        bool whole = false, cutting = false;
        for (const auto& mesh : model.meshes)
            if (mesh.texture == static_cast<int>(i))
                (mesh.cutoff > 0 ? cutting : whole) = true;
        const bool held = i >= model.image_faults.size() || model.image_faults[i].empty();
        const auto decoded = [&](bool with_alpha) -> core::result<content::image> {
            if (!held)
                return core::fail(core::errc::not_found, model.image_faults[i]);
            auto picture = with_alpha ? formats::decode_picture_rgba(model.images[i])
                                      : formats::decode_picture(model.images[i]);
            return picture ? content::to_rgba(*picture) : std::move(picture);
        };
        std::string why;
        if (whole) {
            if (auto rgba = decoded(false))
                out.of[i] = std::move(*rgba);
            else
                why = rgba.error().message;
        }
        if (cutting) {
            if (auto rgba = decoded(true))
                out.cutting[i] = std::move(*rgba);
            else
                why = rgba.error().message;
        }
        if (!why.empty())
            out.refused.push_back(core::tr(
                "mesh_painter.picture_cannot_use",
                {i < model.image_names.size() ? model.image_names[i] : std::to_string(i + 1),
                 why}));
    }
    return out;
}

mesh_model make_mesh_model(const formats::gltf_model& model, float scale,
                           std::vector<std::string>* refused) {
    mesh_model out;
    auto pictures = pictures_of(model);
    if (refused)
        *refused = std::move(pictures.refused);
    const auto numbered = [&out](std::vector<std::optional<content::image>>& of) {
        std::vector<int> numbers(of.size(), -1);
        for (std::size_t i = 0; i < of.size(); ++i)
            if (of[i]) {
                numbers[i] = static_cast<int>(out.textures.size());
                out.textures.push_back(std::move(*of[i]));
            }
        return numbers;
    };
    const auto texture_of = numbered(pictures.of), cutting_of = numbered(pictures.cutting);
    for (const auto& mesh : model.meshes) {
        mesh_model::part part;
        part.colour = mesh.colour;
        part.material = mesh.material;
        part.lamp = mesh.emissive[0] > 0 || mesh.emissive[1] > 0 || mesh.emissive[2] > 0;
        part.glow = mesh.emissive;
        part.run = mesh.run;
        if (mesh.texture >= 0 && static_cast<std::size_t>(mesh.texture) < texture_of.size())
            part.texture =
                (mesh.cutoff > 0 ? cutting_of : texture_of)[static_cast<std::size_t>(mesh.texture)];
        part.indices = mesh.indices;
        if (part.texture >= 0)
            part.cutoff = mesh.cutoff;
        else if (mesh.texture < 0 && mesh.colour[3] < mesh.cutoff)
            part.indices.clear(); // (without a picture it is there as a whole, or not at all)
        part.points.resize(mesh.positions.size());
        for (std::size_t i = 0; i < mesh.positions.size(); ++i) {
            auto& p = part.points[i];
            p.x = mesh.positions[i][0] * scale;
            p.y = mesh.positions[i][1] * scale;
            p.z = mesh.positions[i][2] * scale;
            if (i < mesh.uvs.size())
                p.u = mesh.uvs[i][0], p.v = mesh.uvs[i][1];
        }
        if (mesh.normals.size() == mesh.positions.size()) {
            for (std::size_t i = 0; i < mesh.normals.size(); ++i) {
                auto& p = part.points[i];
                p.nx = mesh.normals[i][0], p.ny = mesh.normals[i][1], p.nz = mesh.normals[i][2];
            }
        } else {
            // (Without normals, each point faces the way its triangles do, on the whole.)
            std::vector<std::array<double, 3>> sum(part.points.size());
            for (std::size_t t = 0; t + 2 < part.indices.size(); t += 3) {
                const auto& a = part.points[part.indices[t]];
                const auto& b = part.points[part.indices[t + 1]];
                const auto& c = part.points[part.indices[t + 2]];
                const auto n =
                    cross({b.x - a.x, b.y - a.y, b.z - a.z}, {c.x - a.x, c.y - a.y, c.z - a.z});
                for (std::size_t k = 0; k < 3; ++k)
                    for (std::size_t axis = 0; axis < 3; ++axis)
                        sum[part.indices[t + k]][axis] += n[axis];
            }
            for (std::size_t i = 0; i < sum.size(); ++i) {
                const double length = std::sqrt(sum[i][0] * sum[i][0] + sum[i][1] * sum[i][1] +
                                                sum[i][2] * sum[i][2]);
                if (length > 0) {
                    part.points[i].nx = static_cast<float>(sum[i][0] / length);
                    part.points[i].ny = static_cast<float>(sum[i][1] / length);
                    part.points[i].nz = static_cast<float>(sum[i][2] / length);
                }
            }
        }
        // glTF's nose is +z, and the game's object space has a thing's nose along -z (an object
        // turned by a heading of 0 flies away from the camera, towards -z there): the points and
        // normals are turned half a turn about the up axis, which keeps the triangles' winding.
        for (auto& p : part.points) {
            p.x = -p.x, p.z = -p.z;
            p.nx = -p.nx, p.nz = -p.nz;
        }
        if (part.texture >= 0)
            part.faces = face_colours(part, out.textures[static_cast<std::size_t>(part.texture)]);
        out.parts.push_back(std::move(part));
    }
    bound_mesh(out);
    give_rig(out, model, scale);
    bound_rig(out);
    return out;
}

void light_evenly(mesh_model& model) {
    using place = std::array<float, 3>;
    // The normals of the points in one place, each once with how many have it. Past so many of
    // them they are taken in groups that turn nearly one way, so that the work stays in
    // proportion to the points however many meet.
    constexpr std::size_t most_apart = 256;
    struct normal {
        std::array<double, 3> sum{};
        place mean{}; ///< of those turned to within 60 degrees of it
    };
    struct meeting {
        std::map<place, normal> normals;
        bool grouped = false;
        place key(const place& n) const {
            const auto to = [](float v) { return std::round(v * 8) / 8; };
            return grouped ? place{to(n[0]), to(n[1]), to(n[2])} : n;
        }
        void add(const place& n, const std::array<double, 3>& sum) {
            auto& at = normals[key(n)];
            for (std::size_t k = 0; k < 3; ++k)
                at.sum[k] += sum[k];
        }
    };
    const auto unit = [](const std::array<double, 3>& v) {
        const double length = std::hypot(v[0], v[1], v[2]);
        if (!(length > 0) || !std::isfinite(length))
            return place{};
        return place{static_cast<float>(v[0] / length), static_cast<float>(v[1] / length),
                     static_cast<float>(v[2] / length)};
    };
    // (A node's scale is in its normals: only their way is taken.)
    const auto way = [&](const render::gpu_vertex& p) { return unit({p.nx, p.ny, p.nz}); };
    const auto finite = [](const render::gpu_vertex& p) {
        return std::isfinite(p.x) && std::isfinite(p.y) && std::isfinite(p.z);
    };
    // (A part with no colour run is lit as one that is not even: it has no run to move along.)
    const auto evened = [](const mesh_model::part& part) {
        return !part.lamp && !part.run.empty();
    };
    // The points by their place, in each place by their normals, and those that have one normal in
    // the order of the parts: a station has some hundred thousand. (Places are told apart by a
    // number made of them first. One with a zero below nought is the same as with one above.)
    const auto number_of = [](const place& at) {
        std::uint64_t h = 0;
        for (const float v : at)
            h = (h ^ std::bit_cast<std::uint32_t>(v == 0 ? 0.0f : v)) * 0x9E3779B97F4A7C15u,
            h ^= h >> 32;
        return h;
    };
    struct turned_point {
        std::uint64_t number = 0;
        place at{}, n{};
        std::uint32_t order = 0;
        render::gpu_vertex* point = nullptr;
    };
    std::vector<turned_point> points;
    std::size_t most = 0;
    for (const auto& part : model.parts)
        most += evened(part) ? part.points.size() : 0;
    points.reserve(most);
    for (auto& part : model.parts) {
        if (!evened(part))
            continue;
        part.smooth = true;
        for (auto& p : part.points) {
            const auto n = way(p);
            if (finite(p) && n != place{}) {
                const place at{p.x, p.y, p.z};
                points.push_back(
                    {number_of(at), at, n, static_cast<std::uint32_t>(points.size()), &p});
            }
            p.nx = n[0], p.ny = n[1], p.nz = n[2];
        }
    }
    std::ranges::sort(points, [](const turned_point& a, const turned_point& b) {
        if (a.number != b.number)
            return a.number < b.number;
        return std::tie(a.at, a.n, a.order) < std::tie(b.at, b.n, b.order);
    });
    const auto put = [](render::gpu_vertex& p, const place& mean) {
        if (mean != place{})
            p.nx = mean[0], p.ny = mean[1], p.nz = mean[2];
    };
    // The mean of those of `normals` (each with a `sum`) turned to within 60 degrees of each.
    const auto set_means = [&unit](auto& normals, auto&& of) {
        for (auto& one : normals) {
            const auto a = unit(of(one).sum);
            std::array<double, 3> sum{};
            for (auto& other : normals) {
                const auto b = unit(of(other).sum);
                if (&one == &other || a[0] * b[0] + a[1] * b[1] + a[2] * b[2] > 0.5f)
                    for (std::size_t k = 0; k < 3; ++k)
                        sum[k] += of(other).sum[k];
            }
            of(one).mean = unit(sum);
        }
    };
    std::vector<normal> apart;
    for (auto from = points.begin(); from != points.end();) {
        const auto to = std::find_if(from, points.end(),
                                     [&](const turned_point& p) { return p.at != from->at; });
        apart.clear();
        for (auto p = from; p != to; ++p) {
            if (p == from || p->n != (p - 1)->n)
                apart.emplace_back();
            for (std::size_t k = 0; k < 3; ++k)
                apart.back().sum[k] += p->n[k];
        }
        if (apart.size() <= most_apart) {
            set_means(apart, [](normal& n) -> normal& { return n; });
            std::size_t which = 0;
            for (auto p = from; p != to; ++p) {
                if (p != from && p->n != (p - 1)->n)
                    ++which;
                put(*p->point, apart[which].mean);
            }
            from = to;
            continue;
        }
        std::sort(from, to,
                  [](const turned_point& a, const turned_point& b) { return a.order < b.order; });
        meeting here;
        for (auto p = from; p != to; ++p) {
            here.add(p->n, {p->n[0], p->n[1], p->n[2]});
            if (!here.grouped && here.normals.size() > most_apart) {
                const auto had = std::exchange(here.normals, {});
                here.grouped = true;
                for (const auto& [one, of] : had)
                    here.add(one, of.sum);
            }
        }
        set_means(here.normals, [](auto& n) -> normal& { return n.second; });
        for (auto p = from; p != to; ++p)
            put(*p->point, here.normals.at(here.key(p->n)).mean);
        from = to;
    }
}

core::result<mesh_model> make_ball_model(const content::image& picture, float radius, float night) {
    auto levels = ball_levels(picture);
    if (!levels)
        return std::unexpected(levels.error());
    // (An icosahedron, each face cut `cuts` ways, its corners pushed out onto the ball.)
    constexpr int cuts = 14;
    const double g = (1 + std::sqrt(5.0)) / 2;
    const std::array<vec3_of_ball, 12> corners{{{-1, g, 0},
                                                {1, g, 0},
                                                {-1, -g, 0},
                                                {1, -g, 0},
                                                {0, -1, g},
                                                {0, 1, g},
                                                {0, -1, -g},
                                                {0, 1, -g},
                                                {g, 0, -1},
                                                {g, 0, 1},
                                                {-g, 0, -1},
                                                {-g, 0, 1}}};
    constexpr std::array<std::array<int, 3>, 20> faces{
        {{0, 11, 5},  {0, 5, 1},  {0, 1, 7},  {0, 7, 10}, {0, 10, 11}, {1, 5, 9}, {5, 11, 4},
         {11, 10, 2}, {10, 7, 6}, {7, 1, 8},  {3, 9, 4},  {3, 4, 2},   {3, 2, 6}, {3, 6, 8},
         {3, 8, 9},   {4, 9, 5},  {2, 4, 11}, {6, 2, 10}, {8, 6, 7},   {9, 8, 1}}};
    mesh_model::part part;
    for (const auto& face : faces) {
        const auto first = static_cast<std::uint32_t>(part.points.size());
        // (Rows from the face's first corner: row `i` has `cuts + 1 - i` points.)
        std::vector<std::uint32_t> row;
        for (int i = 0, at = 0; i <= cuts; ++i) {
            row.push_back(first + static_cast<std::uint32_t>(at));
            for (int j = 0; j <= cuts - i; ++j, ++at) {
                vec3_of_ball p{};
                double length = 0;
                for (std::size_t k = 0; k < 3; ++k) {
                    p[k] = corners[static_cast<std::size_t>(face[0])][k] * (cuts - i - j) +
                           corners[static_cast<std::size_t>(face[1])][k] * i +
                           corners[static_cast<std::size_t>(face[2])][k] * j;
                    length += p[k] * p[k];
                }
                length = std::sqrt(length);
                render::gpu_vertex v;
                v.nx = static_cast<float>(p[0] / length);
                v.ny = static_cast<float>(p[1] / length);
                v.nz = static_cast<float>(p[2] / length);
                v.x = v.nx * radius, v.y = v.ny * radius, v.z = v.nz * radius;
                part.points.push_back(v);
            }
        }
        for (int i = 0; i < cuts; ++i)
            for (int j = 0; j < cuts - i; ++j) {
                const auto here = row[static_cast<std::size_t>(i)] + static_cast<std::uint32_t>(j);
                const auto next =
                    row[static_cast<std::size_t>(i) + 1] + static_cast<std::uint32_t>(j);
                part.indices.insert(part.indices.end(), {here, next, here + 1});
                if (j < cuts - i - 1)
                    part.indices.insert(part.indices.end(), {next, next + 1, here + 1});
            }
    }
    mesh_model out;
    out.parts.push_back(std::move(part));
    out.textures = std::move(*levels);
    out.ball = radius;
    out.ball_night = std::clamp(night, 0.0f, 1.0f);
    out.closed = true;
    out.box = mesh_model::mesh_box{{-radius, -radius, -radius}, {radius, radius, radius}, radius};
    return out;
}

double pattern_share(double radius, bool round) {
    const double least = round ? least_patterned_round : least_patterned;
    return std::clamp((radius - least) / (least / 2), 0.0, 1.0);
}

double radius_on_picture(const mesh_model& model, const mesh_placement& place) {
    if (!model.box)
        return std::numeric_limits<double>::infinity();
    std::array<float, 3> middle{};
    for (std::size_t k = 0; k < 3; ++k)
        middle[k] = (model.box->lo[k] + model.box->hi[k]) / 2;
    const double depth = place.camera_of(middle)[2];
    if (!(depth > near_depth))
        return std::numeric_limits<double>::infinity();
    double across = 0;
    for (const auto& axis : place.axes)
        across += axis[0] * axis[0];
    return static_cast<double>(place.focal) * place.per_unit * model.box->radius *
           std::sqrt(across) / depth;
}

std::size_t detail_of(const mesh_model& model, double radius, std::size_t was) {
    // (The coarsest form the radius asks for at once, and the coarsest it may still keep.)
    std::size_t asked = 0, kept = 0;
    for (const auto& level : model.levels) {
        asked += radius < level.under ? 1u : 0u;
        kept += radius < level.under * level_return ? 1u : 0u;
    }
    return std::clamp(was, asked, kept);
}

float reach_of(const mesh_model& model) {
    float out = 0;
    for (const auto* parts : {&model.parts, &model.panes})
        for (const auto& part : *parts)
            for (const auto& p : part.points)
                out = std::max(out, std::sqrt(p.x * p.x + p.y * p.y + p.z * p.z));
    return out;
}

void bound_mesh(mesh_model& model) {
    model.box.reset();
    for (const auto& part : model.parts)
        for (const auto& p : part.points) {
            const std::array<float, 3> at{p.x, p.y, p.z};
            if (!model.box)
                model.box = mesh_model::mesh_box{at, at, 0};
            for (std::size_t k = 0; k < 3; ++k) {
                model.box->lo[k] = std::min(model.box->lo[k], at[k]);
                model.box->hi[k] = std::max(model.box->hi[k], at[k]);
            }
        }
    if (!model.box)
        return;
    double farthest = 0;
    for (const auto& part : model.parts)
        for (const auto& p : part.points) {
            const std::array<float, 3> at{p.x, p.y, p.z};
            double sum = 0;
            for (std::size_t k = 0; k < 3; ++k) {
                const double off = at[k] - (model.box->lo[k] + model.box->hi[k]) / 2.0;
                sum += off * off;
            }
            farthest = std::max(farthest, sum);
        }
    model.box->radius = static_cast<float>(std::sqrt(farthest));
}

namespace {

using vec3 = std::array<double, 3>;

double dot3(const vec3& a, const vec3& b) {
    return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
}

vec3 minus3(const vec3& a, const vec3& b) {
    return {a[0] - b[0], a[1] - b[1], a[2] - b[2]};
}

/// A triangle of a model, for `raise_decals`: its part, its first index there, its corners, the
/// way it faces (of length 1) and the box about it.
struct model_face {
    std::size_t part = 0, first = 0;
    std::array<vec3, 3> p{};
    vec3 n{};
    vec3 lo{}, hi{};
};

using flat_triangle = std::array<std::array<double, 2>, 3>;

/// Whether two triangles of one plane cover some of the same ground, by more than an edge or a
/// corner: no line along an edge of either has both wholly on its two sides (touching counts as
/// apart, within a billionth of their size).
bool overlap_flat(const flat_triangle& a, const flat_triangle& b) {
    double size = 0;
    for (const auto* t : {&a, &b})
        for (const auto& c : *t)
            size = std::max({size, std::abs(c[0]), std::abs(c[1])});
    const double slack = 1e-9 * std::max(size, 1e-30);
    for (const auto* t : {&a, &b})
        for (std::size_t k = 0; k < 3; ++k) {
            const auto& from = (*t)[k];
            const auto& to = (*t)[(k + 1) % 3];
            double ax = -(to[1] - from[1]), ay = to[0] - from[0];
            const double length = std::hypot(ax, ay);
            if (!(length > 0))
                continue;
            ax /= length, ay /= length;
            double a_lo = 1e300, a_hi = -1e300, b_lo = 1e300, b_hi = -1e300;
            for (const auto& c : a) {
                const double v = c[0] * ax + c[1] * ay;
                a_lo = std::min(a_lo, v), a_hi = std::max(a_hi, v);
            }
            for (const auto& c : b) {
                const double v = c[0] * ax + c[1] * ay;
                b_lo = std::min(b_lo, v), b_hi = std::max(b_hi, v);
            }
            if (a_hi <= b_lo + slack || b_hi <= a_lo + slack)
                return false;
        }
    return true;
}

/// Whether `over` lies over `under`: facing the same way, all its corners in front of `under`'s
/// plane by more than nothing and no more than `gap`, and covering some of `under` (by more than
/// an edge) as seen along `under`'s normal.
bool lies_over(const model_face& over, const model_face& under, double gap) {
    for (std::size_t k = 0; k < 3; ++k)
        if (over.hi[k] < under.lo[k] - gap || over.lo[k] > under.hi[k] + gap)
            return false;
    if (dot3(over.n, under.n) < 0.9999)
        return false;
    const double plane = dot3(under.n, under.p[0]);
    for (const auto& c : over.p) {
        const double off = dot3(under.n, c) - plane;
        if (!(off > 0) || off > gap)
            return false;
    }
    // (Both in `under`'s plane, seen along the axis its normal is nearest.)
    std::size_t drop = 0;
    for (std::size_t k = 1; k < 3; ++k)
        if (std::abs(under.n[k]) > std::abs(under.n[drop]))
            drop = k;
    const std::size_t u = drop == 0 ? 1 : 0, v = drop == 2 ? 1 : 2;
    flat_triangle a{}, b{};
    for (std::size_t k = 0; k < 3; ++k) {
        const double off = dot3(under.n, over.p[k]) - plane;
        const vec3 on{over.p[k][0] - off * under.n[0], over.p[k][1] - off * under.n[1],
                      over.p[k][2] - off * under.n[2]};
        a[k] = {on[u], on[v]};
        b[k] = {under.p[k][u], under.p[k][v]};
    }
    return overlap_flat(a, b);
}

/// The point of triangle `a`, `b`, `c` nearest `q`.
vec3 nearest_on_triangle(const vec3& q, const vec3& a, const vec3& b, const vec3& c) {
    const vec3 ab = minus3(b, a), ac = minus3(c, a), aq = minus3(q, a);
    const double d1 = dot3(ab, aq), d2 = dot3(ac, aq);
    if (d1 <= 0 && d2 <= 0)
        return a;
    const vec3 bq = minus3(q, b);
    const double d3 = dot3(ab, bq), d4 = dot3(ac, bq);
    if (d3 >= 0 && d4 <= d3)
        return b;
    const double vc = d1 * d4 - d3 * d2;
    if (vc <= 0 && d1 >= 0 && d3 <= 0) {
        const double t = d1 / (d1 - d3);
        return {a[0] + t * ab[0], a[1] + t * ab[1], a[2] + t * ab[2]};
    }
    const vec3 cq = minus3(q, c);
    const double d5 = dot3(ab, cq), d6 = dot3(ac, cq);
    if (d6 >= 0 && d5 <= d6)
        return c;
    const double vb = d5 * d2 - d1 * d6;
    if (vb <= 0 && d2 >= 0 && d6 <= 0) {
        const double t = d2 / (d2 - d6);
        return {a[0] + t * ac[0], a[1] + t * ac[1], a[2] + t * ac[2]};
    }
    const double va = d3 * d6 - d5 * d4;
    if (va <= 0 && (d4 - d3) >= 0 && (d5 - d6) >= 0) {
        const double t = (d4 - d3) / ((d4 - d3) + (d5 - d6));
        return {b[0] + t * (c[0] - b[0]), b[1] + t * (c[1] - b[1]), b[2] + t * (c[2] - b[2])};
    }
    const double sum = va + vb + vc;
    if (!(std::abs(sum) > 0))
        return a;
    const double v = vb / sum, w = vc / sum;
    return {a[0] + ab[0] * v + ac[0] * w, a[1] + ab[1] * v + ac[1] * w,
            a[2] + ab[2] * v + ac[2] * w};
}

} // namespace

namespace {

/// The triangles of `part` whose first indices are `firsts`, in their order, as a part of its own,
/// with those of its lamps (`mesh_model::part::lamps`) that are among them.
mesh_model::part piece_of(const mesh_model::part& part, const std::vector<std::size_t>& firsts) {
    mesh_model::part made;
    static_cast<render::surface&>(made) = part;
    made.texture = part.texture;
    made.cutoff = part.cutoff;
    made.glow = part.glow;
    made.raised = part.raised;
    made.lit_by = part.lit_by;
    made.glass = part.glass;
    made.pattern = part.pattern, made.mark = part.mark;
    made.lay = part.lay, made.strength = part.strength;
    made.hold = part.hold;
    // (Each point's place now, by its place in the part: in a table where the piece is a good share
    // of the part, which a station's hull is, else in a map.)
    constexpr auto none = static_cast<std::uint32_t>(-1);
    std::vector<std::uint32_t> table;
    std::unordered_map<std::uint32_t, std::uint32_t> few;
    if (firsts.size() * 30 >= part.points.size())
        table.assign(part.points.size(), none);
    std::map<std::size_t, std::uint32_t> first_now; // a triangle's first index, then now
    made.indices.reserve(firsts.size() * 3);
    for (const std::size_t t : firsts) {
        if (!part.faces.empty())
            made.faces.push_back(part.faces[t / 3]);
        if (!part.lamps.empty())
            first_now[t] = static_cast<std::uint32_t>(made.indices.size());
        for (std::size_t n = 0; n < 3; ++n) {
            const auto index = part.indices[t + n];
            auto& now = table.empty() ? few.try_emplace(index, none).first->second : table[index];
            if (now == none) {
                now = static_cast<std::uint32_t>(made.points.size());
                made.points.push_back(part.points[index]);
                if (!part.holds.empty())
                    made.holds.push_back(part.holds[index]);
                if (!part.shifts.empty())
                    made.shifts.push_back(part.shifts[index]);
            }
            made.indices.push_back(now);
        }
    }
    made.points.shrink_to_fit(); // (it is kept for the run)
    for (const auto& lamp : part.lamps) {
        if (lamp.triangles.empty() || !first_now.contains(lamp.triangles.front()))
            continue;
        auto moved = lamp;
        for (auto& first : moved.triangles)
            first = first_now.at(first);
        made.lamps.push_back(std::move(moved));
    }
    return made;
}

/// Sets of numbers from 0 up, each by itself at first, that are joined.
class joined_sets {
public:
    explicit joined_sets(std::size_t count) : in_(count) {
        for (std::size_t n = 0; n < count; ++n)
            in_[n] = n;
    }
    /// The least number of the set `n` is in.
    std::size_t root(std::size_t n) {
        while (in_[n] != n)
            n = in_[n] = in_[in_[n]];
        return n;
    }
    void join(std::size_t a, std::size_t b) {
        a = root(a), b = root(b);
        in_[std::max(a, b)] = std::min(a, b);
    }

private:
    std::vector<std::size_t> in_;
};

} // namespace

std::size_t raise_decals(mesh_model& model, double gap) {
    if (!(gap > 0))
        return 0;
    std::vector<model_face> faces;
    std::size_t most = 0;
    for (const auto& part : model.parts)
        most += part.indices.size() / 3;
    faces.reserve(most);
    for (std::size_t pi = 0; pi < model.parts.size(); ++pi) {
        const auto& part = model.parts[pi];
        if (!well_formed(part))
            continue;
        for (std::size_t t = 0; t + 2 < part.indices.size(); t += 3) {
            model_face f;
            f.part = pi, f.first = t;
            for (std::size_t n = 0; n < 3; ++n) {
                const auto& v = part.points[part.indices[t + n]];
                f.p[n] = {v.x, v.y, v.z};
            }
            f.n = cross(minus3(f.p[1], f.p[0]), minus3(f.p[2], f.p[0]));
            const double length = std::sqrt(dot3(f.n, f.n));
            if (!(length > 0) || !std::isfinite(length))
                continue;
            for (auto& c : f.n)
                c /= length;
            for (std::size_t k = 0; k < 3; ++k) {
                f.lo[k] = std::min({f.p[0][k], f.p[1][k], f.p[2][k]});
                f.hi[k] = std::max({f.p[0][k], f.p[1][k], f.p[2][k]});
            }
            faces.push_back(f);
        }
    }
    if (faces.empty())
        return 0;
    // The faces each lies over, found through a grid: a cell as wide as a face is on the whole,
    // each face in the cells its box (widened by the gap) reaches, and a pair of faces tried in
    // the one cell where their boxes' meeting begins. A face that reaches more than 64 cells is
    // tried against every face instead.
    vec3 lo = faces[0].lo, hi = faces[0].hi;
    double widths = 0;
    for (const auto& f : faces) {
        for (std::size_t k = 0; k < 3; ++k)
            lo[k] = std::min(lo[k], f.lo[k] - gap), hi[k] = std::max(hi[k], f.hi[k] + gap);
        widths += std::max({f.hi[0] - f.lo[0], f.hi[1] - f.lo[1], f.hi[2] - f.lo[2]});
    }
    const double cell = std::max(widths / static_cast<double>(faces.size()) + 2 * gap, 1e-30);
    constexpr std::int64_t most_cells = 1 << 20;
    std::array<std::int64_t, 3> cells{};
    for (std::size_t k = 0; k < 3; ++k)
        cells[k] = std::clamp<std::int64_t>(
            static_cast<std::int64_t>(std::min((hi[k] - lo[k]) / cell, 1e15)) + 1, 1, most_cells);
    const auto cell_of = [&](double v, std::size_t k) {
        return std::clamp<std::int64_t>(static_cast<std::int64_t>(std::floor((v - lo[k]) / cell)),
                                        0, cells[k] - 1);
    };
    const auto key = [](std::int64_t x, std::int64_t y, std::int64_t z) {
        return static_cast<std::uint64_t>(x) << 42 | static_cast<std::uint64_t>(y) << 21 |
               static_cast<std::uint64_t>(z);
    };
    // (Two faces that face the same way, as near as is asked, are as near in how far their normals
    // go along any one line: `along`, on a line that lies along nothing models are built along. In
    // a cell the faces are in that order, and each is tried against those just after it: a station
    // has some hundred thousand faces, and tens of millions of pairs that share a cell.)
    constexpr double same_way = 0.9999, nearly = 0.01415; // (the root of 2 - 2 * 0.9999, and over)
    struct placed_face {
        std::uint64_t cell = 0;
        double along = 0;
        std::uint32_t face = 0;
        bool operator<(const placed_face& o) const {
            return std::tie(cell, along, face) < std::tie(o.cell, o.along, o.face);
        }
    };
    std::vector<placed_face> grid;
    grid.reserve(faces.size() * 4);
    std::vector<std::uint32_t> large;
    // (What nearly every pair is told apart by, close together in memory.)
    struct face_reach {
        vec3 n{}, lo{}, hi{};
        double along = 0;
        std::size_t part = 0;
        std::array<std::int64_t, 3> from{}; ///< the first cell of its widened box
    };
    std::vector<face_reach> reaches(faces.size());
    for (std::size_t i = 0; i < faces.size(); ++i) {
        std::array<std::int64_t, 3> from{}, to{};
        std::int64_t reach = 1;
        for (std::size_t k = 0; k < 3; ++k) {
            from[k] = cell_of(faces[i].lo[k] - gap, k);
            to[k] = cell_of(faces[i].hi[k] + gap, k);
            reach *= to[k] - from[k] + 1;
        }
        reaches[i] = {faces[i].n,    faces[i].lo, faces[i].hi, dot3(faces[i].n, {0.36, 0.48, 0.8}),
                      faces[i].part, from};
        if (reach > 64) {
            large.push_back(static_cast<std::uint32_t>(i));
            continue;
        }
        for (auto x = from[0]; x <= to[0]; ++x)
            for (auto y = from[1]; y <= to[1]; ++y)
                for (auto z = from[2]; z <= to[2]; ++z)
                    grid.push_back({key(x, y, z), reaches[i].along, static_cast<std::uint32_t>(i)});
    }
    std::ranges::sort(grid, std::less{});
    std::size_t tried = 0;
    std::vector<std::vector<std::size_t>> under(faces.size());
    const auto try_pair = [&](std::size_t i, std::size_t j) {
        ++tried;
        const auto &f = reaches[i], &g = reaches[j];
        if (f.part == g.part || dot3(f.n, g.n) < same_way)
            return;
        bool f_over = true, g_over = true;
        for (std::size_t k = 0; k < 3; ++k) {
            f_over = f_over && !(f.hi[k] < g.lo[k] - gap || f.lo[k] > g.hi[k] + gap);
            g_over = g_over && !(g.hi[k] < f.lo[k] - gap || g.lo[k] > f.hi[k] + gap);
        }
        if (f_over && lies_over(faces[i], faces[j], gap))
            under[i].push_back(j);
        if (g_over && lies_over(faces[j], faces[i], gap))
            under[j].push_back(i);
    };
    for (auto a = grid.begin(); a != grid.end(); ++a)
        for (auto b = a + 1; b != grid.end() && b->cell == a->cell && b->along - a->along <= nearly;
             ++b) {
            const auto &f = reaches[a->face].from, &g = reaches[b->face].from;
            if (key(std::max(f[0], g[0]), std::max(f[1], g[1]), std::max(f[2], g[2])) != a->cell) {
                ++tried;
                continue;
            }
            try_pair(a->face, b->face);
        }
    std::vector<placed_face>().swap(grid); // (some megabytes, before the parts are made anew)
    std::vector<bool> is_large(faces.size(), false);
    for (const auto i : large)
        is_large[i] = true;
    std::vector<std::pair<double, std::uint32_t>> by_way;
    if (!large.empty())
        for (std::size_t i = 0; i < faces.size(); ++i)
            by_way.emplace_back(reaches[i].along, static_cast<std::uint32_t>(i));
    std::ranges::sort(by_way);
    for (const auto i : large)
        for (auto at = std::ranges::lower_bound(by_way, reaches[i].along - nearly, {},
                                                &std::pair<double, std::uint32_t>::first);
             at != by_way.end() && at->first <= reaches[i].along + nearly; ++at)
            if (const auto j = at->second; j != i && (!is_large[j] || j > i))
                try_pair(i, j);
    // Each face's layer: one above the highest of those it lies over (at most `most_raised`).
    std::vector<int> layer(faces.size(), 0);
    for (int round = 0; round < most_raised; ++round) {
        bool changed = false;
        for (std::size_t i = 0; i < faces.size(); ++i)
            for (const std::size_t j : under[i])
                if (layer[j] + 1 > layer[i] && layer[i] < most_raised) {
                    layer[i] = std::min(most_raised, layer[j] + 1);
                    changed = true;
                }
        if (!changed)
            break;
    }
    // The layer of each triangle by its part and first index; a lamp taken as one is raised
    // whole, as high as its highest triangle.
    std::vector<std::vector<int>> layer_of(model.parts.size());
    for (std::size_t pi = 0; pi < model.parts.size(); ++pi)
        layer_of[pi].assign(model.parts[pi].indices.size() / 3, 0);
    bool any = false;
    for (std::size_t i = 0; i < faces.size(); ++i)
        if (layer[i] > 0) {
            layer_of[faces[i].part][faces[i].first / 3] = layer[i];
            any = true;
        }
    if (!any)
        return tried;
    for (std::size_t pi = 0; pi < model.parts.size(); ++pi)
        for (const auto& lamp : model.parts[pi].lamps) {
            int top = 0;
            for (const auto first : lamp.triangles)
                top = std::max(top, layer_of[pi][first / 3]);
            for (const auto first : lamp.triangles)
                layer_of[pi][first / 3] = top;
        }
    // Each part split into a part for each of its faces' layers, in the parts' order.
    std::vector<mesh_model::part> parts;
    for (std::size_t pi = 0; pi < model.parts.size(); ++pi) {
        auto& part = model.parts[pi];
        std::map<int, std::vector<std::size_t>> by_layer; // the first index of each triangle
        for (std::size_t t = 0; t + 2 < part.indices.size(); t += 3)
            by_layer[layer_of[pi][t / 3]].push_back(t);
        if (by_layer.size() <= 1 && (by_layer.empty() || by_layer.begin()->first == 0)) {
            parts.push_back(std::move(part));
            continue;
        }
        for (const auto& [raised, firsts] : by_layer) {
            parts.push_back(piece_of(part, firsts));
            parts.back().raised = raised;
        }
    }
    model.parts = std::move(parts);
    return tried;
}

mesh_model make_lamp_ball(const std::array<float, 3>& at, float radius,
                          const std::array<float, 3>& colour) {
    // The eight sides between the axes, each cut in four, twice, and every corner put out onto the
    // ball: sixteen corners round its widest.
    std::vector<vec3> corners{{1, 0, 0}, {-1, 0, 0}, {0, 1, 0}, {0, -1, 0}, {0, 0, 1}, {0, 0, -1}};
    std::vector<std::uint32_t> sides{0, 2, 4, 2, 1, 4, 1, 3, 4, 3, 0, 4,
                                     2, 0, 5, 1, 2, 5, 3, 1, 5, 0, 3, 5};
    for (int cut = 0; cut < 2; ++cut) {
        std::map<std::pair<std::uint32_t, std::uint32_t>, std::uint32_t> halves;
        const auto half = [&](std::uint32_t a, std::uint32_t b) {
            const auto [found, added] =
                halves.try_emplace(std::minmax(a, b), static_cast<std::uint32_t>(corners.size()));
            if (added) {
                vec3 m{};
                for (std::size_t k = 0; k < 3; ++k)
                    m[k] = corners[a][k] + corners[b][k];
                const double length = std::hypot(m[0], m[1], m[2]);
                corners.push_back({m[0] / length, m[1] / length, m[2] / length});
            }
            return found->second;
        };
        std::vector<std::uint32_t> finer;
        for (std::size_t t = 0; t < sides.size(); t += 3) {
            const auto a = sides[t], b = sides[t + 1], c = sides[t + 2];
            const auto ab = half(a, b), bc = half(b, c), ca = half(c, a);
            finer.insert(finer.end(), {a, ab, ca, ab, b, bc, ca, bc, c, ab, bc, ca});
        }
        sides = std::move(finer);
    }
    mesh_model out;
    mesh_model::part part;
    for (const auto& way : corners) {
        render::gpu_vertex v;
        v.nx = static_cast<float>(way[0]);
        v.ny = static_cast<float>(way[1]);
        v.nz = static_cast<float>(way[2]);
        v.x = at[0] + v.nx * radius, v.y = at[1] + v.ny * radius, v.z = at[2] + v.nz * radius;
        part.points.push_back(v);
    }
    part.indices.assign(sides.begin(), sides.end());
    part.colour = {colour[0], colour[1], colour[2], 1};
    part.lamp = true;
    out.parts.push_back(std::move(part));
    glow_each_lamp(out);
    return out;
}

void glow_each_lamp(mesh_model& model) {
    for (auto& part : model.parts) {
        part.lamps.clear();
        if (!part.lamp || !well_formed(part))
            continue;
        // (Triangles meet where a corner of one is at the place of a corner of the other.)
        const std::size_t triangles = part.indices.size() / 3;
        joined_sets joined(triangles);
        std::map<std::array<float, 3>, std::size_t> first_at;
        for (std::size_t t = 0; t < triangles; ++t)
            for (std::size_t n = 0; n < 3; ++n) {
                const auto& p = part.points[part.indices[t * 3 + n]];
                const auto [at, added] = first_at.try_emplace({p.x, p.y, p.z}, t);
                if (!added)
                    joined.join(at->second, t);
            }
        std::map<std::size_t, std::size_t> number;
        for (std::size_t t = 0; t < triangles; ++t) {
            const auto [at, added] = number.try_emplace(joined.root(t), part.lamps.size());
            if (added)
                part.lamps.emplace_back();
            part.lamps[at->second].triangles.push_back(static_cast<std::uint32_t>(t * 3));
        }
        for (auto& lamp : part.lamps) {
            const auto corner = [&](std::uint32_t first, std::size_t n) {
                const auto& p = part.points[part.indices[first + n]];
                return vec3{p.x, p.y, p.z};
            };
            // The box, and the middle of the lamp's area.
            vec3 lo{1e300, 1e300, 1e300}, hi{-1e300, -1e300, -1e300}, middle{}, sum{};
            double area = 0;
            std::vector<vec3> middles;
            for (const auto first : lamp.triangles) {
                const vec3 a = corner(first, 0), b = corner(first, 1), c = corner(first, 2);
                for (const auto& q : {a, b, c})
                    for (std::size_t k = 0; k < 3; ++k)
                        lo[k] = std::min(lo[k], q[k]), hi[k] = std::max(hi[k], q[k]);
                const vec3 m{(a[0] + b[0] + c[0]) / 3, (a[1] + b[1] + c[1]) / 3,
                             (a[2] + b[2] + c[2]) / 3};
                middles.push_back(m);
                const vec3 n = cross(minus3(b, a), minus3(c, a));
                const double w = std::sqrt(dot3(n, n)) / 2;
                area += w;
                for (std::size_t k = 0; k < 3; ++k)
                    sum[k] += m[k] * w, middle[k] += m[k];
            }
            for (std::size_t k = 0; k < 3; ++k) {
                middle[k] =
                    area > 0 ? sum[k] / area : middle[k] / static_cast<double>(middles.size());
                lamp.lo[k] = static_cast<float>(lo[k]);
                lamp.hi[k] = static_cast<float>(hi[k]);
            }
            // Its sights: the point of its faces nearest the middle of its area, then the
            // middles of the triangles farthest from those taken so far.
            vec3 first_sight = corner(lamp.triangles[0], 0);
            double best = 1e300;
            for (const auto first : lamp.triangles) {
                const auto on = nearest_on_triangle(middle, corner(first, 0), corner(first, 1),
                                                    corner(first, 2));
                const auto d = minus3(on, middle);
                if (dot3(d, d) < best)
                    best = dot3(d, d), first_sight = on;
            }
            std::vector<vec3> taken{first_sight};
            while (taken.size() < lamp.sights.size()) {
                std::size_t far = 0;
                double farthest = -1;
                for (std::size_t m = 0; m < middles.size(); ++m) {
                    double nearest = 1e300;
                    for (const auto& t : taken) {
                        const auto d = minus3(middles[m], t);
                        nearest = std::min(nearest, dot3(d, d));
                    }
                    if (nearest > farthest)
                        farthest = nearest, far = m;
                }
                taken.push_back(middles[far]);
            }
            for (std::size_t k = 0; k < lamp.sights.size(); ++k)
                lamp.sights[k] = {static_cast<float>(taken[k][0]), static_cast<float>(taken[k][1]),
                                  static_cast<float>(taken[k][2])};
        }
    }
}

void find_glass(mesh_model& model, std::span<const lamp_place> lamps) {
    if (lamps.empty() || model.ball)
        return;
    // The triangles of all the lamp parts, joined where they meet: a glass may be in more than one
    // part, its faces raised differently.
    struct triangle {
        std::size_t part = 0, first = 0;
    };
    std::vector<triangle> all;
    for (std::size_t p = 0; p < model.parts.size(); ++p)
        if (const auto& part = model.parts[p]; part.lamp && well_formed(part))
            for (std::size_t t = 0; t < part.indices.size(); t += 3)
                all.push_back({p, t});
    if (all.empty())
        return;
    using corner = std::tuple<std::string_view, std::array<float, 4>, std::array<float, 3>>;
    joined_sets joined(all.size());
    std::map<corner, std::size_t> first_at;
    const auto point = [&](const triangle& t, std::size_t n) {
        const auto& part = model.parts[t.part];
        const auto& p = part.points[part.indices[t.first + n]];
        return std::array<float, 3>{p.x, p.y, p.z};
    };
    for (std::size_t t = 0; t < all.size(); ++t)
        for (std::size_t n = 0; n < 3; ++n) {
            const auto& part = model.parts[all[t].part];
            const auto [at, added] =
                first_at.try_emplace({part.material, part.colour, point(all[t], n)}, t);
            if (!added)
                joined.join(at->second, t);
        }
    struct glass {
        std::array<float, 3> lo, hi;
        std::uint32_t lit_by = 0;
    };
    std::map<std::size_t, glass> found; // by the set's least triangle
    for (std::size_t t = 0; t < all.size(); ++t)
        for (std::size_t n = 0; n < 3; ++n) {
            const auto p = point(all[t], n);
            auto& of = found.try_emplace(joined.root(t), glass{p, p}).first->second;
            for (std::size_t k = 0; k < 3; ++k)
                of.lo[k] = std::min(of.lo[k], p[k]), of.hi[k] = std::max(of.hi[k], p[k]);
        }
    bool any = false;
    for (const auto& lamp : lamps) {
        if (lamp.number < 0 || lamp.number >= 32)
            continue;
        glass* nearest = nullptr;
        double least = std::numeric_limits<double>::infinity();
        for (auto& [root, of] : found) {
            std::array<double, 3> off{}, across{};
            for (std::size_t k = 0; k < 3; ++k) {
                off[k] =
                    std::max({0.0, double{of.lo[k]} - lamp.at[k], lamp.at[k] - double{of.hi[k]}});
                across[k] = double{of.hi[k]} - of.lo[k];
            }
            const double away = std::hypot(off[0], off[1], off[2]);
            if (away < least && away <= std::hypot(across[0], across[1], across[2]))
                least = away, nearest = &of;
        }
        if (nearest) {
            nearest->lit_by |= std::uint32_t{1} << lamp.number;
            any = true;
        }
    }
    if (!any)
        return;
    // Each part with some glass split into a part for each glass and one for the rest, in the
    // order of their first triangles.
    std::vector<mesh_model::part> parts;
    std::size_t next = 0; // (in `all`, which has the parts' triangles in their order)
    for (std::size_t p = 0; p < model.parts.size(); ++p) {
        auto& part = model.parts[p];
        struct piece {
            std::uint32_t lit_by = 0;
            std::vector<std::size_t> firsts;
        };
        std::vector<piece> pieces;
        for (; next < all.size() && all[next].part == p; ++next) {
            const auto lit_by = found.at(joined.root(next)).lit_by;
            auto at = std::ranges::find(pieces, lit_by, &piece::lit_by);
            if (at == pieces.end())
                at = pieces.insert(at, piece{lit_by, {}});
            at->firsts.push_back(all[next].first);
        }
        if (pieces.size() <= 1) {
            part.lit_by = pieces.empty() ? 0 : pieces.front().lit_by;
            parts.push_back(std::move(part));
            continue;
        }
        for (const auto& one : pieces) {
            parts.push_back(piece_of(part, one.firsts));
            parts.back().lit_by = one.lit_by;
        }
    }
    model.parts = std::move(parts);
}

std::unique_ptr<model_painter> make_software_painter(mesh_source meshes, detail_choice detail,
                                                     detail_choice glass) {
    return std::make_unique<software_painter>(std::move(meshes), std::move(detail),
                                              std::move(glass));
}

std::unique_ptr<model_painter> make_gpu_painter(mesh_source meshes,
                                                std::shared_ptr<render::gpu_surface> gpu,
                                                detail_choice detail, detail_choice glass) {
    if (!gpu)
        return make_software_painter(std::move(meshes), std::move(detail), std::move(glass));
    return std::make_unique<gpu_painter>(std::move(meshes), std::move(gpu), std::move(detail),
                                         std::move(glass));
}

std::unique_ptr<presentation>
make_truecolour_presentation(int per_unit, mesh_source meshes,
                             std::shared_ptr<render::gpu_surface> gpu) {
    return std::make_unique<truecolour_presentation>(per_unit, std::move(meshes), std::move(gpu));
}

std::unique_ptr<presentation> make_framed_presentation(int frame_width, int frame_height,
                                                       mesh_source meshes,
                                                       std::shared_ptr<render::gpu_surface> gpu,
                                                       bool soft_text) {
    return std::make_unique<truecolour_presentation>(frame_width, frame_height, std::move(meshes),
                                                     std::move(gpu), soft_text);
}

} // namespace starspeed::games::present
