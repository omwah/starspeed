#pragma once

#include "games/common/campaign/ending_text.h"
#include "games/common/world/species_ids.h"
#include "games/hyperspeed/hyperspeed_rating.h"

#include <array>
#include <cstdint>

namespace starspeed::games::hyperspeed {

using namespace common;

/// How Hyperspeed's ending reads the expedition: the performance of the status page, and which of
/// the 29 species live in the cluster.
struct hyperspeed_ending_state {
    hyperspeed_expedition expedition;
    std::array<bool, second_game_aliens> in_cluster{};
};

/// How the outcome reads: 0 a foothold, 1 a safe haven, 2 supremacy (cut from the rating).
int hyperspeed_ending_variant(const hyperspeed_ending_state& s);
/// What the hold held: 0 just enough, 1 plenty, 2 prosperity and wealth.
int hyperspeed_resource_verdict(const hyperspeed_ending_state& s);
/// How safe the cluster is: 0 perilous, 1 little danger, 2 completely safe.
int hyperspeed_danger_verdict(const hyperspeed_ending_state& s);
/// The percentage of the colonists lost on the way (`random` is a number from the game's generator).
int hyperspeed_colonists_lost(const hyperspeed_ending_state& s, int random);

/// This game's outcome of an expedition (`random` as `hyperspeed_colonists_lost` takes it).
ending_outcome hyperspeed_outcome(const hyperspeed_ending_state& s, int random);

/// The words of Hyperspeed's ending: the 67 strings of its data file, and the program's own pieces
/// (the time's words, then the closing page's and the lists' joins; in the program's order).
struct hyperspeed_ending_words {
    std::vector<std::string> file;
    std::vector<std::string> program;
    static constexpr std::size_t file_count = 67, program_count = 30;
    bool complete() const { return file.size() >= file_count && program.size() >= program_count; }
};

/// The page of the report, as paragraphs (and the line that closes it).
ending_page make_hyperspeed_ending_page(const hyperspeed_ending_state& s,
                                        const hyperspeed_ending_words& words,
                                        const ending_outcome& outcome);

} // namespace starspeed::games::hyperspeed
