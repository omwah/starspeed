#pragma once
// The ships of the peoples a pack's game fights, as the pack gives them (`rules/fleet_ships.json`):
// the numbers of each kind of ship and of its weapons, and which ships a fleet has and where they
// start. The program only reads and checks them; the pack's script asks for them
// (`starspeed.fleet_ships`), sets the ships up and flies them.

#include "games/common/combat/built_behaviours.h"

#include <array>
#include <cstdint>
#include <map>
#include <optional>
#include <span>
#include <string>
#include <utility>
#include <variant>
#include <vector>

namespace starspeed::games::combat {

struct fleet_kind;

/// One weapon of a kind of ship.
struct fleet_weapon {
    std::int32_t damage = 0;
    std::int32_t reach = 0;    ///< the gap to its mark under which it is fired
    std::int32_t cooldown = 0; ///< frames from one shot to the next
    std::int32_t speed = 0;    ///< the shot's; 0: the fight's `bolt_speed`
    std::int32_t life = 0;     ///< frames
    std::int32_t model = 0;    ///< of the player's side's list
    friend bool operator==(const fleet_weapon&, const fleet_weapon&) = default;
};

/// How a kind of ship behaves in a fight: one of the behaviours the pack's scripts register
/// (`starspeed.register_behaviour`), and the values the file gives it. The scripts say which
/// values there are and what they may be.
struct fleet_behaviour {
    using value = std::variant<bool, std::int32_t, std::string>;
    std::string name;
    std::int32_t version = 1;
    std::map<std::string, value, std::less<>> values;
    friend bool operator==(const fleet_behaviour&, const fleet_behaviour&) = default;
};

/// One kind of ship.
struct fleet_ship_kind {
    std::int32_t hull = 0;
    std::int32_t radius = 0;
    std::int32_t top_speed = 0;
    std::int32_t accel = 0; ///< 0: it does not fly by thrust
    std::int32_t turn_rate = 0;
    std::int32_t model = 0;     ///< 256: the first of its people's list
    std::int32_t mass = 0;      ///< 0: its hull
    std::int32_t hold_mass = 0; ///< 0: its mass
    std::map<std::string, fleet_weapon, std::less<>> weapons;
    std::optional<fleet_behaviour> behaviour; ///< none: the pack's script says it all itself
    friend bool operator==(const fleet_ship_kind&, const fleet_ship_kind&) = default;
};

/// One ship of a fleet and where it starts, from the player's ship: across, ahead and up.
struct fleet_start {
    std::string kind;
    std::array<std::int32_t, 3> place{};
    std::int32_t heading = 0x8000;
    std::int32_t pitch = 0;
    friend bool operator==(const fleet_start&, const fleet_start&) = default;
};

/// One people's ships and its fleets, the smallest fleet first.
struct fleet_people {
    std::map<std::string, fleet_ship_kind, std::less<>> ships;
    std::vector<std::vector<fleet_start>> fleets;
    /// Whether the script takes speeds, reaches and places at the pace of the fights.
    bool paced = true;
    friend bool operator==(const fleet_people&, const fleet_people&) = default;
};

/// The peoples a game gives ships, by the species' name; empty: the game has no such file.
struct fleet_ships {
    std::map<std::string, fleet_people, std::less<>> peoples;
    /// The behaviours the file makes of phases, which any of the ships may have.
    built_behaviours behaviours;
    friend bool operator==(const fleet_ships&, const fleet_ships&) = default;
};

/// The engines of a kind of ship as a fight has them.
struct flown_engines {
    int top_speed = 0, accel = 0;
    friend bool operator==(const flown_engines&, const flown_engines&) = default;
};

/// The top speed and acceleration of `ship` at the percent of all ships (`ship_speed_percent`) and
/// then at the pace, as a script flies it: a top speed cut at 32767 takes the acceleration down
/// with it, so that the time to reach it stays, and engines that push at all push by 1 or more.
flown_engines engines_at(const fleet_ship_kind& ship, int ship_percent, int pace);

/// What is wrong with the fleets of a people whose script can set up `kinds`, one sentence each: a
/// kind it does not know, or more of one than it takes. Empty: nothing.
std::vector<std::string> fleets_beyond(const fleet_people& people,
                                       std::span<const fleet_kind> kinds);

} // namespace starspeed::games::combat
