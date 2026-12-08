#pragma once
// The head of an arrow that scrolls a list: the engine room's rack and the trading page's lists.
#include "render/renderer.h"

#include <algorithm>

namespace starspeed::games::screens {

/// An arrow's head in the middle of the box (x0, y0)-(x1, y1), both ends in it, row by row from
/// its point, two thirds as high as the box.
inline void draw_scroll_arrow(render::renderer& r, const render::view& v, const render::pen& pen,
                              int x0, int y0, int x1, int y1, bool up) {
    const int tall = std::max(1, (y1 - y0 + 1) * 2 / 3);
    const int top = y0 + (y1 - y0 + 1 - tall) / 2, mid = (x0 + x1 + 1) / 2;
    for (int row = 0; row < tall; ++row) {
        const int half = (up ? row : tall - 1 - row) * 3 / 2 + 1;
        r.fill_rect(v, pen, {mid - half, top + row, 2 * half, 1});
    }
}

} // namespace starspeed::games::screens
