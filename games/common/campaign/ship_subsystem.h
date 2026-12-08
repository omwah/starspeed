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
    combat::ship_holder& player_model() override { return player_ship_; }
    combat::ship_holder& escape_model() override { return new_ship_; }

    // What it keeps.
    /// What the ship viewer needs; empty if the models or palette are missing.
    std::optional<screens::ship_view_screen::assets> ship_assets;
    std::optional<screens::engine_room::assets> engine_ui; ///< the engine room, if there is one
    std::shared_ptr<const screens::engine_room> engine_room;
    /// Where each of the 18 components is among the ship's three rows of eleven spares.
    std::array<std::size_t, trade::component_count> spare_cell{};
    std::array<std::string, 6> system_names;
    std::array<std::uint8_t, 29> gauge_bars{};
    /// What answers a game's own ship's questions of arithmetic: the game's `ship_rules` service,
    /// asked each time (null while the ship is the original games').
    std::unique_ptr<combat::ship_rules> declared_rules;
    /// The ship of the practice engine room, with its stock (empty until it is first asked for).
    /// It is no part of a game: never saved, and kept through a new game and a load.
    std::optional<combat::ship_holder> practice_ship;
    std::string pod_home_text; ///< what the pod key says when there is no home base to go to
    /// The ship viewer's list: each species' ships with the distance each comes to, and the eye's
    /// slant.
    std::vector<std::vector<screens::ship_view_screen::shot>> viewer_species;
    std::uint16_t viewer_pitch = 0;
    core::layout_space viewer_space{};
    bool viewer_loop = false;
    bool viewer_hand = false;

private:
    combat::ship_holder player_ship_; ///< the ship as the last fight left it
    combat::ship_holder new_ship_;    ///< a new ship, as the escape pod brings
};

} // namespace starspeed::games::common
