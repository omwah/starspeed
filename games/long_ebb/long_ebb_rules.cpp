#include "games/long_ebb/long_ebb_rules.h"

#include "games/common/campaign/campaign_view_adapter.h"
#include "games/common/hooks/combat_rules.h"
#include "games/common/hooks/ending_rules.h"
#include "games/common/hooks/game_data.h"
#include "games/common/hooks/game_flow.h"
#include "games/common/hooks/game_pages.h"
#include "games/common/hooks/menu_lines.h"
#include "games/common/hooks/mining_rules.h"
#include "games/common/hooks/page_keys.h"
#include "games/common/hooks/port_pages.h"
#include "games/common/hooks/species_rules.h"
#include "games/common/hooks/talk_actions.h"
#include "games/common/hooks/world_events.h"
#include "games/common/survey/survey.h"
#include "games/common/world/components.h"
#include "games/long_ebb/long_ebb_ending.h"
#include "games/long_ebb/long_ebb_fights.h"
#include "games/long_ebb/long_ebb_gauntlet.h"
#include "games/long_ebb/long_ebb_story.h"
#include "games/long_ebb/long_ebb_talk.h"

#include <algorithm>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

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

/// A number of the ship's arithmetic: what `rules/ship.json` gives under `numbers`, or the game's
/// own where it gives none.
int number_of(const declared_ship& ship, const char* name, int otherwise) {
    return ship.layout ? ship.layout->number(name, otherwise) : otherwise;
}

/// The spares of the item with this id, or null where the ship has none of that name.
int* spares_of(declared_ship& ship, std::string_view id) {
    if (!ship.layout)
        return nullptr;
    const auto& ids = ship.layout->item_ids;
    const auto at = std::find(ids.begin(), ids.end(), id);
    const auto number = static_cast<std::size_t>(at - ids.begin());
    return at == ids.end() || number >= ship.spares.size() ? nullptr : &ship.spares[number];
}

/// Runs `deal` (a hit's or a demand's taking from the reserves) with the plating item counted as
/// the ship's plating, which is spent before any other spare, and with the seed cases put aside,
/// which a hit or a demand never takes. What is left of both is put back after.
template <class Deal> int with_plating_first(declared_ship& ship, Deal&& deal) {
    int* const plating = spares_of(ship, "plating");
    int* const cases = spares_of(ship, "seed_case");
    const int own = ship.plating;
    const int armour = plating ? *plating : 0;
    const int aside = cases ? *cases : 0;
    if (plating)
        *plating = 0;
    if (cases)
        *cases = 0;
    ship.plating += armour;
    const int result = deal();
    // (The item's plating is spent first: the ship's own, if it has any, is kept until it is gone.)
    const int left = ship.plating;
    ship.plating = std::min(own, left);
    if (plating)
        *plating += left - ship.plating;
    if (cases)
        *cases += aside;
    return result;
}

/// The ship's arithmetic: what its working parts give (`ship_numbers`), and
/// the program's plain stand-in for what a hit, a demand or a talk takes.
class ebb_ship_rules final : public hooks::ship_rules {
public:
    int gun_delay(const declared_ship& ship) const override {
        // (Emitters past the most counted here add to the rate by the shape's `above_count`.)
        const int emitters =
            std::min(working_of(ship, "lance_emitter"),
                     number_of(ship, "most_emitters", ship_numbers::most_emitters));
        return std::max(1,
                        number_of(ship, "gun_delay", ship_numbers::gun_delay) -
                            number_of(ship, "delay_per_emitter", ship_numbers::delay_per_emitter) *
                                emitters);
    }
    int gun_damage(const declared_ship& ship) const override {
        const int lenses = working_of(ship, "lance_lens");
        // (A game may give the whole damage of so many working lenses, over what each adds.)
        const int full = number_of(ship, "full_lenses", 0);
        const int plain = ship_numbers::gun_damage + ship_numbers::damage_per_lens * lenses;
        return full > 0 && lenses >= full ? number_of(ship, "full_lens_damage", plain) : plain;
    }
    int power_capacity(const declared_ship& ship) const override {
        return number_of(ship, "power_per_cell", ship_numbers::power_per_cell) *
               working_of(ship, "cell_stack");
    }
    int radar_reach(const declared_ship& ship) const override {
        return 100 + number_of(ship, "radar_percent_per_eye", ship_numbers::radar_percent_per_eye) *
                         working_of(ship, "range_eye");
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
        // (A hit is worth one part for each `points_per_part` points of it. With a hull the
        // table of `rules/ship.json` says where it lands, and what breaks no part wears the
        // hull. A ship file with none is dealt it as follows: the bay is drawn evenly, and what a
        // bay has no part left to give passes to the plating, then the spares.)
        // (What is returned is the points that broke nothing, which the fight counts as taken by
        // the ship's plating: all of a hit that is under a part, and what the parts asked for did
        // not find, with the points that were less than a part.)
        if (ship.layout && ship.layout->hull)
            return combat::standard_ship::hit_with_hull(ship, effect, amount,
                                                        ship_numbers::points_per_part, rng);
        const int parts = amount / ship_numbers::points_per_part;
        if (parts <= 0)
            return amount;
        const int missed = with_plating_first(
            ship, [&] { return combat::standard_ship::hit(ship, effect, parts, rng); });
        return missed * ship_numbers::points_per_part + amount % ship_numbers::points_per_part;
    }
    int demand(declared_ship& ship, int count, core::rng& rng) const override {
        return with_plating_first(ship,
                                  [&] { return combat::standard_ship::demand(ship, count, rng); });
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
    void after_fight(hooks::campaign_view& view, hooks::variable_map& vars,
                     hooks::species_number species, int level) override {
        gauntlet::won(view, vars, species);
        gauntlet::wing_won(view, vars, species, level);
    }
    void settle_tally(hooks::campaign_view&, hooks::variable_map&, hooks::species_number) override {
    }
};

/// Damage is one scale from the first day to the last.
class ebb_combat_rules final : public hooks::combat_rules {
public:
    std::int16_t damage_unit(int, std::int64_t) const override { return 1; }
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

/// Every deposit gives one of what its kind yields for one scoop pod item of the hold, which the
/// mining spends.
class ebb_mining_rules final : public hooks::mining_rules {
public:
    survey::mine_result mine(survey::mining_hold& hold, survey::mining_site& site,
                             trade::holdings* cargo) const override {
        // (The pods are the scoop pod items the hold holds: the counter follows them.)
        const int pod = cargo ? cargo->items().find("scoop_pod") : -1;
        if (pod >= 0)
            hold.pods = static_cast<int>(std::min<std::int32_t>(cargo->count(pod), 32767));
        const auto result = survey::mine_into(hold, site, cargo);
        if (pod >= 0 && result == survey::mine_result::mined)
            cargo->add(pod, -1);
        return result;
    }
};

/// The game ends at the day of the Ebb, on the next arrival; how it went is what the story has
/// kept (`long_ebb_story.h`), which the ending's page is written from (`long_ebb_ending.h`).
class ebb_ending_rules final : public hooks::ending_rules {
public:
    bool ends_at(const entt::registry& world, entt::entity) const override {
        return story::deadline_reached(world);
    }
    hooks::ending_outcome outcome(hooks::campaign_view& view) override {
        // (A run that has not ended by a talk ends here, by the days: the first end stands.)
        if (story::deadline_reached(view.world()))
            story::finish(view, story::ended_by::deadline);
        // (The words are the game's own list; a view without them gives the outcome alone.)
        static const std::vector<std::string> none;
        const auto* const campaign = dynamic_cast<common::campaign_view_adapter*>(&view);
        return ending::outcome_of(view, campaign ? campaign->screen_words().ending : none);
    }
};

/// The pages the program makes from the original games' rules, which this game has no use for: its
/// ending is shown from its layout and the page its rules write, and it has no status page.
class ebb_game_pages final : public hooks::game_pages {
public:
    std::unique_ptr<ui::screen> status_page(hooks::campaign_view&) override { return nullptr; }
    std::unique_ptr<ui::screen> ending(hooks::campaign_view&,
                                       const common::ending_outcome&) override {
        return nullptr;
    }
};

/// The system the tug is at (`otherwise` when it is at none, as in a world with no tug).
entt::entity tug_system(hooks::campaign_view& view, entt::entity otherwise) {
    for (const auto player : view.world().view<player_tag>())
        if (const auto* const at = view.world().try_get<location>(player);
            at && at->system != entt::null && view.world().valid(at->system))
            return at->system;
    return otherwise;
}

/// The cockpit at a system, with the people's ships in it as an arrival finds them.
hooks::flow_step cockpit_at(entt::entity system) {
    hooks::flow_step step{"cockpit", {}};
    step.args.numbers.emplace("approach", 1);
    step.args.system = system;
    return step;
}

/// Where the game goes between its screens: a new game opens the Warden's talk (at Harbour, where
/// the tug lies) and, when that talk is over, the cockpit; an arrival shows the cockpit at the
/// system, from which a probe brings up the system's page. Everything else goes where the campaign
/// takes it.
class ebb_game_flow final : public hooks::game_flow {
public:
    std::optional<hooks::flow_step> next(hooks::campaign_view& view,
                                         const hooks::flow_event& event) override {
        using kind = hooks::flow_event::kind;
        if (event.what == kind::game_started) {
            const int warden = view.species_of("warden");
            if (warden == hooks::no_species)
                return std::nullopt;
            opening_ = true;
            hooks::flow_step step{"talk", {}};
            step.args.numbers.emplace("species", warden);
            return step;
        }
        // (A run that has ended shows its ending: the pod's coming home and a talk that ended the
        // run lead there, and so does an arrival that finds it over. A system page would offer
        // more to do.)
        const auto ended = view.vars().find(story::ended_variable);
        const bool over = ended != view.vars().end() && ended->second != 0;
        if (event.what == kind::ship_lost && over)
            return hooks::flow_step{"ending", {}};
        // (The first talk is over: the cockpit, with the chart a key from it (N), not the menu the
        // new game was started from.)
        if (event.what == kind::talk_ended && (std::exchange(opening_, false) || over))
            return over ? hooks::flow_step{"ending", {}}
                        : cockpit_at(tug_system(view, event.system));
        if (event.what == kind::arrived && event.system != entt::null)
            return over ? hooks::flow_step{"ending", {}} : cockpit_at(event.system);
        // (The probe brings up the page of the system it reached.)
        if (event.what == kind::named && event.name == "probe" && !over &&
            event.system != entt::null)
            return hooks::flow_step{"system_view", {{}, {}, event.system}};
        // (Leaving the chart, flying from the page of a system, and leaving the page, go to the
        // cockpit, which is where the tug is: the page of a place not yet reached may be open, and
        // flying from it does not take the cockpit there.)
        if (event.what == kind::named && (event.name == "chart_left" || event.name == "fly") &&
            !over)
            return cockpit_at(tug_system(view, event.system));
        return std::nullopt;
    }

private:
    bool opening_ = false; ///< the talk a new game opened is the one open
};

/// What time and arrival do to the world: nothing is refilled by visiting home, and the escape pod
/// does not give a new ship (the game ends when the tug is lost).
class ebb_world_events final : public hooks::world_events {
public:
    void leg_flown(hooks::campaign_view& view, int) override {
        // (On the way the tug is at no system: the Log has nothing to say of the Ebb round it.)
        story::note_stage_here(view, entt::null);
    }
    void arrived(hooks::campaign_view& view, entt::entity system) override {
        // (The days of the journey have been added: a system whose day has come is under the Ebb
        // before its page is shown, and what the script counted is answered.)
        story::apply_tide(view);
        story::reconcile(view);
        story::note_stage_here(view, system);
    }
    bool refuses_journeys() const override { return true; }
    std::string refuse_journey(hooks::campaign_view& view, entt::entity from, entt::entity to,
                               int legs) override {
        return story::refuse_journey(view, from, to, legs);
    }
    bool notes_journeys() const override { return true; }
    std::string journey_note(hooks::campaign_view& view, entt::entity from, entt::entity to,
                             int legs) override {
        return story::journey_note(view, from, to, legs);
    }
    std::string cockpit_warning(hooks::campaign_view& view, entt::entity system) override {
        return story::warning_at(view, system);
    }
    void at_system(hooks::campaign_view& view, entt::entity system, bool departing) override {
        if (departing)
            story::forget_harbour_notices(view);
        story::restock_buoys(view, system, departing);
        story::mend_at_harbour(view, system, departing);
        // (Being at Harbour is enough: no talk with the Warden is needed.)
        const int home = view.species_of("warden");
        if (home != hooks::no_species && view.world().get<star_system_info>(system).species == home)
            story::send_gunner(view);
    }
    std::string cockpit_notice(hooks::campaign_view& view) override {
        if (auto said = story::loan_notice(view); !said.empty())
            return said;
        // (The hull first, as Harbour does it first: then the buoys.)
        if (auto said = story::hull_notice(view); !said.empty())
            return said;
        if (auto said = story::buoy_notice(view); !said.empty())
            return said;
        if (auto said = story::gunner_notice(view); !said.empty())
            return said;
        return story::wingman_notice(view);
    }
    void loaded(hooks::campaign_view& view) override { story::on_loaded(view); }
    screens::chart_overlay chart_marks(hooks::campaign_view& view) override {
        return story::chart_marks(view);
    }
    screens::clock_reading cockpit_clock(hooks::campaign_view& view) override {
        return story::cockpit_clock(view);
    }
    bool fight_won(hooks::campaign_view&, hooks::species_number, int) override { return false; }
    bool spares_base(hooks::campaign_view&, hooks::species_number, entt::entity) override {
        return false;
    }
    void base_beaten(hooks::campaign_view&, entt::entity) override {}
    void ship_lost(hooks::campaign_view& view) override {
        // (The pod reaches Harbour with the ship it has, and the day is the deadline's.)
        view.vars()[day_variable] = ship_numbers::deadline;
        view.vars()["ebb.day"] = ship_numbers::deadline;
        story::apply_tide(view);
        story::finish(view, story::ended_by::lost);
    }
    hooks::home_refit_state home_visit(hooks::campaign_view&,
                                       hooks::home_refit_state arriving) override {
        return arriving;
    }
    hooks::pod_trip pod(hooks::campaign_view& view) override {
        hooks::pod_trip trip;
        // (Harbour is home: the Warden's people hold it, and the pod goes there.)
        if (const int warden = view.species_of("warden"); warden != hooks::no_species)
            trip.home_species = warden;
        trip.replaces_ship = false;
        trip.restocks = false;
        trip.days = 0;
        trip.armour = 0;
        return trip;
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
    replace<hooks::game_pages, ebb_game_pages>(host);
    replace<hooks::world_events, ebb_world_events>(host);
    replace<hooks::port_pages, ebb_port_pages>(host);
    replace<hooks::menu_lines, ebb_menu_lines>(host);
    replace<hooks::page_keys, ebb_page_keys>(host);
    host.context().decorate<hooks::fight_rules>(
        [](std::unique_ptr<hooks::fight_rules>) { return make_fight_rules(); });
    host.context().decorate<hooks::talk_actions>(
        [](std::unique_ptr<hooks::talk_actions>) { return make_talk_actions(); });
}

} // namespace starspeed::games::long_ebb
