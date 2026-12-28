#include "render/pattern.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <string>
#include <utility>

namespace starspeed::render {

namespace {

bool power_of_two(int n) {
    return n > 0 && (n & (n - 1)) == 0;
}

/// A picture's channels in floats, one square of it.
struct plane {
    int width = 0, height = 0;
    std::vector<float> values; ///< `channels` a pixel
};

plane halved(const plane& from, std::size_t channels) {
    plane to;
    to.width = std::max(1, from.width / 2);
    to.height = std::max(1, from.height / 2);
    to.values.resize(static_cast<std::size_t>(to.width) * static_cast<std::size_t>(to.height) *
                     channels);
    const auto at = [&](int x, int y, std::size_t ch) {
        const auto px = static_cast<std::size_t>(std::min(x, from.width - 1));
        const auto py = static_cast<std::size_t>(std::min(y, from.height - 1));
        return from.values[(py * static_cast<std::size_t>(from.width) + px) * channels + ch];
    };
    std::size_t n = 0;
    for (int y = 0; y < to.height; ++y)
        for (int x = 0; x < to.width; ++x)
            for (std::size_t ch = 0; ch < channels; ++ch)
                to.values[n++] = (at(2 * x, 2 * y, ch) + at(2 * x + 1, 2 * y, ch) +
                                  at(2 * x, 2 * y + 1, ch) + at(2 * x + 1, 2 * y + 1, ch)) /
                                 4;
    return to;
}

std::uint8_t byte_of(float v) {
    return static_cast<std::uint8_t>(std::lround(std::clamp(v, 0.0f, 255.0f)));
}

/// The pattern of one level (`face`: the square of a round one).
pattern_value sample_level(const pattern& p, std::size_t level, int face, float u, float v) {
    const auto& image = p.levels[level];
    const int w = image.width, h = p.round ? image.height / 6 : image.height;
    const float x = u * static_cast<float>(w) - 0.5f, y = v * static_cast<float>(h) - 0.5f;
    const float fx = std::floor(x), fy = std::floor(y);
    const float ax = x - fx, ay = y - fy;
    int x0 = static_cast<int>(fx), y0 = static_cast<int>(fy);
    int x1 = x0 + 1, y1 = y0 + 1;
    if (p.round || p.what == pattern::kind::mark) {
        x0 = std::clamp(x0, 0, w - 1), x1 = std::clamp(x1, 0, w - 1);
        y0 = std::clamp(y0, 0, h - 1), y1 = std::clamp(y1, 0, h - 1);
    } else {
        // (The sides are powers of two.)
        x0 &= w - 1, x1 &= w - 1, y0 &= h - 1, y1 &= h - 1;
    }
    y0 += face * h, y1 += face * h;
    const std::array<float, 4> share{(1 - ax) * (1 - ay), ax * (1 - ay), (1 - ax) * ay, ax * ay};
    const auto place = [w](int px, int py) {
        return static_cast<std::size_t>(py) * static_cast<std::size_t>(w) +
               static_cast<std::size_t>(px);
    };
    const std::array<std::size_t, 4> at{place(x0, y0), place(x1, y0), place(x0, y1), place(x1, y1)};
    pattern_value out{};
    if (image.format == content::pixel_format::indexed8) {
        for (std::size_t k = 0; k < 4; ++k)
            out[0] += share[k] * static_cast<float>(int{image.pixels[at[k]]} - middle_grey);
        out[0] /= 127.0f;
        return out;
    }
    for (std::size_t k = 0; k < 4; ++k)
        for (std::size_t ch = 0; ch < 4; ++ch)
            out[ch] += share[k] * image.pixels[at[k] * 4 + ch];
    for (auto& channel : out)
        channel /= 255.0f;
    return out;
}

pattern_value sample_between(const pattern& p, int face, float u, float v, float level) {
    const auto last = static_cast<float>(p.levels.size() - 1);
    level = std::clamp(level, 0.0f, last);
    const auto low = static_cast<std::size_t>(level);
    const float share = level - static_cast<float>(low);
    auto out = sample_level(p, low, face, u, v);
    if (share > 0) {
        const auto next = sample_level(p, low + 1, face, u, v);
        for (std::size_t ch = 0; ch < out.size(); ++ch)
            out[ch] += (next[ch] - out[ch]) * share;
    }
    return out;
}

float brightest(const std::array<float, 3>& c) {
    return std::max({c[0], c[1], c[2]});
}

std::array<float, 3> entry_of(const surface& of, std::size_t n) {
    return {of.run[n][0] / 255.0f, of.run[n][1] / 255.0f, of.run[n][2] / 255.0f};
}

} // namespace

double grey_balance(const content::image& rgba) {
    double sum = 0;
    for (std::size_t i = 0; i + 3 < rgba.pixels.size(); i += 4)
        sum += (rgba.pixels[i] + rgba.pixels[i + 1] + rgba.pixels[i + 2]) / 3.0;
    const auto pixels = rgba.pixels.size() / 4;
    return pixels ? sum / static_cast<double>(pixels) - middle_grey : 0;
}

bool has_colour(const content::image& rgba) {
    for (std::size_t i = 0; i + 3 < rgba.pixels.size(); i += 4) {
        const auto [least, most] =
            std::minmax({rgba.pixels[i], rgba.pixels[i + 1], rgba.pixels[i + 2]});
        if (most - least > 2)
            return true;
    }
    return false;
}

core::result<pattern> make_pattern(const content::image& rgba, pattern::kind what) {
    pattern out;
    out.what = what;
    out.round = what == pattern::kind::detail && rgba.width > 0 && rgba.height == 6 * rgba.width;
    const int faces = out.round ? 6 : 1;
    const int height = rgba.height / faces;
    const auto side = [](int n) {
        return power_of_two(n) && n >= pattern_side_least && n <= pattern_side_most;
    };
    if (rgba.format != content::pixel_format::rgba8 || !rgba.valid() || !side(rgba.width) ||
        !side(height))
        return core::fail(
            core::errc::invalid,
            "the picture is " + std::to_string(rgba.width) + " x " + std::to_string(rgba.height) +
                " pixels. Each side must be 16, 32, 64, 128, 256, 512 or 1024 pixels, for example "
                "256 x 256; a detail texture for a round body is six such squares one under "
                "another, for example 256 x 1536");
    const std::size_t channels = what == pattern::kind::detail ? 1 : 4;
    const float off = what == pattern::kind::detail ? static_cast<float>(grey_balance(rgba)) : 0;
    std::vector<plane> squares(static_cast<std::size_t>(faces));
    const auto pixels = static_cast<std::size_t>(rgba.width) * static_cast<std::size_t>(height);
    for (std::size_t f = 0; f < squares.size(); ++f) {
        auto& s = squares[f];
        s.width = rgba.width, s.height = height;
        s.values.reserve(pixels * channels);
        for (std::size_t i = f * pixels; i < (f + 1) * pixels; ++i) {
            const auto* from = rgba.pixels.data() + i * 4;
            if (what == pattern::kind::detail) {
                s.values.push_back(static_cast<float>(from[0] + from[1] + from[2]) / 3 - off);
                continue;
            }
            const float alpha = what == pattern::kind::mark ? from[3] / 255.0f : 1.0f;
            for (std::size_t ch = 0; ch < 3; ++ch)
                s.values.push_back(from[ch] * alpha);
            s.values.push_back(alpha * 255.0f);
        }
    }
    for (;;) {
        const auto& first = squares.front();
        const bool last = first.width == 1 && first.height == 1;
        content::image level;
        level.width = first.width;
        level.height = first.height * faces;
        level.format =
            channels == 1 ? content::pixel_format::indexed8 : content::pixel_format::rgba8;
        level.pixels.reserve(first.values.size() * squares.size());
        for (const auto& s : squares)
            for (const float v : s.values)
                level.pixels.push_back(channels == 1 && last ? std::uint8_t{middle_grey}
                                                             : byte_of(v));
        out.levels.push_back(std::move(level));
        if (last)
            break;
        for (auto& s : squares)
            s = halved(s, channels);
    }
    return out;
}

pattern_value sample(const pattern& p, float u, float v, float level) {
    if (p.levels.empty())
        return {};
    if (p.what == pattern::kind::mark && !(u >= 0 && u <= 1 && v >= 0 && v <= 1))
        return {};
    if (p.what != pattern::kind::mark)
        u -= std::floor(u), v -= std::floor(v);
    return sample_between(p, 0, u, v, level);
}

pattern_value sample_round(const pattern& p, float x, float y, float z, float level) {
    if (p.levels.empty() || !p.round)
        return {};
    const float ax = std::abs(x), ay = std::abs(y), az = std::abs(z);
    int face = 0;
    float u = 0, v = 0, along = 0;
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
    if (!(along > 0))
        return {};
    return sample_between(p, face, (u / along + 1) / 2, (v / along + 1) / 2, level);
}

float lowest_on_run(const surface& of) {
    if (of.run.size() < 2)
        return 0;
    return brightest(entry_of(of, 0)) <= brightest(entry_of(of, 1)) ? 0.0f : 1.0f;
}

std::array<std::uint8_t, 3> patterned_colour(const surface& of, bool lit,
                                             std::optional<double> towards, float detail,
                                             const pattern_value& over) {
    const bool shaded = lit && !of.lamp && towards.has_value();
    if (!std::isfinite(detail))
        detail = 0;
    std::array<float, 3> shown{};
    // (How much of its full light a picture over the surface has.)
    float light = 1;
    if (of.stepped(lit)) {
        const auto steps = std::min(of.run.size(), most_run_steps);
        const float at = !shaded     ? 0.0f
                         : of.smooth ? static_cast<float>(run_place(steps, *towards))
                                     : static_cast<float>(run_entry(steps, *towards));
        shown = entry_of(of, 0);
        if (at > 0) {
            const float along = std::clamp(at + detail, std::min(lowest_on_run(of), at),
                                           static_cast<float>(steps - 1));
            const auto low = static_cast<std::size_t>(along);
            const auto a = entry_of(of, low), b = entry_of(of, std::min(low + 1, steps - 1));
            for (std::size_t ch = 0; ch < 3; ++ch)
                shown[ch] = a[ch] + (b[ch] - a[ch]) * (along - static_cast<float>(low));
        }
        const float full = brightest(entry_of(of, steps - 1));
        light = full > 0 ? std::min(brightest(shown) / full, 1.0f) : 0.0f;
    } else {
        light = shaded ? std::min(1.0f, ambient_light + diffuse_light *
                                                            static_cast<float>(
                                                                std::max(0.0, *towards)))
                       : 1.0f;
        for (std::size_t ch = 0; ch < 3; ++ch)
            shown[ch] = of.colour[ch] * light * (1 + detail);
        light *= 1 + detail;
    }
    std::array<std::uint8_t, 3> out{};
    for (std::size_t ch = 0; ch < 3; ++ch)
        out[ch] = static_cast<std::uint8_t>(std::lround(
            std::clamp(shown[ch] * (1 - over[3]) + over[ch] * light, 0.0f, 1.0f) * 255.0f));
    return out;
}

} // namespace starspeed::render
