#pragma once
// How the default ending rules reckon how an expedition went, which the top level gives a game's
// rules (`common::side_makers`): the original games' side keeps the first game's record of its 17
// aliens (`make_original_ending_reckoner`, games/dos16/campaign/original_ending.h); a game of its
// own species is reckoned over a record sized by them (`make_own_species_reckoner`, the default
// where none is given).

#include "games/common/campaign/ending_report.h"
#include "games/common/campaign/ending_text.h"

#include <cstddef>
#include <memory>
#include <optional>

namespace starspeed::games::common {

class ending_reckoner {
public:
    virtual ~ending_reckoner() = default;
    /// How many species the record of a game whose highest species number is `highest` holds
    /// (numbers 2 up).
    virtual std::size_t species_count(int highest) const = 0;
    /// The outcome of the expedition (`random`: a number from the game's generator).
    virtual ending_outcome outcome(const expedition_record& r, int random) const = 0;
    /// How well it did, the number the outcomes are cut from (the status page's rating).
    virtual int rating(const expedition_record& r) const = 0;
    /// The page the original games' sentence plan writes of it with `words` (none: the game's
    /// reckoning has no such plan).
    virtual std::optional<ending_page> page(const expedition_record& r, const ending_words& words,
                                            const ending_outcome& outcome) const = 0;
};

/// The reckoning of a game of its own species: the record holds the species numbered from 2 to
/// the highest the game has, and the outcome is the first game's numbers over them
/// (`outcome_of`); it has no sentence plan.
std::unique_ptr<ending_reckoner> make_own_species_reckoner();
/// The same, as the one a campaign uses where its rules give none.
const ending_reckoner& own_species_reckoning();

} // namespace starspeed::games::common
