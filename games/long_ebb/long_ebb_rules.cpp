#include "games/long_ebb/long_ebb_rules.h"

#include "games/common/campaign/campaign_view_adapter.h"
#include "games/common/hooks/combat_rules.h"
#include "games/common/hooks/ending_rules.h"
#include "games/common/hooks/game_data.h"
#include "games/common/hooks/game_flow.h"
#include "games/common/hooks/menu_lines.h"
#include "games/common/hooks/mining_rules.h"
#include "games/common/hooks/page_keys.h"
#include "games/common/hooks/port_pages.h"
#include "games/common/hooks/species_rules.h"
#include "games/common/hooks/talk_actions.h"
#include "games/common/hooks/world_events.h"
#include "games/common/survey/survey.h"
#include "games/common/world/components.h"

#include <algorithm>
#include <cstdint>
#include <memory>
#include <optional>
#include <string_view>
#include <utility>

namespace starspeed::games::long_ebb {

namespace {

using combat::declared_ship;

/// The variable that holds the day: the scripts add to it as legs are flown (`scripts/main.lua`).
constexpr const char* day_variable = "mod.long-ebb.day";

/// How many sockets of the ship hold a working part of the item with this id.
int working_of(const declared_ship& ship, std::string_view id) {
    int found = 0;
    if (!ship.layout)
        return found;
    for (const auto& bay : ship.bays)
        for (const auto& socket : bay)
            if (socket.working && socket.part >= 0 &&
                static_cast<std::size_t>(socket.part) < ship.layout->item_ids.size() &&
                ship.layout->item_ids[static_cast<std::size_t>(socket.part)] == id)
                ++found;
    return found;
}

/// The ship's arithmetic: what its working parts give (`ship_numbers`), and
/// the program's plain stand-in for what a hit, a demand or a talk takes.
class ebb_ship_rules final : public hooks::ship_rules {
public:
    int gun_delay(const declared_ship& ship) const override {
        const int emitters =
            std::min(working_of(ship, "lance_emitter"), ship_numbers::most_emitters);
        return ship_numbers::gun_delay - ship_numbers::delay_per_emitter * emitters;
    }
    int gun_damage(const declared_ship& ship) const override {
        return ship_numbers::gun_damage +
               ship_numbers::damage_per_lens * working_of(ship, "lance_lens");
    }
    int power_capacity(const declared_ship& ship) const override {
        return ship_numbers::power_per_cell * working_of(ship, "cell_stack");
    }
    int shield_front(const declared_ship& ship) const override {
        return std::min(ship_numbers::screen_per_working * working_of(ship, "fore_screen"),
                        ship_numbers::most_screen);
    }
    int shield_back(const declared_ship& ship) const override {
        return std::min(ship_numbers::screen_per_working * working_of(ship, "aft_screen"),
                        ship_numbers::most_screen);
    }
    int drive_working(const declared_ship& ship) const override {
        return std::min(working_of(ship, "spin_coil"), working_of(ship, "thrust_bell"));
    }
    int fuel_for(const declared_ship& ship, int) const override {
        switch (drive_working(ship)) {
        case 0:
            return ship_numbers::fuel_no_pairs;
        case 1:
            return ship_numbers::fuel_one_pair;
        case 2:
            return ship_numbers::fuel_two_pairs;
        default:
            return ship_numbers::fuel_three_pairs;
        }
    }
    int hit(declared_ship& ship, hooks::hit_effect effect, int amount,
            core::rng& rng) const override {
        // (A hit is worth one part for each `points_per_part` points of it; the bay is drawn
        // evenly, and what a bay has no part left to give passes to the plating, then the spares.)
        // (What is returned is the points that broke nothing, which the fight counts as taken by
        // the ship's plating: all of a hit that is under a part, and what the parts asked for did
        // not find, with the points that were less than a part.)
        const int parts = amount / ship_numbers::points_per_part;
        if (parts <= 0)
            return amount;
        const int missed = combat::standard_ship::hit(ship, effect, parts, rng);
        return missed * ship_numbers::points_per_part + amount % ship_numbers::points_per_part;
    }
    int demand(declared_ship& ship, int count, core::rng& rng) const override {
        return combat::standard_ship::demand(ship, count, rng);
    }
    void strip(declared_ship& ship, core::rng& rng) const override {
        combat::standard_ship::strip(ship, rng);
    }
    void surrender(declared_ship& ship) const override { combat::standard_ship::surrender(ship); }
    void restore(declared_ship& ship, int bay) const override {
        combat::standard_ship::restore(ship, bay);
    }
};

/// The species' records start as the data says, and nothing in the Shoal takes stock or tallies.
class ebb_species_rules final : public hooks::species_rules {
public:
    void start(hooks::campaign_view& view, hooks::variable_map& vars) override {
        // (A game with its own fields keeps each by name, as `species.<number>.<field>`.)
        for (const auto& s : view.data().species_list)
            for (const auto& [offset, value] : s.starting_record)
                vars[view.data().layout.variable(s.number, static_cast<unsigned>(offset))] = value;
    }
    void take_stock(hooks::campaign_view&, hooks::variable_map&) override {}
    void settle_tally(hooks::campaign_view&, hooks::variable_map&, hooks::species_number) override {
    }
};

/// Damage is one scale from the first day to the last.
class ebb_combat_rules final : public hooks::combat_rules {
public:
    std::int16_t damage_unit(int, std::int64_t) const override { return 192; }
    int hit_amount(hooks::species_number, int amount) const override { return amount; }
    int systems_hit(combat::ship_systems& ship, hooks::species_number, hooks::hit_effect effect,
                    int amount, core::rng& rng) const override {
        return ship.hit(effect, amount, rng);
    }
    hooks::approach_rules approach(hooks::species_number,
                                   const hooks::approach_rules& standard) const override {
        return standard;
    }
};

/// Every deposit gives one of what its kind yields for one pod.
class ebb_mining_rules final : public hooks::mining_rules {
public:
    survey::mine_result mine(survey::mining_hold& hold, survey::mining_site& site,
                             trade::holdings* cargo) const override {
        return survey::mine_into(hold, site, cargo);
    }
};

/// The game ends by the ending rules, not by an arrival that nothing here says is the end yet.
class ebb_ending_rules final : public hooks::ending_rules {
public:
    bool ends_at(const entt::registry&, entt::entity) const override { return false; }
    hooks::ending_outcome outcome(hooks::campaign_view&) override { return {}; }
};

/// The campaign goes where it goes when no one says otherwise.
class ebb_game_flow final : public hooks::game_flow {
public:
    std::optional<hooks::flow_step> next(hooks::campaign_view&, const hooks::flow_event&) override {
        return std::nullopt;
    }
};

/// What time and arrival do to the world: nothing is refilled by visiting home, and the escape pod
/// does not give a new ship (the game ends when the tug is lost).
class ebb_world_events final : public hooks::world_events {
public:
    void leg_flown(hooks::campaign_view&, int) override {}
    void arrived(hooks::campaign_view&, entt::entity) override {}
    bool fight_won(hooks::campaign_view&, hooks::species_number, int) override { return false; }
    bool spares_base(hooks::campaign_view&, hooks::species_number, entt::entity) override {
        return false;
    }
    void base_beaten(hooks::campaign_view&, entt::entity) override {}
    void ship_lost(hooks::campaign_view& view) override {
        // (The pod reaches Harbour with the ship it has, and the day is the deadline's.)
        view.vars()[day_variable] = ship_numbers::deadline;
        view.vars()["ebb.day"] = ship_numbers::deadline;
    }
    hooks::home_refit_state home_visit(hooks::campaign_view&,
                                       hooks::home_refit_state arriving) override {
        return arriving;
    }
    hooks::pod_trip pod(hooks::campaign_view&) override {
        hooks::pod_trip trip;
        trip.replaces_ship = false;
        trip.restocks = false;
        trip.days = 0;
        trip.armour = 0;
        return trip;
    }
};

/// Where the tug is, for the conversations' variables: the day (the game's own `mod.long-ebb.day`
/// is the one source, kept by the scripts as legs are flown and by the pod rule; `ebb.day` is a
/// copy of it for the graphs), `ebb.place` (0 away from every system, else the system's number plus
/// one), `ebb.drowned` (1 when the system has drowned: its field `drowns_on` is not past), and for
/// each item `have.<id>` (the hold's and the working fitted parts').
void tell_where(hooks::campaign_view& view, hooks::variable_map& vars) {
    const auto day_at = vars.find(day_variable);
    const std::int64_t day = day_at == vars.end() ? 0 : day_at->second;
    vars["ebb.day"] = day;
    std::int64_t place = 0, drowned = 0;
    auto& world = view.world();
    for (const auto player : world.view<player_tag, location>()) {
        const auto at = world.get<location>(player).system;
        const auto* const info = world.valid(at) ? world.try_get<star_system_info>(at) : nullptr;
        if (!info)
            continue;
        place = info->index + 1;
        if (const auto* const fields = world.try_get<system_fields>(at))
            if (const auto found = fields->values.find("drowns_on");
                found != fields->values.end() && found->second > 0 && day >= found->second)
                drowned = 1;
    }
    vars["ebb.place"] = place;
    vars["ebb.drowned"] = drowned;
    const auto& items = *view.data().items;
    const auto* const ship = view.player_model().declared();
    for (std::size_t i = 0; i < items.size(); ++i) {
        const auto& id = items.at(static_cast<int>(i)).id;
        vars["have." + id] =
            view.cargo().count(static_cast<int>(i)) + (ship ? working_of(*ship, id) : 0);
    }
}

/// The conversations' actions that open the trade page (`trade` and `trade_special:<table>`, the
/// table one of `talk_prices.json`) and that say where the tug is (`ebb:where`; it is also done as
/// each conversation opens, before its first words are read). The game's other actions are
/// written with its conversations.
class ebb_talk_actions final : public hooks::talk_actions {
public:
    hooks::talk_result run(hooks::campaign_view& view, const hooks::talk_call& call) override {
        hooks::talk_result result;
        if (call.name == "ebb" && call.arg == "where") {
            result.handled = true;
            tell_where(view, *call.vars);
        } else if (call.name == "trade") {
            result.handled = true;
            result.follow_up = "trade";
        } else if (call.name == "trade_special" && !call.arg.empty()) {
            result.handled = true;
            result.follow_up = "trade_special:" + call.arg;
        }
        return result;
    }
    void opened(hooks::campaign_view& view, hooks::species_number) override {
        tell_where(view, view.vars());
    }
    std::function<std::string(int)> insert(hooks::campaign_view&, hooks::species_number) override {
        return {};
    }
};

/// The program's own pages (the title, pause, settings and the file dialog), which the campaign
/// builds from the game's window layout and which no rule of a game decides.
class ebb_port_pages final : public hooks::port_pages {
public:
    std::unique_ptr<ui::screen> title(hooks::campaign_view& view) override {
        auto* const campaign = dynamic_cast<common::campaign_view_adapter*>(&view);
        return campaign ? campaign->original_title() : nullptr;
    }
    std::unique_ptr<ui::screen> pause_menu(hooks::campaign_view& view, pause_answer answer,
                                           bool practice, bool no_save) override {
        auto* const campaign = dynamic_cast<common::campaign_view_adapter*>(&view);
        return campaign ? campaign->original_pause_menu(std::move(answer), practice, no_save)
                        : nullptr;
    }
    std::unique_ptr<ui::screen> settings(hooks::campaign_view& view) override {
        auto* const campaign = dynamic_cast<common::campaign_view_adapter*>(&view);
        return campaign ? campaign->original_settings() : nullptr;
    }
    std::unique_ptr<ui::screen> file_dialog(hooks::campaign_view& view, bool saving,
                                            screen_sink sink) override {
        auto* const campaign = dynamic_cast<common::campaign_view_adapter*>(&view);
        return campaign ? campaign->original_file_dialog(saving, std::move(sink)) : nullptr;
    }
};

/// The lines the program puts under its own menus (Save, Load, Settings, Quit).
class ebb_menu_lines final : public hooks::menu_lines {
public:
    std::vector<hooks::menu_line> below(hooks::campaign_view& view,
                                        std::string_view menu) override {
        auto* const campaign = dynamic_cast<common::campaign_view_adapter*>(&view);
        return campaign ? campaign->original_menu_lines(menu) : std::vector<hooks::menu_line>{};
    }
};

/// No key of the game opens a page of its own yet.
class ebb_page_keys final : public hooks::page_keys {
public:
    std::unique_ptr<ui::screen> pressed(hooks::campaign_view&, const input::input_state&) override {
        return nullptr;
    }
};

/// Installs `Rule` in place of the service's rule of the original games.
template <class Service, class Rule> void replace(hooks::mod_host& host) {
    host.context().decorate<Service>([](std::unique_ptr<Service>) -> std::unique_ptr<Service> {
        return std::make_unique<Rule>();
    });
}

} // namespace

std::unique_ptr<hooks::ship_rules> make_ship_rules() {
    return std::make_unique<ebb_ship_rules>();
}

void replace_rules(hooks::mod_host& host) {
    replace<hooks::ship_rules, ebb_ship_rules>(host);
    replace<hooks::species_rules, ebb_species_rules>(host);
    replace<hooks::combat_rules, ebb_combat_rules>(host);
    replace<hooks::mining_rules, ebb_mining_rules>(host);
    replace<hooks::ending_rules, ebb_ending_rules>(host);
    replace<hooks::game_flow, ebb_game_flow>(host);
    replace<hooks::world_events, ebb_world_events>(host);
    replace<hooks::port_pages, ebb_port_pages>(host);
    replace<hooks::menu_lines, ebb_menu_lines>(host);
    replace<hooks::page_keys, ebb_page_keys>(host);
    replace<hooks::talk_actions, ebb_talk_actions>(host);
}

} // namespace starspeed::games::long_ebb
