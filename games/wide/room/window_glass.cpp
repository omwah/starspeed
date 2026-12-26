// The windows of a room (see the header).
#include "games/wide/room/window_glass.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <numbers>
#include <optional>
#include <string>

namespace starspeed::games::room {

namespace {

using corner_list = std::array<std::pair<int, int>, 4>;

double between(const std::pair<int, int>& a, const std::pair<int, int>& b) {
    return std::hypot(static_cast<double>(a.first - b.first),
                      static_cast<double>(a.second - b.second));
}

/// Which way the corner `b` turns from `a` to `c` (above 0: to the right, as the picture shows it).
long long turn_at(const std::pair<int, int>& a, const std::pair<int, int>& b,
                  const std::pair<int, int>& c) {
    return static_cast<long long>(b.first - a.first) * (c.second - b.second) -
           static_cast<long long>(b.second - a.second) * (c.first - b.first);
}

/// From a place of the room's picture to a place of the flat view (0 to 1 across and down): the
/// view of a flat pane, slanted as its corners are.
class slant {
public:
    explicit slant(const corner_list& c) {
        // (From the square to the four corners, then turned round.)
        const double x0 = c[0].first, y0 = c[0].second, x1 = c[1].first, y1 = c[1].second;
        const double x2 = c[2].first, y2 = c[2].second, x3 = c[3].first, y3 = c[3].second;
        const double dx1 = x1 - x2, dx2 = x3 - x2, dy1 = y1 - y2, dy2 = y3 - y2;
        const double sx = x0 - x1 + x2 - x3, sy = y0 - y1 + y2 - y3;
        const double whole = dx1 * dy2 - dx2 * dy1;
        const double g = (sx * dy2 - dx2 * sy) / whole, h = (dx1 * sy - sx * dy1) / whole;
        const std::array<double, 9> m{x1 - x0 + g * x1,
                                      x3 - x0 + h * x3,
                                      x0,
                                      y1 - y0 + g * y1,
                                      y3 - y0 + h * y3,
                                      y0,
                                      g,
                                      h,
                                      1};
        back_ = {m[4] * m[8] - m[5] * m[7], m[2] * m[7] - m[1] * m[8], m[1] * m[5] - m[2] * m[4],
                 m[5] * m[6] - m[3] * m[8], m[0] * m[8] - m[2] * m[6], m[2] * m[3] - m[0] * m[5],
                 m[3] * m[7] - m[4] * m[6], m[1] * m[6] - m[0] * m[7], m[0] * m[4] - m[1] * m[3]};
    }
    std::pair<double, double> flat(double x, double y) const {
        const double w = back_[6] * x + back_[7] * y + back_[8];
        return {(back_[0] * x + back_[1] * y + back_[2]) / w,
                (back_[3] * x + back_[4] * y + back_[5]) / w};
    }

private:
    std::array<double, 9> back_{};
};

/// The colour of `view` at (`x`, `y`), in its pixels (their middles at a half), between the four
/// nearest.
std::array<double, 3> colour_at(const content::image& view, double x, double y) {
    const double u = std::clamp(x - 0.5, 0.0, view.width - 1.0);
    const double v = std::clamp(y - 0.5, 0.0, view.height - 1.0);
    const int left = static_cast<int>(u), top = static_cast<int>(v);
    const int right = std::min(left + 1, view.width - 1), foot = std::min(top + 1, view.height - 1);
    const double across = u - left, down = v - top;
    const auto pixel = [&view](int px, int py) {
        return view.pixels.data() + (static_cast<std::size_t>(py) * view.width + px) * 4;
    };
    const std::uint8_t *a = pixel(left, top), *b = pixel(right, top), *c = pixel(left, foot),
                       *d = pixel(right, foot);
    std::array<double, 3> out{};
    for (std::size_t i = 0; i < 3; ++i)
        out[i] = (a[i] * (1 - across) + b[i] * across) * (1 - down) +
                 (c[i] * (1 - across) + d[i] * across) * down;
    return out;
}

} // namespace

pane_box box_of(const corner_list& corners) {
    int left = corners[0].first, right = left, top = corners[0].second, foot = top;
    for (const auto& [x, y] : corners) {
        left = std::min(left, x), right = std::max(right, x);
        top = std::min(top, y), foot = std::max(foot, y);
    }
    return {left, top, right - left, foot - top};
}

std::string corners_fault(const corner_list& corners) {
    for (std::size_t i = 0; i < 4; ++i)
        if (turn_at(corners[i], corners[(i + 1) % 4], corners[(i + 2) % 4]) <= 0)
            return "'corners' must go round the pane from its top left corner: top left, top "
                   "right, bottom right, bottom left, with no dent and no two in one line with a "
                   "third, for example [[450, 283], [1469, 283], [1469, 415], [450, 415]]";
    return {};
}

std::pair<int, int> view_size(const window_record& window) {
    const auto& c = window.corners;
    const int width = std::max(
        1, static_cast<int>(std::lround(std::max(between(c[0], c[1]), between(c[3], c[2])))));
    if (!window.high)
        return {width, std::max(1, static_cast<int>(std::lround(
                                       std::max(between(c[0], c[3]), between(c[1], c[2])))))};
    constexpr double half = std::numbers::pi / 360;
    const double high = width * std::tan(*window.high * half) / std::tan(window.wide * half);
    return {width, std::clamp(static_cast<int>(std::lround(high)), 1, ceilings::window_side)};
}

std::string mask_fault(const window_record& window, const content::image& mask) {
    const auto box = box_of(window.corners);
    if (mask.format != content::pixel_format::indexed8 || mask.pal)
        return "the mask of a window's glass must be a grey picture with no palette and no clear "
               "pixels: white where the glass is, black where something is before it";
    if (mask.width != box.w || mask.height != box.h)
        return "the mask is " + std::to_string(mask.width) + " by " + std::to_string(mask.height) +
               " pixels, and it must be the size of the box about the window's corners, " +
               std::to_string(box.w) + " by " + std::to_string(box.h);
    return {};
}

pane glazed(const window_record& window, const content::image& view, const content::image* mask) {
    const auto box = box_of(window.corners);
    pane out;
    out.x = box.x, out.y = box.y;
    auto& p = out.picture;
    p.width = box.w, p.height = box.h;
    p.format = content::pixel_format::rgba8;
    p.pixels.assign(static_cast<std::size_t>(box.w) * static_cast<std::size_t>(box.h) * 4, 0);
    const slant place(window.corners);
    // (A pane that lies flat in the picture takes the view's pixels as they are.)
    const auto& c = window.corners;
    const bool flat = view.width == box.w && view.height == box.h && c[0].second == c[1].second &&
                      c[2].second == c[3].second && c[0].first == c[3].first &&
                      c[1].first == c[2].first;
    constexpr int fine = 4; // (looks a pixel, each way)
    for (int y = 0; y < box.h; ++y)
        for (int x = 0; x < box.w; ++x) {
            const auto at = static_cast<std::size_t>(y) * box.w + x;
            const int glass = mask ? mask->pixels[at] : 255;
            if (glass == 0)
                continue;
            auto* const to = p.pixels.data() + at * 4;
            if (flat) {
                std::copy_n(view.pixels.data() + at * 4, 3, to);
                to[3] = static_cast<std::uint8_t>(glass);
                continue;
            }
            std::array<double, 3> sum{};
            int inside = 0;
            for (int k = 0; k < fine * fine; ++k) {
                const auto [u, v] = place.flat(box.x + x + (k % fine + 0.5) / fine,
                                               box.y + y + (k / fine + 0.5) / fine);
                // (A mask may reach a little past the pane's edge: the edge of the view goes on.)
                if (!mask && (u < 0 || u > 1 || v < 0 || v > 1))
                    continue;
                ++inside;
                const auto colour = colour_at(view, u * view.width, v * view.height);
                for (std::size_t i = 0; i < 3; ++i)
                    sum[i] += colour[i];
            }
            if (inside == 0)
                continue;
            for (std::size_t i = 0; i < 3; ++i)
                to[i] = static_cast<std::uint8_t>(std::lround(sum[i] / inside));
            to[3] = static_cast<std::uint8_t>(glass * inside / (fine * fine));
        }
    return out;
}

} // namespace starspeed::games::room
