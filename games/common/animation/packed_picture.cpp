#include "games/common/animation/packed_picture.h"

#include <array>
#include <cstddef>

namespace starspeed::games::animation {

namespace {

struct pixel {
    std::uint8_t r = 0, g = 0, b = 0, a = 0;
    friend bool operator==(const pixel&, const pixel&) = default;
    /// Where it is among the 64 seen before.
    std::size_t place() const { return (r * 3u + g * 5u + b * 7u + a * 11u) % 64u; }
};

// What a byte says by its two highest bits; the last two values of `run` stand for a pixel written
// out, without and with its alpha.
constexpr unsigned seen = 0x00, close = 0x40, further = 0x80, run = 0xC0, plain = 0xFE,
                   whole = 0xFF;
constexpr unsigned longest_run = 62;

/// `now` less `before`, going round at 256, from -128 to 127.
int step(std::uint8_t now, std::uint8_t before) {
    return static_cast<std::int8_t>(static_cast<std::uint8_t>(now - before));
}

} // namespace

packed_picture::packed_picture(const content::image& picture)
    : width_(picture.width), height_(picture.height),
      full_(picture.format == content::pixel_format::rgba8) {
    const std::size_t size = full_ ? 4 : 1;
    std::vector<std::uint8_t> out;
    out.reserve(picture.pixels.size() / 2 + 16);
    const auto put = [&out](unsigned v) { out.push_back(static_cast<std::uint8_t>(v)); };
    std::array<pixel, 64> before{};
    pixel last;
    unsigned alike = 0;
    const auto end_run = [&] {
        if (alike > 0)
            put(run | (alike - 1));
        alike = 0;
    };
    for (std::size_t i = 0; i + size <= picture.pixels.size(); i += size) {
        const auto* const p = &picture.pixels[i];
        const pixel now = full_ ? pixel{p[0], p[1], p[2], p[3]} : pixel{p[0], p[0], p[0], 0};
        if (now == last) {
            if (++alike == longest_run)
                end_run();
            continue;
        }
        end_run();
        const int g = step(now.g, last.g);
        const int r = step(now.r, last.r), b = step(now.b, last.b);
        const bool same_alpha = now.a == last.a;
        last = now;
        auto& kept = before[now.place()];
        if (kept == now) {
            put(seen | static_cast<unsigned>(now.place()));
            continue;
        }
        kept = now;
        if (!same_alpha) {
            put(whole), put(now.r), put(now.g), put(now.b), put(now.a);
        } else if (r >= -2 && r <= 1 && g >= -2 && g <= 1 && b >= -2 && b <= 1) {
            put(close | static_cast<unsigned>((r + 2) << 4 | (g + 2) << 2 | (b + 2)));
        } else if (g >= -32 && g <= 31 && r - g >= -8 && r - g <= 7 && b - g >= -8 && b - g <= 7) {
            put(further | static_cast<unsigned>(g + 32));
            put(static_cast<unsigned>((r - g + 8) << 4 | (b - g + 8)));
        } else {
            put(plain), put(now.r), put(now.g), put(now.b);
        }
    }
    end_run();
    packed_.assign(out.begin(), out.end()); // (no larger than it is)
}

std::vector<std::uint8_t> packed_picture::pixels() const {
    const auto count = static_cast<std::size_t>(width_) * static_cast<std::size_t>(height_);
    std::vector<std::uint8_t> out(count * (full_ ? 4 : 1));
    std::array<pixel, 64> before{};
    pixel now;
    const std::uint8_t* from = packed_.data();
    const auto add = [](std::uint8_t v, int by) { return static_cast<std::uint8_t>(v + by); };
    for (std::size_t i = 0; i < count;) {
        const unsigned v = *from++;
        std::size_t times = 1;
        if (v < close) {
            now = before[v];
        } else if (v >= run && v < plain) {
            times = v - run + 1;
        } else {
            if (v < further) {
                now.r = add(now.r, static_cast<int>(v >> 4 & 3) - 2);
                now.g = add(now.g, static_cast<int>(v >> 2 & 3) - 2);
                now.b = add(now.b, static_cast<int>(v & 3) - 2);
            } else if (v < run) {
                const int g = static_cast<int>(v & 63) - 32;
                const unsigned rest = *from++;
                now.r = add(now.r, g + static_cast<int>(rest >> 4) - 8);
                now.g = add(now.g, g);
                now.b = add(now.b, g + static_cast<int>(rest & 15) - 8);
            } else {
                now.r = from[0], now.g = from[1], now.b = from[2];
                from += 3;
                if (v == whole)
                    now.a = *from++;
            }
            before[now.place()] = now;
        }
        for (; times > 0; --times, ++i) {
            if (!full_) {
                out[i] = now.g;
                continue;
            }
            auto* const p = &out[i * 4];
            p[0] = now.r, p[1] = now.g, p[2] = now.b, p[3] = now.a;
        }
    }
    return out;
}

} // namespace starspeed::games::animation
