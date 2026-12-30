#include "games/wide/present/ball_picture.h"

#include "core/words.h"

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

/// The levels of a picture in full colour, or a grey one.
std::vector<content::image> colour_levels(const content::image& picture) {
    content::image level;
    level.width = picture.width, level.height = picture.height;
    level.format = content::pixel_format::rgba8;
    if (picture.format == content::pixel_format::rgba8) {
        level.pixels = picture.pixels;
        for (std::size_t i = 3; i < level.pixels.size(); i += 4)
            level.pixels[i] = 255;
    } else {
        level.pixels.reserve(picture.pixels.size() * 4);
        for (const auto grey : picture.pixels)
            level.pixels.insert(level.pixels.end(), {grey, grey, grey, 255});
    }
    std::vector<content::image> levels;
    levels.push_back(std::move(level));
    while (levels.back().width / 2 >= ball_side_smallest_copy) {
        const auto& from = levels.back();
        content::image half;
        half.width = from.width / 2, half.height = from.height / 2;
        half.format = from.format;
        half.pixels.reserve(from.pixels.size() / 4);
        // (The sides are of even size: no four pixels are of two of them.)
        const auto line = static_cast<std::size_t>(from.width) * 4;
        for (std::size_t row = 0; row < from.pixels.size(); row += 2 * line)
            for (std::size_t at = row; at < row + line; at += 8)
                for (std::size_t c = 0; c < 4; ++c)
                    half.pixels.push_back(static_cast<std::uint8_t>(
                        (from.pixels[at + c] + from.pixels[at + 4 + c] +
                         from.pixels[at + line + c] + from.pixels[at + line + 4 + c] + 2) /
                        4));
        levels.push_back(std::move(half));
    }
    return levels;
}

/// Which pixel of a cube of `side` pixels each way, its sides one after another, lies towards `x`,
/// `y`, `z`.
std::size_t pixel_towards(int side, double x, double y, double z) {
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
    const double half = 0.5 * side / along;
    const int column = std::clamp(static_cast<int>((u + along) * half), 0, side - 1);
    const int row = std::clamp(static_cast<int>((v + along) * half), 0, side - 1);
    const auto n = static_cast<std::size_t>(side);
    return (face * n + static_cast<std::size_t>(row)) * n + static_cast<std::size_t>(column);
}

} // namespace

core::result<void> ball_picture_fits(const content::image& picture) {
    const int side = picture.width;
    if (side < ball_side_least || side > ball_side_most || (side & (side - 1)) != 0 ||
        picture.height != 6 * side)
        return core::fail(core::errc::invalid, core::tr("ball_picture.balls_picture_must_six_sides",
                                                        {std::to_string(picture.width),
                                                         std::to_string(picture.height)}));
    return {};
}

core::result<std::vector<content::image>> ball_levels(const content::image& picture) {
    if (auto fits = ball_picture_fits(picture); !fits)
        return std::unexpected(fits.error());
    if (!picture.valid())
        return core::fail(core::errc::invalid, core::tr("ball_picture.balls_picture_cut_short"));
    if (picture.format == content::pixel_format::rgba8 || !picture.pal)
        return colour_levels(picture);
    const int side = picture.width;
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
    const int side = ball_side_of(level);
    const auto n = static_cast<std::size_t>(side);
    const std::size_t ground = level.pixels[pixel_towards(side, x, y, z)];
    const std::size_t at = 6 * n * n + (ground + std::min(tone, ball_tones - 1)) % 256 * 4;
    return {level.pixels[at], level.pixels[at + 1], level.pixels[at + 2]};
}

std::array<std::uint8_t, 3> ball_full_colour(const content::image& level, double x, double y,
                                             double z) {
    const std::size_t at = pixel_towards(level.width, x, y, z) * 4;
    return {level.pixels[at], level.pixels[at + 1], level.pixels[at + 2]};
}

} // namespace starspeed::games::present
