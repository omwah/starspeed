#pragma once
// A body of a 3D scene held by a named part of another's model: a tool in a hand. In the scene's
// own world, which its rules and its cameras go by, the body stands at the middle of the one that
// holds it, in whole numbers (`world::follow`). Where the part has it is worked out for a picture
// alone, from the pose the picture shows, and put back after it.

#include "core/error.h"
#include "games/wide/combat/wide_math.h"
#include "games/wide/scene3d/scene3d_set.h"

#include <cstddef>
#include <nlohmann/json_fwd.hpp>
#include <string>
#include <vector>

namespace starspeed::games::scene3d {

class director;

/// Who holds a body, from a table of its keys (`by` and `part` needed, `offset` and `turn`), called
/// `what` in the message.
core::result<hold_order> read_hold(const nlohmann::json& one, const std::string& what);

/// For as long as it lives, the bodies of `scene` that a part of another holds, and those that
/// follow them, are where the parts are at the tick `now`, which may lie between two.
class held_in_place {
public:
    held_in_place(director& scene, double now);
    ~held_in_place();
    held_in_place(const held_in_place&) = delete;
    held_in_place& operator=(const held_in_place&) = delete;

private:
    struct moved {
        std::size_t slot = 0;
        combat::wide::vec at;
        combat::wide::mat facing{};
    };
    director* scene_;
    std::vector<moved> back_;
};

} // namespace starspeed::games::scene3d
