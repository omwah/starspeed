#include "games/wide/present/mouth_pose.h"

#include "games/wide/combat/wide_math.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>

namespace starspeed::games::present {

void lay_mouth(model_pose& pose, const supply::model_mouth& mouth,
               const animation::mouth_shape& shape) {
    if (shape.shut())
        return;
    const double level = mouth.level / 100.0;
    const auto add = [&](const std::string& name, double much) {
        if (!name.empty() && much > 0)
            pose.shapes.push_back({name, much * level});
    };
    // (What a model with no shape for a sound opens its mouth by for it.)
    const double opened = std::max({shape.open, mouth.wide.empty() ? shape.wide * .6 : 0,
                                    mouth.round.empty() ? shape.round * .7 : 0});
    add(mouth.open, opened);
    add(mouth.wide, shape.wide);
    add(mouth.round, shape.round);
    if (mouth.jaw.empty())
        return;
    // (The jaw falls for every sound: least for "ee".)
    const double fallen = std::max({shape.open, shape.wide * .6, shape.round * .7}) * level;
    if (!(fallen > 0))
        return;
    // (An angle is 2^32 to the turn.)
    const auto angle = [&](std::size_t k) {
        return static_cast<combat::wide::angle>(static_cast<std::uint32_t>(
            std::llround(std::remainder(mouth.turn[k] * fallen, 360.0) / 360.0 * 0x1p32)));
    };
    const auto facing = combat::wide::from_angles(angle(0), angle(1), angle(2));
    constexpr std::int32_t one = 1 << 24;
    const std::array<combat::wide::vec64, 3> axes{{{one, 0, 0}, {0, one, 0}, {0, 0, one}}};
    std::array<std::array<double, 3>, 3> turn{};
    for (std::size_t axis = 0; axis < 3; ++axis) {
        const auto to = combat::wide::rotate(facing, axes[axis]);
        turn[0][axis] = static_cast<double>(to.x) / one;
        turn[1][axis] = static_cast<double>(to.y) / one;
        turn[2][axis] = static_cast<double>(to.z) / one;
    }
    const auto at = std::ranges::find(pose.parts, mouth.jaw, &model_pose::part_pose::part);
    if (at == pose.parts.end()) {
        model_pose::part_pose made;
        made.part = mouth.jaw;
        made.turn = turn;
        pose.parts.push_back(std::move(made));
        return;
    }
    const auto before = at->turn;
    for (std::size_t row = 0; row < 3; ++row)
        for (std::size_t column = 0; column < 3; ++column) {
            at->turn[row][column] = 0;
            for (std::size_t k = 0; k < 3; ++k)
                at->turn[row][column] += before[row][k] * turn[k][column];
        }
}

} // namespace starspeed::games::present
