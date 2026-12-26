#pragma once
// The handles of a ship movement's path: where a handle let go in the world puts a place, in the
// form the place already has, so that a place found from a body or a dock stays found from it.

#include "studio/core/camera_plan.h"

#include <nlohmann/json.hpp>

namespace starspeed::studio {

/// The axes a place's numbers are measured in: its zero, and where one unit of right, of ahead
/// and of up goes. The world's axes unless said.
struct place_axes {
    plan_point origin{}, right{1, 0, 0}, ahead{0, 1, 0}, up{0, 0, 1};
};

/// The place `place` moved so that it comes to `to` in the world. `axes`: those of the body or the
/// docking place it is found from (for `toward`, `ahead` is the way to the body). A docking
/// place's offset of less than `snap` units is taken away, which puts it at the dock again.
nlohmann::ordered_json moved_place(const nlohmann::ordered_json& place, const plan_point& to,
                                   const place_axes& axes, double snap);

} // namespace starspeed::studio
