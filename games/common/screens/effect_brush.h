#pragma once
/// What the effects drawn over a fight's view share (`hit_effects`, `burst_effects`): a brush
/// that draws in palette entries into the view's window, a number that looks scattered and is the
/// same every time, and the size a length has on the screen. Only whole numbers.
#include "engine/content/content.h"
#include "engine/render/renderer.h"
#include "games/common/space3d/object_renderer.h"

#include <algorithm>
#include <cstdint>

namespace starspeed::games::screens::effect {

/// A number made of two, for places that look scattered and are the same every time.
inline unsigned scatter(unsigned a, unsigned b) {
    unsigned h = a * 2654435761u ^ (b + 0x9E3779B9u) * 40503u;
    h ^= h >> 15;
    h *= 2246822519u;
    h ^= h >> 13;
    return h;
}

/// Draws into a window whose corner is at (`left`, `top`) and whose last column and row are
/// `max_x` and `max_y`, with the colours as palette entries. Nothing it draws goes outside the
/// window: points and lines are cut to it as sprites are, so no effect shows over a panel. Its
/// dots and lines are offered to the renderer to keep for a GPU (`render::renderer::keep_effect`)
/// and drawn where it does not; sprites are always drawn.
struct brush {
    render::renderer& r;
    render::view v;
    int left, top;
    brush(render::renderer& to, const space3d::view_window& w) : r(to), left(w.left), top(w.top) {
        v.origin_x = w.left, v.origin_y = w.top;
        v.max_x = w.right - w.left, v.max_y = w.bottom - w.top;
        v.clip_lines = true;
    }
    /// How far past the places given what is drawn is, finer than a unit (256ths of a unit each
    /// way): a GPU that is given the dots and lines to draw draws them there; the processor draws
    /// them at the places given.
    int shift_x = 0, shift_y = 0;
    void dot(int x, int y, int colour) {
        const render::pen p{static_cast<render::color_index>(colour), render::color_op::replace};
        if (!r.keep_effect(v, p, x - left, y - top, x - left, y - top, false, shift_x, shift_y))
            r.plot(v, p, x - left, y - top);
    }
    void line(int x0, int y0, int x1, int y1, int colour) {
        const render::pen p{static_cast<render::color_index>(colour), render::color_op::replace};
        if (!r.keep_effect(v, p, x0 - left, y0 - top, x1 - left, y1 - top, true, shift_x, shift_y))
            r.line(v, p, x0 - left, y0 - top, x1 - left, y1 - top);
    }
    /// Draws at the finer place `fine_x`, `fine_y` (256ths of a unit from the window's middle,
    /// as `flight::project_point_fine` gives it) of what is drawn at the whole place (`x`, `y`):
    /// the shift between the two, or none where they are more than a few units apart.
    void shift_to(std::int64_t fine_x, std::int64_t fine_y, int x, int y, int centre_x,
                  int centre_y) {
        constexpr std::int64_t most = 8 * 256;
        const std::int64_t dx = fine_x - std::int64_t{x - centre_x} * 256,
                           dy = fine_y - std::int64_t{y - centre_y} * 256;
        const bool near = dx >= -most && dx <= most && dy >= -most && dy <= most;
        shift_x = near ? static_cast<int>(dx) : 0;
        shift_y = near ? static_cast<int>(dy) : 0;
    }
    /// A sprite (colour 0 clear) of `w` x `h` with its corner at (`x`, `y`).
    void sprite(int x, int y, int w, int h, const content::image& image) {
        if (w == image.width && h == image.height)
            r.draw_sprite(v, x - left, y - top, image);
        else
            r.draw_sprite_scaled(v, x - left, y - top, w, h, image);
    }
    /// A filled disc of `radius` (a pixel is a little taller than it is wide: the rows are the
    /// same).
    void disc(int cx, int cy, int radius, int colour) {
        for (int dy = -radius; dy <= radius; ++dy) {
            int dx = 0;
            while ((dx + 1) * (dx + 1) + dy * dy <= radius * radius + radius)
                ++dx;
            line(cx - dx, cy + dy, cx + dx, cy + dy, colour);
        }
    }
};

/// Pixels a length of `units` in the fight's units takes at `ahead` units from the eye.
inline int pixels_of(int units, int focal, std::int64_t ahead) {
    return static_cast<int>(static_cast<std::int64_t>(units) * (focal / 2) /
                            std::max<std::int64_t>(1, ahead));
}

} // namespace starspeed::games::screens::effect
