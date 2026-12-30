#include "games/wide/room/people_look.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>

namespace starspeed::games::room {

figure_shape figure_shape_of(const animation::sprite_sheet& sheet) {
    figure_shape out;
    if (sheet.frames.empty())
        return out;
    int tag = sheet.tag_index("stand_s");
    if (tag < 0)
        tag = sheet.tag_index("idle");
    const auto& f = sheet.drawn(tag < 0 ? 0 : sheet.tags[static_cast<std::size_t>(tag)].from);
    const auto& p = f.picture;
    if (!p.valid() || p.width <= 0 || p.height <= 0)
        return out;
    const bool full = p.format == content::pixel_format::rgba8;
    const auto pixel = [&](int x, int y) {
        return &p.pixels[(static_cast<std::size_t>(y) * static_cast<std::size_t>(p.width) +
                          static_cast<std::size_t>(x)) *
                         (full ? 4 : 1)];
    };
    const auto solid = [&](int x, int y) {
        return full ? pixel(x, y)[3] >= 200 : *pixel(x, y) != 0;
    };
    const int foot = std::clamp(f.origin_y - f.part_y, 0, p.height - 1);
    int top = foot;
    for (int y = 0; y < foot && top == foot; ++y)
        for (int x = 0; x < p.width && top == foot; ++x)
            if (solid(x, y))
                top = y;
    out.tall = foot - top;
    // How wide what is solid is, in the rows from `from` to the feet.
    const auto width_from = [&](int from) {
        int left = p.width, right = -1;
        for (int y = std::max(from, 0); y <= foot; ++y)
            for (int x = 0; x < p.width; ++x)
                if (solid(x, y))
                    left = std::min(left, x), right = std::max(right, x);
        return std::max(0, right - left + 1);
    };
    int wide = width_from(foot - std::max(2, out.tall / 8));
    if (wide == 0) // (it hangs over its origin)
        wide = width_from(0) / 2;
    out.half = std::max(1, (wide + 1) / 2);
    if (!full)
        return out;
    // A painted shadow: dark pixels that are part clear, with others like them on every side (the
    // smoothed edge of a boot is a pixel or two wide, and has none inside it).
    const auto soft = [&](int x, int y) {
        const auto* const c = pixel(x, y);
        return c[3] >= 8 && c[3] < 200 && std::max({c[0], c[1], c[2]}) <= 48;
    };
    int inside = 0;
    for (int y = std::max(1, foot - out.tall / 10); y + 1 < p.height; ++y)
        for (int x = 1; x + 1 < p.width; ++x)
            inside +=
                soft(x, y) && soft(x - 1, y) && soft(x + 1, y) && soft(x, y - 1) && soft(x, y + 1);
    out.shadowed = inside >= out.half;
    return out;
}

int shadow_strength(std::optional<int> own, const figure_shape& shape, int rooms) {
    return own ? *own : shape.shadowed ? 0 : rooms;
}

shadow_size shadow_of(const figure_shape& shape, int percent) {
    if (shape.half <= 0 || percent <= 0)
        return {};
    // (Wider than the feet by seven parts in ten, as its edge is clear, and as low as a floor
    // looked at from over a person's head has it.)
    const int across = std::max(1, (shape.half * 17 * percent + 500) / 1000);
    return {across, std::max(1, (across * 3 + 5) / 10)};
}

content::image shadow_picture(const shadow_size& size, int strength, int per_unit) {
    content::image out;
    out.format = content::pixel_format::rgba8;
    out.width = (2 * size.across + 1) * per_unit;
    out.height = (2 * size.down + 1) * per_unit;
    out.pixels.assign(
        static_cast<std::size_t>(out.width) * static_cast<std::size_t>(out.height) * 4, 0);
    const float dark = std::min(0.9f, 0.5f * static_cast<float>(strength) / 100) * 255;
    auto* to = out.pixels.data();
    for (int y = 0; y < out.height; ++y) {
        const float v = static_cast<float>(2 * y + 1) / static_cast<float>(out.height) - 1;
        for (int x = 0; x < out.width; ++x, to += 4) {
            const float u = static_cast<float>(2 * x + 1) / static_cast<float>(out.width) - 1;
            const float in = 1 - u * u - v * v;
            if (in > 0)
                to[3] = static_cast<std::uint8_t>(dark * in * in * (3 - 2 * in) + 0.5f);
        }
    }
    return out;
}

std::vector<std::size_t> shadow_places(const std::vector<floor_thing>& things) {
    std::vector<std::size_t> out(things.size());
    for (std::size_t i = 0; i < things.size(); ++i) {
        const auto& own = things[i];
        out[i] = i;
        for (std::size_t j = i; j-- > 0;) {
            const auto& other = things[j];
            if (other.layer != own.layer || other.y <= own.y - own.reach)
                break;
            if (other.stands)
                out[i] = j;
        }
    }
    return out;
}

} // namespace starspeed::games::room
