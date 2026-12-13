#pragma once
// Where a picture is shown in a window, and the window's points as the picture's pixels and back:
// as SDL's renderer places a picture of a logical size with letterbox presentation (bars at the
// sides or above and below where the shapes differ), the same float arithmetic, so that a pointer
// maps to the same pixel of the picture whether the window is presented by SDL's renderer or by
// the GPU executor. (Without SDL, so that it is testable everywhere.)

#include <cmath>

namespace starspeed::platform {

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
/// place on the picture, in its pixels (outside it where the point is on a bar).
inline void window_to_picture(float wx, float wy, int window_w, int window_h, int output_w,
                              int output_h, int picture_w, int picture_h, float& px, float& py) {
    const float dpi_x = window_w > 0 ? static_cast<float>(output_w) / static_cast<float>(window_w) : 1.0f;
    const float dpi_y = window_h > 0 ? static_cast<float>(output_h) / static_cast<float>(window_h) : 1.0f;
    const auto r = letterbox(output_w, output_h, picture_w, picture_h);
    px = r.w > 0 ? ((wx * dpi_x - r.x) * static_cast<float>(picture_w)) / r.w : 0;
    py = r.h > 0 ? ((wy * dpi_y - r.y) * static_cast<float>(picture_h)) / r.h : 0;
}

/// A place on the picture, in its pixels, as a point of the window (the reverse).
inline void picture_to_window(float px, float py, int window_w, int window_h, int output_w,
                              int output_h, int picture_w, int picture_h, float& wx, float& wy) {
    const float dpi_x = window_w > 0 ? static_cast<float>(output_w) / static_cast<float>(window_w) : 1.0f;
    const float dpi_y = window_h > 0 ? static_cast<float>(output_h) / static_cast<float>(window_h) : 1.0f;
    const auto r = letterbox(output_w, output_h, picture_w, picture_h);
    const float x = picture_w > 0 ? r.x + (px * r.w) / static_cast<float>(picture_w) : r.x;
    const float y = picture_h > 0 ? r.y + (py * r.h) / static_cast<float>(picture_h) : r.y;
    wx = x / dpi_x;
    wy = y / dpi_y;
}

} // namespace starspeed::platform
