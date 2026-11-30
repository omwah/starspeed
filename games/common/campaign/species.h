#pragma once

#include "games/common/world/species_vars.h"
#include "games/common/world/world_fields.h"

#include <cstdint>
#include <map>
#include <string>
#include <string_view>

namespace starspeed::games::common {

/// The bytes of the original's species records and counters, kept in a conversation's variables under
/// their names (`world_fields.h`), which the species' graphs read.
class species_bytes {
public:
    /// `counters_in_rows`: the game keeps the species' counters in the rows after the records
    /// (`row.<species - 2>.<n>`), as Hyperspeed does, not in `tally.<species>.<n>`.
    explicit species_bytes(std::map<std::string, std::int64_t>& vars, bool counters_in_rows = false)
        : vars_(&vars), rows_(counters_in_rows) {}
    /// The byte at a position as a signed number (the original's arithmetic on them is signed).
    int get(unsigned position) const;
    int get(std::string_view name) const;
    /// Whether the byte has been given a value.
    bool has(unsigned position) const;
    bool has(std::string_view name) const;
    void set(unsigned position, int value);
    void set(std::string_view name, int value);
    void add(unsigned position, int delta) { set(position, get(position) + delta); }
    void add(std::string_view name, int delta) { set(name, get(name) + delta); }
    /// The variable of byte `index` of a species' 23 counters, where this game keeps them.
    std::string counter(int species, unsigned index) const;

private:
    std::map<std::string, std::int64_t>* vars_;
    bool rows_ = false;
};

/// The position of byte `offset` of a species' record (species 2 to 18, 29 bytes each).
inline unsigned species_record(int species, unsigned offset = 0) { return record_position(species, offset); }

/// A won fight against a species, of this level (0 and 1 the fights at a home world's and a colony's
/// base, 2 and 3 in space): the species has had another encounter, its contacts since are forgotten,
/// and the kind of fight is counted (both in the species' record and in the counters) unless
/// `counts_kill` is false (the Balathide's fights are not counted so).
void count_fight(species_bytes& bytes, int species, int level, bool counts_kill = true);

/// What the first three species make of what the ship has done to them in the first cluster (the
/// stage their conversations are at, and their standing).
void brood_takes_stock(species_bytes& bytes, const species_vars& of);
void cicisbeo_takes_stock(species_bytes& bytes, const species_vars& of);
void fel_takes_stock(species_bytes& bytes, const species_vars& of);
/// Every species' counters of what the ship has done start again.
void clear_tallies(species_bytes& bytes, int last_species);

// What a talk of the second cluster leaves in its species' tally goes into the species' record when the talk is over:
// the last sixteen counts are added to the record's last sixteen fields, and the tally (those and the first
// three) is cleared. `species` counts from the third species (0 is species 2).
void settle_talk_tally(species_bytes& bytes, int species);

/// Every species' standing is kept between 1 and 24.
void clamp_standings(species_bytes& bytes, int last_species);

/// What a won fight in the second cluster does to the species' standings (each species' own sheet of
/// changes): `species` was fought at `level` (see `count_fight`); `talked_to` is that the last
/// conversation was with it; `live_of_index` is how many worlds the original counts for the number
/// `species - 2` (it asks about that number, not the species'). @return true if the Monad's remains
/// are to be cleared.
bool second_cluster_fight(species_bytes& bytes, const species_vars& of, int species, int level,
                          bool talked_to, int live_of_index, int last_species);

} // namespace starspeed::games::common
