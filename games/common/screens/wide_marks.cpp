#include "games/common/screens/wide_marks.h"

#include "games/common/combat/wide/wide_math.h"
#include "games/common/flight/projection.h"

#include <algorithm>
#include <cstdint>
#include <cstdlib>

namespace starspeed::games::screens {

target_mark_place place_target_mark(const flight::camera_point& seen, int radius,
                                    const std::optional<present::seen_extent>& drawn, int width,
                                    int height, int focal, bool square_pixels,
                                    const cockpit_layout::target_mark_style& style) {
    target_mark_place out;
    const int cx = (width - 1) / 2, cy = (height - 1) / 2;
    // The way to it across and down the view, in the picture's own proportions.
    std::int64_t across = seen.right, down = -seen.up;
    if (!square_pixels)
        down = down * 3 / 4;
    // (One unit ahead is 65536 of the camera's sums.)
    if (seen.ahead >= 0x10000) {
        const auto inside = [&](std::int64_t x, std::int64_t y) {
            return x >= 0 && x < width && y >= 0 && y < height;
        };
        const std::int64_t own_x = cx + across * focal / (2 * seen.ahead);
        const std::int64_t own_y = cy + down * focal / (2 * seen.ahead);
        const std::int64_t x = drawn ? drawn->x : own_x, y = drawn ? drawn->y : own_y;
        if (inside(x, y)) {
            const std::int64_t size = drawn
                                          ? std::max(drawn->half_w, drawn->half_h)
                                          : std::int64_t{radius} * focal / (2 * (seen.ahead >> 16));
            const int most =
                std::max(style.least, std::min(style.most, std::min(width, height) / 2 - 4));
            out.in_view = true;
            out.x = static_cast<int>(x), out.y = static_cast<int>(y);
            out.half =
                static_cast<int>(std::clamp<std::int64_t>(size + style.padding, style.least, most));
            // (The sides stay open however long the arms are asked to be.)
            out.stroke = std::min(style.stroke, out.half * 2 / 3);
            return out;
        }
        // (The target's own middle is in the view and the middle of what is seen is not: the
        // arrow is on the side of the latter.)
        if (inside(own_x, own_y))
            across = x - cx, down = y - cy;
    }
    // (Only the proportion counts: brought down to numbers whose squares add up.)
    const std::int64_t behind = seen.ahead < 0 ? -seen.ahead : 0;
    std::int64_t most = std::max({std::abs(across), std::abs(down), behind});
    while (most >= (std::int64_t{1} << 20))
        across /= 2, down /= 2, most /= 2;
    if (std::abs(across) <= most / 1024 && std::abs(down) <= most / 1024)
        across = 1, down = 0; // (dead astern: either way will do, and it is always the same)
    const std::int64_t inset_x = cx - 2, inset_y = cy - 2;
    std::int64_t x = 0, y = 0;
    if (std::abs(across) * inset_y >= std::abs(down) * inset_x) {
        x = across > 0 ? inset_x : -inset_x;
        y = down * inset_x / std::abs(across);
    } else {
        y = down > 0 ? inset_y : -inset_y;
        x = across * inset_y / std::abs(down);
    }
    out.x = static_cast<int>(cx + x), out.y = static_cast<int>(cy + y);
    // (In 1024ths of a unit's length, from the larger numbers so that the root is a fine one.)
    const std::int64_t a = across * 1024, d = down * 1024;
    const auto length = std::max<std::int64_t>(1, static_cast<std::int64_t>(combat::wide::isqrt64(
                                                      static_cast<std::uint64_t>(a * a + d * d))));
    out.way_x = static_cast<int>(a * 1024 / length);
    out.way_y = static_cast<int>(d * 1024 / length);
    return out;
}

flight_path_place place_flight_path(const flight::camera_point& going, int width, int height,
                                    int focal, bool square_pixels, int inset) {
    flight_path_place out;
    const int cx = (width - 1) / 2, cy = (height - 1) / 2;
    std::int64_t across = going.right, down = -going.up;
    if (!square_pixels)
        down = down * 3 / 4;
    if (going.ahead >= 0x10000) {
        // (To the nearest unit, the same either side of the middle.)
        const auto nearest = [](std::int64_t n, std::int64_t d) {
            return (n < 0 ? n - d / 2 : n + d / 2) / d;
        };
        const std::int64_t x = cx + nearest(across * focal, 2 * going.ahead);
        const std::int64_t y = cy + nearest(down * focal, 2 * going.ahead);
        if (x >= 0 && x < width && y >= 0 && y < height) {
            out.in_view = true;
            out.x = static_cast<int>(x), out.y = static_cast<int>(y);
            return out;
        }
    }
    // (Only the proportion counts: brought down to numbers whose squares add up.)
    const std::int64_t behind = going.ahead < 0 ? -going.ahead : 0;
    std::int64_t most = std::max({std::abs(across), std::abs(down), behind});
    while (most >= (std::int64_t{1} << 20))
        across /= 2, down /= 2, most /= 2;
    // (Near dead astern the side the velocity is on is down to its last units: the arrow stays at
    // the view's foot.)
    const std::int64_t aft = going.ahead < 0 ? most / 16 : 0;
    if (std::abs(across) <= aft && std::abs(down) <= aft)
        across = 0, down = 1;
    const std::int64_t inset_x = std::max(0, cx - inset), inset_y = std::max(0, cy - inset);
    std::int64_t x = 0, y = 0;
    if (std::abs(across) * inset_y >= std::abs(down) * inset_x) {
        x = across > 0 ? inset_x : -inset_x;
        y = across != 0 ? down * inset_x / std::abs(across) : 0;
    } else {
        y = down > 0 ? inset_y : -inset_y;
        x = across * inset_y / std::abs(down);
    }
    out.x = static_cast<int>(cx + x), out.y = static_cast<int>(cy + y);
    const std::int64_t a = across * 1024, d = down * 1024;
    const auto length = std::max<std::int64_t>(1, static_cast<std::int64_t>(combat::wide::isqrt64(
                                                      static_cast<std::uint64_t>(a * a + d * d))));
    out.way_x = static_cast<int>(a * 1024 / length);
    out.way_y = static_cast<int>(d * 1024 / length);
    return out;
}

} // namespace starspeed::games::screens
