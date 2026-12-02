// The world's events that Hyperspeed alone has: what its third and fourth clusters do as time
// passes, and what an arrival raises.
#include "games/hyperspeed/hyperspeed_world.h"

#include "games/common/campaign/conquest.h"
#include "games/common/campaign/species.h"
#include "games/common/campaign/species_vars_of.h"
#include "games/common/flight/flight_math.h"
#include "games/common/world/components.h"
#include "games/common/world/species_ids.h"

#include <algorithm>
#include <cstdint>

namespace starspeed::games::hyperspeed {

using namespace common;

// Hyperspeed's third cluster: the Athdalde's homeworld moves, as in the second cluster (here
// leaving out the species 9, 20 and 1 as places to move to), the Automata (species 10, once the
// score is high) and the Vorc (species 24, once the Vorc are known) settle a new world each some
// time after the last.
void third_cluster_events(common::campaign_view_adapter& view) {
    const auto& third_names = view.third_cluster_names();
    auto& vars = view.vars();
    const auto in_file_order = view.systems();
    const int count = static_cast<int>(in_file_order.size());
    if (count == 0 || third_names.size() < 4)
        return;
    const std::int64_t now = vars["score.total"];
    const auto random = [&view] { return static_cast<int>(view.random().next15()); };
    auto system = [&](int i) -> star_system_info& {
        return view.world().get<star_system_info>(in_file_order[static_cast<std::size_t>(i)]);
    };
    auto excluded = [&](const star_system_info& s, int species) {
        return s.species == species || s.species == view.species_of("human") ||
               s.species == player_species || s.trailer[5] == 2;
    };

    if (now - vars["c3.moved"] > 4000) {
        vars["c3.moved"] = now;
        int from = -1;
        for (int i = 0; i < count; ++i)
            if (system(i).species == view.species_of("athdal") && system(i).trailer[3] == 0)
                from = i;
        if (from != -1) {
            int best = 16000, to = -1;
            for (int tries = 1; tries < 0x14; ++tries) {
                const int pick = random() % count;
                const auto& s = system(pick);
                if (excluded(s, 9))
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
                old.name = third_names[0];
                if (auto* deposits = view.world().try_get<system_deposits>(
                        in_file_order[static_cast<std::size_t>(to)]))
                    std::ranges::fill(deposits->slots, std::uint8_t{0xFF});
                auto& s = system(to);
                s.species = static_cast<std::uint8_t>(view.species_of("athdal"));
                s.header_fields[0] = 0;
                s.trailer[5] = 2;
                s.trailer[3] = 0;
                s.name = third_names[1];
            }
        }
    }

    // A colony of the Automata (species 10) or of the Vorc (species 24): a world picked at random
    // (the first of nineteen tries that is not already theirs, a home or the player's) is settled.
    species_bytes bytes(vars);
    struct colony {
        int species;
        bool ready;
        const char* timer;
        std::size_t name;
        bool fresh_symbol;
    };
    const bool automata_ready = view.live_worlds(view.species_of("automata")) != 0 &&
                                now >= 20000; // (the banked score, here the whole)
    const bool vorc_ready = view.live_worlds(view.species_of("vorc")) != 0 &&
                            bytes.get(common::species_vars_of(view)("vorc", "f0d")) != 0;
    for (const colony& c :
         {colony{view.species_of("automata"), automata_ready, "c3.automata", 2, false},
          {view.species_of("vorc"), vorc_ready, "c3.vorc", 3, true}}) {
        if (!c.ready || now - vars[c.timer] <= 4000)
            continue;
        vars[c.timer] = now;
        int picked = -1;
        for (int tries = 1; tries < 0x14 && picked == -1; ++tries) {
            const int pick = random() % count;
            if (!excluded(system(pick), c.species))
                picked = pick;
        }
        if (picked == -1)
            continue;
        auto& s = system(picked);
        s.species = static_cast<std::uint8_t>(c.species);
        s.trailer[5] = 1;
        if (c.fresh_symbol) {
            if (s.header_fields[0] == 0xC || s.header_fields[0] == 0)
                s.header_fields[0] = static_cast<std::uint8_t>(random() % 0xB + 1);
        } else {
            s.header_fields[0] = 0xC;
        }
        s.trailer[3] = 0;
        s.name = third_names[c.name];
    }
}

// Hyperspeed's fourth cluster: what the conversations ordered is carried out as time passes: the
// first world of a species that is not taken is taken (its name is marked as a former one) when a
// flag of the species' records says so.
void fourth_cluster_events(common::campaign_view_adapter& view) {
    const auto& species_symbols = view.species_symbols();
    const auto& former_text = view.former_text();
    auto& vars = view.vars();
    species_bytes bytes(vars);
    const auto in_file_order = view.systems();
    auto seize = [&](int species, int kind) {
        for (const auto e : in_file_order) {
            auto& s = view.world().get<star_system_info>(e);
            if (s.species != species || s.trailer[3] != 0 || (kind != 0 && s.trailer[5] != kind))
                continue;
            mark_taken(s, view.world().try_get<system_state>(e), former_text, "");
            if (!species_symbols.empty())
                s.header_fields[2] = species_symbols[0];
            return;
        }
    };
    if (bytes.get(common::species_vars_of(view)("moonchi", "f12")) != 0)
        seize(view.species_of("moonchi"), 0);
    if (bytes.get(common::species_vars_of(view)("moonchi", "f10")) != 0)
        seize(view.species_of("zeveult"), 1);
    if (bytes.get(common::species_vars_of(view)("moonchi", "f11")) != 0)
        seize(view.species_of("archzeveult"), 2);
    for (const unsigned at : {0x2E5u, 0x2E6u, 0x2E7u})
        bytes.set(state_field(at), 0);
}

// A ship carrying the trajans leaves them at a taken or empty world (at the named world of the
// fourth cluster), which becomes theirs.
void land_trajans(common::campaign_view_adapter& view, entt::entity system) {
    const auto& trajan_names = view.delivery_names();
    const auto& species_symbols = view.species_symbols();
    if (!view.world().valid(system) || !view.world().all_of<star_system_info>(system) ||
        trajan_names.size() < 3)
        return;
    auto& vars = view.vars();
    species_bytes bytes(vars);
    auto& s = view.world().get<star_system_info>(system);
    if (bytes.get("hs_has_trajans") != 0) {
        const bool here = view.cluster() == 4 ? s.name == trajan_names[0]
                                              : (s.trailer[3] != 0 || s.species == no_species);
        if (here) {
            if (view.cluster() == 3) {
                s.name = trajan_names[1];
                s.trailer[5] = 1;
            } else {
                s.name = trajan_names[2];
                s.trailer[5] = 2;
            }
            if (s.header_fields[0] == 0 || s.header_fields[0] == 0xC)
                s.header_fields[0] = 0xF;
            s.species = static_cast<std::uint8_t>(view.species_of("trajan"));
            if (species_symbols.size() > 0x17)
                s.header_fields[2] = species_symbols[0x17];
            s.trailer[4] = 2;
            s.trailer[3] = 0;
            bytes.set("hs_has_trajans", 0);
            bytes.add(common::species_vars_of(view)("trajan", "standing"), -3);
        }
    }
}

// What Hyperspeed does when a journey ends at a system: the trajans may be landed, and the species'
// records note that the ship has come to the world they asked it to.
void arrival_events(common::campaign_view_adapter& view, entt::entity system) {
    const auto& trajan_names = view.delivery_names();
    land_trajans(view, system);
    if (!view.world().valid(system) || !view.world().all_of<star_system_info>(system) ||
        trajan_names.size() < 3)
        return;
    auto& vars = view.vars();
    species_bytes bytes(vars);
    auto& s = view.world().get<star_system_info>(system);
    // The world a species asked for: its record notes the arrival.
    if (bytes.get(common::species_vars_of(view)("thoth", "scout_asked")) != 0) {
        const int wanted = bytes.get(common::species_vars_of(view)("thoth", "f0e"));
        const int species_here = view.species_in_sight(system);
        bool there = false;
        if (view.cluster() == 3)
            there = s.trailer[5] == 2 && species_here == wanted;
        else if (view.cluster() == 4)
            there = s.header_fields[1] == wanted;
        if (there)
            bytes.set(common::species_vars_of(view)("thoth", "f0f"), 1);
    }
}

} // namespace starspeed::games::hyperspeed
