#pragma once
// The packs' 3D scenes and rooms, which the campaign makes through what the top level gives the
// game's rules (`common::side_makers`): the wide side makes them (`make_wide_scenes_and_rooms`,
// wide_campaign.h), with the campaign's own parts (campaign_scene3d.cpp and campaign_room.cpp, in
// the wide side's library of the campaign).

#include "core/error.h"
#include "games/common/ui/screen.h"

#include <cstdint>
#include <map>
#include <memory>
#include <nlohmann/json_fwd.hpp>
#include <optional>
#include <string>
#include <string_view>

namespace starspeed::games::scene3d {
class scene_script;
}

namespace starspeed::games::common {

class campaign;
struct room_entering;
struct saved_room;

class scenes_and_rooms {
public:
    virtual ~scenes_and_rooms() = default;
    /// The screen of the 3D scene `script` plays (see `campaign::make_scene3d`).
    virtual std::unique_ptr<ui::screen> scene(campaign& game,
                                              std::shared_ptr<scene3d::scene_script> script,
                                              std::string& why) const = 0;
    /// Whether the game has the model `<set>:<mesh>` (see `campaign::has_scene_model`).
    virtual bool has_scene_model(const campaign& game, std::string_view model) const = 0;
    /// The screen of the room a script registered as `name` (see `campaign::make_room`).
    virtual std::unique_ptr<ui::screen> room(campaign& game, std::string_view name,
                                             const std::string& arguments, std::string& why,
                                             const room_entering& how) const = 0;
    /// A saved game's room, judged (see `read_saved_room`, wide_campaign.h).
    virtual core::result<saved_room> read_saved_room(const nlohmann::json& in) const = 0;
    /// A talk's action `room_state:<arg>` done on the room shown in `game`, its variables written
    /// to the talk's `vars` (null: none); what is wrong is written to the log.
    virtual void room_state(campaign& game, const std::string& arg,
                            std::map<std::string, std::int64_t>* vars) const = 0;
    /// While what it answers lives, a script's function called for a talk may use the calls of the
    /// room shown in `game` (null: no room is shown, or its script is not running).
    virtual std::shared_ptr<void> lend_room(campaign& game) const = 0;
};

} // namespace starspeed::games::common
