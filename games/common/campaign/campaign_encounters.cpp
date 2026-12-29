#include "core/words.h"
#include "games/common/campaign/encounter_numbers.h"
#include "games/common/campaign/game_internal.h"
#include "games/common/hooks/game_data.h"
#include "games/common/hooks/species_layout.h"
#include "games/common/screens/screens.h"
#include "games/common/world/species_ids.h"

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <functional>
#include <string>
#include <utility>
#include <vector>

// The encounters a pack places on arriving at a system (`encounters/<name>.json`): which one
// happens, its cockpit, and what stays once it is over. A pack that has none is as it was: nothing
// here then draws, counts or keeps anything.

namespace starspeed::games::common {

void campaign::note_encounter_game() {
    if (!content_ || content_->place_encounters().empty())
        return;
    // (Read from the stream, never drawn: every other chance of the game stays as it was.)
    auto& number = world_.get<variables>(ensure_player(world_))
                       .values[std::string(supply::encounter_game_variable)];
    if (number == 0)
        number = static_cast<std::int64_t>(rng_.state()) + 1;
}

int campaign::species_called(const std::string& name) const {
    for (const auto& traits : data().species_list)
        if (traits.name == name)
            return traits.number;
    return hooks::no_species;
}

// The encounter of an arrival at `to`: the first of its place, by priority and then by name, that
// may happen again, whose conditions hold and whose chance passes. It is counted as it begins.
const supply::place_encounter* campaign::choose_encounter(entt::entity to) {
    const auto& all = content_->place_encounters();
    note_encounter_game();
    auto& at = world_.get<variables>(ensure_player(world_));
    const auto arrival = ++at.values[std::string(supply::encounter_arrivals_variable)];
    const auto& system = world_.get<star_system_info>(to).key();
    std::vector<const supply::place_encounter*> here;
    for (const auto& one : all)
        if (std::ranges::find(one.at, system) != one.at.end())
            here.push_back(&one);
    // (A try of an encounter meets that one, whatever its conditions, chance and count say.)
    for (const auto* one : here)
        if (one->name == tried_encounter_)
            return one;
    std::ranges::stable_sort(here, [](const auto* a, const auto* b) {
        return a->priority != b->priority ? a->priority > b->priority : a->name < b->name;
    });
    for (const auto* one : here) {
        const auto seen = supply::encounter_seen_variable(one->name);
        if (one->repeat > 0 && at.get(seen) >= one->repeat)
            continue;
        if (!std::ranges::all_of(one->when, [&](const dialog::condition& c) {
                return dialog::holds(c, at.values, &at.texts);
            }))
            continue;
        if (!std::ranges::all_of(one->species(), [this](const std::string& name) {
                return is_alien(species_called(name));
            }))
            continue; // (the pack's check says so)
        if (!supply::encounter_chance_passes(at.get(std::string(supply::encounter_game_variable)),
                                             arrival, one->name, one->chance))
            continue;
        return one;
    }
    return nullptr;
}

std::unique_ptr<ui::screen> campaign::begin_encounter(entt::entity to) {
    end_encounter("left");
    encounter_ships_stay_.reset();
    if (!content_ || content_->place_encounters().empty() || !can_fly_fights())
        return nullptr;
    if (tried_encounter_.empty()) {
        // (A flow that takes this arrival elsewhere than to a cockpit, as to an ending, keeps it.)
        hooks::flow_event event;
        event.what = hooks::flow_event::kind::arrived;
        event.cluster = current_cluster_;
        event.system = to;
        auto seen = view();
        if (const auto step = flow_service().next(seen, event); step && step->screen != "cockpit")
            return nullptr;
    }
    const auto* const chosen = choose_encounter(to);
    if (!chosen)
        return nullptr;
    const auto player = ensure_player(world_);
    std::vector<int> peoples;
    for (const auto& name : chosen->species())
        peoples.push_back(species_called(name));
    std::ranges::sort(peoples);
    encounter_on on{*chosen,
                    to,
                    chosen->ships.empty() ? hooks::no_species : species_called(chosen->speaks),
                    std::move(peoples),
                    ships().player_model(),
                    world_.get<trade::ship_cargo>(player),
                    mining_hold_of(player),
                    std::nullopt};
    encounter_ = std::move(on);
    auto& values = world_.get<variables>(player).values;
    ++values[supply::encounter_seen_variable(chosen->name)];
    values[supply::encounter_on_variable(chosen->name)] = 1;
    // (`make_combat` takes the encounter's ships and numbers while it is on.)
    auto near = make_combat(encounter_->species, 0, !chosen->fight, to);
    auto* const cockpit = dynamic_cast<screens::combat_screen*>(near.get());
    if (!cockpit) {
        --values[supply::encounter_seen_variable(chosen->name)];
        values[supply::encounter_on_variable(chosen->name)] = 0;
        take_back_from_encounter();
        encounter_.reset();
        return nullptr;
    }
    publish(hooks::encounter_started{chosen->name, system_number(to)});
    return near;
}

entt::entity campaign::start_try_at(const std::function<bool(const std::string& key)>& wanted,
                                    std::string& key) {
    // (A game's clusters are numbered from 1.)
    constexpr int most_clusters = 255;
    int cluster = 0;
    key.clear();
    for (int n = 1; n <= most_clusters && !cluster; ++n) {
        if (!content_->has_cluster(n))
            continue;
        const auto read = content_->cluster(n);
        if (!read || !*read)
            continue;
        for (const auto& one : (*read)->systems)
            if (!one.retired && wanted(one.key())) {
                cluster = n;
                key = one.key();
                break;
            }
    }
    if (!cluster)
        return entt::null;
    static_cast<void>(start_new_game(cluster));
    throwaway_ = true;
    entt::entity to = entt::null;
    for (const auto [e, info] : world_.view<const star_system_info>().each())
        if (info.key() == key)
            to = e;
    const auto player = ensure_player(world_);
    if (to == entt::null || !world_.try_get<location>(player))
        return entt::null;
    world_.get<location>(player).system = to;
    travelling().ship_adrift() = false;
    const auto& target = world_.get<star_system_info>(to);
    travelling().space_position() = {target.x, target.y, target.z};
    return to;
}

std::unique_ptr<ui::screen> campaign::try_encounter(const std::string& name, std::string& why) {
    const std::vector<supply::place_encounter> none;
    const auto& all = content_ ? content_->place_encounters() : none;
    // (An improved version may be asked for by its own file's name as well.)
    const auto found = std::ranges::find_if(all, [&](const supply::place_encounter& one) {
        return one.name == name || (!one.file.empty() && one.file == name);
    });
    if (found == all.end()) {
        std::string known;
        for (const auto& one : all)
            known += (known.empty() ? "" : ", ") + one.name;
        why = core::tr(
            "campaign_encounters.game_has_no_encounter_named",
            {name, (known.empty() ? core::tr("campaign_encounters.has_no_encounters_each_file")
                                  : core::tr("campaign_encounters.encounters", {known}))});
        return nullptr;
    }
    for (const auto& one : found->species())
        if (!is_alien(species_called(one))) {
            why = core::tr("campaign_encounters.encounter_places_ships_game_has", {name, one});
            return nullptr;
        }
    std::string system;
    const auto to = start_try_at(
        [&](const std::string& key) {
            return std::ranges::find(found->at, key) != found->at.end();
        },
        system);
    if (to == entt::null) {
        why = system.empty()
                  ? core::tr("campaign_encounters.encounter_names_no_system_game", {name})
                  : core::tr("campaign_encounters.system_could_not_made_encounter", {system});
        return nullptr;
    }
    tried_encounter_ = found->name;
    auto met = begin_encounter(to);
    tried_encounter_.clear();
    if (!met) {
        why = core::tr("campaign_encounters.encounter_could_not_begin_game", {name});
        return nullptr;
    }
    fights_part().greeting.clear();
    return stays_after_win(std::move(met));
}

std::unique_ptr<ui::screen> campaign::try_station(const std::string& name, std::string& told,
                                                  std::string& why) {
    const auto lower = [](std::string text) {
        std::ranges::transform(text, text.begin(), [](unsigned char ch) {
            return static_cast<char>(std::tolower(ch));
        });
        return text;
    };
    // The port asked for, by its whole name or as the first of its system's.
    const auto asked = lower(name);
    std::string known, system, port;
    for (const auto& [at, body] : fights_part().scenery.second.places)
        for (const auto& one : body.ports) {
            const auto full = at + "." + one.id;
            known += (known.empty() ? "" : ", ") + full;
            if (port.empty() && (asked == at || asked == lower(full))) {
                system = at;
                port = one.id;
            }
        }
    if (port.empty()) {
        why = core::tr("campaign_encounters.game_has_no_station_named",
                       {name, (known.empty() ? core::tr("campaign_encounters.has_no_stations")
                                             : core::tr("campaign_encounters.stations", {known}))});
        return nullptr;
    }
    std::string key;
    const auto to = start_try_at([&](const std::string& one) { return lower(one) == system; }, key);
    if (to == entt::null) {
        why = core::tr("campaign_encounters.station_in_no_system", {name, system});
        return nullptr;
    }
    auto near = make_cockpit(to);
    auto* const cockpit = dynamic_cast<screens::combat_screen*>(near.get());
    if (!cockpit) {
        why = core::tr("campaign_encounters.station_no_cockpit", {name});
        return nullptr;
    }
    const auto far = cockpit->distance_to_port(port);
    if (!far) {
        why = core::tr("campaign_encounters.station_not_placed", {name});
        return nullptr;
    }
    constexpr long long units_a_metre = 24;
    told =
        core::tr("campaign_encounters.station_is_away",
                 {system + "." + port, std::to_string(*far), std::to_string(*far / units_a_metre)});
    cockpit->come_out_of_drive();
    return near;
}

// What a pack turns off in `keeps` is as it was before.
void campaign::put_back_after(const encounter_on& on, std::string_view outcome) {
    const auto& keeps = on.def.keeps;
    const auto player = ensure_player(world_);
    auto& cargo = world_.get<trade::ship_cargo>(player);
    auto* const now = ships().player_model().declared();
    const auto* const then = on.ship.declared();
    if (!keeps.cargo) {
        cargo.goods = on.cargo.goods;
        cargo.fuel = on.cargo.fuel;
        mining_hold_of(player) = on.mined;
    }
    if (!keeps.losses)
        cargo.missiles = on.cargo.missiles;
    if (!now || !then) {
        // (The original games' own shape of ship has no packs, and so no encounters.)
        return;
    }
    if (!keeps.losses && outcome == "lost") {
        *now = *then; // (a lost ship is back as it was)
    } else {
        if (!keeps.damage) {
            now->hull = std::max(now->hull, then->hull);
            now->plating = std::max(now->plating, then->plating);
            for (std::size_t bay = 0; bay < now->bays.size() && bay < then->bays.size(); ++bay)
                for (std::size_t i = 0; i < now->bays[bay].size() && i < then->bays[bay].size();
                     ++i)
                    if (now->bays[bay][i].hit && !then->bays[bay][i].hit)
                        now->bays[bay][i] = then->bays[bay][i];
            now->refresh();
        }
        if (!keeps.losses)
            // (The craft the ship launches, by the items that count them.)
            for (const auto& type : data().fight_shape.launch_types) {
                const int item = type.item.empty() ? -1 : data().items->find(type.item);
                if (const auto at = static_cast<std::size_t>(item);
                    item >= 0 && at < now->spares.size() && at < then->spares.size())
                    now->spares[at] = std::max(now->spares[at], then->spares[at]);
            }
    }
    if (!keeps.cargo)
        hold_into_spares(); // (the hold's count is the store of loose parts)
    else
        spares_into_hold();
}

void campaign::lend_to_encounter() {
    auto* const ship = ships().player_model().declared();
    if (!encounter_ || encounter_->own || !ship)
        return;
    const auto& numbers = encounter_->def.numbers;
    if (numbers.fitted.empty() && !numbers.hull && numbers.hull_strength_percent == 100)
        return;
    encounter_->own = *ship;
    lend_encounter_ship(numbers, *ship);
}

bool campaign::take_back_from_encounter() {
    if (!encounter_ || !encounter_->own)
        return false;
    hold_into_spares(); // (the hold's count is the store of loose parts)
    if (auto* const ship = ships().player_model().declared())
        return_encounter_ship(encounter_->def.numbers, *ship, *encounter_->own);
    spares_into_hold();
    encounter_->own.reset();
    return true;
}

void campaign::end_encounter(std::string_view outcome) {
    if (!encounter_)
        return;
    if (take_back_from_encounter())
        encounter_put_back_ = true;
    auto on = std::move(*encounter_);
    encounter_.reset();
    if (const auto& keeps = on.def.keeps; !keeps.damage || !keeps.cargo || !keeps.losses) {
        put_back_after(on, outcome);
        encounter_put_back_ = true;
    }
    world_.get<variables>(ensure_player(world_))
        .values[supply::encounter_on_variable(on.def.name)] = 0;
    publish(hooks::encounter_ended{on.def.name, system_number(on.system), std::string(outcome)});
    // (At peace they are still there: the next cockpit of this stay has them where they were put.)
    if (outcome == "peace")
        encounter_ships_stay_ = std::move(on);
}

const campaign::encounter_on* campaign::encounter_ships_at(entt::entity system, int species) const {
    if (system == entt::null)
        return nullptr;
    if (encounter_ && encounter_->system == system)
        return &*encounter_;
    if (encounter_ships_stay_ && encounter_ships_stay_->system == system &&
        (species == hooks::no_species || species == encounter_ships_stay_->species))
        return &*encounter_ships_stay_;
    return nullptr;
}

} // namespace starspeed::games::common
