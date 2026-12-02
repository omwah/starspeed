#pragma once
// The campaign's travel subsystem. Journeys in legs: fuel, time added and meetings rolled.
#include "games/common/campaign/subsystem.h"
#include "games/common/campaign/subsystem_services.h"
#include "games/common/ui/ui.h"

#include <array>
#include <cstdint>
#include <entt/entt.hpp>
#include <memory>
#include <string>
#include <vector>

namespace starspeed::games::common {

/// Journeys in legs: fuel, time added and meetings rolled.
class travel_subsystem final : public campaign_subsystem, public travel_access {
public:
    static constexpr std::string_view subsystem_name = subsystem_names::travel;
    std::string_view name() const override { return subsystem_name; }

    // The service the others use (see `travel_access`).
    std::array<std::int16_t, 3>& space_position() override { return space_position_; }
    bool& ship_adrift() override { return ship_adrift_; }
    journey_state& journey() override { return journey_; }
    int& drive_frames() override { return drive_frames_; }
    std::shared_ptr<std::unique_ptr<ui::screen>>& drive_next() override { return drive_next_; }

    // What it keeps.
    entt::entity journey_from =
        entt::null; ///< the system the last journey set out from (boxed on the chart)
    std::vector<std::string> travel_text; ///< the words of a journey
    int forced_meeting =
        0; ///< a species that is about to find the ship (see `encounter_world::forced`)

private:
    journey_state journey_;
    std::array<std::int16_t, 3> space_position_{}; ///< where the ship is between systems
    bool ship_adrift_ =
        false;             ///< the ship is a little way off its system (as a new game starts it)
    int drive_frames_ = 0; ///< asked of the next cockpit made (see `drive_view`)
    std::shared_ptr<std::unique_ptr<ui::screen>> drive_next_;
};

} // namespace starspeed::games::common
