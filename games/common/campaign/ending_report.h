#pragma once

#include "games/common/campaign/rating_weights.h"
#include "games/common/world/species_ids.h"

#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace starspeed::games::common {

/// What the original's ending looks at: how the expedition went. Each species is one of the 17 aliens
/// (species numbers 2..18 are indexes 0..16 here).
struct ending_state {
    int cluster = 1; ///< 1 or 2
    /// What the hold has of each resource (the original's order: radioactives, water, organics,
    /// metal).
    std::array<std::int16_t, 4> resources{};
    int colony = 0; ///< the size of the colony the player's people started (the original's count)
    /// The score (what has been added in, and what is still waiting to be).
    std::int32_t score = 0;
    /// A species whose systems have all been taken (none of its systems has a clear contact flag).
    std::array<bool, first_game_aliens> destroyed{};
    /// A species the player signed a treaty with.
    std::array<bool, first_game_aliens> signed_treaty{};
    /// A species that lives in this cluster.
    std::array<bool, first_game_aliens> in_cluster{};
    /// What a species' loss and a treaty with it are worth in this cluster (`rating_weights_of`,
    /// species_ratings.h).
    std::array<rating_weights, first_game_aliens> weights{};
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
/// The first game's outcome of an expedition (`random` as `colonists_lost` takes it).
ending_outcome outcome_of(const ending_state& s, int random);

/// How well the expedition did, the number the ending's three outcomes are cut from.
int expedition_rating(const ending_state& s);
/// How the outcome reads: 0 a foothold, 1 a safe haven, 2 supremacy.
int ending_variant(const ending_state& s);
/// What the hold held, as a verdict: 0 just enough, 1 plenty, 2 prosperity and wealth.
int resource_verdict(const ending_state& s);
/// How safe the cluster is: 0 still perilous, 1 held little danger, 2 completely safe.
int danger_verdict(const ending_state& s);
/// The percentage of the colonists who died on the way (0 for none). `random` is a number from the
/// game's generator.
int colonists_lost(const ending_state& s, int random);
/// The time the expedition took, written as the original writes it ("2 years, 3 months and 4 days"
/// without the "and": "2 years, 3 months, 4 days "), or empty if no time has passed.
/// `literals` are the original's words " year", "s", ", ", " ", " month", "s", ", ", " ", " day", "s", " ".
std::string expedition_time(const ending_state& s, const std::array<std::string, 11>& literals);

} // namespace starspeed::games::common
