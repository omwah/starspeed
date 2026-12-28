#include "games/wide/room/full_colour.h"

#include "render/renderer.h"

#include <cstddef>
#include <cstdint>
#include <unordered_map>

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

content::image in_entries(const content::image& picture, const content::palette& colours) {
    content::image out;
    if (picture.format != content::pixel_format::rgba8 || !picture.valid())
        return out;
    out.width = picture.width, out.height = picture.height;
    out.pixels.resize(picture.pixels.size() / 4);
    out.pal = colours;
    // (Each colour is looked for once.)
    std::unordered_map<std::uint32_t, std::uint8_t> known;
    for (std::size_t i = 0; i < out.pixels.size(); ++i) {
        const auto* const p = &picture.pixels[i * 4];
        if (p[3] < 128)
            continue;
        const auto key = static_cast<std::uint32_t>(p[0] << 16 | p[1] << 8 | p[2]);
        const auto [at, fresh] = known.try_emplace(key);
        if (fresh)
            at->second = render::nearest_entry(colours, {p[0], p[1], p[2]});
        out.pixels[i] = at->second;
    }
    return out;
}

} // namespace starspeed::games::room
