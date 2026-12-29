#include "render/panes.h"

#include "core/work_pool.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>

namespace starspeed::render {

namespace {

/// The rows a thread takes at a time.
constexpr int band = 32;

/// The first whole pixel whose middle is at `v` or past it, held to `low` to `high`.
int first_from(double v, int low, int high) {
    return static_cast<int>(
        std::clamp(std::ceil(v - 0.5), static_cast<double>(low), static_cast<double>(high)));
}

/// Where the side from `p` to `q` crosses the row whose middle is at `y`: the same to the last bit
/// whichever of its ends comes first, so that two panes meet along it exactly. False: it does not.
bool crosses(const std::array<float, 3>& p, const std::array<float, 3>& q, double y, double& x) {
    const auto& high = p[1] <= q[1] ? p : q;
    const auto& low = p[1] <= q[1] ? q : p;
    if (!(high[1] <= y && y < low[1]))
        return false;
    const double x0 = high[0], y0 = high[1];
    x = x0 + (y - y0) * (low[0] - x0) / (low[1] - y0);
    return true;
}

} // namespace

void paint_panes(std::span<const gpu_pane> panes, const rect& scissor, std::span<const float> depth,
                 std::uint8_t* rgba, int width, int height) {
    const int left = std::max(0, scissor.x), right = std::min(width, scissor.x + scissor.w);
    const int top = std::max(0, scissor.y), bottom = std::min(height, scissor.y + scissor.h);
    if (panes.empty() || right <= left || bottom <= top)
        return;
    const auto pixels = static_cast<std::size_t>(width) * static_cast<std::size_t>(height);
    const bool hidden = depth.size() >= pixels;
    core::share_work((bottom - top + band - 1) / band, [&](int which) {
        const int from = top + which * band, to = std::min(bottom, from + band);
        for (const auto& pane : panes) {
            const auto& [a, b, c] = pane.corners;
            const float highest = std::min({a[1], b[1], c[1]});
            const float lowest = std::max({a[1], b[1], c[1]});
            if (pane.rgba[3] == 0 || lowest < static_cast<float>(from) ||
                highest > static_cast<float>(to))
                continue;
            // The depth is even over the picture: its steps across and down.
            const double abx = static_cast<double>(b[0]) - a[0],
                         aby = static_cast<double>(b[1]) - a[1];
            const double acx = static_cast<double>(c[0]) - a[0],
                         acy = static_cast<double>(c[1]) - a[1];
            const double twice = abx * acy - aby * acx;
            if (twice == 0)
                continue;
            const double abz = static_cast<double>(b[2]) - a[2],
                         acz = static_cast<double>(c[2]) - a[2];
            const double across = (abz * acy - acz * aby) / twice;
            const double down = (acz * abx - abz * acx) / twice;
            const std::uint32_t cover = pane.rgba[3], left_over = 255 - cover;
            std::array<std::uint32_t, 4> laid{0, 0, 0, cover};
            for (std::size_t k = 0; k < 3; ++k)
                laid[k] = (pane.rgba[k] * cover + 127) / 255;
            const int first = first_from(highest, from, to), last = first_from(lowest, from, to);
            for (int y = first; y < last; ++y) {
                const double middle = y + 0.5;
                std::array<double, 3> at{};
                std::size_t found = 0;
                for (std::size_t k = 0; k < 3; ++k)
                    if (crosses(pane.corners[k], pane.corners[(k + 1) % 3], middle, at[found]))
                        ++found;
                if (found < 2)
                    continue;
                const int x0 = first_from(std::min(at[0], at[1]), left, right);
                const int x1 = first_from(std::max(at[0], at[1]), left, right);
                const auto row = static_cast<std::size_t>(y) * static_cast<std::size_t>(width);
                const double start = a[2] + down * (middle - a[1]) + across * (0.5 - a[0]);
                for (int x = x0; x < x1; ++x) {
                    const auto here = row + static_cast<std::size_t>(x);
                    if (hidden && depth[here] > static_cast<float>(start + across * x))
                        continue;
                    auto* p = rgba + here * 4;
                    for (std::size_t k = 0; k < 4; ++k)
                        p[k] = static_cast<std::uint8_t>(laid[k] + (p[k] * left_over + 127) / 255);
                }
            }
        }
    });
}

void far_to_near(std::span<gpu_pane> panes) {
    const auto nearness = [](const gpu_pane& pane) {
        return pane.corners[0][2] + pane.corners[1][2] + pane.corners[2][2];
    };
    std::ranges::stable_sort(panes, {}, nearness);
}

rect panes_box(std::span<const gpu_pane> panes, const rect& within) {
    // (All of them together: they are the panes of a few models, side by side.)
    if (panes.empty() || within.w <= 0 || within.h <= 0)
        return {};
    std::array<float, 2> lo{1e9f, 1e9f}, hi{-1e9f, -1e9f};
    for (const auto& pane : panes)
        for (const auto& corner : pane.corners)
            for (std::size_t k = 0; k < 2; ++k)
                lo[k] = std::min(lo[k], corner[k]), hi[k] = std::max(hi[k], corner[k]);
    const auto held = [](float v, int from, int size) {
        return static_cast<int>(
            std::clamp(v, static_cast<float>(from), static_cast<float>(from + size)));
    };
    const int left = held(std::floor(lo[0]), within.x, within.w);
    const int top = held(std::floor(lo[1]), within.y, within.h);
    const int right = held(std::ceil(hi[0]), within.x, within.w);
    const int bottom = held(std::ceil(hi[1]), within.y, within.h);
    if (right <= left || bottom <= top)
        return {};
    return {left, top, right - left, bottom - top};
}

rect around(const rect& a, const rect& b) {
    if (a.w <= 0 || a.h <= 0)
        return b;
    if (b.w <= 0 || b.h <= 0)
        return a;
    const int left = std::min(a.x, b.x), top = std::min(a.y, b.y);
    return {left, top, std::max(a.x + a.w, b.x + b.w) - left, std::max(a.y + a.h, b.y + b.h) - top};
}

} // namespace starspeed::render
