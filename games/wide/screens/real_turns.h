#pragma once
/// The wide world's attitudes as the painters of meshes take them: the rotations the view's Q15
/// matrices are rounded from (`combat::camera_of`, `combat::orientation_of`), in real numbers. For
/// drawing only: the fight and what it is seen as (`seen_wide`) stay in whole numbers.

#include "games/common/space3d/real_matrix.h"
#include "games/wide/combat/wide_fight.h"

#include <cstdint>

namespace starspeed::games::screens {

/// `combat::camera_of(m)` and `combat::orientation_of(m)` unrounded: where those hold 32768 times
/// an entry rounded to 16 bits, these hold the entry of the Q30 attitude.
space3d::real_mat3 real_camera_of(const combat::wide::mat& m);
space3d::real_mat3 real_orientation_of(const combat::wide::mat& m);

/// `space3d::rotation_zyx` and `space3d::object_orientation` of the same 16-bit angles, unrounded
/// (made as the wide world makes an attitude from its angles, in 32 bits).
space3d::real_mat3 real_rotation_zyx(std::uint16_t a, std::uint16_t b, std::uint16_t c);
space3d::real_mat3 real_object_orientation(std::uint16_t turn, std::uint16_t pitch,
                                           std::uint16_t roll);

/// `fight.view_camera(eye)` unrounded.
space3d::real_mat3 real_view_camera(const combat::wide_fight& fight, int eye);

} // namespace starspeed::games::screens
