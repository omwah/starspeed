#include "games/common/flight/projection.h"

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace starspeed::games::flight {

namespace {
// The projection's divide: a quotient that does not fit in 16 bits is taken again from the
// dividend shifted right 8 and shifted back left (the original's overflow handler does this).
std::int32_t divide(std::int32_t dividend, std::int16_t divisor) {
    if (divisor == 0)
        return 0;
    const std::int32_t q = dividend / divisor;
    if (q >= -32768 && q <= 32767)
        return q;
    return static_cast<std::int16_t>((dividend >> 8) / divisor) * 256;
}
} // namespace

screen_point project_point(const matrix& camera, std::int16_t dx, std::int16_t dy, std::int16_t dz,
                           int centre_x, int centre_y, int focal, bool square_pixels) {
    // Each column of the matrix takes the point as (dx, dz, dy); the products are doubled (the
    // Q15 multiply) and summed in 32 bits.
    const std::int16_t v[3] = {dx, dz, dy};
    std::int32_t p[3];
    for (int c = 0; c < 3; ++c) {
        std::uint32_t sum = 0;
        for (int r = 0; r < 3; ++r)
            sum += static_cast<std::uint32_t>(std::int32_t{v[r]} *
                                              camera[static_cast<std::size_t>(3 * r + c)])
                   << 1;
        p[c] = static_cast<std::int32_t>(sum);
    }
    const std::int32_t x = p[0], y = p[1], depth = p[2];
    if (depth < 0x10000)
        return {-1000, -1000, false};
    // The depth is doubled: the game's screen mode has pixels taller than wide.
    const auto d = static_cast<std::int16_t>(static_cast<std::int16_t>(depth >> 16) << 1);
    if (d <= 0) // so far that doubling it overflowed
        return {-32768, -32768, false};
    screen_point out;
    out.in_front = true;
    // (A longer focal length scales what is projected; the original's own 256 leaves it as it was,
    // wrapped to 16 bits where the quotient is too big, as the original's is. Any other focal
    // length, which the field of view setting gives, holds the place to the screen's numbers, as
    // the wide projection does, where the wrap would put a star far off the axis on the other
    // side.)
    const auto place = [focal](std::int32_t quotient, int centre) {
        if (focal == 256)
            return static_cast<std::int16_t>(quotient + centre);
        const std::int64_t whole = std::int64_t{quotient} * focal / 256 + centre;
        return static_cast<std::int16_t>(std::clamp<std::int64_t>(whole, -32767, 32767));
    };
    out.x = place(divide(x >> 8, d), centre_x);
    const std::int32_t y24 = y >> 8;
    out.y = place(divide(square_pixels ? -y24 : (y24 >> 2) - y24, d), centre_y);
    return out;
}

screen_point project_point_wide(const matrix& camera, std::int32_t dx, std::int32_t dy,
                                std::int32_t dz, int centre_x, int centre_y, int focal,
                                bool square_pixels) {
    // The same sums as `project_point`'s (the camera's columns take the point as (dx, dz, dy)),
    // but each product is kept whole: Q15 camera times offset, doubled, as a 64-bit number.
    const std::int64_t v[3] = {dx, dz, dy};
    std::int64_t p[3];
    for (int c = 0; c < 3; ++c) {
        std::int64_t sum = 0;
        for (int r = 0; r < 3; ++r)
            sum += v[r] * camera[static_cast<std::size_t>(3 * r + c)] * 2;
        p[c] = sum;
    }
    if (p[2] < 0x10000)
        return {-1000, -1000, false};
    // The depth in whole units, doubled for the pixels taller than wide.
    const std::int64_t d = (p[2] >> 16) << 1;
    const auto fit = [](std::int64_t v) {
        return static_cast<std::int16_t>(std::clamp<std::int64_t>(v, -32767, 32767));
    };
    const std::int64_t x = (p[0] >> 8) * focal / 256;
    const std::int64_t y24 = p[1] >> 8;
    const std::int64_t y = (square_pixels ? -y24 : (y24 >> 2) - y24) * focal / 256;
    screen_point out;
    out.in_front = true;
    out.x = fit(x / d + centre_x);
    out.y = fit(y / d + centre_y);
    return out;
}

fine_point project_point_fine(const matrix& camera, std::int64_t dx, std::int64_t dy,
                              std::int64_t dz, int focal, bool square_pixels) {
    // (The sums of `project_point_wide`, taken in doubles: a point told in 256ths of a unit needs
    // more than 64 bits for them. The place is right, depth and divide (x >> 8) * focal / 256 /
    // ((depth >> 16) << 1) without the shifts: x * focal / 2 / depth units.)
    const double v[3] = {static_cast<double>(dx), static_cast<double>(dz), static_cast<double>(dy)};
    double p[3];
    for (int c = 0; c < 3; ++c) {
        double sum = 0;
        for (int r = 0; r < 3; ++r)
            sum += v[r] * static_cast<double>(camera[static_cast<std::size_t>(3 * r + c)]) * 2.0;
        p[c] = sum;
    }
    if (!(p[2] > 0))
        return {};
    // (In 256ths: x * 128 * focal / depth; up the screen is down, by three quarters where the
    // pixels are taller than wide.)
    const double scale = 128.0 * static_cast<double>(focal) / p[2];
    const auto held = [](double n) {
        return static_cast<std::int32_t>(std::llround(std::clamp(n, -1073741824.0, 1073741824.0)));
    };
    fine_point out;
    out.in_front = true;
    out.x = held(p[0] * scale);
    out.y = held(-p[1] * scale * (square_pixels ? 1.0 : 0.75));
    return out;
}

camera_point camera_vector(const matrix& camera, std::int32_t dx, std::int32_t dy,
                           std::int32_t dz) {
    // (The camera's columns take the point as (dx, dz, dy), as `project_point_wide` has it.)
    const std::int64_t v[3] = {dx, dz, dy};
    std::int64_t p[3];
    for (int c = 0; c < 3; ++c) {
        std::int64_t sum = 0;
        for (int r = 0; r < 3; ++r)
            sum += v[r] * camera[static_cast<std::size_t>(3 * r + c)] * 2;
        p[c] = sum;
    }
    return {p[0], p[1], p[2]};
}

} // namespace starspeed::games::flight
