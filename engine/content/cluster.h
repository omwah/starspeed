#pragma once

#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace starspeed::content {

/// One star system of a cluster.
struct star_system {
    std::string name;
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
    /// The system's 11 resource deposits: 0xFF for none, otherwise the low nibble is the deposit
    /// type (0-4) and +0x10 marks it already mined.
    std::array<std::uint8_t, 11> deposits{};

    /// The last byte of the trailer classifies the system: 2 a home, 1 a colony, 0xFF empty.
    std::uint8_t kind() const { return trailer[5]; }
};

struct cluster {
    std::vector<star_system> systems;
};

} // namespace starspeed::content
