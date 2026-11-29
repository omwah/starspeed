#include <algorithm>
#include "games/common/campaign/game_internal.h"
#include "games/common/campaign/home_refit.h"
#include "games/common/campaign/world_vars.h"

namespace starspeed::games::common {

// What the first cluster's species do as time passes (each stretch of a journey): the Broodmasters
// come back to a system that has been taken (some time after any has been), and the Cicis, once
// their standing is high, send a ship to find the player.
void campaign::first_cluster_events(int time) {
    auto& vars = world_.get<variables>(ensure_player(world_)).values;
    const auto in_file_order = systems_in_file_order(world_);
    auto live = [&](int species) {
        int n = 0;
        for (const auto e : in_file_order) {
            const auto& s = world_.get<star_system_info>(e);
            n += s.species == species && s.trailer[3] == 0;
        }
        return n;
    };
    if (live(2) != 0) {
        bool any_taken = false;
        for (const auto e : in_file_order)
            any_taken = any_taken || world_.get<star_system_info>(e).trailer[3] != 0;
        if (any_taken)
            vars["time.brood"] += time;
        if (vars["time.brood"] > 800) {
            for (const auto e : in_file_order) {
                auto& s = world_.get<star_system_info>(e);
                if (s.trailer[3] == 1 && s.species != 2) {
                    vars["time.brood"] = 0;
                    s.name = brood_colony_name_;
                    s.species = 2;
                    s.trailer[5] = 1; // a colony
                    s.trailer[3] = 0; // not taken
                    s.header_fields[2] = brood_symbol_;
                    break;
                }
            }
        }
    }
    species_bytes bytes(vars);
    if (live(3) != 0) {
        const bool standing_high = static_cast<std::int8_t>(bytes.get("species.3.standing")) > 0x12; // (a signed byte)
        if (standing_high)
            vars["time.cicis"] += time;
        if (vars["time.cicis"] >= 600 && standing_high && bytes.get("species.3.fights_0") == 0) {
            forced_meeting_ = 3;
            vars["time.cicis"] = 0;
        }
    }
    if (!profile_.event_driven_species)
        settle_first_cluster(bytes);
    else if (ext_)
        ext_->species_events(vars);
}

// The Athdalde speak of a species: the species of a world not taken, chosen at random (never the species
// numbered 0, 1, 3, 9, 11, 13, 16 and 18), kept as the species' number less two.
void campaign::pick_named_species(std::map<std::string, std::int64_t>& vars) {
    const auto in_file_order = systems_in_file_order(world_);
    if (in_file_order.empty())
        return;
    int named = -1;
    do {
        const auto& s = world_.get<star_system_info>(
            in_file_order[static_cast<std::size_t>(rng_.next15()) % in_file_order.size()]);
        if (s.trailer[3] != 0)
            continue;
        const int species = s.species;
        named = species;
        if (species == 9 || species == 0x10 || species == 0xd || species == 3 || species == 0x12 || species == 0xb ||
            species == 1 || species == 0)
            named = -1;
    } while (named == -1);
    species_bytes(vars).set(world_var::named_species, named - 2);
}

int campaign::live_worlds(int species) const {
    int n = 0;
    for (const auto e : world_.view<star_system_info>()) {
        const auto& s = world_.get<star_system_info>(e);
        n += s.species == species && s.trailer[3] == 0;
    }
    return n;
}

// What the second cluster's species do as time passes: the Athdalde's homeworld moves to a new
// system now and then (the old one is left a husk), the Broodmasters or the Dacians (whichever has
// more worlds) settle a taken system again, and a species wiped out lets the other settle at once.
void campaign::second_cluster_events() {
    auto& vars = world_.get<variables>(ensure_player(world_)).values;
    species_bytes bytes(vars);
    const auto in_file_order = systems_in_file_order(world_);
    const int count = static_cast<int>(in_file_order.size());
    if (count == 0 || second_names_.size() < 7)
        return;
    const std::int64_t now = vars["score.total"];
    const auto random = [this] { return static_cast<int>(rng_.next15()); };
    auto system = [&](int i) -> star_system_info& { return world_.get<star_system_info>(in_file_order[i]); };
    auto give_name = [&](int i, std::size_t name) { system(i).name = second_names_[name]; };

    // The Athdalde's homeworld moves.
    if (now - vars["c2.moved"] > 2000) {
        vars["c2.moved"] = now;
        int from = -1;
        for (int i = 0; i < count; ++i)
            if (system(i).species == 9 && system(i).trailer[3] == 0)
                from = i;
        if (from != -1) {
            int best = 16000, to = -1;
            for (int tries = 1; tries < 0x14; ++tries) {
                int pick = random() % count;
                const auto& s = system(pick);
                if (s.species == 9 || s.species == 13 || s.species == 11 || s.species == 1 || s.trailer[5] == 2)
                    pick = -1;
                if (pick == 0x2f)
                    pick = -1;
                if (pick == -1)
                    continue;
                using fm = flight::flight_math;
                const auto& f = system(from);
                const auto yz = fm::distance(static_cast<std::int16_t>(s.y - f.y), static_cast<std::int16_t>(s.z - f.z));
                const auto d = static_cast<std::int16_t>(
                    fm::distance(static_cast<std::int16_t>(s.x - f.x), static_cast<std::int16_t>(yz)));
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
                if (auto* deposits = world_.try_get<system_deposits>(in_file_order[to]))
                    deposits->slots.fill(0xFF);
                auto& s = system(to);
                s.species = 9;
                s.header_fields[0] = 0;
                s.trailer[5] = 2;
                s.trailer[3] = 0;
                give_name(to, 3);
            }
        }
    }

    // The Broodmasters or the Dacians settle again.
    int settler = -1;
    if (live_worlds(2) != 0)
        settler = 2;
    if (live_worlds(2) < live_worlds(0xc))
        settler = 0xc;
    if (settler == -1)
        return;
    int target = static_cast<int>(vars["c2.target"]) - 1; // (-1: none)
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
            give_name(target, settler == 2 ? 4 : 5);
        }
        target = -1;
    }
    vars["c2.target"] = target + 1;

    // Once a group of the other species has no world left, the settler (if it is not at its highest
    // standing) settles a world of its own some time later.
    if (static_cast<std::int8_t>(bytes.get(species_record(settler, 1))) < 0x18 && vars["c2.group"] == 0) {
        int group = 0;
        if (live_worlds(0xd) + live_worlds(3) + live_worlds(8) == 0)
            group = 2;
        if (live_worlds(0x11) + live_worlds(0xf) + live_worlds(10) == 0)
            group = 1;
        if (live_worlds(0xd) + live_worlds(3) + live_worlds(8) == 0 &&
            live_worlds(0x11) + live_worlds(0xf) + live_worlds(10) == 0)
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
            give_name(target, settler == 2 ? 6 : 7);
        }
        vars["c2.group"] = 0;
    }
}

// Hyperspeed's third cluster: the Athdalde's homeworld moves, as in the second cluster (here
// leaving out the species 9, 20 and 1 as places to move to), the Automata (species 10, once the score is high) and
// the Vorc (species 24, once the Vorc are known) settle a new world each some time after the last.
void campaign::third_cluster_events() {
    auto& vars = world_.get<variables>(ensure_player(world_)).values;
    const auto in_file_order = systems_in_file_order(world_);
    const int count = static_cast<int>(in_file_order.size());
    if (count == 0 || third_names_.size() < 4)
        return;
    const std::int64_t now = vars["score.total"];
    const auto random = [this] { return static_cast<int>(rng_.next15()); };
    auto system = [&](int i) -> star_system_info& { return world_.get<star_system_info>(in_file_order[static_cast<std::size_t>(i)]); };
    auto excluded = [&](const star_system_info& s, int species) {
        return s.species == species || s.species == 0x14 || s.species == 1 || s.trailer[5] == 2;
    };

    if (now - vars["c3.moved"] > 4000) {
        vars["c3.moved"] = now;
        int from = -1;
        for (int i = 0; i < count; ++i)
            if (system(i).species == 9 && system(i).trailer[3] == 0)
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
                const auto yz = fm::distance(static_cast<std::int16_t>(s.y - f.y), static_cast<std::int16_t>(s.z - f.z));
                const auto d = static_cast<std::int16_t>(
                    fm::distance(static_cast<std::int16_t>(s.x - f.x), static_cast<std::int16_t>(yz)));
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
                old.name = third_names_[0];
                if (auto* deposits = world_.try_get<system_deposits>(in_file_order[static_cast<std::size_t>(to)]))
                    deposits->slots.fill(0xFF);
                auto& s = system(to);
                s.species = 9;
                s.header_fields[0] = 0;
                s.trailer[5] = 2;
                s.trailer[3] = 0;
                s.name = third_names_[1];
            }
        }
    }

    // A colony of the Automata (species 10) or of the Vorc (species 24): a world picked at random (the
    // first of nineteen tries that is not already theirs, a home or the player's) is settled.
    species_bytes bytes(vars);
    struct colony { int species; bool ready; const char* timer; std::size_t name; bool fresh_symbol; };
    const bool automata_ready = live_worlds(10) != 0 && now >= 20000; // (the banked score, here the whole)
    const bool vorc_ready = live_worlds(0x18) != 0 && bytes.get("species.24.f0d") != 0;
    for (const colony& c : {colony{10, automata_ready, "c3.automata", 2, false}, {0x18, vorc_ready, "c3.vorc", 3, true}}) {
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
        s.name = third_names_[c.name];
    }
}

// Hyperspeed's fourth cluster: what the conversations ordered is carried out as time passes: the
// first world of a species that is not taken is taken (its name is marked as a former one) when a
// flag of the species' records says so.
void campaign::fourth_cluster_events() {
    auto& vars = world_.get<variables>(ensure_player(world_)).values;
    species_bytes bytes(vars);
    const auto in_file_order = systems_in_file_order(world_);
    auto seize = [&](int species, int kind) {
        for (const auto e : in_file_order) {
            auto& s = world_.get<star_system_info>(e);
            if (s.species != species || s.trailer[3] != 0 || (kind != 0 && s.trailer[5] != kind))
                continue;
            mark_taken(s, world_.try_get<system_state>(e), former_text_, "");
            if (!species_symbols_.empty())
                s.header_fields[2] = species_symbols_[0];
            return;
        }
    };
    if (bytes.get("species.27.f12") != 0)
        seize(0x1B, 0);
    if (bytes.get("species.27.f10") != 0)
        seize(0x1D, 1);
    if (bytes.get("species.27.f11") != 0)
        seize(0x1E, 2);
    for (const unsigned at : {0x2E5u, 0x2E6u, 0x2E7u})
        bytes.set(state_field(at), 0);
}

// A ship carrying the trajans leaves them at a taken or empty world (at the named world of the fourth
// cluster), which becomes theirs.
void campaign::land_trajans(entt::entity system) {
    if (!world_.valid(system) || !world_.all_of<star_system_info>(system) || trajan_names_.size() < 3)
        return;
    auto& vars = world_.get<variables>(ensure_player(world_)).values;
    species_bytes bytes(vars);
    auto& s = world_.get<star_system_info>(system);
    if (bytes.get("hs_has_trajans") != 0) {
        const bool here = current_cluster_ == 4 ? s.name == trajan_names_[0] : (s.trailer[3] != 0 || s.species == 0);
        if (here) {
            if (current_cluster_ == 3) {
                s.name = trajan_names_[1];
                s.trailer[5] = 1;
            } else {
                s.name = trajan_names_[2];
                s.trailer[5] = 2;
            }
            if (s.header_fields[0] == 0 || s.header_fields[0] == 0xC)
                s.header_fields[0] = 0xF;
            s.species = 0x17;
            if (species_symbols_.size() > 0x17)
                s.header_fields[2] = species_symbols_[0x17];
            s.trailer[4] = 2;
            s.trailer[3] = 0;
            bytes.set("hs_has_trajans", 0);
            bytes.add("species.23.standing", -3);
        }
    }
}

// What Hyperspeed does when a journey ends at a system: the trajans may be landed, and the species'
// records note that the ship has come to the world they asked it to.
void campaign::arrival_events(entt::entity system) {
    land_trajans(system);
    if (!world_.valid(system) || !world_.all_of<star_system_info>(system) || trajan_names_.size() < 3)
        return;
    auto& vars = world_.get<variables>(ensure_player(world_)).values;
    species_bytes bytes(vars);
    auto& s = world_.get<star_system_info>(system);
    // The world a species asked for: its record notes the arrival.
    if (bytes.get("species.22.scout_asked") != 0) {
        const int wanted = bytes.get("species.22.f0e");
        const int species_here = species_in_sight(system);
        bool there = false;
        if (current_cluster_ == 3)
            there = s.trailer[5] == 2 && species_here == wanted;
        else if (current_cluster_ == 4)
            there = s.header_fields[1] == wanted;
        if (there)
            bytes.set("species.22.f0f", 1);
    }
}

void campaign::give_gift(int part) {
    const auto player = ensure_player(world_);
    if (part == 1) {
        visit_home();
    } else if (part == 2) {
        // The gifted ship: every slot fitted, nothing in the hold.
        player_ship_ = combat::ship_systems::gifted(new_ship_.picks);
        auto& cargo = world_.get<trade::ship_cargo>(player);
        cargo.goods.components.fill(0);
        cargo.fuel = trade::full_fuel;
    } else if (part == 3) {
        // The Stentors' new base: the first system of the cluster.
        for (const auto e : world_.view<star_system_info>())
            if (world_.get<star_system_info>(e).index == 0) {
                found_base(world_.get<star_system_info>(e), gift_base_);
                break;
            }
    }
}

void campaign::visit_home() {
    const auto player = ensure_player(world_);
    auto& cargo = world_.get<trade::ship_cargo>(player);
    auto& hold = world_.get_or_emplace<survey::mining_hold>(player);
    auto& vars = world_.get<variables>(player).values;
    home_refit_state state;
    state.armour = player_ship_.armour();
    state.since_home = static_cast<std::int16_t>(vars["time.since_home"]);   // (a signed word)
    state = home_refit(state);
    cargo.fuel = state.fuel;
    cargo.missiles = state.missiles;
    hold.pods = state.pods;
    player_ship_.armour() = static_cast<std::int16_t>(state.armour);
    spares_into_hold();
    vars["time.since_home"] = state.since_home;
}

// The star chart over a fight (Navigate): S there is the spindrive and Alt and S the emergency one,
// each refused for the reasons the original gives; the destination chosen is the ship's.

screens::combat_screen::assets::navigation campaign::navigate_from_fight(
    const combat::ship_systems& ship, bool fighting) {
    auto go = std::make_shared<int>(0);
    auto chart = make_chart();
    auto* map = static_cast<screens::starmap_screen*>(chart.get());
    const auto asking = [this, ship, fighting, go](bool emergency) {
        return [this, ship, fighting, go, emergency](entt::entity to, std::string& refusal)
                   -> std::unique_ptr<ui::screen> {
            journey_.to = to;
            auto why = emergency_refusal(ship);
            if (why.empty() && !emergency && fighting)
                why = travel_words(14);
            if (!why.empty()) {
                refusal = why;
                return nullptr;
            }
            *go = emergency ? 2 : 1;
            return std::make_unique<handoff_screen>();
        };
    };
    map->set_travel(asking(false));
    map->set_emergency(asking(true));
    map->set_close_when([go] { return *go != 0; });
    return {std::move(chart), go};
}

bool campaign::bring_pod_home() {
    const auto player = ensure_player(world_);
    entt::entity home = entt::null;
    for (const auto e : world_.view<star_system_info>())
        if (world_.get<star_system_info>(e).species == 1)
            home = e;
    if (home == entt::null)
        return false;
    // A new Trailblazer waits at the home base; the pod's trip costs two thousand days, which take the
    // place of the days since the ship was last there.
    player_ship_ = new_ship_;
    auto& goods = world_.get<trade::ship_cargo>(player);
    goods.goods.components = starting_goods_.components;
    world_.get<location>(player).system = home;
    auto& vars = world_.get<variables>(player).values;
    vars["score.total"] += 2000 - static_cast<std::int16_t>(vars["time.since_home"]);
    vars["time.since_home"] = 0;
    if (profile_.arrival_events)
        vars["hs_has_trajans"] = 0; // (who rode in the old ship are lost with it)
    hold_into_spares();
    visit_home();
    player_ship_.armour() = combat::ship_systems::new_ship_armour;
    spares_into_hold();
    return true;
}

std::string campaign::travel_words(std::size_t index) const {
    return index < travel_text_.size() ? travel_text_[index] : std::string();
}

// The expedition is over when the page that tells of the goals met has been read (see the status page) and the
// ship then arrives at a system where a colony site, a deposit of the fifth kind, has been mined: the colony ship
// meets it there.
bool campaign::colony_ship_waits(entt::entity system) const {
    bool read = false;
    for (const auto p : world_.view<variables>())
        read = read || world_.get<variables>(p).get(world_var::congratulated) != 0;
    const auto* deposits = world_.try_get<system_deposits>(system);
    return read && deposits && std::find(deposits->slots.begin(), deposits->slots.end(), 0x14) != deposits->slots.end();
}

} // namespace starspeed::games::common

namespace starspeed::games::common {

void campaign::apply_event(const std::string& spec) {
    // "N" or "N:argument" (event 2 names a species).
    const auto colon = spec.find(':');
    const int number = std::atoi(spec.c_str());
    const int argument = colon == std::string::npos ? 0 : std::atoi(spec.c_str() + colon + 1);
    auto player_vars = [this]() -> variables* {
        for (const auto p : world_.view<player_tag, variables>())
            return &world_.get<variables>(p);
        return nullptr;
    };
    switch (number) {
    case 0:
        player_ship_.break_panel(rng_);
        if (auto* v = player_vars())
            v->values[world_var::panels_broken] = player_ship_.panels_broken;
        break;
    case 1:
        player_ship_.mend_panels();
        if (auto* v = player_vars()) {
            v->values[world_var::panels_broken] = 0;
            v->values[profile_.panels_mended_var] = 1;
        }
        break;
    case 3:
        if (auto* v = player_vars())
            raise_the_counter(*v);
        break;
    case 6:
        if (current_cluster_ == stripping_cluster)
            player_ship_.strip(rng_);
        else if (auto* v = player_vars())
            ++v->values[world_var::goal_raise];
        break;
    case 4: {
        std::vector<std::pair<std::uint16_t, entt::entity>> order;
        for (const auto e : world_.view<star_system_info>())
            order.emplace_back(world_.get<star_system_info>(e).index, e);
        std::sort(order.begin(), order.end());
        std::vector<std::array<std::int16_t, 3>> places;
        for (const auto& [index, e] : order) {
            const auto& s = world_.get<star_system_info>(e);
            places.push_back({s.x, s.y, s.z});
        }
        const auto put = random_ship_place(places, rng_);
        if (places.empty())
            break;
        for (const auto p : world_.view<player_tag, location>())
            world_.get<location>(p).system = order[static_cast<std::size_t>(put.system)].second;
        ship_adrift_ = true;
        space_position_ = put.at;
        teleported_ = true;
        break;
    }
    case 5:
        for (const auto e : world_.view<star_system_info>())
            if (world_.get<star_system_info>(e).index == 0) {
                found_system(world_.get<star_system_info>(e), founded_);
                break;
            }
        break;
    case 2:
        give_up_systems(world_, argument, emptied_);
        break;
    default:
        break; // (the others are not applied yet)
    }
}

} // namespace starspeed::games::common
