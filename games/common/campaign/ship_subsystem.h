#pragma once
// The campaign's ship subsystem. The player's ship, its engine room and the viewer of ships.
#include "games/common/campaign/subsystem.h"
#include "games/common/campaign/subsystem_services.h"
#include "games/common/combat/ship_systems.h"
#include "games/common/screens/engine_room.h"
#include "games/common/screens/screens.h"
#include "games/common/trade/trade.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace starspeed::games::common {

/// The player's ship, its engine room and the viewer of ships.
class ship_subsystem final : public campaign_subsystem, public ship_access {
public:
    static constexpr std::string_view subsystem_name = subsystem_names::ship;
    std::string_view name() const override { return subsystem_name; }

    // The service the others use (see `ship_access`).
    combat::ship_systems& player_ship() override { return player_ship_; }
    combat::ship_systems& escape_ship() override { return new_ship_; }

    // What it keeps.
    /// What the ship viewer needs; empty if the models or palette are missing.
    std::optional<screens::ship_view_screen::assets> ship_assets;
    std::optional<screens::engine_room::assets> engine_ui; ///< the engine room, if there is one
    std::shared_ptr<const screens::engine_room> engine_room;
    /// Where each of the 18 components is among the ship's three rows of eleven spares.
    std::array<std::size_t, trade::component_count> spare_cell{};
    std::array<std::string, 6> system_names;
    std::array<std::uint8_t, 29> gauge_bars{};
    std::string pod_home_text; ///< what the pod key says when there is no home base to go to
    /// The ship viewer's list: each species' ships with the distance each comes to, and the eye's
    /// slant.
    std::vector<std::vector<screens::ship_view_screen::shot>> viewer_species;
    std::uint16_t viewer_pitch = 0;

private:
    combat::ship_systems player_ship_; ///< the ship as the last fight left it
    combat::ship_systems new_ship_;    ///< a new Trailblazer, as the escape pod brings
};

} // namespace starspeed::games::common
