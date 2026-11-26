#pragma once

#include <cstdint>
#include <map>
#include <string>
#include <string_view>

#include "games/common/world/world_fields.h"

namespace starspeed::games::common {

/// The bytes of the original's race records and counters, kept in a conversation's variables under
/// the names `raw.<address>` (the address in lower-case hexadecimal), which the races' graphs read.
class race_bytes {
public:
    /// `counters_in_rows`: the game keeps the races' counters in the rows after the records
    /// (`row.<race - 2>.<n>`), as Hyperspeed does, not in `tally.<race>.<n>`.
    explicit race_bytes(std::map<std::string, std::int64_t>& vars, bool counters_in_rows = false)
        : vars_(&vars), rows_(counters_in_rows) {}
    /// The byte at an address as a signed number (the original's arithmetic on them is signed).
    int get(unsigned address) const;
    int get(std::string_view name) const;
    /// Whether the byte has been given a value.
    bool has(unsigned address) const;
    void set(unsigned address, int value);
    void set(std::string_view name, int value);
    void add(unsigned address, int delta) { set(address, get(address) + delta); }
    void add(std::string_view name, int delta) { set(name, get(name) + delta); }
    /// The address of byte `index` of a race's 23 counters, where this game keeps them.
    unsigned counter(int race, unsigned index) const;

private:
    std::map<std::string, std::int64_t>* vars_;
    bool rows_ = false;
};

/// The address of byte `offset` of a race's record (races 2 to 18, 29 bytes each).
inline unsigned race_record(int race, unsigned offset = 0) { return record_address(race, offset); }
/// The address of byte `index` of a race's 23 counters of what the ship has done to it since they
/// were last settled (0: bases beaten at a colony, 1: at a home world, 2: fleets in space).
inline unsigned race_counter(int race, unsigned index) { return tally_address(race, index); }

/// What a new game starts the races at: each one's standing.
void start_races(race_bytes& bytes, bool hyperspeed = false);

/// A won fight against a race, of this level (0 and 1 the fights at a home world's and a colony's
/// base, 2 and 3 in space): the race has had another encounter, its contacts since are forgotten,
/// and the kind of fight is counted (both in the race's record and in the counters) unless
/// `counts_kill` is false (the Balathide's fights are not counted so).
void count_fight(race_bytes& bytes, int race, int level, bool counts_kill = true);

/// The first cluster's races take stock (what the ship has done to them since last time sets their
/// standing and the stage their conversations are at), and the counters start again.
void settle_first_cluster(race_bytes& bytes);

// What a talk of the second cluster leaves in its race's tally goes into the race's record when the talk is over:
// the last sixteen counts are added to the record's last sixteen fields, and the tally (those and the first
// three) is cleared. `race` counts from the third race (0 is race 2).
void settle_talk_tally(race_bytes& bytes, int race);

/// Every race's standing is kept between 1 and 24.
void clamp_standings(race_bytes& bytes, int last_race = 18);

/// What a won fight in the second cluster does to the races' standings (each race's own sheet of
/// changes): `race` was fought at `level` (see `count_fight`); `talked_to` is that the last
/// conversation was with it; `live_of_index` is how many worlds the original counts for the number
/// `race - 2` (it asks about that number, not the race's). @return true if the Monad's remains
/// are to be cleared.
bool second_cluster_fight(race_bytes& bytes, int race, int level, bool talked_to, int live_of_index);

} // namespace starspeed::games::common
