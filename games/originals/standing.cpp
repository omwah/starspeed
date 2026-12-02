#include "games/originals/standing.h"

#include "games/common/campaign/campaign_view_adapter.h"
#include "games/common/campaign/species_vars_of.h"
#include "games/common/world/species_ids.h"
#include "games/common/world/world_fields.h"

#include <string_view>
#include <utility>

namespace starspeed::games::originals {

using common::clamp_standing;
using common::clamp_standings;
using common::species_bytes;
using common::species_vars;

namespace {
// The Brood's stage.
void brood_stage(species_bytes& b, const species_vars& of) {
    if (b.get(of("brood", "treaty")) != 0) {
        b.set("brood_stage", 2);
        return;
    }
    if (b.get(of("brood", "fights_0")) == 0 && b.get(of("brood", "fights_1")) == 0) {
        if (b.get(of("lutin", "fights_0")) + b.get(of("lutin", "fights_1")) == 3 &&
            b.get(of("fel", "fights_0")) + b.get(of("fel", "fights_1")) == 2 &&
            b.get(of("cicisbeo", "fights_0")) + b.get(of("cicisbeo", "fights_1")) == 1)
            b.set("brood_stage", 1);
        return;
    }
    b.set("brood_stage", 3);
}

// The Brood's standing.
void brood_standing(species_bytes& b, const species_vars& of) {
    if (b.get(of.tally("brood", 0)) != 0)
        b.add(of("brood", "standing"), 6);
    if (b.get(of.tally("brood", 1)) != 0)
        b.add(of("brood", "standing"), 0x14);
    if (b.get(of.tally("cicisbeo", 1)) != 0 || b.get(of.tally("cicisbeo", 0)) != 0 ||
        b.get(of.tally("fel", 1)) != 0 || b.get(of.tally("fel", 0)) != 0 ||
        b.get(of.tally("lutin", 1)) != 0 || b.get(of.tally("lutin", 0)) != 0)
        b.add(of("brood", "standing"), -6);
    if (b.get(of.tally("cicisbeo", 2)) != 0 || b.get(of.tally("fel", 2)) != 0 ||
        b.get(of.tally("lutin", 2)) != 0)
        b.add(of("brood", "standing"), -2);
    if (b.get(of.tally("didin", 1)) != 0 || b.get(of.tally("didin", 0)) != 0 ||
        b.get(of.tally("stentor", 1)) != 0 || b.get(of.tally("stentor", 0)) != 0)
        b.add(of("brood", "standing"), 3);
    clamp_standing(b, of("brood", "standing"));
}

// The Cicis' stage.
void cicis_stage(species_bytes& b, const species_vars& of) {
    if (b.get(of("cicisbeo", "treaty")) != 0) {
        b.set("cicis_stage", 1);
        return;
    }
    if ((b.get(of("fel", "encounters")) != 0 || b.get(of("fel", "contacts")) != 0) &&
        b.get(of("fel", "told_cicisbeo_of_fel")) == 0) {
        b.set("cicis_stage", 5);
        return;
    }
    const int didin = b.get(of("didin", "fights_0")) + b.get(of("didin", "fights_1")),
              stentor = b.get(of("stentor", "fights_0")) + b.get(of("stentor", "fights_1"));
    if (didin == 1 || (stentor == 1 && b.get(of("fel", "told_cicisbeo_of_fel")) != 0)) {
        b.set("cicis_stage", 3);
        return;
    }
    if (didin != 1 && stentor != 1) {
        if (b.get(of("fel", "told_cicisbeo_of_fel")) != 0)
            b.set("cicis_stage", 4);
        return;
    }
    b.set("cicis_stage", 2);
}

// The Cicis' standing.
void cicis_standing(species_bytes& b, const species_vars& of) {
    if (b.get(of.tally("didin", 1)) != 0 || b.get(of.tally("didin", 0)) != 0)
        b.add(of("cicisbeo", "standing"), -4);
    if (b.get(of.tally("stentor", 1)) != 0 || b.get(of.tally("stentor", 0)) != 0)
        b.add(of("cicisbeo", "standing"), -4);
    if (b.get(of.tally("fel", 4)) != 0)
        b.add(of("cicisbeo", "standing"), -9);
    if (b.get(of.tally("cicisbeo", 2)) != 0)
        b.add(of("cicisbeo", "standing"), 4);
    if (b.get(of.tally("cicisbeo", 1)) != 0)
        b.add(of("cicisbeo", "standing"), 0x18);
    clamp_standing(b, of("cicisbeo", "standing"));
}

// The Fel's stage: 2 once the treaty is signed, 0 until they have been met three times, then 1.
void fel_stage(species_bytes& b, const species_vars& of) {
    if (b.get(of("fel", "treaty")) != 0) {
        b.set("fel_stage", 2);
        return;
    }
    b.set("fel_stage", b.get(of("fel", "encounters")) + b.get(of("fel", "contacts")) < 3 ? 0 : 1);
}

// The Fel's standing.
void fel_standing(species_bytes& b, const species_vars& of) {
    if (b.get(of.tally("fel", 2)) != 0)
        b.add(of("fel", "standing"), 6);
    if (b.get(of.tally("fel", 1)) != 0 || b.get(of.tally("fel", 0)) != 0)
        b.add(of("fel", "standing"), 0xc);
    if (b.get(of.tally("fel", 5)) != 0)
        b.add(of("fel", "standing"), 6);
    if (b.get(of.tally("fel", 6)) != 0)
        b.add(of("fel", "standing"), -1);
    clamp_standing(b, of("fel", "standing"));
}
} // namespace

void brood_takes_stock(species_bytes& b, const species_vars& of) {
    brood_stage(b, of);
    brood_standing(b, of);
}

void cicisbeo_takes_stock(species_bytes& b, const species_vars& of) {
    cicis_stage(b, of);
    cicis_standing(b, of);
}

void fel_takes_stock(species_bytes& b, const species_vars& of) {
    fel_stage(b, of);
    fel_standing(b, of);
}

bool second_cluster_fight(species_bytes& b, const species_vars& of, int species, int level,
                          bool talked_to, int live_of_index, int last_species) {
    if (species == of.number("monad"))
        return false;
    auto add = [&](std::string_view a, int d) { b.add(a, d); };
    // The conversation's stage with the species that was fought (the Athdalde's, byte 0 of species
    // 9).
    auto stage = [&] {
        if (talked_to && b.get(of("athdal", "stage")) == 1)
            b.set(of("athdal", "stage"), 2);
        else
            b.set(of("athdal", "stage"), 3);
    };
    const bool base = level == 0 || level == 1, space = level == 2 || level == 3;
    const auto fought = [&](std::string_view name) { return species == of.number(name); };
    if (fought("acari")) {
        add(of("cicisbeo", "standing"), 3);
        add(of.tally("dacian", 8), 1);
        if (base) {
            if (level == 0)
                add(of("dignee", "standing"), 6);
            add(of("acari", "standing"), 5), add(of("brood", "standing"), -2),
                add(of("dacian", "standing"), -4), add(of("dignee", "standing"), 6),
                add("escape_cost", -4);
            b.set(of.tally("venge", 7), 1);
            stage();
        } else if (space) {
            add(of("acari", "standing"), 2), add(of("brood", "standing"), -1),
                add(of("dacian", "standing"), -2), add(of("dignee", "standing"), 2),
                add("escape_cost", -2);
        }
    } else if (fought("athdal")) {
        if (level >= 0 && level < 4)
            add("escape_cost", -4), add(of("cicisbeo", "standing"), -4);
    } else if (fought("automata")) {
        add(of.tally("dacian", 9), 1);
        if (base) {
            b.set(of.tally("venge", 12), 1);
            add(of("jot", "standing"), 2), add(of("dacian", "standing"), -2),
                add(of("brood", "standing"), -2), add("escape_cost", -4);
            stage();
        } else if (space) {
            add(of("dacian", "standing"), -1), add(of("brood", "standing"), -1),
                add("escape_cost", -4);
            if (b.get("fight_counted") != 0)
                b.set(of.tally("venge", 12), 1);
        }
    } else if (fought("balath")) {
        if (level >= 0 && level < 2)
            add("escape_cost", -4);
        else if (space)
            add("escape_cost", -3);
    } else if (fought("brood")) {
        add(of("dacian", "standing"), b.get(of("dacian", "boast_heard")) == 0 ? -3 : 2);
        if (base) {
            if (level == 0)
                add(of("brood", "standing"), 0xe);
            b.set(of.tally("venge", 8), 1), b.set(of.tally("dignee", 7), 1);
            add(of("dignee", "standing"), -6), add(of("brood", "standing"), 6),
                add("escape_cost", -4);
            stage();
        } else if (space) {
            add("escape_cost", -4);
        }
    } else if (fought("cicisbeo")) {
        add(of.tally("dacian", 8), 1);
        add(of("acari", "standing"), 2);
        if (base) {
            if (level == 0)
                add(of("cicisbeo", "standing"), 0x15), add(of("dignee", "standing"), 0xc);
            add(of("dacian", "standing"), -4), add(of("cicisbeo", "standing"), 3),
                add(of("brood", "standing"), -2), add("escape_cost", -4);
            b.set(of.tally("venge", 7), 1);
        } else if (space) {
            add(of("dacian", "standing"), -2), add(of("cicisbeo", "standing"), 4),
                add(of("brood", "standing"), -1), add(of("dignee", "standing"), 2),
                add("escape_cost", -3);
        }
    } else if (fought("dacian")) {
        if (base) {
            b.set(of.tally("dignee", 7), 1), b.set(of.tally("venge", 8), 1);
            add(of("dignee", "standing"), -6), add(of("dacian", "standing"), 0xc),
                add("escape_cost", -4), add(of("brood", "standing"), 6);
            stage();
        } else if (space) {
            add(of("dacian", "standing"), 6), add("escape_cost", -3);
        }
    } else if (fought("dignee")) {
        add(of("cicisbeo", "standing"), 3);
        add(of.tally("dacian", 8), 1);
        add(of("acari", "standing"), 2);
        if (level >= 0 && level < 2) {
            add(of("dignee", "standing"), 0x12);
            b.set(of.tally("venge", 7), 1);
            add(of("dacian", "standing"), -4), add("escape_cost", -4),
                add(of("brood", "standing"), -6);
        } else if (space) {
            add(of("dignee", "standing"), 4), add(of("dacian", "standing"), -2),
                add(of("brood", "standing"), -1), add("escape_cost", -4);
        }
    } else if (fought("halicot")) {
        if (base) {
            add(of("halicot", "standing"), 0xc), add("escape_cost", -4);
            b.set(of.tally("cicisbeo", 9), 1), b.set(of("cicisbeo", "f0d"), 0);
            add(of("cicisbeo", "standing"), -9);
            stage();
        } else if (space) {
            add("escape_cost", -2), add(of("halicot", "standing"), 6);
        }
    } else if (fought("jot")) {
        add(of.tally("dacian", 9), 1);
        if (base) {
            if (level == 0)
                add(of("jot", "standing"), 1);
            b.set(of.tally("venge", 12), 1);
            add(of("jot", "standing"), 2), add(of("dacian", "standing"), -2),
                add("escape_cost", -4), add(of("brood", "standing"), -6);
            stage();
        } else if (space) {
            add(of("jot", "standing"), 1), add(of("dacian", "standing"), -1),
                add(of("brood", "standing"), -1);
            b.set(of.tally("venge", 12), 1);
            add("escape_cost", -4);
        }
    } else if (fought("venge")) {
        add(of.tally("dacian", 9), 1);
        if (b.get(of("venge", "treaty")) != 0) {
            b.set(of.tally("venge", 14), 1);
            b.set(of("venge", "treaty"), 0);
        }
        if (base) {
            add(of("jot", "standing"), 2), add(of("dacian", "standing"), -2),
                add("escape_cost", -4), add(of("brood", "standing"), -2);
            stage();
        } else if (space) {
            add(of("dacian", "standing"), -1), add(of("brood", "standing"), -1),
                add("escape_cost", -4);
        }
    } else if (fought("vort")) {
        if (level >= 0 && level < 2)
            add(of("halicot", "standing"), -3), add(of("brood", "standing"), 3),
                add("escape_cost", -6);
        else if (space)
            add("escape_cost", -3);
    }
    // Whatever the species, the fight is counted, and a species with no worlds left is noted.
    add(of.tally("dacian", 10), 1);
    if (b.get("fight_counted") != 0)
        b.set(of.tally("monad", 8), 1);
    b.set("fight_counted", 1);
    clamp_standings(b, last_species);
    if (live_of_index == 0) {
        b.set(of.tally("monad", 7), 1);
        if (species == of.number("dignee"))
            return true;
    }
    return false;
}

/// Registers the first game's stock rules, by the names its data gives the species.
void add_first_game_stock_rules(hooks::species_handlers& handlers) {
    using rule = void (*)(species_bytes&, const species_vars&);
    for (const auto& [name, takes] : {std::pair<const char*, rule>{"brood", brood_takes_stock},
                                      {"cicisbeo", cicisbeo_takes_stock},
                                      {"fel", fel_takes_stock}})
        handlers.add_stock_rule(name,
                                [takes](hooks::campaign_view& view, hooks::variable_map& vars) {
                                    species_bytes bytes(vars);
                                    takes(bytes, common::species_vars_of(view));
                                });
}

} // namespace starspeed::games::originals
