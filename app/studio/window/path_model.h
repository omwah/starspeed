#pragma once
// A path with handles, of the camera's movement or of a ship's, as the inspector and the preview
// draw it and take hold of it.

#include "studio/core/camera_plan.h"
#include "studio/window/stage.h"

#include <functional>
#include <nlohmann/json.hpp>
#include <optional>
#include <string>
#include <utility>

namespace starspeed::studio {

/// A command and its arguments, to be run by `app::edit`.
using path_edit = std::pair<std::string, nlohmann::ordered_json>;

struct path_model {
    stage_frame frame;   ///< what the plan's points are measured from
    plan_point middle{}; ///< the target's place, or where the ship sets out from
    bool ship = false;
    /// The path and its handles with what a handle held has changed (an empty object: as it is).
    std::function<camera_plan(const nlohmann::ordered_json& changed)> planned;
    /// What is changed with the handle taken to `to` (`side`: up and ahead, not right and ahead).
    std::function<nlohmann::ordered_json(const std::string& handle, const plan_point& to,
                                         bool side)>
        moved;
    /// The change that the handle let go makes (none: nothing is other than it was).
    std::function<std::optional<path_edit>(const nlohmann::ordered_json& changed)> done;
};

} // namespace starspeed::studio
