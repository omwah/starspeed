#pragma once
#include <cstdint>
#include <functional>

/// The hooks: what code outside the campaign is given to see and to change. Nothing here is complete yet, and
/// nothing here may be relied on.
namespace starspeed::games::hooks {

/// A species' number: 0 no species, 1 the player's people, 2 and up an alien. (The original's records and saved
/// games are laid out by these numbers.)
using species_number = int;
inline constexpr species_number no_species = 0;
inline constexpr species_number player_species = 1;
constexpr bool is_alien(species_number species) { return species >= 2; }

/// A star system by its place in its cluster's file.
struct system_index {
    std::uint16_t value = 0xFFFF; ///< 0xFFFF is no system
    friend constexpr bool operator==(const system_index&, const system_index&) = default;
};

/// Reads one byte of a species' record.
using standing_fn = std::function<int(species_number species, unsigned offset)>;

/// 15-bit random numbers from the game's one stream.
using random15_fn = std::function<int()>;

} // namespace starspeed::games::hooks
