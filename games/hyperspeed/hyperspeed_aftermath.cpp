// What a fight won in Hyperspeed's second, third and fourth clusters does to the species.
#include "games/hyperspeed/hyperspeed_aftermath.h"

#include "games/common/campaign/species.h"
#include "games/common/hooks/game_data.h"
#include "games/common/world/components.h"
#include "games/hyperspeed/hyperspeed_records.h"

namespace starspeed::games::hyperspeed {

namespace {

// A fight by its level: a base or a home world is the first two, a fight in open space the other two.
bool at_base(int level) { return level == 0 || level == 1; }
bool in_space(int level) { return level == 2 || level == 3; }

constexpr const char* met_before = "fight_counted";   // (a fight has been counted before)
constexpr const char* spoken_of = "named_species";       // (the species last spoken of, less two)
constexpr const char* orders_won = "orders_won";

/// What ends the second and third clusters' sheets, whatever the species: the fight is counted, a species with no world
/// left is noted (one species' end mends the ship), and the standings are kept in range.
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
        if (which == 9)
            mend = true;
    }
    common::species_bytes bytes(vars);
    common::clamp_standings(bytes, view.data().last_species());
}

/// The second cluster. `which` is the species' number less two.
void second_cluster_fight(hooks::campaign_view& view, std::map<std::string, std::int64_t>& vars,
                          int which, int level, bool& mend) {
    if (which == 0xe)
        return;
    records r(vars);
    auto add = [&](unsigned at, int d) { r.add(at, d); };
    auto flag = [&](unsigned at) { r.set(at, 1); };
    auto& met = vars[met_before];
    // The conversation's stage with the species that was fought.
    auto stage = [&] { r.set(0xcbu, vars[spoken_of] == which && r.get(0xcbu) == 1 ? 2 : 3); };
    const bool base = at_base(level), space = in_space(level);
    switch (which) {
    case 0:
        add(0x123, r.get(0x133u) == 0 ? -3 : 2);
        if (base) {
            if (level == 0)
                add(0x1, 14);
            flag(0x4aa), flag(0x44d), add(0x140, -6), add(0x1, 6), add(0x1d1, -4);
            stage();
        } else if (space) {
            add(0x1d1, -4);
        }
        break;
    case 1:
        add(0x437, 1), add(0xaf, 2);
        if (base) {
            if (level == 0)
                add(0x1e, 21), add(0x140, 12);
            add(0x123, -4), add(0x1e, 3), add(0x1, -2), add(0x1d1, -4), flag(0x4a9);
        } else if (space) {
            add(0x123, -2), add(0x1e, 4), add(0x1, -1), add(0x140, 2), add(0x1d1, -3);
        }
        break;
    case 6:
        add(0x1e, 3), add(0x437, 1);
        if (base) {
            if (level == 0)
                add(0x140, 6);
            add(0xaf, 5), add(0x1, -2), add(0x123, -4), add(0x140, 6), add(0x1d1, -4), flag(0x4a9);
            stage();
        } else if (space) {
            add(0xaf, 2), add(0x1, -1), add(0x123, -2), add(0x140, 2), add(0x1d1, -2);
        }
        break;
    case 7:
        if (base || space)
            add(0x1d1, -4), add(0x1e, -4);
        break;
    case 8:
        add(0x438, 1);
        if (base) {
            flag(0x4ae), add(0x17a, 2), add(0x123, -2), add(0x1, -2), add(0x1d1, -4);
            stage();
        } else if (space) {
            add(0x123, -1), add(0x1, -1), add(0x1d1, -4);
            if (met != 0)
                flag(0x4ae);
        }
        break;
    case 9:
        if (base)
            add(0x1d1, -4);
        else if (space)
            add(0x1d1, -3);
        break;
    case 10:
        if (base) {
            flag(0x44d), flag(0x4aa), add(0x140, -6), add(0x123, 12), add(0x1d1, -4), add(0x1, 6);
            stage();
        } else if (level == 3) {
            if (met != 0)
                add(0x123, 6);
            met = 1;
            add(0x1d1, -3);
        }
        break;
    case 11:
        add(0x1e, 3), add(0x437, 1), add(0xaf, 2);
        if (base)
            add(0x140, 18), flag(0x4a9), add(0x123, -4), add(0x1d1, -4), add(0x1, -6);
        else if (space)
            add(0x140, 4), add(0x123, -2), add(0x1, -1), add(0x1d1, -4);
        break;
    case 12:
        if (base) {
            add(0x15d, 12), add(0x1d1, -4), flag(0x369), r.set(0x2au, 0), add(0x1e, -9);
            stage();
        } else if (space) {
            add(0x1d1, -2), add(0x15d, 6);
        }
        break;
    case 13:
        add(0x438, 1);
        if (base) {
            if (level == 0)
                add(0x17a, 1);
            flag(0x4ae), add(0x17a, 2), add(0x123, -2), add(0x1d1, -4), add(0x1, -6);
            stage();
        } else if (space) {
            add(0x17a, 1), add(0x123, -1), add(0x1, -1), flag(0x4ae), add(0x1d1, -4);
        }
        break;
    case 15:
        add(0x438, 1);
        if (r.get(0x1bbu) != 0)
            flag(0x4b0), r.set(0x1bbu, 0);
        if (base) {
            add(0x17a, 2), add(0x123, -2), add(0x1d1, -4), add(0x1, -2);
            stage();
        } else if (space) {
            add(0x123, -1), add(0x1, -1), add(0x1d1, -4);
        }
        break;
    case 16:
        if (base)
            add(0x15d, -3), add(0x1, 3), add(0x1d1, -6);
        else if (space)
            add(0x1d1, -3);
        break;
    default:
        break;
    }
    count_and_close(view, vars, which, mend);
}

/// The third cluster. `which` is the species' number less two.
void third_cluster_fight(hooks::campaign_view& view, std::map<std::string, std::int64_t>& vars,
                         int which, int level, bool& mend) {
    if (which == 0xe)
        return;
    records r(vars);
    auto add = [&](unsigned at, int d) { r.add(at, d); };
    auto flag = [&](unsigned at) { r.set(at, 1); };
    // The second time on, some losses weigh more.
    auto after_another = [&](unsigned at, int d) {
        if (vars[met_before] != 0)
            add(at, d);
        vars[met_before] = 1;
    };
    auto marked_if = [&](int kind) {
        if (r.get(0xf8u) == kind)
            flag(0xfa);
    };
    if (view.live_worlds(0xc) == 0)
        r.set(0x12fu, 0);
    const bool base = at_base(level), space = in_space(level);
    switch (which - 2) {
    case 0:
        add(0x1d1, -3);
        if (base)
            add(0x1d1, -2);
        break;
    case 3:
    case 5:
        add(0x1d1, -3);
        if (base)
            add(0x1d1, -1);
        break;
    case 6:
        add(0x1d1, -4);
        if (base)
            add(0x17a, -1), add(0x228, -3), add(0x123, -4);
        else if (space)
            add(0x228, -2), add(0x123, -1);
        break;
    case 7:
        add(0x1d1, -2);
        break;
    case 8:
        add(0x228, 2), add(0x1d1, -3);
        if (base) {
            if (level == 1)
                marked_if(1);
            add(0x1d1, -1), add(0x123, 12);
            if (r.get(0xf7u) != 0)
                add(0x17a, 1);
            marked_if(4);
        } else if (level == 2) {
            marked_if(1);
        } else if (level == 3) {
            marked_if(1);
            after_another(0x123, 6);
        }
        break;
    case 11:
        add(0x123, -3), add(0x228, 2), add(0x1d1, -4);
        if (base) {
            if (level == 1) {
                add(0x17a, 2);
                marked_if(2);
            }
            add(0x17a, 1);
            marked_if(5);
        } else if (space) {
            add(0x17a, 1);
            marked_if(2);
        }
        break;
    case 14:
        add(0x1d1, -4);
        if (base)
            add(0x1d1, -2);
        break;
    case 15:
        add(0x1ee, 1), add(0x1d1, -2);
        if (base)
            add(0x1d1, -2);
        break;
    case 17:
        add(0x1d1, -4);
        if (base) {
            if (level == 1)
                marked_if(3);
            add(0x228, 6);
            if (r.get(0xf7u) != 0)
                add(0x17a, 1);
            marked_if(6);
        } else if (space) {
            add(0x228, 3);
            marked_if(3);
        }
        break;
    case 18:
        add(0x228, -1), add(0x1d1, -4);
        if (base)
            add(0x245, 6);
        else if (space)
            add(0x245, 3);
        break;
    case 19:
        add(0x1d1, -2);
        if (base) {
            if (level == 0)
                add(0x262, 8);
            add(0x262, 4), add(0x1d1, -2);
        } else if (space) {
            add(0x262, 2);
        }
        break;
    case 20: {
        auto& world = view.world();
        star_system_info* here = nullptr;
        for (const auto p : world.view<player_tag, location>()) {
            const auto at = world.get<location>(p).system;
            if (world.valid(at))
                here = world.try_get<star_system_info>(at);
        }
        // The first fight at a Vorc world they are not yet known from: it is marked, and a second such mark makes
        // them known (their colonies' time starts now).
        if (here && here->trailer[4] == 0 && r.get(0x28bu) == 0) {
            if (base) {
                here->trailer[4] = 1;
                int marked = 0;
                for (const auto e : world.view<star_system_info>()) {
                    const auto& s = world.get<star_system_info>(e);
                    marked += s.species == 0x18 && s.trailer[4] != 0;
                }
                if (marked > 1) {
                    flag(0x28b);
                    vars["c3.vorc"] = vars["score.total"];
                }
            }
            break;
        }
        add(0x228, -1), add(0x1d1, -2);
        if (base)
            add(0x123, -3), add(0x1d1, -2);
        else if (space)
            add(0x123, -1);
        break;
    }
    case 21:
        add(0x228, -1), add(0x1d1, -3);
        if (base)
            add(0x29c, 6), add(0x1d1, -1);
        else if (space)
            add(0x29c, 2);
        break;
    default:
        break;
    }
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
    if (view.live_worlds(0x1d) == 0 || r.get(0xf5u) != 0)
        flags({0xbb, 0x64, 0x169, 0xf9});
    if (view.live_worlds(0x1e) == 0)
        flags({0xd, 0x26f, 0x1c1, 0x251, 0x2e3});
    if (view.live_worlds(0x1c) == 0)
        flags({0xd, 0x26f, 0x1c1});
    if (view.live_worlds(0x19) == 0)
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
            taken += s.species == 0x18 && (s.name == names[10] || s.name == names[11]) && s.trailer[3] == 1;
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
                          int which, int level, const std::vector<std::string>& names) {
    fourth_cluster_orders(view, vars, which, level, names);
    records r(vars);
    auto add = [&](unsigned at, int d) { r.add(at, d); };
    auto set = [&](unsigned at, int v) { r.set(at, v); };
    auto after_another = [&](std::initializer_list<std::pair<unsigned, int>> changes) {
        if (vars[met_before] != 0)
            for (const auto& [at, d] : changes)
                add(at, d);
        vars[met_before] = 1;
    };
    // A species' base won: the first time it is told of, after that it costs.
    auto first_or_costly = [&](unsigned told, int number) {
        if (r.get(told) == 0)
            set(0x31f, 1), set(0x325, number);
        else
            add(0x310, -4);
    };
    const bool base = at_base(level), space = in_space(level);
    switch (which) {
    case 0:
        if (base) {
            if (level == 1)
                add(0x1, 6);
            add(0x1, 16);
            first_or_costly(0xd, 0);
            set(0xd, 0xff);
        } else if (space) {
            add(0x310, -1), add(0x1, 2);
        }
        break;
    case 3:
        set(0x4ae, 1);
        if (base) {
            first_or_costly(0x64, 3);
            set(0x64, 0xff);
            add(0x58, 12);
        } else if (space) {
            add(0x310, -1), add(0x58, 6);
        }
        break;
    case 6:
        if (base) {
            first_or_costly(0xbb, 6);
            set(0xbb, 0xff);
            add(0xaf, 5);
        } else if (space) {
            add(0xaf, 2), add(0x310, -1);
        }
        break;
    case 8:
        if (base && r.get(0x1c8u) != 0)
            set(0x1c2, 1);
        break;
    case 12:
        set(0x4ae, 1);
        if (base) {
            first_or_costly(0x169, 0xc);
            set(0x169, 0xff);
        } else if (space) {
            add(0x310, -1), add(0x15d, 6);
        }
        break;
    case 15:
        if (base) {
            first_or_costly(0x1c5, 0xf);
            set(0x1c5, 0xff);
        } else if (space) {
            add(0x310, -1), set(0x4a4, 1);
        }
        break;
    case 20:
        if (base) {
            add(0x245, 6);
            first_or_costly(0x251, 0x14);
            set(0x251, 0xff);
        } else if (space) {
            after_another({{0x245, 3}});
            add(0x310, -1);
        }
        break;
    case 21:
        if (base) {
            if (level == 1)
                add(0x262, 4);
            add(0x262, 8);
            first_or_costly(0x26f, 0x15);
            set(0x26f, 0xff);
        } else if (space) {
            add(0x262, 2), add(0x310, -1);
        }
        break;
    case 22:
        if (base) {
            set(0x54b, 1), add(0x310, 2);
            if (r.get(0x1c9u) != 0)
                set(0x1c3, 1);
        } else if (space) {
            after_another({{0x310, 1}});
        }
        break;
    case 23:
        if (base) {
            add(0x29c, 6), add(0x310, 2);
            if (r.get(0x1cau) != 0)
                set(0x1c4, 1);
        } else if (space) {
            after_another({{0x310, 1}, {0x29c, 2}});
        }
        break;
    case 24:
        if (base)
            ++vars[orders_won];
        break;
    case 25:
        set(0x4ae, 1);
        if (base) {
            add(0x2d6, 6);
            first_or_costly(0x2e3, 0x19);
        } else if (space) {
            add(0x2d6, 3), add(0x310, -1);
        }
        break;
    case 26:
        if (base)
            add(0x310, 2);
        else if (space)
            after_another({{0x310, 1}});
        break;
    case 27:
        if (level == 2 || level == 3) {
            add(0x310, 2), add(0x2d6, -1), add(0x1, -1);
        } else {
            if (level == 1)
                add(0x310, 6), add(0x32d, 1), add(0x29c, 2);
            if (base)
                add(0x29c, 2), set(0x4a9, 1), add(0x1, -3), add(0x2d6, -3);
        }
        break;
    case 28:
        add(0x31e, 1);
        if (level == 0)
            add(0x29c, 2);
        break;
    default:
        break;
    }
    common::species_bytes bytes(vars);
    common::clamp_standings(bytes, view.data().last_species());
}

} // namespace

bool fight_aftermath(hooks::campaign_view& view, int species, int level,
                     const std::vector<std::string>& fourth_names) {
    auto& vars = view.vars();
    const int which = species - 2;
    bool mend = false;
    switch (view.cluster()) {
    case 2:
        second_cluster_fight(view, vars, which, level, mend);
        break;
    case 3:
        third_cluster_fight(view, vars, which, level, mend);
        break;
    case 4:
        fourth_cluster_fight(view, vars, which, level, fourth_names);
        break;
    default: break;
    }
    return mend;
}

} // namespace starspeed::games::hyperspeed
