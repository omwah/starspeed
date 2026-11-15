#pragma once

#include <array>
#include <cstdint>

namespace starspeed::games::space3d {

/// A 3-component vector of 16-bit integers.
using vec3 = std::array<std::int16_t, 3>;
/// A 3x3 rotation matrix in Q15 (32767 is 1.0), row by row.
using mat3 = std::array<vec3, 3>;

/// `v * m` in Q15, with the full 32-bit products summed before the result is taken, as the
/// original's Lightspeed build does (Hyperspeed's build rounds differently).
vec3 transform(const vec3& v, const mat3& m);

/// `v * m` as Hyperspeed's build does it: each product's high word alone is kept and those are
/// summed before the doubling, so the carries from the low words are lost (the results differ from
/// `transform`'s by up to 2).
vec3 transform_hyperspeed(const vec3& v, const mat3& m);

/// `a * b` in Q15; each result element is the high word of the doubled 32-bit sum of products.
mat3 multiply(const mat3& a, const mat3& b);

mat3 transpose(const mat3& m);

/// The full 32-bit products of `v * m` (no rounding to Q15): out[c] = sum over r of v[r] * m[r][c].
std::array<std::int32_t, 3> products(const vec3& v, const mat3& m);

} // namespace starspeed::games::space3d
