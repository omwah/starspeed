#include "games/common/campaign/species.h"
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

void start_species(species_bytes& b, int last_species) {
    // The first byte after each record's start is its standing.
    static constexpr struct { int species, standing; } starts[] = {
        {2, 0xf}, {3, 0x12}, {4, 0},    {5, 0xc},  {6, 0},   {7, 0},   {8, 4}, {9, 0},
        {10, 0},  {11, 0},   {12, 0x10}, {13, 0xc}, {14, 9}, {15, 2}, {16, 0}, {17, 0}, {18, 0x18}};
    for (const auto& s : starts)
        b.set(species_record(s.species, 1), s.standing);
    // The species after the eighteenth, which the later game has, one of them with a second byte set.
    static constexpr int more[] = {0, 0, 0, 6, 8, 0, 12, 1, 12, 0, 8, 9};
    for (int k = 0; k < 12 && 19 + k <= last_species; ++k)
        b.set(species_record(19 + k, 1), more[k]);
    if (last_species >= 27)
        b.set(species_record(27, 15), 2);
}

void count_fight(species_bytes& b, int species, int level, bool counts_kill) {
    if (species <= 1)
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

namespace {
void clamp_standing(species_bytes& b, std::string_view name) {
    if (b.get(name) < 1)
        b.set(name, 1);
    if (b.get(name) > 0x18)
        b.set(name, 0x18);
}

// The Brood's stage.
void brood_stage(species_bytes& b) {
    if (b.get("species.2.treaty") != 0) {
        b.set("brood_stage", 2);
        return;
    }
    if (b.get("species.2.fights_0") == 0 && b.get("species.2.fights_1") == 0) {
        if (b.get("species.6.fights_0") + b.get("species.6.fights_1") == 3 && b.get("species.5.fights_0") + b.get("species.5.fights_1") == 2 &&
            b.get("species.3.fights_0") + b.get("species.3.fights_1") == 1)
            b.set("brood_stage", 1);
        return;
    }
    b.set("brood_stage", 3);
}

// The Brood's standing.
void brood_standing(species_bytes& b) {
    if (b.get("tally.2.0") != 0) b.add("species.2.standing", 6);
    if (b.get("tally.2.1") != 0) b.add("species.2.standing", 0x14);
    if (b.get("tally.3.1") != 0 || b.get("tally.3.0") != 0 || b.get("tally.5.1") != 0 || b.get("tally.5.0") != 0 ||
        b.get("tally.6.1") != 0 || b.get("tally.6.0") != 0)
        b.add("species.2.standing", -6);
    if (b.get("tally.3.2") != 0 || b.get("tally.5.2") != 0 || b.get("tally.6.2") != 0)
        b.add("species.2.standing", -2);
    if (b.get("tally.4.1") != 0 || b.get("tally.4.0") != 0 || b.get("tally.7.1") != 0 || b.get("tally.7.0") != 0)
        b.add("species.2.standing", 3);
    clamp_standing(b, "species.2.standing");
}

// The Cicis' stage.
void cicis_stage(species_bytes& b) {
    if (b.get("species.3.treaty") != 0) {
        b.set("cicis_stage", 1);
        return;
    }
    if ((b.get("species.5.encounters") != 0 || b.get("species.5.contacts") != 0) && b.get("species.5.told_cicisbeo_of_fel") == 0) {
        b.set("cicis_stage", 5);
        return;
    }
    const int didin = b.get("species.4.fights_0") + b.get("species.4.fights_1"), stentor = b.get("species.7.fights_0") + b.get("species.7.fights_1");
    if (didin == 1 || (stentor == 1 && b.get("species.5.told_cicisbeo_of_fel") != 0)) {
        b.set("cicis_stage", 3);
        return;
    }
    if (didin != 1 && stentor != 1) {
        if (b.get("species.5.told_cicisbeo_of_fel") != 0)
            b.set("cicis_stage", 4);
        return;
    }
    b.set("cicis_stage", 2);
}

// The Cicis' standing.
void cicis_standing(species_bytes& b) {
    if (b.get("tally.4.1") != 0 || b.get("tally.4.0") != 0) b.add("species.3.standing", -4);
    if (b.get("tally.7.1") != 0 || b.get("tally.7.0") != 0) b.add("species.3.standing", -4);
    if (b.get("tally.5.4") != 0) b.add("species.3.standing", -9);
    if (b.get("tally.3.2") != 0) b.add("species.3.standing", 4);
    if (b.get("tally.3.1") != 0) b.add("species.3.standing", 0x18);
    clamp_standing(b, "species.3.standing");
}

// The Fel's stage: 2 once the treaty is signed, 0 until they have been met three times, then 1.
void fel_stage(species_bytes& b) {
    if (b.get("species.5.treaty") != 0) {
        b.set("fel_stage", 2);
        return;
    }
    b.set("fel_stage", b.get("species.5.encounters") + b.get("species.5.contacts") < 3 ? 0 : 1);
}

// The Fel's standing.
void fel_standing(species_bytes& b) {
    if (b.get("tally.5.2") != 0) b.add("species.5.standing", 6);
    if (b.get("tally.5.1") != 0 || b.get("tally.5.0") != 0) b.add("species.5.standing", 0xc);
    if (b.get("tally.5.5") != 0) b.add("species.5.standing", 6);
    if (b.get("tally.5.6") != 0) b.add("species.5.standing", -1);
    clamp_standing(b, "species.5.standing");
}
} // namespace

void settle_talk_tally(species_bytes& b, int species) {
    const int id = species + 2;
    for (unsigned k = 0; k < 3; ++k)
        b.set(b.counter(id, k), 0);
    for (unsigned k = 0; k < 16; ++k) {
        b.add(species_record(id, 13 + k), b.get(b.counter(id, 7 + k)));
        b.set(b.counter(id, 7 + k), 0);
    }
}

void settle_first_cluster(species_bytes& b, int last_species) {
    brood_stage(b);
    brood_standing(b);
    cicis_stage(b);
    cicis_standing(b);
    fel_stage(b);
    fel_standing(b);
    // The counters start again.
    for (int species = 2; species <= last_species; ++species)
        for (unsigned i = 0; i < 23; ++i)
            b.set(tally_field(species, i), 0);
}

void clamp_standings(species_bytes& b, int last_species) {
    for (int species = 2; species <= last_species; ++species) {
        clamp_standing(b, species_field(species, 1));
    }
}

bool second_cluster_fight(species_bytes& b, int species, int level, bool talked_to, int live_of_index, int last_species) {
    const int p = species - 2;
    if (p == 0xe)
        return false;
    auto add = [&](std::string_view a, int d) { b.add(a, d); };
    // The conversation's stage with the species that was fought (the Athdalde's, byte 0 of species 9).
    auto stage = [&] {
        if (talked_to && b.get("species.9.stage") == 1)
            b.set("species.9.stage", 2);
        else
            b.set("species.9.stage", 3);
    };
    const bool base = level == 0 || level == 1, space = level == 2 || level == 3;
    switch (p) {
    case 6:
        add("species.3.standing", 3);
        add("tally.12.8", 1);
        if (base) {
            if (level == 0)
                add("species.13.standing", 6);
            add("species.8.standing", 5), add("species.2.standing", -2), add("species.12.standing", -4), add("species.13.standing", 6), add("escape_cost", -4);
            b.set("tally.17.7", 1);
            stage();
        } else if (space) {
            add("species.8.standing", 2), add("species.2.standing", -1), add("species.12.standing", -2), add("species.13.standing", 2), add("escape_cost", -2);
        }
        break;
    case 7:
        if (level >= 0 && level < 4)
            add("escape_cost", -4), add("species.3.standing", -4);
        break;
    case 8:
        add("tally.12.9", 1);
        if (base) {
            b.set("tally.17.12", 1);
            add("species.15.standing", 2), add("species.12.standing", -2), add("species.2.standing", -2), add("escape_cost", -4);
            stage();
        } else if (space) {
            add("species.12.standing", -1), add("species.2.standing", -1), add("escape_cost", -4);
            if (b.get("fight_counted") != 0)
                b.set("tally.17.12", 1);
        }
        break;
    case 9:
        if (level >= 0 && level < 2)
            add("escape_cost", -4);
        else if (space)
            add("escape_cost", -3);
        break;
    case 0:
        add("species.12.standing", b.get("species.12.boast_heard") == 0 ? -3 : 2);
        if (base) {
            if (level == 0)
                add("species.2.standing", 0xe);
            b.set("tally.17.8", 1), b.set("tally.13.7", 1);
            add("species.13.standing", -6), add("species.2.standing", 6), add("escape_cost", -4);
            stage();
        } else if (space) {
            add("escape_cost", -4);
        }
        break;
    case 1:
        add("tally.12.8", 1);
        add("species.8.standing", 2);
        if (base) {
            if (level == 0)
                add("species.3.standing", 0x15), add("species.13.standing", 0xc);
            add("species.12.standing", -4), add("species.3.standing", 3), add("species.2.standing", -2), add("escape_cost", -4);
            b.set("tally.17.7", 1);
        } else if (space) {
            add("species.12.standing", -2), add("species.3.standing", 4), add("species.2.standing", -1), add("species.13.standing", 2), add("escape_cost", -3);
        }
        break;
    case 10:
        if (base) {
            b.set("tally.13.7", 1), b.set("tally.17.8", 1);
            add("species.13.standing", -6), add("species.12.standing", 0xc), add("escape_cost", -4), add("species.2.standing", 6);
            stage();
        } else if (space) {
            add("species.12.standing", 6), add("escape_cost", -3);
        }
        break;
    case 11:
        add("species.3.standing", 3);
        add("tally.12.8", 1);
        add("species.8.standing", 2);
        if (level >= 0 && level < 2) {
            add("species.13.standing", 0x12);
            b.set("tally.17.7", 1);
            add("species.12.standing", -4), add("escape_cost", -4), add("species.2.standing", -6);
        } else if (space) {
            add("species.13.standing", 4), add("species.12.standing", -2), add("species.2.standing", -1), add("escape_cost", -4);
        }
        break;
    case 12:
        if (base) {
            add("species.14.standing", 0xc), add("escape_cost", -4);
            b.set("tally.3.9", 1), b.set("species.3.f0d", 0);
            add("species.3.standing", -9);
            stage();
        } else if (space) {
            add("escape_cost", -2), add("species.14.standing", 6);
        }
        break;
    case 13:
        add("tally.12.9", 1);
        if (base) {
            if (level == 0)
                add("species.15.standing", 1);
            b.set("tally.17.12", 1);
            add("species.15.standing", 2), add("species.12.standing", -2), add("escape_cost", -4), add("species.2.standing", -6);
            stage();
        } else if (space) {
            add("species.15.standing", 1), add("species.12.standing", -1), add("species.2.standing", -1);
            b.set("tally.17.12", 1);
            add("escape_cost", -4);
        }
        break;
    case 15:
        add("tally.12.9", 1);
        if (b.get("species.17.treaty") != 0) {
            b.set("tally.17.14", 1);
            b.set("species.17.treaty", 0);
        }
        if (base) {
            add("species.15.standing", 2), add("species.12.standing", -2), add("escape_cost", -4), add("species.2.standing", -2);
            stage();
        } else if (space) {
            add("species.12.standing", -1), add("species.2.standing", -1), add("escape_cost", -4);
        }
        break;
    case 16:
        if (level >= 0 && level < 2)
            add("species.14.standing", -3), add("species.2.standing", 3), add("escape_cost", -6);
        else if (space)
            add("escape_cost", -3);
        break;
    default:
        break;
    }
    // Whatever the species, the fight is counted, and a species with no worlds left is noted.
    add("tally.12.10", 1);
    if (b.get("fight_counted") != 0)
        b.set("tally.16.8", 1);
    b.set("fight_counted", 1);
    clamp_standings(b, last_species);
    if (live_of_index == 0) {
        b.set("tally.16.7", 1);
        if (p == 0xb)
            return true;
    }
    return false;
}

} // namespace starspeed::games::common
