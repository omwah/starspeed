#pragma once

#include "content/cluster.h"
#include "games/common/world/text_variables.h"

#include <array>
#include <cstdint>
#include <entt/entt.hpp>
#include <map>
#include <string>
#include <utility>
#include <vector>

namespace starspeed::games {

/// A star system (an entity with this component, plus `system_deposits` and `system_state`).
struct star_system_info {
    std::string name;
    /// The name the game's files find it by where that is not the name shown (see `key`).
    std::string id;
    std::int16_t x = 0, y = 0, z = 0;
    std::uint8_t species = 0;    ///< owning species (0 none, 1 the player's base)
    std::uint8_t kind = 0xFF; ///< 2 home, 1 colony, 0xFF empty
    /// The rest of the original's per-system header and trailer, carried along unchanged.
    std::array<std::uint8_t, 4> header_reserved{};
    std::array<std::uint8_t, 3> header_fields{};
    std::array<std::uint8_t, 6> trailer{};
    /// Where the system is in the cluster file (entity ids are recycled, so they do not keep that order).
    std::uint16_t index = 0xFFFF;

    /// What the game's files and scripts call the system.
    const std::string& key() const { return id.empty() ? name : id; }
    /// Gives the system another name as the game goes on (a colony founded, a world taken). It
    /// goes by that name from then on, whatever it was called before.
    void call(std::string now) {
        name = std::move(now);
        id.clear();
    }
};

/// The system's resource deposits: 0xFF none, low nibble the kind (0-4 in the original games, whose
/// systems have eleven places), +0x10 once mined. A game of its own may give a system none to as
/// many as its layout allows.
struct system_deposits {
    std::vector<std::uint8_t> slots = std::vector<std::uint8_t>(11);
};

/// What a game that declares fields on its systems keeps there, by name (a system of the original
/// games has none of this component).
struct system_fields {
    std::map<std::string, int> values;
};

/// The original's 36 bytes of per-system state (meaning not decoded yet).
struct system_state {
    std::array<std::uint8_t, 36> bytes{};
};

/// Where the player is. Attached to the player entity.
struct location {
    entt::entity system = entt::null;
};

/// Named integer values the game and mods keep about the world: standing with each
/// species, flags, counters. Attached to the player entity. A name may hold text instead
/// (`texts`; see text_variables.h): a name holds one or the other, and where code that writes
/// numbers alone has put a number beside a text, the number is what the name holds.
struct variables {
    std::map<std::string, std::int64_t> values;
    text_map texts;
    std::int64_t get(const std::string& name, std::int64_t fallback = 0) const {
        auto it = values.find(name);
        return it == values.end() ? fallback : it->second;
    }
};

/// Marks the player's entity.
struct player_tag {};

/// Builds the entities of a cluster in `registry`, one per system, in file order. A system marked
/// retired is left out, and the others keep their numbers.
std::vector<entt::entity> spawn_cluster(entt::registry& registry, const content::cluster& cluster);

/// The cluster's systems in the order of the cluster file.
std::vector<entt::entity> systems_in_file_order(entt::registry& registry);

/// A system's number: its place in the cluster file, from 0, which a retired system before it does
/// not change (-1: no system).
int number_of_system(entt::registry& registry, entt::entity system);

/// The system of that number (null: the game has none).
entt::entity system_numbered(entt::registry& registry, std::int64_t number);

/// The player entity, created on first use, standing at `start` (or nowhere).
entt::entity ensure_player(entt::registry& registry, entt::entity start = entt::null);

} // namespace starspeed::games
