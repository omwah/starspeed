#include "games/wide/room/people_look.h"

#include "render/light_seen.h"

#include <algorithm>
#include <array>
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
    // (The origin's row, which may lie below the picture, and the last row of it above that.)
    const int floor = f.origin_y - f.part_y;
    const int foot = std::clamp(floor, 0, p.height - 1);
    int top = foot;
    for (int y = 0; y < foot && top == foot; ++y)
        for (int x = 0; x < p.width && top == foot; ++x)
            if (solid(x, y))
                top = y;
    out.tall = std::max(floor, foot) - top;
    // How wide what is solid is, in the rows from `from` to the feet.
    const auto width_from = [&](int from) {
        int left = p.width, right = -1;
        for (int y = std::max(from, 0); y <= foot; ++y)
            for (int x = 0; x < p.width; ++x)
                if (solid(x, y))
                    left = std::min(left, x), right = std::max(right, x);
        return std::max(0, right - left + 1);
    };
    int wide = width_from(std::max(floor, foot) - std::max(2, out.tall / 8));
    out.hangs = wide == 0;
    if (out.hangs)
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
    return own ? *own : shape.shadowed || shape.hangs ? 0 : rooms;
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
    out.width = std::min((2 * size.across + 1) * per_unit, shadow_side);
    out.height = std::min((2 * size.down + 1) * per_unit, shadow_side);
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

int brightness(const lamp& lamp, std::int64_t tick) {
    const int burning = lamp.level * 256 / 100;
    const int flicker = lamp.record.flicker;
    if (flicker <= 0 || burning <= 0)
        return burning;
    // (A new depth, 0 to 255, every few ticks, the way between them gone evenly: made from the
    // lamp's name, so that two lamps do not flicker as one.)
    constexpr std::int64_t every = 5;
    const auto depth_at = [&lamp](std::int64_t step) {
        std::uint64_t mixed = static_cast<std::uint64_t>(step) * 0x9E3779B97F4A7C15ULL;
        for (const char c : lamp.record.id)
            mixed = (mixed ^ static_cast<unsigned char>(c)) * 0x100000001B3ULL;
        mixed ^= mixed >> 29;
        mixed *= 0xBF58476D1CE4E5B9ULL;
        return static_cast<int>(mixed >> 56);
    };
    const std::int64_t step = tick / every;
    const int along = static_cast<int>(tick % every);
    const int depth =
        (depth_at(step) * (static_cast<int>(every) - along) + depth_at(step + 1) * along) /
        static_cast<int>(every);
    return burning - burning * flicker * depth / (100 * 256);
}

screens::sprite_light light_on(std::span<const lamp> lamps, std::int64_t tick, int x, int foot,
                               int tall, int strength) {
    screens::sprite_light out;
    if (strength <= 0)
        return out;
    // The lamps' colours by how much each gives, and what is left that none of them reaches.
    std::array<double, 3> colour{};
    double unlit = 1;
    for (const auto& one : lamps) {
        const auto& r = one.record;
        const double across = x - r.x;
        const double down = std::clamp(r.y, foot - std::max(tall, 0), foot) - r.y;
        const double part = (across * across + down * down) / (double{1} * r.reach * r.reach);
        if (part >= 1)
            continue;
        const auto seen =
            render::light_seen({r.colour[0] / 255.0f, r.colour[1] / 255.0f, r.colour[2] / 255.0f});
        const double gives = (1 - part) * (1 - part) * r.strength / 100 * brightness(one, tick) /
                             256 * seen.strength;
        for (std::size_t c = 0; c < 3; ++c)
            colour[c] += gives * seen.colour[c];
        unlit *= 1 - std::min(1.0, gives * std::ranges::max(seen.colour));
    }
    const double most = std::max({colour[0], colour[1], colour[2]});
    if (most <= 0)
        return out;
    const double lit = (1 - unlit) * strength / 100;
    // (In steps, so that a figure hardly moved is not drawn anew.)
    const auto in_steps = [](double part) { return static_cast<int>(part * 64 + 0.5) * 4; };
    for (std::size_t c = 0; c < 3; ++c) {
        const double hue = colour[c] / most;
        out.keep[c] = 256 - in_steps(std::min(0.75, 0.55 * lit * (1 - hue)));
        out.lift[c] = in_steps(std::min(0.35, 0.2 * lit * hue));
    }
    return out;
}

} // namespace starspeed::games::room
