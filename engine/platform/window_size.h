#pragma once
// How big a window is for a game's own picture size: a whole multiple of it, or a percent of it.
// (Without SDL, so that it is testable everywhere.)

#include <algorithm>

namespace starspeed::platform {

/// A window's size in pixels.
struct window_extent {
    int width = 0, height = 0;
    friend constexpr bool operator==(const window_extent&, const window_extent&) = default;
};

/// The window for a picture `logical_width` x `logical_height` units: `scale` times it, or, if
/// `percent` is above 0, that percent of it (rounded to the nearest pixel, never below 1). The
/// picture is shown whole inside the window, with bars at the sides or above and below where the
/// window's shape is not the picture's.
constexpr window_extent window_size(int logical_width, int logical_height, int scale, int percent) {
    const auto size = [&](int logical) {
        if (percent > 0)
            return std::max(1, (logical * percent + 50) / 100);
        return std::max(1, logical * std::max(1, scale));
    };
    return {size(logical_width), size(logical_height)};
}

/// `scale` (at least 1) held to the largest whole multiple of a picture `logical_width` x
/// `logical_height` that a room `room_width` x `room_height` pixels holds (at least 1, at most 16,
/// as `sdl_platform::largest_scale` gives it); as it is where the room is not known (a side not
/// above 0).
constexpr int fitting_scale(int scale, int logical_width, int logical_height, int room_width,
                            int room_height) {
    scale = std::max(1, scale);
    if (logical_width < 1 || logical_height < 1 || room_width < 1 || room_height < 1)
        return scale;
    const int fits =
        std::clamp(std::min(room_width / logical_width, room_height / logical_height), 1, 16);
    return std::min(scale, fits);
}

/// The largest percent of the picture that a room `room_width` x `room_height` pixels holds (at
/// least 1, at most 400).
constexpr int largest_percent(int logical_width, int logical_height, int room_width,
                              int room_height) {
    if (logical_width < 1 || logical_height < 1)
        return 1;
    const long long across = static_cast<long long>(room_width) * 100 / logical_width;
    const long long down = static_cast<long long>(room_height) * 100 / logical_height;
    return static_cast<int>(std::clamp(std::min(across, down), 1LL, 400LL));
}

} // namespace starspeed::platform
