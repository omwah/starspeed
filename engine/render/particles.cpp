#include "render/particles.h"

#include "core/work_pool.h"

#include <algorithm>
#include <cmath>
#include <cstddef>

namespace starspeed::render {

namespace {

/// The rows a thread takes at a time.
constexpr int band = 32;

/// The pixels `p` may reach, inside `within`.
rect reach_of(const gpu_particle& p, const rect& within) {
    const float out = p.radius + 1;
    const auto held = [](float v) { return static_cast<int>(std::clamp(v, -1.0f, 1048576.0f)); };
    const int left = std::max(within.x, held(std::floor(std::min(p.from[0], p.to[0]) - out)));
    const int top = std::max(within.y, held(std::floor(std::min(p.from[1], p.to[1]) - out)));
    const int right =
        std::min(within.x + within.w, held(std::ceil(std::max(p.from[0], p.to[0]) + out)));
    const int bottom =
        std::min(within.y + within.h, held(std::ceil(std::max(p.from[1], p.to[1]) + out)));
    return {left, top, std::max(0, right - left), std::max(0, bottom - top)};
}

std::uint8_t byte_of(float v) {
    return static_cast<std::uint8_t>(std::clamp(v, 0.0f, 255.0f) + 0.5f);
}

} // namespace

float particle_cover(const gpu_particle& p, float x, float y) {
    const float along_x = p.to[0] - p.from[0], along_y = p.to[1] - p.from[1];
    const float length = along_x * along_x + along_y * along_y;
    const float at =
        length > 0 ? std::clamp(((x - p.from[0]) * along_x + (y - p.from[1]) * along_y) / length,
                                0.0f, 1.0f)
                   : 0.0f;
    const float dx = x - (p.from[0] + at * along_x), dy = y - (p.from[1] + at * along_y);
    const float away = std::sqrt(dx * dx + dy * dy);
    const auto inside = [&](float radius) { return std::clamp(radius + 0.5f - away, 0.0f, 1.0f); };
    if (p.shape == particle_shape::puff)
        return (inside(p.radius) + inside(p.radius * 0.72f) + inside(p.radius * 0.42f)) / 3;
    const float cover = inside(p.radius);
    if (p.shape == particle_shape::streak)
        return cover * (at < 1.0f / 3 ? 1.0f : at < 2.0f / 3 ? 0.6f : 0.3f);
    return cover;
}

void paint_particles(std::span<const gpu_particle> particles, const rect& scissor,
                     std::span<const float> depth, std::uint8_t* rgba, int width, int height) {
    rect within{std::max(0, scissor.x), std::max(0, scissor.y), 0, 0};
    within.w = std::max(0, std::min(scissor.x + scissor.w, width) - within.x);
    within.h = std::max(0, std::min(scissor.y + scissor.h, height) - within.y);
    const auto pixels = static_cast<std::size_t>(width) * static_cast<std::size_t>(height);
    const bool hidden = depth.size() >= pixels;
    core::share_work((within.h + band - 1) / band, [&](int which) {
        const int top = within.y + which * band;
        const rect rows{within.x, top, within.w, std::min(band, within.y + within.h - top)};
        for (const auto& p : particles) {
            const auto r = reach_of(p, rows);
            for (int y = r.y; y < r.y + r.h; ++y)
                for (int x = r.x; x < r.x + r.w; ++x) {
                    const auto at = static_cast<std::size_t>(y) * static_cast<std::size_t>(width) +
                                    static_cast<std::size_t>(x);
                    if (hidden && depth[at] > p.depth)
                        continue;
                    const float a = particle_cover(p, static_cast<float>(x) + 0.5f,
                                                   static_cast<float>(y) + 0.5f) *
                                    static_cast<float>(p.rgba[3]) / 255;
                    if (a <= 0)
                        continue;
                    auto* to = rgba + at * 4;
                    for (std::size_t c = 0; c < 3; ++c)
                        to[c] = byte_of(static_cast<float>(p.rgba[c]) * a +
                                        static_cast<float>(to[c]) * (1 - a));
                    to[3] = byte_of(255 * a + static_cast<float>(to[3]) * (1 - a));
                }
        }
    });
}

rect particles_box(std::span<const gpu_particle> particles, const rect& within) {
    int left = 0, top = 0, right = 0, bottom = 0;
    for (const auto& p : particles) {
        const auto r = reach_of(p, within);
        if (r.w <= 0 || r.h <= 0)
            continue;
        const bool first = right == left;
        left = first ? r.x : std::min(left, r.x);
        top = first ? r.y : std::min(top, r.y);
        right = first ? r.x + r.w : std::max(right, r.x + r.w);
        bottom = first ? r.y + r.h : std::max(bottom, r.y + r.h);
    }
    return {left, top, right - left, bottom - top};
}

void lay_particles(std::uint8_t* particles, std::uint8_t* rgba, int width, int height,
                   const rect& box) {
    const int left = std::clamp(box.x, 0, width), right = std::clamp(box.x + box.w, left, width);
    const int top = std::clamp(box.y, 0, height),
              bottom = std::clamp(box.y + box.h, top, height);
    core::share_work((bottom - top + band - 1) / band, [&](int which) {
        const int from = top + which * band;
        for (int y = from; y < std::min(bottom, from + band); ++y) {
            const auto row = static_cast<std::size_t>(y) * static_cast<std::size_t>(width);
            auto* over = particles + (row + static_cast<std::size_t>(left)) * 4;
            auto* at = rgba + (row + static_cast<std::size_t>(left)) * 4;
            for (int x = left; x < right; ++x, over += 4, at += 4) {
                if (over[3] == 0)
                    continue;
                // (What is left of the layer's own share of the pixel under them.)
                const float under =
                    static_cast<float>(at[3]) * (1 - static_cast<float>(over[3]) / 255) / 255;
                const float all = static_cast<float>(over[3]) / 255 + under;
                for (std::size_t c = 0; c < 3; ++c)
                    at[c] = byte_of(
                        (static_cast<float>(over[c]) + static_cast<float>(at[c]) * under) / all);
                at[3] = byte_of(all * 255);
                over[0] = over[1] = over[2] = over[3] = 0;
            }
        }
    });
}

} // namespace starspeed::render
