#pragma once
// What one subsystem of the campaign asks of another. A subsystem does not reach into another's
// state: the owner implements the interface here, and the campaign hands it to whoever asks. When
// a game has no such subsystem the interface will give a declared answer (no ship: "nothing to
// take"); until a game may leave one out, every one of them is present and answers as its owner
// does.
#include "games/common/campaign/travel.h"
#include "games/common/combat/ship_model.h"
#include "games/common/combat/ship_systems.h"
#include "games/common/screens/screens.h"
#include "games/common/trade/trade.h"
#include "games/common/ui/ui.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <entt/entt.hpp>
#include <map>
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>

namespace starspeed::games::common {

/// What the ship subsystem gives the others: the player's ship, as the last fight left it, and the
/// new one an escape pod brings.
class ship_access {
public:
    virtual ~ship_access() = default;
    /// The ship the player flies, whatever its shape.
    virtual combat::ship_holder& player_model() = 0;
    /// A new ship, as the escape pod brings it.
    virtual combat::ship_holder& escape_model() = 0;
    /// The same ships as the original games' (the engine room, the saved game and the status page
    /// read their bytes). Throws `std::logic_error` for a game whose ship is of its own shape.
    combat::ship_systems& player_ship() { return original_of(player_model()); }
    combat::ship_systems& escape_ship() { return original_of(escape_model()); }

private:
    static combat::ship_systems& original_of(combat::ship_holder& ship) {
        if (auto* const original = ship.systems())
            return *original;
        throw std::logic_error("the game's ship is not the original games' ship");
    }
};

/// What the trade subsystem gives the others: each species' prices and the goods a new ship
/// carries.
class trade_access {
public:
    virtual ~trade_access() = default;
    /// One row for each species (the species' number less two).
    virtual std::vector<trade::price_row>& prices() = 0;
    /// What a new game's ship carries.
    virtual trade::holdings& starting_goods() = 0;
    /// The special offers and reshuffles the talks name, by table.
    virtual std::map<std::string, std::vector<std::uint8_t>>& special_tables() = 0;
    /// Whether a talk that reshuffles prices only once has done so.
    virtual bool& prices_reshuffled() = 0;
};

/// A journey in legs: where it is going, how far along, and which legs are left.
struct journey_state {
    bool active = false;
    entt::entity to = entt::null;
    std::vector<int> legs;
    std::size_t next = 0;
    journey_position at;
    std::array<std::int16_t, 3> start{}; ///< where it set out from
};

/// What the travel subsystem gives the others: where the ship is between systems, the journey it
/// is on, and the rush of the drive the next cockpit begins with.
class travel_access {
public:
    virtual ~travel_access() = default;
    /// Where the ship is between systems.
    virtual std::array<std::int16_t, 3>& space_position() = 0;
    /// Whether the ship is a little way off its system (as a new game starts it).
    virtual bool& ship_adrift() = 0;
    /// The journey now under way.
    virtual journey_state& journey() = 0;
    /// How many frames the next cockpit made is to show the spindrive's rush for.
    virtual int& drive_frames() = 0;
    /// What follows the rush.
    virtual std::shared_ptr<std::unique_ptr<ui::screen>>& drive_next() = 0;
};

/// What the fights subsystem gives the others: the cockpit there is, while there is one.
class cockpit_access {
public:
    virtual ~cockpit_access() = default;
    /// The cockpit whose instruments the pages over it draw (expired when there is none). For that
    /// alone: in the original games it is expired in the cockpit at the end of a journey too, over
    /// which their pages are drawn as if it were not there. Whatever asks about the ship, a fight
    /// or a save asks `campaign::cockpit_in_hand`, which knows that cockpit as well.
    virtual std::weak_ptr<screens::combat_screen* const>& cockpit_pages_show() = 0;
    /// The cockpit the drive has led to, in a game whose pages are drawn as if it were not there
    /// (the original games: `cockpit_pages_show` leaves it out). It has the ship in hand all the
    /// same.
    virtual std::weak_ptr<screens::combat_screen* const>& cockpit_come_to() = 0;
};

} // namespace starspeed::games::common
