#pragma once

#include "games/common/campaign/rating_weights.h"

#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace starspeed::games::common {

/// What the default ending rules look at: how the expedition went, with one entry for each
/// species of the game (species numbers 2 up are indexes 0 up), as many as the game's side asks
/// for (`ending_reckoner::species_count`).
struct expedition_record {
    int cluster = 1;  // 1 or 2
    /// What the hold has of each resource (the original's order: radioactives, water, organics,
    /// metal).
    std::array<std::int16_t, 4> resources{};
    int colony = 0; ///< the size of the colony the player's people started (the original's count)
    /// The score (what has been added in, and what is still waiting to be).
    std::int32_t score = 0;
    /// How one species stands at the end.
    struct standing {
        bool destroyed = false;     ///< all its systems have been taken
        bool signed_treaty = false; ///< the player signed a treaty with it
        bool in_cluster = false;    ///< it lives in this cluster
        /// What its loss and a treaty with it are worth in this cluster (`rating_weights_of`,
        /// species_ratings.h).
        rating_weights weights{};
    };
    std::vector<standing> species;
};

/// How the expedition went, as the ending tells it.
struct ending_outcome {
    int rating = 0;         ///< the number the outcome is cut from
    int variant = 0;        ///< 0 a foothold, 1 a safe haven, 2 supremacy
    int resources = 0;      ///< 0 just enough, 1 plenty, 2 prosperity and wealth
    int danger = 0;         ///< 0 still perilous, 1 little danger, 2 completely safe
    int colonists_lost = 0; ///< the percentage lost on the way
    /// The layout's outcome this is, by name; empty to take the layout's outcome numbered
    /// `variant`. A game whose rules do not keep the original's record gives a name alone.
    std::string name{};
    /// The page a game's rules wrote for this outcome, for the ending to show instead of the one
    /// its layout declares or the original games' sentence plan makes: its paragraphs (none: not
    /// given), the line that asks for a key, the words set over the scene, and the closing title
    /// and line set over the planet (each empty for none). The outcome named above still gives the
    /// fades and the scene.
    std::vector<std::string> paragraphs{};
    std::string prompt{}, narration{}, closing_title{}, closing_line{};
};
/// The first game's outcome of an expedition as the default ending rules reckon it for a game of
/// its own species (`random` as `colonists_lost` takes it): the original's numbers, over as many
/// species as the record holds. A species the record does not reach keeps no system, and so is
/// gone.
ending_outcome outcome_of(const expedition_record& r, int random);
/// How well the expedition did, the number the outcomes are cut from.
int expedition_rating(const expedition_record& r);
/// How the outcome reads: 0 a foothold, 1 a safe haven, 2 supremacy.
int ending_variant(const expedition_record& r);
/// What the hold held, as a verdict: 0 just enough, 1 plenty, 2 prosperity and wealth.
int resource_verdict(const expedition_record& r);
/// How safe the cluster is: 0 still perilous, 1 held little danger, 2 completely safe.
int danger_verdict(const expedition_record& r);
/// The percentage of the colonists who died on the way (0 for none). `random` is a number from the
/// game's generator.
int colonists_lost(const expedition_record& r, int random);

} // namespace starspeed::games::common
