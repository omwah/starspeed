#include "games/wide/present/ball_picture.h"

#include <algorithm>
#include <cmath>
#include <string>
#include <utility>

namespace starspeed::games::present {

namespace {

/// The 256 colours of the runs, after a level's grounds.
constexpr std::size_t palette_bytes = 256 * 4;

/// A level's picture of a cube `side` pixels each way, its grounds and colours not yet written.
content::image empty_level(int side) {
    const auto wide = static_cast<std::size_t>(side / 4);
    content::image level;
    level.width = side / 4;
    // (The grounds fill `6 * side` rows; the colours the rows after them.)
    level.height = 6 * side + static_cast<int>((palette_bytes / 4 + wide - 1) / wide);
    level.format = content::pixel_format::rgba8;
    level.pixels.assign(
        static_cast<std::size_t>(level.width) * static_cast<std::size_t>(level.height) * 4, 0);
    return level;
}

} // namespace

core::result<std::vector<content::image>> ball_levels(const content::image& picture) {
    const auto refused = [](const std::string& why) {
        return core::fail(core::errc::invalid, why);
    };
    if (picture.format != content::pixel_format::indexed8 || !picture.pal || !picture.valid())
        return refused("a ball's picture must be a PNG with a palette, each ground's eight tones "
                       "one after another in it");
    const int side = picture.width;
    if (side < ball_side_least || side > ball_side_most || (side & (side - 1)) != 0 ||
        picture.height != 6 * side)
        return refused("a ball's picture must be the six sides of a cube one under another, its "
                       "width a power of two from 16 to 2048 and its height six times that, for "
                       "example 1024 x 6144; this one is " +
                       std::to_string(picture.width) + " x " + std::to_string(picture.height));
    std::vector<content::image> levels;
    std::vector<std::uint8_t> grounds(picture.pixels.size());
    std::transform(picture.pixels.begin(), picture.pixels.end(), grounds.begin(),
                   [](std::uint8_t p) { return static_cast<std::uint8_t>(p / ball_tones * 8); });
    for (int n = side;;) {
        auto level = empty_level(n);
        std::copy(grounds.begin(), grounds.end(), level.pixels.begin());
        const auto palette = 6 * static_cast<std::size_t>(n) * static_cast<std::size_t>(n);
        for (std::size_t i = 0; i < 256; ++i) {
            const auto colour = picture.pal->colors[i];
            level.pixels[palette + i * 4] = colour.r;
            level.pixels[palette + i * 4 + 1] = colour.g;
            level.pixels[palette + i * 4 + 2] = colour.b;
            level.pixels[palette + i * 4 + 3] = 255;
        }
        levels.push_back(std::move(level));
        if (n / 2 < ball_side_smallest_copy)
            break;
        // (The smaller copy: of each two by two, the ground most of them have, the first of those
        // that have as many.)
        const auto wide = static_cast<std::size_t>(n), half = wide / 2;
        std::vector<std::uint8_t> smaller(6 * half * half);
        for (std::size_t face = 0; face < 6; ++face)
            for (std::size_t y = 0; y < half; ++y)
                for (std::size_t x = 0; x < half; ++x) {
                    const std::size_t at = face * wide * wide + 2 * y * wide + 2 * x;
                    const std::array<std::uint8_t, 4> four{
                        grounds[at], grounds[at + 1], grounds[at + wide], grounds[at + wide + 1]};
                    std::uint8_t most = four[0];
                    std::ptrdiff_t times = 0;
                    for (const auto one : four)
                        if (const auto count = std::count(four.begin(), four.end(), one);
                            count > times)
                            most = one, times = count;
                    smaller[face * half * half + y * half + x] = most;
                }
        grounds = std::move(smaller);
        n /= 2;
    }
    return levels;
}

std::array<std::uint8_t, 3> ball_colour(const content::image& level, double x, double y, double z,
                                        std::size_t tone) {
    // (The side of the cube the direction meets, and the place across and down it: as ball.frag
    // has it.)
    const double ax = std::abs(x), ay = std::abs(y), az = std::abs(z);
    std::size_t face = 0;
    double u = 0, v = 0, along = 0;
    if (ax >= ay && ax >= az) {
        face = x > 0 ? 0 : 1, along = ax;
        u = x > 0 ? -z : z, v = -y;
    } else if (ay >= az) {
        face = y > 0 ? 2 : 3, along = ay;
        u = x, v = y > 0 ? z : -z;
    } else {
        face = z > 0 ? 4 : 5, along = az;
        u = z > 0 ? x : -x, v = -y;
    }
    const int side = ball_side_of(level);
    const double half = 0.5 * side / along;
    const int column = std::clamp(static_cast<int>((u + along) * half), 0, side - 1);
    const int row = std::clamp(static_cast<int>((v + along) * half), 0, side - 1);
    const auto n = static_cast<std::size_t>(side);
    const std::size_t ground = level.pixels[(face * n + static_cast<std::size_t>(row)) * n +
                                            static_cast<std::size_t>(column)];
    const std::size_t at = 6 * n * n + (ground + std::min(tone, ball_tones - 1)) % 256 * 4;
    return {level.pixels[at], level.pixels[at + 1], level.pixels[at + 2]};
}

} // namespace starspeed::games::present
