// What a fight won in Hyperspeed's second, third and fourth clusters does to the species.
#include "games/hyperspeed/hyperspeed_aftermath.h"

#include "games/common/campaign/species.h"
#include "games/common/hooks/game_data.h"
#include "games/common/world/components.h"
#include "games/common/world/species_ids.h"
#include "games/hyperspeed/hyperspeed_records.h"

namespace starspeed::games::hyperspeed {

namespace {

// A fight by its level: a base or a home world is the first two, a fight in open space the other two.
bool at_base(int level) { return level == 0 || level == 1; }
bool in_space(int level) { return level == 2 || level == 3; }

constexpr const char* met_before = "fight_counted";   // (a fight has been counted before)
constexpr const char* spoken_of = "named_species";       // (the species last spoken of, less two)
constexpr const char* orders_won = "orders_won";

/// What a species' sheet works with: the records, the fight, and the changes the sheets share.
struct fight_sheet {
    hooks::campaign_view& view;
    std::map<std::string, std::int64_t>& vars;
    records r;
    int which; ///< the species' number less two
    int level;
    bool base, space;

    void add(unsigned at, int d) { r.add(at, d); }
    void set(unsigned at, int value) { r.set(at, value); }
    void flag(unsigned at) { r.set(at, 1); }
    /// The conversation's stage with the species that was fought.
    void stage() { r.set(0xcbu, vars[spoken_of] == which && r.get(0xcbu) == 1 ? 2 : 3); }
    /// The second time on, some losses weigh more.
    void after_another(unsigned at, int d) { after_another({{at, d}}); }
    void after_another(std::initializer_list<std::pair<unsigned, int>> changes) {
        if (vars[met_before] != 0)
            for (const auto& [at, d] : changes)
                add(at, d);
        vars[met_before] = 1;
    }
    void marked_if(int kind) {
        if (r.get(0xf8u) == kind)
            flag(0xfa);
    }
    /// A species' base won: the first time it is told of, after that it costs.
    void first_or_costly(unsigned told, int number) {
        if (r.get(told) == 0)
            set(0x31f, 1), set(0x325, number);
        else
            add(0x310, -4);
    }
};

// Each species' own sheet of changes, by cluster.

void brood_sheet(fight_sheet& sheet) {
    switch (sheet.view.cluster()) {
    case 2: {
        sheet.add(0x123, sheet.r.get(0x133u) == 0 ? -3 : 2);
        if (sheet.base) {
            if (sheet.level == 0)
                sheet.add(0x1, 14);
            sheet.flag(0x4aa), sheet.flag(0x44d), sheet.add(0x140, -6), sheet.add(0x1, 6),
                sheet.add(0x1d1, -4);
            sheet.stage();
        } else if (sheet.space) {
            sheet.add(0x1d1, -4);
        }
        break;
    }
    case 4: {
        if (sheet.base) {
            if (sheet.level == 1)
                sheet.add(0x1, 6);
            sheet.add(0x1, 16);
            sheet.first_or_costly(0xd, 0);
            sheet.set(0xd, 0xff);
        } else if (sheet.space) {
            sheet.add(0x310, -1), sheet.add(0x1, 2);
        }
        break;
    }
    default:
        break;
    }
}

void cicisbeo_sheet(fight_sheet& sheet) {
    switch (sheet.view.cluster()) {
    case 2: {
        sheet.add(0x437, 1), sheet.add(0xaf, 2);
        if (sheet.base) {
            if (sheet.level == 0)
                sheet.add(0x1e, 21), sheet.add(0x140, 12);
            sheet.add(0x123, -4), sheet.add(0x1e, 3), sheet.add(0x1, -2), sheet.add(0x1d1, -4),
                sheet.flag(0x4a9);
        } else if (sheet.space) {
            sheet.add(0x123, -2), sheet.add(0x1e, 4), sheet.add(0x1, -1), sheet.add(0x140, 2),
                sheet.add(0x1d1, -3);
        }
        break;
    }
    default:
        break;
    }
}

void didin_sheet(fight_sheet& sheet) {
    switch (sheet.view.cluster()) {
    case 3: {
        sheet.add(0x1d1, -3);
        if (sheet.base)
            sheet.add(0x1d1, -2);
        break;
    }
    default:
        break;
    }
}

void fel_sheet(fight_sheet& sheet) {
    switch (sheet.view.cluster()) {
    case 4: {
        sheet.set(0x4ae, 1);
        if (sheet.base) {
            sheet.first_or_costly(0x64, 3);
            sheet.set(0x64, 0xff);
            sheet.add(0x58, 12);
        } else if (sheet.space) {
            sheet.add(0x310, -1), sheet.add(0x58, 6);
        }
        break;
    }
    default:
        break;
    }
}

void stentor_sheet(fight_sheet& sheet) {
    switch (sheet.view.cluster()) {
    case 3: {
        sheet.add(0x1d1, -3);
        if (sheet.base)
            sheet.add(0x1d1, -1);
        break;
    }
    default:
        break;
    }
}

void acari_sheet(fight_sheet& sheet) {
    switch (sheet.view.cluster()) {
    case 2: {
        sheet.add(0x1e, 3), sheet.add(0x437, 1);
        if (sheet.base) {
            if (sheet.level == 0)
                sheet.add(0x140, 6);
            sheet.add(0xaf, 5), sheet.add(0x1, -2), sheet.add(0x123, -4), sheet.add(0x140, 6),
                sheet.add(0x1d1, -4), sheet.flag(0x4a9);
            sheet.stage();
        } else if (sheet.space) {
            sheet.add(0xaf, 2), sheet.add(0x1, -1), sheet.add(0x123, -2), sheet.add(0x140, 2),
                sheet.add(0x1d1, -2);
        }
        break;
    }
    case 4: {
        if (sheet.base) {
            sheet.first_or_costly(0xbb, 6);
            sheet.set(0xbb, 0xff);
            sheet.add(0xaf, 5);
        } else if (sheet.space) {
            sheet.add(0xaf, 2), sheet.add(0x310, -1);
        }
        break;
    }
    default:
        break;
    }
}

void athdal_sheet(fight_sheet& sheet) {
    switch (sheet.view.cluster()) {
    case 2: {
        if (sheet.base || sheet.space)
            sheet.add(0x1d1, -4), sheet.add(0x1e, -4);
        break;
    }
    case 3: {
        sheet.add(0x1d1, -3);
        if (sheet.base)
            sheet.add(0x1d1, -1);
        break;
    }
    default:
        break;
    }
}

void automata_sheet(fight_sheet& sheet) {
    switch (sheet.view.cluster()) {
    case 2: {
        sheet.add(0x438, 1);
        if (sheet.base) {
            sheet.flag(0x4ae), sheet.add(0x17a, 2), sheet.add(0x123, -2), sheet.add(0x1, -2),
                sheet.add(0x1d1, -4);
            sheet.stage();
        } else if (sheet.space) {
            sheet.add(0x123, -1), sheet.add(0x1, -1), sheet.add(0x1d1, -4);
            if (sheet.vars[met_before] != 0)
                sheet.flag(0x4ae);
        }
        break;
    }
    case 3: {
        sheet.add(0x1d1, -4);
        if (sheet.base)
            sheet.add(0x17a, -1), sheet.add(0x228, -3), sheet.add(0x123, -4);
        else if (sheet.space)
            sheet.add(0x228, -2), sheet.add(0x123, -1);
        break;
    }
    case 4: {
        if (sheet.base && sheet.r.get(0x1c8u) != 0)
            sheet.set(0x1c2, 1);
        break;
    }
    default:
        break;
    }
}

void balath_sheet(fight_sheet& sheet) {
    switch (sheet.view.cluster()) {
    case 2: {
        if (sheet.base)
            sheet.add(0x1d1, -4);
        else if (sheet.space)
            sheet.add(0x1d1, -3);
        break;
    }
    case 3: {
        sheet.add(0x1d1, -2);
        break;
    }
    default:
        break;
    }
}

void dacian_sheet(fight_sheet& sheet) {
    switch (sheet.view.cluster()) {
    case 2: {
        if (sheet.base) {
            sheet.flag(0x44d), sheet.flag(0x4aa), sheet.add(0x140, -6), sheet.add(0x123, 12),
                sheet.add(0x1d1, -4), sheet.add(0x1, 6);
            sheet.stage();
        } else if (sheet.level == 3) {
            if (sheet.vars[met_before] != 0)
                sheet.add(0x123, 6);
            sheet.vars[met_before] = 1;
            sheet.add(0x1d1, -3);
        }
        break;
    }
    case 3: {
        sheet.add(0x228, 2), sheet.add(0x1d1, -3);
        if (sheet.base) {
            if (sheet.level == 1)
                sheet.marked_if(1);
            sheet.add(0x1d1, -1), sheet.add(0x123, 12);
            if (sheet.r.get(0xf7u) != 0)
                sheet.add(0x17a, 1);
            sheet.marked_if(4);
        } else if (sheet.level == 2) {
            sheet.marked_if(1);
        } else if (sheet.level == 3) {
            sheet.marked_if(1);
            sheet.after_another(0x123, 6);
        }
        break;
    }
    default:
        break;
    }
}

void dignee_sheet(fight_sheet& sheet) {
    switch (sheet.view.cluster()) {
    case 2: {
        sheet.add(0x1e, 3), sheet.add(0x437, 1), sheet.add(0xaf, 2);
        if (sheet.base)
            sheet.add(0x140, 18), sheet.flag(0x4a9), sheet.add(0x123, -4), sheet.add(0x1d1, -4),
                sheet.add(0x1, -6);
        else if (sheet.space)
            sheet.add(0x140, 4), sheet.add(0x123, -2), sheet.add(0x1, -1), sheet.add(0x1d1, -4);
        break;
    }
    default:
        break;
    }
}

void halicot_sheet(fight_sheet& sheet) {
    switch (sheet.view.cluster()) {
    case 2: {
        if (sheet.base) {
            sheet.add(0x15d, 12), sheet.add(0x1d1, -4), sheet.flag(0x369), sheet.r.set(0x2au, 0),
                sheet.add(0x1e, -9);
            sheet.stage();
        } else if (sheet.space) {
            sheet.add(0x1d1, -2), sheet.add(0x15d, 6);
        }
        break;
    }
    case 4: {
        sheet.set(0x4ae, 1);
        if (sheet.base) {
            sheet.first_or_costly(0x169, 0xc);
            sheet.set(0x169, 0xff);
        } else if (sheet.space) {
            sheet.add(0x310, -1), sheet.add(0x15d, 6);
        }
        break;
    }
    default:
        break;
    }
}

void jot_sheet(fight_sheet& sheet) {
    switch (sheet.view.cluster()) {
    case 2: {
        sheet.add(0x438, 1);
        if (sheet.base) {
            if (sheet.level == 0)
                sheet.add(0x17a, 1);
            sheet.flag(0x4ae), sheet.add(0x17a, 2), sheet.add(0x123, -2), sheet.add(0x1d1, -4),
                sheet.add(0x1, -6);
            sheet.stage();
        } else if (sheet.space) {
            sheet.add(0x17a, 1), sheet.add(0x123, -1), sheet.add(0x1, -1), sheet.flag(0x4ae),
                sheet.add(0x1d1, -4);
        }
        break;
    }
    case 3: {
        sheet.add(0x123, -3), sheet.add(0x228, 2), sheet.add(0x1d1, -4);
        if (sheet.base) {
            if (sheet.level == 1) {
                sheet.add(0x17a, 2);
                sheet.marked_if(2);
            }
            sheet.add(0x17a, 1);
            sheet.marked_if(5);
        } else if (sheet.space) {
            sheet.add(0x17a, 1);
            sheet.marked_if(2);
        }
        break;
    }
    default:
        break;
    }
}

void venge_sheet(fight_sheet& sheet) {
    switch (sheet.view.cluster()) {
    case 2: {
        sheet.add(0x438, 1);
        if (sheet.r.get(0x1bbu) != 0)
            sheet.flag(0x4b0), sheet.r.set(0x1bbu, 0);
        if (sheet.base) {
            sheet.add(0x17a, 2), sheet.add(0x123, -2), sheet.add(0x1d1, -4), sheet.add(0x1, -2);
            sheet.stage();
        } else if (sheet.space) {
            sheet.add(0x123, -1), sheet.add(0x1, -1), sheet.add(0x1d1, -4);
        }
        break;
    }
    case 4: {
        if (sheet.base) {
            sheet.first_or_costly(0x1c5, 0xf);
            sheet.set(0x1c5, 0xff);
        } else if (sheet.space) {
            sheet.add(0x310, -1), sheet.set(0x4a4, 1);
        }
        break;
    }
    default:
        break;
    }
}

void vort_sheet(fight_sheet& sheet) {
    switch (sheet.view.cluster()) {
    case 2: {
        if (sheet.base)
            sheet.add(0x15d, -3), sheet.add(0x1, 3), sheet.add(0x1d1, -6);
        else if (sheet.space)
            sheet.add(0x1d1, -3);
        break;
    }
    case 3: {
        sheet.add(0x1d1, -4);
        if (sheet.base)
            sheet.add(0x1d1, -2);
        break;
    }
    default:
        break;
    }
}

void blephar_sheet(fight_sheet& sheet) {
    switch (sheet.view.cluster()) {
    case 3: {
        sheet.add(0x1ee, 1), sheet.add(0x1d1, -2);
        if (sheet.base)
            sheet.add(0x1d1, -2);
        break;
    }
    default:
        break;
    }
}

void vitagen_sheet(fight_sheet& sheet) {
    switch (sheet.view.cluster()) {
    case 3: {
        sheet.add(0x1d1, -4);
        if (sheet.base) {
            if (sheet.level == 1)
                sheet.marked_if(3);
            sheet.add(0x228, 6);
            if (sheet.r.get(0xf7u) != 0)
                sheet.add(0x17a, 1);
            sheet.marked_if(6);
        } else if (sheet.space) {
            sheet.add(0x228, 3);
            sheet.marked_if(3);
        }
        break;
    }
    default:
        break;
    }
}

void thoth_sheet(fight_sheet& sheet) {
    switch (sheet.view.cluster()) {
    case 3: {
        sheet.add(0x228, -1), sheet.add(0x1d1, -4);
        if (sheet.base)
            sheet.add(0x245, 6);
        else if (sheet.space)
            sheet.add(0x245, 3);
        break;
    }
    case 4: {
        if (sheet.base) {
            sheet.add(0x245, 6);
            sheet.first_or_costly(0x251, 0x14);
            sheet.set(0x251, 0xff);
        } else if (sheet.space) {
            sheet.after_another({{0x245, 3}});
            sheet.add(0x310, -1);
        }
        break;
    }
    default:
        break;
    }
}

void trajan_sheet(fight_sheet& sheet) {
    switch (sheet.view.cluster()) {
    case 3: {
        sheet.add(0x1d1, -2);
        if (sheet.base) {
            if (sheet.level == 0)
                sheet.add(0x262, 8);
            sheet.add(0x262, 4), sheet.add(0x1d1, -2);
        } else if (sheet.space) {
            sheet.add(0x262, 2);
        }
        break;
    }
    case 4: {
        if (sheet.base) {
            if (sheet.level == 1)
                sheet.add(0x262, 4);
            sheet.add(0x262, 8);
            sheet.first_or_costly(0x26f, 0x15);
            sheet.set(0x26f, 0xff);
        } else if (sheet.space) {
            sheet.add(0x262, 2), sheet.add(0x310, -1);
        }
        break;
    }
    default:
        break;
    }
}

void vorc_sheet(fight_sheet& sheet) {
    switch (sheet.view.cluster()) {
    case 3: {
        auto& world = sheet.view.world();
        star_system_info* here = nullptr;
        for (const auto p : world.view<player_tag, location>()) {
            const auto at = world.get<location>(p).system;
            if (world.valid(at))
                here = world.try_get<star_system_info>(at);
        }
        // The first fight at a Vorc world they are not yet known from: it is marked, and a second
        // such mark makes them known (their colonies' time starts now).
        if (here && here->trailer[4] == 0 && sheet.r.get(0x28bu) == 0) {
            if (sheet.base) {
                here->trailer[4] = 1;
                int marked = 0;
                for (const auto e : world.view<star_system_info>()) {
                    const auto& s = world.get<star_system_info>(e);
                    marked += s.species == sheet.view.species_of("vorc") && s.trailer[4] != 0;
                }
                if (marked > 1) {
                    sheet.flag(0x28b);
                    sheet.vars["c3.vorc"] = sheet.vars["score.total"];
                }
            }
            return;
        }
        sheet.add(0x228, -1), sheet.add(0x1d1, -2);
        if (sheet.base)
            sheet.add(0x123, -3), sheet.add(0x1d1, -2);
        else if (sheet.space)
            sheet.add(0x123, -1);
        break;
    }
    case 4: {
        if (sheet.base) {
            sheet.set(0x54b, 1), sheet.add(0x310, 2);
            if (sheet.r.get(0x1c9u) != 0)
                sheet.set(0x1c3, 1);
        } else if (sheet.space) {
            sheet.after_another({{0x310, 1}});
        }
        break;
    }
    default:
        break;
    }
}

void zor_sheet(fight_sheet& sheet) {
    switch (sheet.view.cluster()) {
    case 3: {
        sheet.add(0x228, -1), sheet.add(0x1d1, -3);
        if (sheet.base)
            sheet.add(0x29c, 6), sheet.add(0x1d1, -1);
        else if (sheet.space)
            sheet.add(0x29c, 2);
        break;
    }
    case 4: {
        if (sheet.base) {
            sheet.add(0x29c, 6), sheet.add(0x310, 2);
            if (sheet.r.get(0x1cau) != 0)
                sheet.set(0x1c4, 1);
        } else if (sheet.space) {
            sheet.after_another({{0x310, 1}, {0x29c, 2}});
        }
        break;
    }
    default:
        break;
    }
}

void collector_sheet(fight_sheet& sheet) {
    switch (sheet.view.cluster()) {
    case 4: {
        if (sheet.base)
            ++sheet.vars[orders_won];
        break;
    }
    default:
        break;
    }
}

void moonchi_sheet(fight_sheet& sheet) {
    switch (sheet.view.cluster()) {
    case 4: {
        sheet.set(0x4ae, 1);
        if (sheet.base) {
            sheet.add(0x2d6, 6);
            sheet.first_or_costly(0x2e3, 0x19);
        } else if (sheet.space) {
            sheet.add(0x2d6, 3), sheet.add(0x310, -1);
        }
        break;
    }
    default:
        break;
    }
}

void rill_sheet(fight_sheet& sheet) {
    switch (sheet.view.cluster()) {
    case 4: {
        if (sheet.base)
            sheet.add(0x310, 2);
        else if (sheet.space)
            sheet.after_another({{0x310, 1}});
        break;
    }
    default:
        break;
    }
}

void zeveult_sheet(fight_sheet& sheet) {
    switch (sheet.view.cluster()) {
    case 4: {
        if (sheet.level == 2 || sheet.level == 3) {
            sheet.add(0x310, 2), sheet.add(0x2d6, -1), sheet.add(0x1, -1);
        } else {
            if (sheet.level == 1)
                sheet.add(0x310, 6), sheet.add(0x32d, 1), sheet.add(0x29c, 2);
            if (sheet.base)
                sheet.add(0x29c, 2), sheet.set(0x4a9, 1), sheet.add(0x1, -3), sheet.add(0x2d6, -3);
        }
        break;
    }
    default:
        break;
    }
}

void archzeveult_sheet(fight_sheet& sheet) {
    switch (sheet.view.cluster()) {
    case 4: {
        sheet.add(0x31e, 1);
        if (sheet.level == 0)
            sheet.add(0x29c, 2);
        break;
    }
    default:
        break;
    }
}

/// Runs the species' own sheet, if it has one.
void own_sheet(hooks::campaign_view& view, std::map<std::string, std::int64_t>& /*vars*/, int which,
               int level, const hooks::species_handlers::aftermath* own) {
    if (own)
        (*own)(view, which + 2, level);
}

/// What ends the second and third clusters' sheets, whatever the species: the fight is counted, a
/// species with no world left is noted (one species' end mends the ship), and the standings are
/// kept in range.
void count_and_close(hooks::campaign_view& view, std::map<std::string, std::int64_t>& vars,
                     int which, bool& mend) {
    records r(vars);
    auto& met = vars[met_before];
    r.add(0x439u, 1);
    if (met != 0)
        r.set(0x493u, 1);
    met = 1;
    if (view.live_worlds(which + 2) == 0) {
        r.set(0x492u, 1);
        if (which + first_alien_species == view.species_of("balath"))
            mend = true;
    }
    common::species_bytes bytes(vars);
    common::clamp_standings(bytes, view.data().last_species());
}

/// The second cluster. `which` is the species' number less two.
void second_cluster_fight(hooks::campaign_view& view, std::map<std::string, std::int64_t>& vars,
                          int which, int level, bool& mend,
                          const hooks::species_handlers::aftermath* own) {
    if (which + first_alien_species == view.species_of("monad"))
        return;
    own_sheet(view, vars, which, level, own);
    count_and_close(view, vars, which, mend);
}

/// The third cluster. `which` is the species' number less two.
void third_cluster_fight(hooks::campaign_view& view, std::map<std::string, std::int64_t>& vars,
                         int which, int level, bool& mend,
                         const hooks::species_handlers::aftermath* own) {
    if (which + first_alien_species == view.species_of("monad"))
        return;
    records r(vars);
    if (view.live_worlds(view.species_of("dacian")) == 0)
        r.set(0x12fu, 0);
    const bool base = at_base(level);
    own_sheet(view, vars, which, level, own);
    // Whatever the species, the fight is counted.
    if (base)
        r.set(0xcbu, vars[spoken_of] == which && r.get(0xcbu) == 1 ? 2 : 3);
    count_and_close(view, vars, which, mend);
}

/// The fourth cluster, first: the worlds and species that have gone, and whether the fight was the one ordered.
void fourth_cluster_orders(hooks::campaign_view& view, std::map<std::string, std::int64_t>& vars,
                           int which, int level, const std::vector<std::string>& names) {
    records r(vars);
    auto flags = [&](std::initializer_list<unsigned> at) {
        for (const unsigned a : at)
            r.set(a, 1);
    };
    auto& world = view.world();
    if (view.live_worlds(view.species_of("zeveult")) == 0 || r.get(0xf5u) != 0)
        flags({0xbb, 0x64, 0x169, 0xf9});
    if (view.live_worlds(view.species_of("archzeveult")) == 0)
        flags({0xd, 0x26f, 0x1c1, 0x251, 0x2e3});
    if (view.live_worlds(view.species_of("rill")) == 0)
        flags({0xd, 0x26f, 0x1c1});
    if (view.live_worlds(view.species_of("zor")) == 0)
        flags({0x251});
    // The world the ship is at.
    std::string here;
    for (const auto p : world.view<player_tag, location>()) {
        const auto at = world.get<location>(p).system;
        if (world.valid(at))
            if (const auto* s = world.try_get<star_system_info>(at))
                here = s->name;
    }
    auto at_world = [&](std::size_t i) { return i < names.size() && here == names[i]; };
    if (at_world(0) || at_world(1) || at_world(2))
        flags({0x31d});
    if (at_world(3))
        flags({0xbb});
    if (at_world(4))
        flags({0x64});
    if (at_world(5)) {
        flags({0x169});
        if (r.get(0x16au) == 0)
            r.add(0x15du, -12), r.set(0x16au, 1);
    }
    if (at_world(6)) {
        flags({0xd});
        if (r.get(0xeu) == 0)
            r.add(0x1u, -12), r.set(0xeu, 1);
    }
    if (at_world(7))
        flags({0x26f});
    if (at_world(8))
        flags({0x1c1, 0x4aa});
    if (at_world(9))
        flags({0x251});
    if (r.get(0x2e3u) == 0 && names.size() > 11) {
        int taken = 0;
        for (const auto e : world.view<star_system_info>()) {
            const auto& s = world.get<star_system_info>(e);
            taken += s.species == view.species_of("vorc") &&
                     (s.name == names[10] || s.name == names[11]) && s.trailer[3] == 1;
        }
        if (taken > 1)
            flags({0x2e3});
    }
    const bool ordered = r.get(0x321u) == which;
    if (at_base(level))
        flags({ordered && r.get(0x322u) == 6 ? 0x5c8u : 0x5c5u});
    else if (in_space(level))
        flags({ordered && r.get(0x322u) == 0 ? 0x5c7u : 0x5c4u});
}

/// The fourth cluster: each species' own sheet of changes.
void fourth_cluster_fight(hooks::campaign_view& view, std::map<std::string, std::int64_t>& vars,
                          int which, int level, const std::vector<std::string>& names,
                          const hooks::species_handlers::aftermath* own) {
    fourth_cluster_orders(view, vars, which, level, names);
    own_sheet(view, vars, which, level, own);
    common::species_bytes bytes(vars);
    common::clamp_standings(bytes, view.data().last_species());
}

/// A species' sheet, run over the campaign's records.
void run_sheet(void (*own)(fight_sheet&), hooks::campaign_view& view, int species, int level) {
    auto& vars = view.vars();
    fight_sheet sheet{view,  vars,           records(vars),  species - 2,
                      level, at_base(level), in_space(level)};
    own(sheet);
}

} // namespace

void add_aftermath_sheets(hooks::species_handlers& handlers) {
    handlers.add_aftermath("brood",
                           [](hooks::campaign_view& view, hooks::species_number species,
                              int level) { run_sheet(brood_sheet, view, species, level); });
    handlers.add_aftermath("cicisbeo",
                           [](hooks::campaign_view& view, hooks::species_number species,
                              int level) { run_sheet(cicisbeo_sheet, view, species, level); });
    handlers.add_aftermath("didin",
                           [](hooks::campaign_view& view, hooks::species_number species,
                              int level) { run_sheet(didin_sheet, view, species, level); });
    handlers.add_aftermath("fel", [](hooks::campaign_view& view, hooks::species_number species,
                                     int level) { run_sheet(fel_sheet, view, species, level); });
    handlers.add_aftermath("stentor",
                           [](hooks::campaign_view& view, hooks::species_number species,
                              int level) { run_sheet(stentor_sheet, view, species, level); });
    handlers.add_aftermath("acari",
                           [](hooks::campaign_view& view, hooks::species_number species,
                              int level) { run_sheet(acari_sheet, view, species, level); });
    handlers.add_aftermath("athdal",
                           [](hooks::campaign_view& view, hooks::species_number species,
                              int level) { run_sheet(athdal_sheet, view, species, level); });
    handlers.add_aftermath("automata",
                           [](hooks::campaign_view& view, hooks::species_number species,
                              int level) { run_sheet(automata_sheet, view, species, level); });
    handlers.add_aftermath("balath",
                           [](hooks::campaign_view& view, hooks::species_number species,
                              int level) { run_sheet(balath_sheet, view, species, level); });
    handlers.add_aftermath("dacian",
                           [](hooks::campaign_view& view, hooks::species_number species,
                              int level) { run_sheet(dacian_sheet, view, species, level); });
    handlers.add_aftermath("dignee",
                           [](hooks::campaign_view& view, hooks::species_number species,
                              int level) { run_sheet(dignee_sheet, view, species, level); });
    handlers.add_aftermath("halicot",
                           [](hooks::campaign_view& view, hooks::species_number species,
                              int level) { run_sheet(halicot_sheet, view, species, level); });
    handlers.add_aftermath("jot", [](hooks::campaign_view& view, hooks::species_number species,
                                     int level) { run_sheet(jot_sheet, view, species, level); });
    handlers.add_aftermath("venge",
                           [](hooks::campaign_view& view, hooks::species_number species,
                              int level) { run_sheet(venge_sheet, view, species, level); });
    handlers.add_aftermath("vort", [](hooks::campaign_view& view, hooks::species_number species,
                                      int level) { run_sheet(vort_sheet, view, species, level); });
    handlers.add_aftermath("blephar",
                           [](hooks::campaign_view& view, hooks::species_number species,
                              int level) { run_sheet(blephar_sheet, view, species, level); });
    handlers.add_aftermath("vitagen",
                           [](hooks::campaign_view& view, hooks::species_number species,
                              int level) { run_sheet(vitagen_sheet, view, species, level); });
    handlers.add_aftermath("thoth",
                           [](hooks::campaign_view& view, hooks::species_number species,
                              int level) { run_sheet(thoth_sheet, view, species, level); });
    handlers.add_aftermath("trajan",
                           [](hooks::campaign_view& view, hooks::species_number species,
                              int level) { run_sheet(trajan_sheet, view, species, level); });
    handlers.add_aftermath("vorc", [](hooks::campaign_view& view, hooks::species_number species,
                                      int level) { run_sheet(vorc_sheet, view, species, level); });
    handlers.add_aftermath("zor", [](hooks::campaign_view& view, hooks::species_number species,
                                     int level) { run_sheet(zor_sheet, view, species, level); });
    handlers.add_aftermath("collector",
                           [](hooks::campaign_view& view, hooks::species_number species,
                              int level) { run_sheet(collector_sheet, view, species, level); });
    handlers.add_aftermath("moonchi",
                           [](hooks::campaign_view& view, hooks::species_number species,
                              int level) { run_sheet(moonchi_sheet, view, species, level); });
    handlers.add_aftermath("rill", [](hooks::campaign_view& view, hooks::species_number species,
                                      int level) { run_sheet(rill_sheet, view, species, level); });
    handlers.add_aftermath("zeveult",
                           [](hooks::campaign_view& view, hooks::species_number species,
                              int level) { run_sheet(zeveult_sheet, view, species, level); });
    handlers.add_aftermath("archzeveult",
                           [](hooks::campaign_view& view, hooks::species_number species,
                              int level) { run_sheet(archzeveult_sheet, view, species, level); });
}

bool fight_aftermath(hooks::campaign_view& view, int species, int level,
                     const std::vector<std::string>& fourth_names,
                     const hooks::species_handlers& handlers) {
    auto& vars = view.vars();
    const int which = species - 2;
    bool mend = false;
    const auto* const traits = view.traits(species);
    const auto* const own = traits ? handlers.find_aftermath(traits->aftermath) : nullptr;
    switch (view.cluster()) {
    case 2:
        second_cluster_fight(view, vars, which, level, mend, own);
        break;
    case 3:
        third_cluster_fight(view, vars, which, level, mend, own);
        break;
    case 4:
        fourth_cluster_fight(view, vars, which, level, fourth_names, own);
        break;
    default: break;
    }
    return mend;
}

} // namespace starspeed::games::hyperspeed
