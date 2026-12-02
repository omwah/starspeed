#include "games/common/campaign/species.h"

#include "games/common/world/species_ids.h"
#include "games/common/world/world_fields.h"

#include <algorithm>
#include <cstdio>

namespace starspeed::games::common {

int species_bytes::get(unsigned position) const { return get(std::string_view(state_field(position))); }

int species_bytes::get(std::string_view name) const {
    const auto found = vars_->find(std::string(name));
    return found == vars_->end() ? 0 : static_cast<std::int8_t>(found->second & 0xFF);
}

bool species_bytes::has(unsigned position) const { return vars_->find(state_field(position)) != vars_->end(); }

bool species_bytes::has(std::string_view name) const { return vars_->find(std::string(name)) != vars_->end(); }

void species_bytes::set(unsigned position, int value) { set(std::string_view(state_field(position)), value); }

void species_bytes::set(std::string_view name, int value) { (*vars_)[std::string(name)] = value & 0xFF; }

std::string species_bytes::counter(int species, unsigned index) const {
    if (!rows_)
        return tally_field(species, index);
    return state_field(rows_start + row_size * static_cast<unsigned>(species - 2) + index);
}

void count_fight(species_bytes& b, int species, int level, bool counts_kill) {
    if (!is_alien(species))
        return;
    b.add(species_record(species, 5), 1);
    b.set(species_record(species, 6), 0);
    if (!counts_kill)
        return;
    const unsigned kind = level == 0 ? 0u : level == 1 ? 1u : 2u; // (the record's byte 2, 3 or 4)
    b.add(species_record(species, 2 + kind), 1);
    // (The counters are in a different order: colony, home world, space.)
    b.add(b.counter(species, level == 0 ? 1u : level == 1 ? 0u : 2u), 1);
}

void apply_outcome(species_bytes& bytes, std::map<std::string, std::int64_t>& vars, int species,
                   const combat::outcome_effect& effect, const hooks::species_layout* layout) {
    if (layout && !layout->positional) {
        if (effect.standing != 0 && layout->is_alien(species)) {
            const auto name = layout->variable(species, 1);
            const auto found = vars.find(name);
            const int now = found == vars.end() ? 0 : static_cast<int>(found->second);
            const auto* field = layout->field_at(1);
            vars[name] =
                field ? layout->clamped(field->name, now + effect.standing) : now + effect.standing;
        }
    } else if (effect.standing != 0 && is_alien(species)) {
        const auto name = species_field(species, 1);
        bytes.add(name, effect.standing);
        clamp_standing(bytes, name);
    }
    for (const auto& [name, delta] : effect.add)
        vars[name] += delta;
    for (const auto& [name, value] : effect.set)
        vars[name] = value;
}

/// One species' standing byte, kept between 1 and 24.
void clamp_standing(species_bytes& b, std::string_view name) {
    if (b.get(name) < 1)
        b.set(name, 1);
    if (b.get(name) > 0x18)
        b.set(name, 0x18);
}

void settle_talk_tally(species_bytes& b, int species) {
    const int id = species + 2;
    for (unsigned k = 0; k < 3; ++k)
        b.set(b.counter(id, k), 0);
    for (unsigned k = 0; k < 16; ++k) {
        b.add(species_record(id, 13 + k), b.get(b.counter(id, 7 + k)));
        b.set(b.counter(id, 7 + k), 0);
    }
}

void clear_tallies(species_bytes& b, int last_species) {
    for (int species = first_alien_species; species <= last_species; ++species)
        for (unsigned i = 0; i < 23; ++i)
            b.set(tally_field(species, i), 0);
}

void clamp_standings(species_bytes& b, int last_species) {
    for (int species = first_alien_species; species <= last_species; ++species) {
        clamp_standing(b, species_field(species, 1));
    }
}

} // namespace starspeed::games::common
