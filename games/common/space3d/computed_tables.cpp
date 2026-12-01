#include "games/common/space3d/computed_tables.h"

#include <algorithm>
#include <cmath>

namespace starspeed::games::space3d {

namespace {

constexpr double pi = 3.14159265358979323846;

// The sine of an angle in radians from 0 to a quarter turn, by its series.
double sine_of(double x) {
    const double square = x * x;
    double term = x, sum = x;
    for (int n = 1; n <= 10; ++n) {
        term = -term * square / ((2.0 * n) * (2.0 * n + 1.0));
        sum += term;
    }
    return sum;
}

// The angle, in radians, whose tangent is `t` (from 0 to 1): the angle halved twice by the
// half-angle formula, then the series, which converges fast for what is left.
double arctangent_of(double t) {
    for (int halvings = 0; halvings < 2; ++halvings)
        t = t / (1.0 + std::sqrt(1.0 + t * t));
    const double square = t * t;
    double power = t, sum = t;
    for (int n = 1; n <= 12; ++n) {
        power = -power * square;
        sum += power / (2.0 * n + 1.0);
    }
    return 4.0 * sum;
}

std::int64_t rounded(double v) {
    return static_cast<std::int64_t>(v < 0 ? v - 0.5 : v + 0.5);
}

void put(core::byte_vector& bytes, std::size_t at, std::int64_t value) {
    bytes[at] = static_cast<std::uint8_t>(value);
    bytes[at + 1] = static_cast<std::uint8_t>(value >> 8);
}

} // namespace

trig_tables computed_trig_tables() {
    trig_tables made;
    made.tables.assign(0x3C00, 0);
    auto& t = made.tables;
    // The quarter wave, a word for each 8th of a step of the angle, in the middle of its step.
    for (std::size_t i = 0; i < 2048; ++i)
        put(t, 2 * i,
            rounded(32767.0 * sine_of((static_cast<double>(i) + 0.5) * 2.0 * pi * 8.0 / 65536.0)));
    // The angle of a ratio of two lengths, as a fraction of a turn.
    for (std::size_t i = 0; i < 4096; ++i)
        put(t, 0x1000 + 2 * i,
            rounded(arctangent_of(static_cast<double>(i) / 4096.0) / (2.0 * pi) * 65536.0));
    // What a length is more than its longer side, for the ratio of the shorter to it.
    for (std::size_t i = 0; i < 256; ++i) {
        const double r = static_cast<double>(i) / 256.0;
        put(t, 0x3000 + 2 * i, rounded((std::sqrt(1.0 + r * r) - 1.0) * 65536.0));
    }
    put(t, 0x3200, rounded((std::sqrt(2.0) - 1.0) * 65536.0));
    // The perspective scale of a distance: the angle whose sine it is, as a fraction of a half turn
    // of 32768.
    for (std::size_t i = 0; i < 1024; ++i) {
        const double x = static_cast<double>(i) * 32.0 / 32768.0;
        const double ratio = x / std::sqrt(1.0 - x * x);
        const double angle =
            ratio < 1.0 ? arctangent_of(ratio) : pi / 2.0 - arctangent_of(1.0 / ratio);
        put(t, 0x3202 + 2 * i, static_cast<std::int64_t>(angle / pi * 32768.0));
    }
    // The base angle of each octant, by what the vector's signs and sizes say, and whether the
    // arctangent is added to it (0) or taken from it (0x80).
    constexpr std::uint16_t bases[8] = {0x0000, 0x4080, 0x0080, 0xC000,
                                        0x8080, 0x4000, 0x8000, 0xC080};
    std::copy(std::begin(bases), std::end(bases), made.octants.begin());
    return made;
}

core::byte_vector computed_sine_table() {
    core::byte_vector table(2 * 257, 0);
    for (std::size_t k = 0; k < 257; ++k) {
        const std::size_t within = k % 256, quarter = within / 64, step = within % 64;
        // The sine over a quarter turn is the same read forward or back, and negated in the second
        // half.
        const double angle =
            static_cast<double>(quarter % 2 == 0 ? step : 64 - step) * 2.0 * pi / 256.0;
        const auto magnitude = rounded(32767.0 * sine_of(angle));
        put(table, 2 * k, (within >= 128) ? -magnitude : magnitude);
    }
    return table;
}

} // namespace starspeed::games::space3d
