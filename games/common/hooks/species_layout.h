#pragma once
// How a game's speakers are numbered and what each keeps about itself: the description that stood
// as fixed sizes (records of 29 bytes, rows of 23, aliens from 2, the player's people 1, the
// standing at byte 1, the treaty at 8, the meeting at 10).
#include "games/common/world/species_ids.h"
#include "games/common/world/world_fields.h"

#include <algorithm>
#include <cstddef>
#include <map>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace starspeed::games::hooks {

/// One thing a speaker keeps about itself, by name, with the range it may take.
struct species_field {
    std::string name;
    int least = 0, most = 255; ///< the values the field may hold
    /// Where it is: the byte of the speaker's record in a game laid out as the originals' are, or
    /// the field's place in the list in a game that declares its own (it has no positions).
    unsigned offset = 0;
    friend bool operator==(const species_field&, const species_field&) = default;
};

/// The speakers a game has and the fields each keeps. A game that gives none has the original
/// games' (`original()`); a game that declares its own keeps them as variables, by name, and has no
/// record or row positions.
struct species_layout {
    /// Laid out as the originals' records and saved games are: by byte position.
    bool positional = true;
    int player = games::player_species;           ///< the number of the player's people
    int first_alien = games::first_alien_species; ///< the number of the first alien
    int aliens = 29;           ///< how many aliens there is room for (from `first_alien` up)
    unsigned record_size = 29; ///< the bytes of an alien's record (positional layouts only)
    unsigned row_size = 23;    ///< the counters of an alien's row (positional layouts only)
    std::vector<species_field> fields; ///< what each alien keeps, by name
    /// The variables the aliens' conversations keep that a saved game of the originals holds in a
    /// field of its own, by that field (`byte_b`, `byte_e`, `byte_f`, `long_h`, `long_a`); one left
    /// out is kept under a name of the program's.
    std::map<std::string, std::string> saved_variables;

    /// The most aliens and fields a game's own file may declare (the reader's bounds).
    static constexpr int most_declared_aliens = 64;
    static constexpr std::size_t most_declared_fields = 64;

    /// The highest number an alien may have.
    int last_species() const { return first_alien + aliens - 1; }
    /// Whether the number is an alien's in this layout.
    bool is_alien(int species) const { return species >= first_alien && species <= last_species(); }

    /// The field of that name (null: none).
    const species_field* field(std::string_view name) const {
        const auto it = std::ranges::find(fields, name, &species_field::name);
        return it == fields.end() ? nullptr : &*it;
    }
    /// The field at a place (null: none).
    const species_field* field_at(unsigned offset) const {
        const auto it = std::ranges::find(fields, offset, &species_field::offset);
        return it == fields.end() ? nullptr : &*it;
    }
    /// The variable one alien keeps a field in: the originals' by position (named by the game's
    /// own names for them), a declared game's `species.<number>.<name>`.
    std::string variable(int species, unsigned offset) const {
        if (positional)
            return common::species_field(species, offset);
        const auto* f = field_at(offset);
        return "species." + std::to_string(species) + "." + (f ? f->name : std::to_string(offset));
    }
    /// The variable one alien keeps the field of that name in, whatever the layout: the originals'
    /// own names for their bytes (`species.<number>.treaty`, `species.<number>.met`) are the same
    /// by name as by position, and a declared game keeps every field so.
    static std::string named(int species, std::string_view field) {
        return "species." + std::to_string(species) + "." + std::string(field);
    }
    /// The value, held to the field's range (a name the layout has no field of is left alone).
    int clamped(std::string_view name, int value) const {
        const auto* f = field(name);
        return f ? std::clamp(value, f->least, f->most) : value;
    }

    /// The original games' layout: exactly the constants the records, rows and conversations have
    /// stood on (29 and 23 bytes, aliens from 2, the player's people 1) and the names the games'
    /// data gives the record's bytes.
    static species_layout original() {
        static const species_layout made = [] {
            species_layout out;
            for (const auto& [offset, name] : common::record_field_names()) {
                species_field f;
                f.name = name;
                f.offset = offset;
                if (name == "standing") // (kept between 1 and 24)
                    f.least = 1, f.most = 24;
                out.fields.push_back(std::move(f));
            }
            return out;
        }();
        return made;
    }
    friend bool operator==(const species_layout&, const species_layout&) = default;
};

} // namespace starspeed::games::hooks
