#include "games/common/space3d/view.h"

namespace starspeed::games::space3d {

namespace {

using i16 = std::int16_t;
using u16 = std::uint16_t;
using i32 = std::int32_t;
using u32 = std::uint32_t;

// Q15 product, rounded as the original rounds it: the high word of the doubled 32-bit product.
i16 q15(i16 a, i16 b) {
    return static_cast<i16>(static_cast<u16>(static_cast<u32>(i32{a} * b) << 1 >> 16));
}

} // namespace

mat3 rotation_zyx(const trig& t, u16 a, u16 b, u16 c) {
    const i16 s1 = t.sin(a), c1 = t.cos(a);
    const i16 s3 = t.sin(c), c3 = t.cos(c);
    const i16 s2 = t.sin(b), c2 = t.cos(b);
    mat3 m{};
    m[0][0] = static_cast<i16>(q15(c3, c1) - q15(q15(s3, s2), s1));
    m[0][1] = static_cast<i16>(q15(q15(c3, s2), s1) + q15(s3, c1));
    m[0][2] = static_cast<i16>(-q15(c2, s1));
    m[1][0] = static_cast<i16>(-q15(s3, c2));
    m[1][1] = q15(c3, c2);
    m[1][2] = s2;
    m[2][0] = static_cast<i16>(q15(q15(s3, s2), c1) + q15(c3, s1));
    m[2][1] = static_cast<i16>(q15(s3, s1) - q15(q15(c3, s2), c1));
    m[2][2] = q15(c2, c1);
    return m;
}

mat3 object_orientation(const trig& t, u16 turn, u16 pitch, u16 roll) {
    return transpose(
        rotation_zyx(t, static_cast<u16>(0 - turn), static_cast<u16>(0 - pitch), roll));
}

mat3 rotation_xyz(const trig& t, u16 a, u16 b, u16 c) {
    const i16 s1 = t.sin(c), c1 = t.cos(c);
    const i16 s3 = t.sin(a), c3 = t.cos(a);
    const i16 s2 = t.sin(b), c2 = t.cos(b);
    mat3 m{};
    m[0][0] = static_cast<i16>(q15(q15(s1, s2), s3) + q15(c1, c3));
    m[0][1] = q15(c2, s3);
    m[0][2] = static_cast<i16>(q15(q15(c1, s2), s3) - q15(s1, c3));
    m[1][0] = static_cast<i16>(q15(q15(s1, s2), c3) - q15(c1, s3));
    m[1][1] = q15(c2, c3);
    m[1][2] = static_cast<i16>(q15(q15(c1, s2), c3) + q15(s1, s3));
    m[2][0] = q15(s1, c2);
    m[2][1] = static_cast<i16>(-s2);
    m[2][2] = q15(c1, c2);
    return m;
}

} // namespace starspeed::games::space3d
