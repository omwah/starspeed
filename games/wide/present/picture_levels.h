#pragma once
/// The pictures of a model as the processor paints them on it: looked up between their pixels, and
/// in a smaller one made of them where the model is drawn small.

#include "content/content.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace starspeed::games::present {

/// A picture of the model and the smaller ones made of it, each half as large as the one before.
class picture_levels {
public:
    explicit picture_levels(const content::image& full) {
        levels_.push_back(full);
        while (levels_.back().width > 1 || levels_.back().height > 1) // (to one pixel)
            levels_.push_back(half(levels_.back()));
    }

    /// Its colour and alpha (0 to 1) at (`u`, `v`), repeated past its edges, where a look covers
    /// `share` of the whole of it: the smaller ones made of it have pixels about as large as that.
    std::array<float, 4> at(double u, double v, double share) const {
        const auto& full = levels_.front();
        const auto& from =
            of(share * static_cast<double>(full.width) * static_cast<double>(full.height));
        const auto wrapped = [](double place, int size) {
            const double part = std::isfinite(place) ? place - std::floor(place) : 0;
            return part * size - 0.5;
        };
        const double x = wrapped(u, from.width), y = wrapped(v, from.height);
        // (Both are from half a pixel before the picture to its last pixel's middle.)
        const int x0 = static_cast<int>(x + 1) - 1, y0 = static_cast<int>(y + 1) - 1;
        const auto fx = static_cast<float>(x - x0), fy = static_cast<float>(y - y0);
        const auto pixel = [&](int px, int py) {
            const int ix = px < 0 ? from.width - 1 : px >= from.width ? 0 : px;
            const int iy = py < 0 ? from.height - 1 : py >= from.height ? 0 : py;
            return &from.pixels[(static_cast<std::size_t>(iy) *
                                     static_cast<std::size_t>(from.width) +
                                 static_cast<std::size_t>(ix)) *
                                4];
        };
        const auto *const a = pixel(x0, y0), *const b = pixel(x0 + 1, y0),
                          *const c = pixel(x0, y0 + 1), *const d = pixel(x0 + 1, y0 + 1);
        std::array<float, 4> out{};
        for (std::size_t ch = 0; ch < 4; ++ch) {
            const float top = static_cast<float>(a[ch]) * (1 - fx) + static_cast<float>(b[ch]) * fx;
            const float low = static_cast<float>(c[ch]) * (1 - fx) + static_cast<float>(d[ch]) * fx;
            out[ch] = (top * (1 - fy) + low * fy) / 255.0f;
        }
        return out;
    }

private:
    /// The one a pixel of which is the nearest to `covered` pixels of the largest.
    const content::image& of(double covered) const {
        std::size_t wanted = 0;
        for (; covered >= 2 && wanted < 31; covered /= 4)
            ++wanted;
        return levels_[std::min(wanted, levels_.size() - 1)];
    }
    static content::image half(const content::image& from) {
        content::image out;
        out.format = content::pixel_format::rgba8;
        out.width = std::max(1, from.width / 2), out.height = std::max(1, from.height / 2);
        out.pixels.resize(static_cast<std::size_t>(out.width) *
                          static_cast<std::size_t>(out.height) * 4);
        for (int y = 0; y < out.height; ++y)
            for (int x = 0; x < out.width; ++x)
                for (int ch = 0; ch < 4; ++ch) {
                    int sum = 2;
                    for (int k = 0; k < 4; ++k) {
                        const int fx = std::min(2 * x + (k & 1), from.width - 1);
                        const int fy = std::min(2 * y + (k >> 1), from.height - 1);
                        sum += from.pixels[(static_cast<std::size_t>(fy) *
                                                static_cast<std::size_t>(from.width) +
                                            static_cast<std::size_t>(fx)) *
                                               4 +
                                           static_cast<std::size_t>(ch)];
                    }
                    out.pixels[(static_cast<std::size_t>(y) * static_cast<std::size_t>(out.width) +
                                static_cast<std::size_t>(x)) *
                                   4 +
                               static_cast<std::size_t>(ch)] = static_cast<std::uint8_t>(sum / 4);
                }
        return out;
    }
    std::vector<content::image> levels_;
};

} // namespace starspeed::games::present
