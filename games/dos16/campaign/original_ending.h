#pragma once
// The first game's account of how an expedition went, as its ending and status page read it: the
// record of its 17 aliens, the numbers the outcome is cut from, the sentence plan of the ending's
// page, and the reckoning the default ending rules are given for an original game.

#include "games/common/campaign/ending_reckoner.h"
#include "games/common/campaign/ending_report.h"
#include "games/common/campaign/ending_text.h"
#include "games/common/campaign/rating_weights.h"
#include "games/common/world/species_ids.h"

#include <array>
#include <cstdint>
#include <memory>
#include <string>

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

ending_page make_ending_page(const ending_state& state, const ending_words& words,
                             const ending_outcome& outcome);

/// The first game's record of an expedition from the default rules' record of its 17 aliens.
ending_state ending_state_of(const expedition_record& r);

/// The reckoning of an original game: the record of the first game's 17 aliens, its numbers and
/// its sentence plan.
std::unique_ptr<ending_reckoner> make_original_ending_reckoner();

} // namespace starspeed::games::common
