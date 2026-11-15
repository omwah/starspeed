#include "games/common/space3d/matrix.h"

namespace starspeed::games::space3d {

namespace {
// 32-bit products wrap as they do on the original's hardware.
std::uint32_t product(std::int16_t a, std::int16_t b) {
    return static_cast<std::uint32_t>(std::int32_t{a} * std::int32_t{b});
}
std::int16_t doubled_high_word(std::uint32_t sum) {
    return static_cast<std::int16_t>(static_cast<std::uint16_t>(sum << 1 >> 16));
}
} // namespace

vec3 transform(const vec3& v, const mat3& m) {
    vec3 out{};
    for (std::size_t c = 0; c < 3; ++c) {
        std::uint32_t sum = 0;
        for (std::size_t r = 0; r < 3; ++r)
            sum += product(v[r], m[r][c]);
        out[c] = doubled_high_word(sum);
    }
    return out;
}

vec3 transform_hyperspeed(const vec3& v, const mat3& m) {
    vec3 out{};
    for (std::size_t c = 0; c < 3; ++c) {
        std::uint16_t sum = 0;
        for (std::size_t r = 0; r < 3; ++r)
            sum = static_cast<std::uint16_t>(
                sum + static_cast<std::uint16_t>((std::int32_t{v[r]} * std::int32_t{m[r][c]}) >> 16));
        out[c] = static_cast<std::int16_t>(static_cast<std::uint16_t>(sum << 1));
    }
    return out;
}

mat3 multiply(const mat3& a, const mat3& b) {
    mat3 out{};
    for (std::size_t r = 0; r < 3; ++r) {
        for (std::size_t c = 0; c < 3; ++c) {
            const std::uint32_t sum =
                product(a[r][0], b[0][c]) + product(a[r][1], b[1][c]) + product(a[r][2], b[2][c]);
            out[r][c] = doubled_high_word(sum);
        }
    }
    return out;
}

std::array<std::int32_t, 3> products(const vec3& v, const mat3& m) {
    std::array<std::int32_t, 3> out{};
    for (std::size_t c = 0; c < 3; ++c) {
        std::uint32_t sum = 0;
        for (std::size_t r = 0; r < 3; ++r)
            sum += product(v[r], m[r][c]);
        out[c] = static_cast<std::int32_t>(sum);
    }
    return out;
}

mat3 transpose(const mat3& m) {
    mat3 out{};
    for (std::size_t r = 0; r < 3; ++r)
        for (std::size_t c = 0; c < 3; ++c)
            out[c][r] = m[r][c];
    return out;
}

} // namespace starspeed::games::space3d
