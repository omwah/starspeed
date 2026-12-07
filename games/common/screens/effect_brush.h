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
/// window: points and lines are cut to it as sprites are, so no effect shows over a panel.
struct brush {
    render::renderer& r;
    render::view v;
    int left, top;
    brush(render::renderer& to, const space3d::view_window& w) : r(to), left(w.left), top(w.top) {
        v.origin_x = w.left, v.origin_y = w.top;
        v.max_x = w.right - w.left, v.max_y = w.bottom - w.top;
        v.clip_lines = true;
    }
    void dot(int x, int y, int colour) {
        r.plot(v, {static_cast<render::color_index>(colour), render::color_op::replace}, x - left,
               y - top);
    }
    void line(int x0, int y0, int x1, int y1, int colour) {
        r.line(v, {static_cast<render::color_index>(colour), render::color_op::replace}, x0 - left,
               y0 - top, x1 - left, y1 - top);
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
