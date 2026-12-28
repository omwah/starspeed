#include "games/wide/room/full_colour.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <limits>

namespace starspeed::games::room {

void lay_on(content::image& picture, const content::rgb& under) {
    if (picture.format != content::pixel_format::rgba8 || !picture.valid())
        return;
    const std::uint8_t below[3] = {under.r, under.g, under.b};
    for (std::size_t i = 0; i < picture.pixels.size(); i += 4) {
        auto* const p = &picture.pixels[i];
        const int alpha = p[3];
        if (alpha == 0 || alpha == 255)
            continue;
        for (std::size_t c = 0; c < 3; ++c)
            p[c] = static_cast<std::uint8_t>((p[c] * alpha + below[c] * (255 - alpha) + 127) / 255);
        p[3] = 255;
    }
}

std::uint8_t nearest_entries::of(std::uint8_t r, std::uint8_t g, std::uint8_t b) {
    auto& near = near_[static_cast<std::size_t>((r >> 4) << 8 | (g >> 4) << 4 | b >> 4)];
    if (near.empty()) {
        // An entry farther from the whole cube than another is from all of it is never the nearest.
        const std::array<int, 3> low{r & 0xF0, g & 0xF0, b & 0xF0};
        std::array<int, 256> least{};
        int reach = std::numeric_limits<int>::max();
        for (std::size_t i = 1; i < 256; ++i) {
            const auto& c = colours_.colors[i];
            const std::array<int, 3> at{c.r, c.g, c.b};
            int most = 0;
            for (std::size_t k = 0; k < 3; ++k) {
                const int below = low[k] - at[k], above = at[k] - (low[k] + 15);
                const int from = std::max({below, above, 0});
                const int to = std::max(std::abs(below), std::abs(above));
                least[i] += from * from, most += to * to;
            }
            reach = std::min(reach, most);
        }
        for (std::size_t i = 1; i < 256; ++i)
            if (least[i] <= reach)
                near.push_back(static_cast<std::uint8_t>(i));
    }
    std::uint8_t best = near.front();
    int off = std::numeric_limits<int>::max();
    for (const auto entry : near) {
        const auto& c = colours_.colors[entry];
        const int dr = c.r - r, dg = c.g - g, db = c.b - b;
        if (const int now = dr * dr + dg * dg + db * db; now < off)
            off = now, best = entry;
    }
    return best;
}

content::image in_entries(const content::image& picture, nearest_entries& colours) {
    content::image out;
    if (picture.format != content::pixel_format::rgba8 || !picture.valid())
        return out;
    out.width = picture.width, out.height = picture.height;
    out.pixels.resize(picture.pixels.size() / 4);
    out.pal = colours.colours();
    for (std::size_t i = 0; i < out.pixels.size(); ++i)
        if (const auto* const p = &picture.pixels[i * 4]; p[3] >= 128)
            out.pixels[i] = colours.of(p[0], p[1], p[2]);
    return out;
}

} // namespace starspeed::games::room
