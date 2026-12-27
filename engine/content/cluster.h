#pragma once

#include <array>
#include <cstdint>
#include <map>
#include <string>
#include <vector>

namespace starspeed::content {

/// One star system of a cluster.
struct star_system {
    std::string name;
    /// The name other files find the system by where that is not the name shown (a pack's `id`;
    /// empty: they find it by its name). See `key`.
    std::string id;
    /// Taken out of new games, its number and its look kept for the games already begun (a pack's
    /// `retired`).
    bool retired = false;
    /// Position in the cluster, in the original's units (x and y across the chart, z depth).
    std::int16_t x = 0, y = 0, z = 0;
    /// The species that owns the system (the game's species numbers; 0 = none, 1 = the player's base).
    std::uint8_t species = 0;
    /// Header and trailer bytes whose meaning is not decoded yet, kept so a system can be written
    /// back unchanged.
    std::array<std::uint8_t, 4> header_reserved{}; ///< header bytes 6..9
    std::array<std::uint8_t, 3> header_fields{};   ///< header bytes 11..13
    std::array<std::uint8_t, 6> trailer{};         ///< the six bytes after the name
    /// 36 bytes of per-system game state (saved with the game; not decoded yet).
    std::array<std::uint8_t, 36> state{};
    /// The system's resource deposits, one byte each: 0xFF for none, otherwise the low nibble is
    /// the deposit's kind (0-4 in the original games) and +0x10 marks it already mined. The
    /// original games' files have eleven of them, none or not; a game of its own may have none to
    /// as many as its layout allows.
    std::vector<std::uint8_t> deposits = std::vector<std::uint8_t>(11);
    /// What a game that declares fields on its systems keeps there, by name (the original games:
    /// none).
    std::map<std::string, int> fields;
    /// Names it was shown by before (a pack's `formerly`): a game saved under one of them, before
    /// the system had an `id`, still finds what files say of it.
    std::vector<std::string> formerly;

    /// The last byte of the trailer classifies the system: 2 a home, 1 a colony, 0xFF empty.
    std::uint8_t kind() const { return trailer[5]; }

    /// What other files and scripts call the system.
    const std::string& key() const { return id.empty() ? name : id; }
};

struct cluster {
    std::vector<star_system> systems;
};

} // namespace starspeed::content
