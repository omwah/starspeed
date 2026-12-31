#include "games/common/campaign/game_internal.h"
#include "games/common/campaign/home_refit.h"
#include "games/common/campaign/species_vars_of.h"
#include "games/common/campaign/world_vars.h"
#include "games/common/world/species_ids.h"

#include <algorithm>

namespace starspeed::games::common {

int campaign::live_worlds(int species) const {
    int n = 0;
    for (const auto e : world_.view<star_system_info>()) {
        const auto& s = world_.get<star_system_info>(e);
        n += s.species == species && s.trailer[3] == 0;
    }
    return n;
}

void campaign::give_gift(int part) {
    const auto player = ensure_player(world_);
    if (part == 1) {
        visit_home();
    } else if (part == 2) {
        // The gifted ship: every slot fitted, nothing in the hold.
        ships().player_model() = combat::ship_holder(ships().escape_model()->gifted());
        auto& cargo = world_.get<trade::ship_cargo>(player);
        std::ranges::fill(cargo.goods.components, 0);
        cargo.fuel = data().numbers.tank;
    }
}

void campaign::visit_home() {
    const auto player = ensure_player(world_);
    auto& cargo = world_.get<trade::ship_cargo>(player);
    auto& hold = mining_hold_of(player);
    auto& vars = world_.get<variables>(player).values;
    home_refit_state state;
    state.armour = ships().player_model()->plating();
    state.since_home = static_cast<std::int16_t>(vars["time.since_home"]);   // (a signed word)
    {
        auto seen = view();
        state = world_event_service().home_visit(seen, state);
    }
    cargo.fuel = state.fuel;
    cargo.missiles = state.missiles;
    hold.pods = state.pods;
    ships().player_model()->set_plating(state.armour);
    spares_into_hold();
    vars["time.since_home"] = state.since_home;
    tell_compared("refit");
}

// The star chart over a fight (Navigate): S there is the spindrive and Alt and S the emergency one,
// each refused for the reasons the original gives; the destination chosen is the ship's.

screens::combat_screen::assets::navigation
campaign::navigate_from_fight(const combat::ship_model& ship, bool fighting, bool no_save, bool held) {
    auto chart = make_chart();
    auto go = chart ? chart_from_fight(*chart, ship, fighting, no_save, held) : nullptr;
    return {std::move(chart), go};
}

std::shared_ptr<int> campaign::chart_from_fight(ui::screen& chart, const combat::ship_model& ship,
                                                bool fighting, bool no_save, bool held) {
    auto* const map = dynamic_cast<screens::starmap_screen*>(&chart);
    if (!map)
        return nullptr;
    auto go = std::make_shared<int>(0);
    // (The refusals are about the cockpit's ship, as it is by then: an engine room a script opened
    // over the chart may have refitted it. With no cockpit left, as it was as the chart opened.)
    const auto kept = std::make_shared<const combat::ship_holder>(ship.clone());
    const auto asking = [this, kept, fighting, held, go](bool emergency) {
        return [this, kept, fighting, held, go,
                emergency](entt::entity to, std::string& refusal) -> std::unique_ptr<ui::screen> {
            // (A fleet that has the ship in the drive lets it go its own ways only: no journey is taken, and the
            // one the ship is on keeps its destination.)
            // (The refusals are about the way to the chosen system, so it is set to ask them, and given back when one
            // refuses: a refused choice changes nothing.)
            const auto before = travelling().journey().to;
            travelling().journey().to = to;
            const auto shown = cockpits().cockpit_shown().lock();
            auto why = held ? fleet_near_text_
                            : emergency_refusal(shown && *shown ? (*shown)->ship_model() : **kept);
            if (why.empty() && !emergency && fighting)
                why = travel_words(14);
            if (!why.empty()) {
                travelling().journey().to = before;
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
    // (Not while a fleet is closing, nor held in the drive: a save from the chart would not record
    // the journey or the meeting. A chart made elsewhere loses the dialog it was given.)
    if (!no_save)
        map->set_file_dialog(page_file_keys(), page_refusal());
    else
        map->set_file_dialog({});
    return go;
}

bool campaign::bring_pod_home() {
    const auto player = ensure_player(world_);
    // As the original has it, a new ship waits at the home base with the starting goods; the pod's
    // trip costs two thousand days, which take the place of the days since the ship was last there.
    // The game's rules may change any of it, and name the people whose system is home.
    hooks::pod_trip trip;
    {
        auto seen = view();
        trip = world_event_service().pod(seen);
    }
    entt::entity home = entt::null;
    for (const auto e : world_.view<star_system_info>())
        if (world_.get<star_system_info>(e).species == trip.home_species)
            home = e;
    if (home == entt::null)
        return false;
    if (trip.replaces_ship)
        ships().player_model() = ships().escape_model();
    if (trip.restocks) {
        auto& goods = world_.get<trade::ship_cargo>(player);
        goods.goods.components = trading().starting_goods().components;
    }
    world_.get<location>(player).system = home;
    end_the_visit();
    auto& vars = world_.get<variables>(player).values;
    vars["score.total"] += trip.days - static_cast<std::int16_t>(vars["time.since_home"]);
    vars["time.since_home"] = 0;
    {
        auto seen = view();
        world_event_service().ship_lost(seen);
    }
    tell_compared("game"); // (the pod's own changes, before the home's refit)
    hold_into_spares();
    visit_home();
    ships().player_model()->set_plating(trip.armour);
    spares_into_hold();
    publish(hooks::system_reached{{world_.get<star_system_info>(home).index}});
    return true;
}

std::string campaign::travel_words(std::size_t index) const {
    return index < travel_part().travel_text.size() ? travel_part().travel_text[index]
                                                    : std::string();
}

bool campaign::colony_ship_waits(entt::entity system) const { return ending_service().ends_at(world_, system); }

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
        ships().player_model()->break_panel(rng_);
        if (auto* v = player_vars())
            v->values[world_var::panels_broken] = ships().player_model()->panels_broken();
        break;
    case 1:
        ships().player_model()->mend_panels();
        if (auto* v = player_vars()) {
            v->values[world_var::panels_broken] = 0;
            v->values[data().talk.panels_mended_var] = 1;
        }
        break;
    case 3:
        if (auto* v = player_vars())
            raise_the_counter(*v);
        break;
    case 6:
        if (current_cluster_ == stripping_cluster)
            ships().player_model()->strip(rng_);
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
        end_the_visit();
        travelling().ship_adrift() = true;
        travelling().space_position() = put.at;
        talks_part().teleported = true;
        break;
    }
    case 2:
        give_up_systems(world_, argument, talks_part().emptied);
        break;
    default:
        break; // (the others are not applied yet)
    }
}

} // namespace starspeed::games::common
