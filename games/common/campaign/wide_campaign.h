#pragma once
// What the wide side gives a campaign: the packs' 3D scenes and rooms (`scenes_and_rooms`), made by
// the campaign's own code of them (campaign_scene3d.cpp, campaign_room.cpp).

#include "core/error.h"
#include "games/common/campaign/game_internal.h"
#include "games/common/campaign/scenes_and_rooms.h"

#include <memory>
#include <nlohmann/json.hpp>

namespace starspeed::games::common {

/// The maker of the packs' 3D scenes and rooms.
std::unique_ptr<scenes_and_rooms> make_wide_scenes_and_rooms();

/// Reads a saved game's room, which may be damaged or hostile: everything is checked and the
/// technical ceilings held; why not, naming the place.
core::result<saved_room> read_saved_room(const nlohmann::json& in);

} // namespace starspeed::games::common
