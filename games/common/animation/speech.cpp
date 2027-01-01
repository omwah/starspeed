#include "games/common/animation/speech.h"

#include <algorithm>
#include <cmath>
#include <cstddef>

namespace starspeed::games::animation {

namespace {

/// Calls `take` with the number of each letter of `text`. (A byte that begins no letter is passed
/// over.)
template <typename F> void each_letter(std::string_view text, F&& take) {
    for (std::size_t i = 0; i < text.size();) {
        const auto c = static_cast<unsigned char>(text[i]);
        const std::size_t length = c < 0x80 ? 1 : c < 0xC0 ? 0 : c < 0xE0 ? 2 : c < 0xF0 ? 3 : 4;
        if (length == 0) {
            ++i;
            continue;
        }
        std::uint32_t code = length == 1 ? c : c & (0xFFu >> (length + 1));
        for (std::size_t k = 1; k < length && i + k < text.size(); ++k)
            code = (code << 6) | (static_cast<unsigned char>(text[i + k]) & 0x3Fu);
        take(code);
        i += length;
    }
}

mouth_sound sound_of(std::uint32_t code) {
    using enum mouth_sound;
    if (code < 0x80) {
        const auto lower = static_cast<char>(code >= 'A' && code <= 'Z' ? code + 32 : code);
        if (lower >= '0' && lower <= '9')
            return open;
        if (lower < 'a' || lower > 'z')
            return shut;
        switch (lower) {
        case 'a':
            return open;
        case 'e':
        case 'i':
        case 'y':
            return wide;
        case 'o':
        case 'u':
        case 'w':
            return round;
        case 'b':
        case 'm':
        case 'p':
            return shut;
        default:
            return half;
        }
    }
    // (The signs and spaces past the first alphabet: general punctuation, those of Chinese and
    // Japanese, and the wide forms of the first alphabet's.)
    if (code < 0xC0 || (code >= 0x2000 && code < 0x2070) || (code >= 0x3000 && code < 0x3040) ||
        (code >= 0xFF00 && code < 0xFF10))
        return shut;
    constexpr mouth_sound turns[] = {open, half, wide, round, half};
    return turns[code % 5];
}

/// How a mouth stands for a sound.
mouth_shape shape_of(mouth_sound sound) {
    switch (sound) {
    case mouth_sound::shut:
        break;
    case mouth_sound::half:
        return {.25, 0, 0};
    case mouth_sound::open:
        return {1, 0, 0};
    case mouth_sound::wide:
        return {0, 1, 0};
    case mouth_sound::round:
        return {0, 0, 1};
    }
    return {};
}

mouth_shape between(const mouth_shape& a, const mouth_shape& b, double k) {
    return {a.open + (b.open - a.open) * k, a.wide + (b.wide - a.wide) * k,
            a.round + (b.round - a.round) * k};
}

/// The mouth goes from one stand to the next so many times a second: faster than that it would
/// only tremble.
constexpr double stands_a_second = 11;

/// The mouth at the moment `at` seconds into the line, which nothing breaks off.
mouth_shape along(const std::vector<mouth_sound>& sounds, double at, int a_second) {
    const double letters = static_cast<double>(sounds.size()), pace = a_second;
    const double lasts = letters / pace;
    if (!(at > 0) || !(at < lasts))
        return {};
    // The stands are spread evenly over the line, shut at both its ends, each that of the first
    // vowel said about then, or else of any letter that opens the mouth.
    const double stands = std::max(2.0, std::ceil(lasts * stands_a_second)), apart = lasts / stands;
    const auto stand = [&](double n) -> mouth_shape {
        if (n <= 0 || n >= stands)
            return {};
        const auto said = [&](double when) {
            return static_cast<std::size_t>(std::clamp(std::floor(when * pace), 0.0, letters - 1));
        };
        const auto most = [&](double which) {
            auto out = mouth_sound::shut;
            for (auto i = said((which - .5) * apart);
                 i <= said((which + .5) * apart) && out < mouth_sound::open; ++i)
                out = std::max(out, sounds[i]);
            return out;
        };
        const auto now = most(n);
        auto out = shape_of(now);
        // (One sound after another alike, and the mouth still moves.)
        if (static_cast<std::int64_t>(n) % 2 == 0 && n > 1 && most(n - 1) == now)
            out = between({}, out, .5);
        return out;
    };
    const double n = std::floor(at / apart), k = at / apart - n;
    return between(stand(n), stand(n + 1), k * k * (3 - 2 * k));
}

} // namespace

std::vector<mouth_sound> sounds_of(std::string_view text) {
    std::vector<mouth_sound> out;
    out.reserve(text.size());
    each_letter(text, [&](std::uint32_t code) { out.push_back(sound_of(code)); });
    return out;
}

std::int64_t letters_in(std::string_view text) {
    std::int64_t out = 0;
    each_letter(text, [&](std::uint32_t) { ++out; });
    return out;
}

std::int64_t ticks_to_say(std::int64_t letters, int a_second, int ticks_per_second) {
    const std::int64_t pace = std::max(1, a_second);
    return (std::max<std::int64_t>(0, letters) * std::max(1, ticks_per_second) + pace - 1) / pace;
}

std::int64_t letters_come(std::int64_t gone, int a_second, int ticks_per_second) {
    return std::max<std::int64_t>(0, gone) * std::max(1, a_second) / std::max(1, ticks_per_second);
}

mouth_shape mouth_at(const spoken_line& line, double now) {
    if (!line.sounds || line.sounds->empty())
        return {};
    const double rate = std::max(1, line.ticks_per_second);
    const bool broken = line.ended >= 0 && now > static_cast<double>(line.ended);
    const double at = broken ? static_cast<double>(line.ended) : now;
    const auto out = along(*line.sounds, (at - static_cast<double>(line.begun)) / rate,
                           std::max(1, line.a_second));
    if (!broken)
        return out;
    const double left = 1 - (now - static_cast<double>(line.ended)) * 12 / rate;
    return left > 0 ? between({}, out, left) : mouth_shape{};
}

} // namespace starspeed::games::animation
