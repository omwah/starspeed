#pragma once

#include <array>
#include <cstdint>

/// The whole-number maths of the wide world: exact square roots, a sine table, an arctangent, and
/// rotation matrices in Q30. Nothing here touches floating point, so every compiler and machine
/// comes out with the same numbers.
///
/// Angles are 32-bit fractions of a turn (2^32 is a full circle). A heading counts from +y (ahead)
/// toward +x (right), as the flat 16-bit world's headings do; a pitch is positive upward (toward
/// +z). Positions are (x right, y ahead, z up). A 16-bit angle `a` of the flat world is `a << 16`
/// here, and a wide angle is a 16-bit one by
/// `(a + 0x8000) >> 16`.
namespace starspeed::games::combat::wide {

/// A fraction of a turn, 2^32 to the turn.
using angle = std::uint32_t;

/// Three whole numbers: a point, a step or a velocity.
struct vec {
    std::int32_t x = 0, y = 0, z = 0;
    friend bool operator==(const vec&, const vec&) = default;
};

/// The same in 64 bits, for the sums and products that do not fit in 32.
struct vec64 {
    std::int64_t x = 0, y = 0, z = 0;
    friend bool operator==(const vec64&, const vec64&) = default;
};

/// A rotation matrix in Q30 (1.0 is `one`), row by row: it turns a vector of the body's own axes
/// into the world's, and its columns are the body's right, ahead and up in the world.
using mat = std::array<std::int32_t, 9>;

/// 1.0 in Q30.
constexpr std::int32_t one = 1 << 30;

/// The matrix that leaves a vector as it is.
constexpr mat identity() {
    return {one, 0, 0, 0, one, 0, 0, 0, one};
}

/// The floor of the square root of `n`: the largest r with r * r <= n. Exact.
std::uint64_t isqrt64(std::uint64_t n);

/// The sine and cosine of `a` in Q30: from a table of a quarter turn (4097 entries) interpolated on
/// the low 18 bits with a correction for the curve between two entries; within 2 of the true value.
std::int32_t sin30(angle a);
std::int32_t cos30(angle a);

/// The angle of the point (x, y) seen from the origin, counted from +y toward +x: 0 along +y, 2^30
/// along +x, 2^31 along -y, 3 * 2^30 along -x. Within 4 units of the true angle (about 6e-9 of a
/// turn), exact along the axes and diagonals. The point (0, 0) gives 0.
angle atan2_turn(std::int64_t y, std::int64_t x);

/// `a * b / 2^30` rounded to the nearest whole number, halves away from zero. Exact for every pair
/// of operands whose result fits in 63 bits (the product itself is worked out in 128 bits); a
/// larger result is cut to +-INT64_MAX.
std::int64_t mul30(std::int64_t a, std::int64_t b);

/// `a * b / c` rounded down, the product worked out in 128 bits. `c` from 1 to 2^63 - 1; a result
/// that does not fit in 64 bits is cut to UINT64_MAX.
std::uint64_t mul_div(std::uint64_t a, std::uint64_t b, std::uint64_t c);

/// `a * b / 2^30` rounded down for `a` up to 2^30 and `b` up to 2^32 (a unit vector's part times a
/// pull): the product is below 2^62, so this is `mul_div(a, b, 2^30)` in plain 64 bits.
inline std::uint64_t mul_shr30(std::uint64_t a, std::uint64_t b) {
    return (a * b) >> 30;
}

/// The length of `v`, rounded down: the square root of the sum of its squares, exact for components
/// within +-2^31 and good to a part in 2^31 beyond (the components are shifted down to fit, and the
/// result back up). A length that does not fit (components of about 2^62 / sqrt(3) and more, when
/// all three are that large) is cut to INT64_MAX.
std::int64_t length(const vec64& v);

/// The unit vector along `v` in Q30, each component rounded. The zero vector stays zero.
vec unit30(const vec64& v);

/// `body` (in the body's own axes) in the world's axes: each component the sum of three products
/// rounded by `mul30`. Meant for a rotation matrix (entries within +-2^30, a little more for
/// rounding) and components within +-2^60: the sums then fit in 64 bits. A larger component gives
/// a result cut by `mul30` or one that wraps; keep a body's coordinates well inside that.
vec64 rotate(const mat& m, const vec64& body);

/// `world` in the body's own axes (the transpose of `rotate`; the same range applies).
vec64 unrotate(const mat& m, const vec64& world);

/// `a` followed by `b` as matrices (the product `a * b`, each product rounded by `mul30`): with `a`
/// a body's attitude and `b` a turn in the body's own axes, the attitude after the turn.
mat multiply(const mat& a, const mat& b);

/// The attitude of a body at `heading` (about the vertical, from +y toward +x), then `pitch` (up
/// from the level), then `roll` (about its own line of flight): the flat world's three angles, kept
/// in 32 bits. A positive roll lowers the body's right side and raises its left (as the flat
/// world's roll angle does in its camera).
mat from_angles(angle heading, angle pitch, angle roll);

/// The three angles of `m`, the inverse of `from_angles` (heading in 0..2^32, pitch in -2^30..2^30
/// as a wrap-around angle). Looking straight up or down roll has no meaning and comes out 0.
void angles_of(const mat& m, angle& heading, angle& pitch, angle& roll);

/// `m` turned by `roll` about its own line of flight, then `pitch` about its own right, then `yaw`
/// about its own up (a positive yaw to the right, a positive pitch up, as the flat world's flight
/// turns them in that order). A turn of 0 is skipped. The result is not made orthonormal: see
/// `orthonormal`.
mat turned(const mat& m, angle yaw, angle pitch, angle roll);

/// `m` made a rotation again after the rounding of many turns: the ahead column is made a unit
/// vector, the right column is made perpendicular to it and a unit vector, and the up column is
/// their cross product. The zero matrix comes out as the zero matrix; one whose ahead column is
/// zero has no direction to keep, and comes out with its right column as a unit vector and the
/// other two zero. A right column along the ahead column is replaced by one of the code's own
/// choosing.
mat orthonormal(const mat& m);

} // namespace starspeed::games::combat::wide
