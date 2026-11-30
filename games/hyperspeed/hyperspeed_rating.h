#pragma once

#include "games/common/campaign/rating_weights.h"
#include "games/common/world/species_ids.h"

#include <array>
#include <cstdint>

namespace starspeed::games::hyperspeed {


/// How the expedition stands in Hyperspeed, as its performance rating reads it (four clusters, 29
/// species). Species are the indexes 0..28 (species numbers 2..30).
struct hyperspeed_expedition {
    int cluster = 1; ///< 1 to 4
    std::array<std::int16_t, 4> resources{}; ///< radioactives, water, organics, metal in the hold
    int colony = 0;                          ///< colonies started
    std::int32_t score = 0;                  ///< the score, with what is waiting to be added
    std::array<bool, second_game_aliens>
        destroyed{}; ///< none of the species' systems is left standing
    std::array<bool, second_game_aliens> treaty{}; ///< a treaty is signed with the species
    /// The third cluster's five prizes (the bytes of one species' record that the player earns).
    std::array<bool, 5> prizes{};
    /// What a species' loss and a treaty with it are worth in this cluster.
    std::array<common::rating_weights, second_game_aliens> weights{};
};

/// The rating (the original's, before it is set against the cluster's best).
int hyperspeed_rating(const hyperspeed_expedition& e);

} // namespace starspeed::games::hyperspeed
