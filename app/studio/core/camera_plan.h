#pragma once
// The path of one of the program's camera movements as plain points, for the window to draw and to
// take hold of: the same sums as `starspeed.movements` makes of its values, seen from the target.

#include <array>
#include <nlohmann/json.hpp>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace starspeed::studio {

/// A place: right, ahead, up.
using plan_point = std::array<double, 3>;

struct camera_plan {
    std::vector<plan_point> path; ///< where the camera goes (one point: it stands)
    std::vector<plan_point> aims; ///< the points it looks at (empty: at the target's middle)
    /// The points that can be taken, by the names `move_camera_point` knows.
    std::vector<std::pair<std::string, plan_point>> handles;
};

/// The values of `params` over the movement's defaults.
nlohmann::ordered_json camera_values(const nlohmann::ordered_json& movement,
                                     const nlohmann::ordered_json& params);

/// The path of the movement named, from all its values; `middle` is the target's place where the
/// points are the world's, and nothing where they ride with it. None for a movement of a pack's.
std::optional<camera_plan> plan_camera(std::string_view name, const nlohmann::ordered_json& values,
                                       const plan_point& middle);

/// The values to set (`params` keys) so that the handle `handle` comes to `to`. `side`: taken in
/// the view from the side, which changes `ahead` and `up` only; else `right` and `ahead`.
nlohmann::ordered_json move_camera_point(std::string_view name,
                                         const nlohmann::ordered_json& values,
                                         const plan_point& middle, const std::string& handle,
                                         const plan_point& to, bool side);

} // namespace starspeed::studio
