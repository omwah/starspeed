#include "games/originals/events.h"

#include "games/common/campaign/campaign_view_adapter.h"
#include "games/common/campaign/species.h"
#include "games/common/campaign/species_vars_of.h"
#include "games/common/flight/flight_math.h"
#include "games/common/world/components.h"
#include "games/common/world/species_ids.h"

#include <algorithm>
#include <cstdint>

namespace starspeed::games::originals {

using common::campaign_view_adapter;
using common::species_bytes;

void first_cluster_events(hooks::campaign_view& view, int time) {
    auto* const game = dynamic_cast<campaign_view_adapter*>(&view);
    if (!game)
        return;
    auto& world = view.world();
    const auto of = common::species_vars_of(view);
    auto& vars = view.vars();
    const auto in_file_order = view.systems();
    auto live = [&](int species) {
        int n = 0;
        for (const auto e : in_file_order) {
            const auto& s = world.get<star_system_info>(e);
            n += s.species == species && s.trailer[3] == 0;
        }
        return n;
    };
    if (live(of.number("brood")) != 0) {
        bool any_taken = false;
        for (const auto e : in_file_order)
            any_taken = any_taken || world.get<star_system_info>(e).trailer[3] != 0;
        if (any_taken)
            vars["time.brood"] += time;
        if (vars["time.brood"] > 800) {
            const auto& names = game->names();
            const std::uint8_t symbol = names.symbols.size() > 2 ? names.symbols[2] : 0;
            for (const auto e : in_file_order) {
                auto& s = world.get<star_system_info>(e);
                if (s.trailer[3] == 1 && s.species != of.number("brood")) {
                    vars["time.brood"] = 0;
                    s.name = names.reclaimed_colony;
                    s.species = static_cast<std::uint8_t>(of.number("brood"));
                    s.trailer[5] = 1; // a colony
                    s.trailer[3] = 0; // not taken
                    s.header_fields[2] = symbol;
                    break;
                }
            }
        }
    }
    species_bytes bytes(vars);
    if (live(of.number("cicisbeo")) != 0) {
        const bool standing_high = static_cast<std::int8_t>(bytes.get(of("cicisbeo", "standing"))) >
                                   0x12; // (a signed byte)
        if (standing_high)
            vars["time.cicis"] += time;
        if (vars["time.cicis"] >= 600 && standing_high &&
            bytes.get(of("cicisbeo", "fights_0")) == 0) {
            game->meet_by_force(of.number("cicisbeo"));
            vars["time.cicis"] = 0;
        }
    }
    game->take_stock(vars);
}

void second_cluster_events(hooks::campaign_view& view) {
    auto* const game = dynamic_cast<campaign_view_adapter*>(&view);
    if (!game)
        return;
    auto& world = view.world();
    auto& vars = view.vars();
    species_bytes bytes(vars);
    const auto in_file_order = view.systems();
    const int count = static_cast<int>(in_file_order.size());
    const auto& second_names = game->names().second_cluster;
    if (count == 0 || second_names.size() < 7)
        return;
    const auto species_of = [&view](const char* name) { return view.species_of(name); };
    const auto live_worlds = [&view](int species) { return view.live_worlds(species); };
    const std::int64_t now = vars["score.total"];
    const auto random = [&view] { return static_cast<int>(view.random().next15()); };
    auto system = [&](int i) -> star_system_info& {
        return world.get<star_system_info>(in_file_order[static_cast<std::size_t>(i)]);
    };
    auto give_name = [&](int i, std::size_t name) { system(i).name = second_names[name]; };

    // The Athdalde's homeworld moves.
    if (now - vars["c2.moved"] > 2000) {
        vars["c2.moved"] = now;
        int from = -1;
        for (int i = 0; i < count; ++i)
            if (system(i).species == species_of("athdal") && system(i).trailer[3] == 0)
                from = i;
        if (from != -1) {
            int best = 16000, to = -1;
            for (int tries = 1; tries < 0x14; ++tries) {
                int pick = random() % count;
                const auto& s = system(pick);
                if (s.species == species_of("athdal") || s.species == species_of("dignee") ||
                    s.species == species_of("balath") || s.species == player_species ||
                    s.trailer[5] == 2)
                    pick = -1;
                if (pick == 0x2f)
                    pick = -1;
                if (pick == -1)
                    continue;
                using fm = flight::flight_math;
                const auto& f = system(from);
                const auto yz = fm::distance(static_cast<std::int16_t>(s.y - f.y),
                                             static_cast<std::int16_t>(s.z - f.z));
                const auto d = static_cast<std::int16_t>(fm::distance(
                    static_cast<std::int16_t>(s.x - f.x), static_cast<std::int16_t>(yz)));
                if (d < best) {
                    to = pick;
                    best = d;
                }
            }
            if (to != -1) {
                auto& old = system(from);
                old.species = 0;
                old.trailer[5] = 0xFF;
                old.trailer[3] = 2;
                give_name(from, 2);
                if (auto* deposits =
                        world.try_get<system_deposits>(in_file_order[static_cast<std::size_t>(to)]))
                    std::ranges::fill(deposits->slots, std::uint8_t{0xFF});
                auto& s = system(to);
                s.species = static_cast<std::uint8_t>(species_of("athdal"));
                s.header_fields[0] = 0;
                s.trailer[5] = 2;
                s.trailer[3] = 0;
                give_name(to, 3);
            }
        }
    }

    // The Broodmasters or the Dacians settle again.
    int settler = -1;
    if (live_worlds(species_of("brood")) != 0)
        settler = species_of("brood");
    if (live_worlds(species_of("brood")) < live_worlds(species_of("dacian")))
        settler = species_of("dacian");
    if (settler == -1)
        return;
    int target = static_cast<int>(vars["c2.target"]) - 1; // (-1: none)
    if (target < -1 ||
        target >= count) // (left by another cluster, where data runs these events again)
        target = -1;
    if (target == -1) {
        for (int i = 0; i < count; ++i) {
            const int pick = random() % count;
            if (system(pick).trailer[3] == 1 && system(pick).species != settler) {
                target = pick;
                vars["c2.target_time"] = now;
            }
        }
    }
    if (now - vars["c2.target_time"] > 0x640 && target != -1) {
        auto& s = system(target);
        if (s.trailer[3] == 1 && s.species != settler) {
            s.species = static_cast<std::uint8_t>(settler);
            s.trailer[5] = 1;
            s.trailer[3] = 0;
            give_name(target, settler == species_of("brood") ? 4 : 5);
        }
        target = -1;
    }
    vars["c2.target"] = target + 1;

    // Once a group of the other species has no world left, the settler (if it is not at its highest
    // standing) settles a world of its own some time later.
    if (static_cast<std::int8_t>(bytes.get(common::species_record(settler, 1))) < 0x18 &&
        vars["c2.group"] == 0) {
        int group = 0;
        if (live_worlds(species_of("dignee")) + live_worlds(species_of("cicisbeo")) +
                live_worlds(species_of("acari")) ==
            0)
            group = 2;
        if (live_worlds(species_of("venge")) + live_worlds(species_of("jot")) +
                live_worlds(species_of("automata")) ==
            0)
            group = 1;
        if (live_worlds(species_of("dignee")) + live_worlds(species_of("cicisbeo")) +
                    live_worlds(species_of("acari")) ==
                0 &&
            live_worlds(species_of("venge")) + live_worlds(species_of("jot")) +
                    live_worlds(species_of("automata")) ==
                0)
            group = 0;
        if (group != 0) {
            vars["c2.group"] = group;
            vars["c2.group_time"] = now;
        }
    }
    if (now - vars["c2.group_time"] >= 0x5dd && vars["c2.group"] != 0) {
        // (When the first settling has just used the target up, the original writes the world
        // "before the first one" in its table, over the program's own variables, and stops the
        // cluster's events for good; here nothing is settled then.)
        if (target != -1) {
            auto& s = system(target);
            s.species = static_cast<std::uint8_t>(settler);
            s.trailer[5] = 1;
            s.trailer[3] = 0;
            give_name(target, settler == species_of("brood") ? 6 : 7);
        }
        vars["c2.group"] = 0;
    }
}

void first_cluster_events(common::campaign& game, int time) {
    common::campaign_view_adapter view(game);
    first_cluster_events(view, time);
}

void second_cluster_events(common::campaign& game) {
    common::campaign_view_adapter view(game);
    second_cluster_events(view);
}

void add_story_events(hooks::species_handlers& handlers) {
    handlers.add_story_event("first_cluster", [](hooks::campaign_view& view, int time) {
        first_cluster_events(view, time);
    });
    handlers.add_story_event("second_cluster",
                             [](hooks::campaign_view& view, int) { second_cluster_events(view); });
}

} // namespace starspeed::games::originals
