#pragma once
// The head of an arrow that scrolls a list: the engine room's rack and the trading page's lists.
#include "render/renderer.h"

#include <algorithm>
#include <array>

namespace starspeed::games::screens {

/// An arrow's head in the middle of the box (x0, y0)-(x1, y1), both ends in it, row by row from
/// its point, two thirds as high as the box. Only the part inside `within` (x0, y0, x1, y1, both
/// ends in it) is drawn: the plain head lies inside its box, so the default is all of it.
inline void draw_scroll_arrow(render::renderer& r, const render::view& v, const render::pen& pen,
                              int x0, int y0, int x1, int y1, bool up,
                              const std::array<int, 4>& within = {-1000000, -1000000, 1000000,
                                                                  1000000}) {
    const int tall = std::max(1, (y1 - y0 + 1) * 2 / 3);
    const int top = y0 + (y1 - y0 + 1 - tall) / 2, mid = (x0 + x1 + 1) / 2;
    for (int row = 0; row < tall; ++row) {
        const int half = (up ? row : tall - 1 - row) * 3 / 2 + 1;
        const int y = top + row, left = std::max(mid - half, within[0]),
                  right = std::min(mid + half - 1, within[2]);
        if (y < within[1] || y > within[3] || right < left)
            continue;
        r.fill_rect(v, pen, {left, y, right - left + 1, 1});
    }
}

/// The same head with an outline of one unit round its triangle, in `outline`, drawn first so the
/// head lies on top of it: the head set one unit out in each of the eight ways. The outline is
/// kept inside `within` (x0, y0, x1, y1, the arrow's click area), so a head that fills it has none
/// on that side.
inline void draw_scroll_arrow_outlined(render::renderer& r, const render::view& v,
                                       const render::pen& pen, const render::pen& outline, int x0,
                                       int y0, int x1, int y1, bool up,
                                       const std::array<int, 4>& within) {
    for (int dy = -1; dy <= 1; ++dy)
        for (int dx = -1; dx <= 1; ++dx)
            if (dx != 0 || dy != 0)
                draw_scroll_arrow(r, v, outline, x0 + dx, y0 + dy, x1 + dx, y1 + dy, up, within);
    draw_scroll_arrow(r, v, pen, x0, y0, x1, y1, up);
}

} // namespace starspeed::games::screens
