#pragma once
// Where a picture is shown in a window, and the window's points as the picture's pixels and back:
// as SDL's renderer places a picture of a logical size with letterbox presentation (bars at the
// sides or above and below where the shapes differ), the same float arithmetic, so that a pointer
// maps to the same pixel of the picture whether the window is presented by SDL's renderer or by
// the GPU executor. (Without SDL, so that it is testable everywhere.)

#include <cmath>

namespace starspeed::platform {

/// How a picture is scaled to the window: each window pixel the picture's pixel under its centre
/// (`nearest`); sharp-bilinear (`sharp`: as if the picture were scaled up by the largest whole
/// number that fits with the nearest pixel, and the rest with a linear filter, so that only the
/// window pixels on the seams between two of the picture's are blended); or a linear filter
/// (`linear`).
enum class picture_scaling { nearest, sharp, linear };

/// A size in pixels.
struct picture_size {
    int width = 0, height = 0;
    friend constexpr bool operator==(const picture_size&, const picture_size&) = default;
};

/// The shape a picture `width` x `height` is shown in: its own, or, with `four_by_three`, 4:3 for a
/// picture of 320 x 200 (the original games' screens, whose pixels were taller than wide on the
/// displays they were made for: shown as 320 x 240 would be). Any other picture keeps its own
/// shape, but for one of a game whose own size (`logical`) is 320 x 200 drawn at a whole number of
/// pixels a unit, as when its models are drawn by the GPU: 4:3 too.
constexpr picture_size shown_shape(int width, int height, bool four_by_three,
                                   picture_size logical = {}) {
    if (four_by_three && width == 320 && height == 200)
        return {320, 240};
    if (four_by_three && logical == picture_size{320, 200} && width > 0 && width % 320 == 0 &&
        height == width / 320 * 200)
        return {width, width / 320 * 240};
    return {width, height};
}

/// The whole number sharp-bilinear scaling scales a picture `picture` pixels across up by first,
/// where it is shown `shown` pixels across (as `letterbox` gives it): the largest that fits, at
/// least 1.
inline float sharp_prescale(float shown, int picture) {
    return picture > 0 ? std::fmax(1.0f, std::floor(shown / static_cast<float>(picture))) : 1.0f;
}

/// A rectangle in pixels of the window's output, not whole numbers.
struct shown_rect {
    float x = 0, y = 0, w = 0, h = 0;
};

/// Where a picture `picture_w` x `picture_h` lands in an output `output_w` x `output_h` pixels:
/// as large as fits whole, centred; all of the output where either size is not above 0 or the
/// shapes are the same to a ten-thousandth.
inline shown_rect letterbox(int output_w, int output_h, int picture_w, int picture_h) {
    const float ow = static_cast<float>(output_w), oh = static_cast<float>(output_h);
    const float lw = static_cast<float>(picture_w), lh = static_cast<float>(picture_h);
    if (lw <= 0.0f || lh <= 0.0f || ow <= 0.0f || oh <= 0.0f)
        return {0, 0, ow, oh};
    const float want_aspect = lw / lh, real_aspect = ow / oh;
    if (std::fabs(want_aspect - real_aspect) < 0.0001f)
        return {0, 0, ow, oh};
    shown_rect r;
    if (want_aspect > real_aspect) {
        const float scale = ow / lw;
        r.w = ow;
        r.h = std::floor(lh * scale);
        r.y = (oh - r.h) / 2.0f;
    } else {
        const float scale = oh / lh;
        r.h = oh;
        r.w = std::floor(lw * scale);
        r.x = (ow - r.w) / 2.0f;
    }
    return r;
}

/// A point of the window (`window_w` x `window_h` points, `output_w` x `output_h` pixels) as a
/// place on the picture, in its pixels (outside it where the point is on a bar). The picture is
/// placed as one of the shape `shown_w` x `shown_h` (`shown_shape`; 0: its own) and stretched to
/// it.
inline void window_to_picture(float wx, float wy, int window_w, int window_h, int output_w,
                              int output_h, int picture_w, int picture_h, float& px, float& py,
                              int shown_w = 0, int shown_h = 0) {
    const float dpi_x = window_w > 0 ? static_cast<float>(output_w) / static_cast<float>(window_w) : 1.0f;
    const float dpi_y = window_h > 0 ? static_cast<float>(output_h) / static_cast<float>(window_h) : 1.0f;
    const auto r = letterbox(output_w, output_h, shown_w > 0 ? shown_w : picture_w,
                             shown_h > 0 ? shown_h : picture_h);
    px = r.w > 0 ? ((wx * dpi_x - r.x) * static_cast<float>(picture_w)) / r.w : 0;
    py = r.h > 0 ? ((wy * dpi_y - r.y) * static_cast<float>(picture_h)) / r.h : 0;
}

/// A place on the picture, in its pixels, as a point of the window (the reverse).
inline void picture_to_window(float px, float py, int window_w, int window_h, int output_w,
                              int output_h, int picture_w, int picture_h, float& wx, float& wy,
                              int shown_w = 0, int shown_h = 0) {
    const float dpi_x = window_w > 0 ? static_cast<float>(output_w) / static_cast<float>(window_w) : 1.0f;
    const float dpi_y = window_h > 0 ? static_cast<float>(output_h) / static_cast<float>(window_h) : 1.0f;
    const auto r = letterbox(output_w, output_h, shown_w > 0 ? shown_w : picture_w,
                             shown_h > 0 ? shown_h : picture_h);
    const float x = picture_w > 0 ? r.x + (px * r.w) / static_cast<float>(picture_w) : r.x;
    const float y = picture_h > 0 ? r.y + (py * r.h) / static_cast<float>(picture_h) : r.y;
    wx = x / dpi_x;
    wy = y / dpi_y;
}

} // namespace starspeed::platform
