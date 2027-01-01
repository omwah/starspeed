#pragma once
// What the wide side gives a campaign: the packs' 3D scenes and rooms (`scenes_and_rooms`), made by
// the campaign's own code of them (campaign_scene3d.cpp, campaign_room.cpp).

#include "content/content.h"
#include "core/error.h"
#include "games/common/campaign/game_internal.h"
#include "games/common/campaign/scenes_and_rooms.h"

#include <cstdint>
#include <map>
#include <memory>
#include <nlohmann/json.hpp>
#include <optional>
#include <string>
#include <string_view>

namespace starspeed::games::scene3d {
struct system_record;
}

namespace starspeed::games::screens {
struct system_look;
}

namespace starspeed::games::room {
struct window_record;
}

namespace starspeed::games::common {

/// The packs' 3D scenes and rooms as the campaign makes them. It is the campaign's friend: its own
/// code of them (campaign_scene3d.cpp, campaign_room.cpp) reads and keeps the campaign's state, so
/// that the campaign's class declares nothing of the wide side.
class wide_campaign_scenes final : public scenes_and_rooms {
public:
    std::unique_ptr<ui::screen> scene(campaign& game, std::shared_ptr<scene3d::scene_script> script,
                                      std::string& why) const override;
    bool has_scene_model(const campaign& game, std::string_view model) const override;
    std::unique_ptr<ui::screen> room(campaign& game, std::string_view name,
                                     const std::string& arguments, std::string& why,
                                     const room_entering& how) const override;
    core::result<saved_room> read_saved_room(const nlohmann::json& in) const override;
    void room_state(campaign& game, const std::string& arg,
                    std::map<std::string, std::int64_t>* vars) const override;
    std::shared_ptr<void> lend_room(campaign& game) const override;

    /// A 3D scene's screen (campaign_scene3d.cpp).
    static std::unique_ptr<ui::screen>
    scene3d_screen_of(campaign& game, std::shared_ptr<scene3d::scene_script> script,
                      std::string& why);
    /// Whether a model is the game's (campaign_scene3d.cpp).
    static bool scene_model_found(const campaign& game, std::string_view model);
    /// The star system a 3D scene's set names (`at`: a name, a cluster and a place in it, `here`,
    /// `bound`, or `trigger`, the system `trigger` gives, the scene's `args.system`) as a flight
    /// there shows it with the set's `turned` (an error with words where there is no such system)
    /// (campaign_scene3d.cpp).
    static core::result<screens::system_look> system_for_scene(campaign& game,
                                                               const scene3d::system_record& system,
                                                               std::optional<std::int64_t> trigger);
    /// A room's screen (campaign_room.cpp).
    static std::unique_ptr<ui::screen> room_screen_of(campaign& game, std::string_view name,
                                                      const std::string& arguments,
                                                      std::string& why, const room_entering& how);
    /// What is seen out of a room's window (campaign_room.cpp), of that many pixels: from the
    /// flight that waits under the room as it stands, or else with nobody about; none where the
    /// body the window is on is not at the system.
    static std::optional<content::image>
    outside_of(campaign& game, const room::window_record& window, int width, int height);
};

/// The maker of the packs' 3D scenes and rooms.
std::unique_ptr<scenes_and_rooms> make_wide_scenes_and_rooms();

/// Reads a saved game's room, which may be damaged or hostile: everything is checked and the
/// technical ceilings held; why not, naming the place.
core::result<saved_room> read_saved_room(const nlohmann::json& in);

} // namespace starspeed::games::common
