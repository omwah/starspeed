#pragma once
#include <cstddef>

namespace starspeed::games {

/// The numbers that are no particular species': nobody's, the player's people, and the first
/// alien's. (The original's records and saved games are laid out by the species' numbers.)
inline constexpr int no_species = 0;
inline constexpr int player_species = 1;
inline constexpr int first_alien_species = 2;
constexpr bool is_alien(int species) {
    return species >= first_alien_species;
}

/// How many aliens each game's records and tables are laid out for.
inline constexpr std::size_t first_game_aliens = 17, second_game_aliens = 29;

} // namespace starspeed::games
