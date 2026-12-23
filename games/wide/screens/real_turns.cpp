#include "games/wide/screens/real_turns.h"

#include "games/wide/combat/wide_math.h"

#include <cstddef>

namespace starspeed::games::screens {

namespace {
/// A 16-bit angle as the wide world's 32-bit one.
combat::wide::angle wide_angle(std::uint16_t a) {
    return static_cast<combat::wide::angle>(a) << 16;
}
} // namespace

/// The attitude's entries in real numbers, laid out as `camera_of` lays them.
space3d::real_mat3 real_camera_of(const combat::wide::mat& m) {
    const auto f = [&m](int row, int column) {
        return m[static_cast<std::size_t>(3 * row + column)] /
               static_cast<double>(combat::wide::one);
    };
    return {{{f(0, 0), f(0, 2), -f(0, 1)},
             {f(2, 0), f(2, 2), -f(2, 1)},
             {-f(1, 0), -f(1, 2), f(1, 1)}}};
}

space3d::real_mat3 real_orientation_of(const combat::wide::mat& m) {
    return space3d::transpose(real_camera_of(m));
}

// (The camera of the angles (heading, pitch, roll) is `rotation_zyx(heading, -pitch, roll)`, and
// a thing so turned is drawn by `object_orientation(-heading, pitch, roll)`: see `camera_of`.)
space3d::real_mat3 real_rotation_zyx(std::uint16_t a, std::uint16_t b, std::uint16_t c) {
    return real_camera_of(combat::wide::from_angles(
        wide_angle(a), wide_angle(static_cast<std::uint16_t>(0 - b)), wide_angle(c)));
}

space3d::real_mat3 real_object_orientation(std::uint16_t turn, std::uint16_t pitch,
                                           std::uint16_t roll) {
    return real_orientation_of(combat::wide::from_angles(
        wide_angle(static_cast<std::uint16_t>(0 - turn)), wide_angle(pitch), wide_angle(roll)));
}

space3d::real_mat3 real_view_camera(const combat::wide_fight& fight, int eye) {
    return real_camera_of(fight.view_camera_facing(eye));
}

} // namespace starspeed::games::screens
