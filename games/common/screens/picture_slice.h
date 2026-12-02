#pragma once
// A piece cut from a picture, as the pages that draw from sheets of pieces cut them.

#include "content/content.h"

#include <algorithm>
#include <cstddef>

namespace starspeed::games::screens {

/// The piece of `from` (of either kind of pixels) at (`x`, `y`), `w` x `h`; what lies outside the
/// picture is left clear. A piece is never larger than the picture it is cut from (a larger cut
/// is cut to the picture's size).
inline content::image slice_of(const content::image& from, int x, int y, int w, int h) {
    content::image out;
    out.format = from.format;
    const auto bytes = static_cast<std::size_t>(from.bytes_per_pixel());
    out.width = std::clamp(w, 0, std::max(from.width, 0));
    out.height = std::clamp(h, 0, std::max(from.height, 0));
    out.pixels.assign(
        static_cast<std::size_t>(out.width) * static_cast<std::size_t>(out.height) * bytes, 0);
    if (!from.valid())
        return out;
    for (int j = 0; j < out.height; ++j)
        for (int i = 0; i < out.width; ++i) {
            const int sx = x + i, sy = y + j;
            if (sx < 0 || sx >= from.width || sy < 0 || sy >= from.height)
                continue;
            const auto to = (static_cast<std::size_t>(j) * static_cast<std::size_t>(out.width) +
                             static_cast<std::size_t>(i)) *
                            bytes;
            const auto at = (static_cast<std::size_t>(sy) * static_cast<std::size_t>(from.width) +
                             static_cast<std::size_t>(sx)) *
                            bytes;
            std::copy_n(from.pixels.begin() + static_cast<std::ptrdiff_t>(at), bytes,
                        out.pixels.begin() + static_cast<std::ptrdiff_t>(to));
        }
    return out;
}

} // namespace starspeed::games::screens
