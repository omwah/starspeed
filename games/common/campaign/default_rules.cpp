#include "games/common/campaign/default_rules.h"

#include "ext/event_bus.h"
#include "games/common/campaign/campaign_view_adapter.h"
#include "games/common/campaign/species.h"
#include "games/common/campaign/species_vars_of.h"
#include "games/common/campaign/travel.h"
#include "games/common/campaign/world_vars.h"
#include "games/common/hooks/game_data.h"
#include "games/common/hooks/game_pages.h"
#include "games/common/hooks/menu_lines.h"
#include "games/common/hooks/page_keys.h"
#include "games/common/hooks/port_pages.h"
#include "games/common/hooks/save_sections.h"
#include "games/common/hooks/traits.h"
#include "games/common/present/presentation.h"
#include "games/common/world/components.h"

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace starspeed::games::common {

namespace {

inherited_rule_stop& stop_for_inherited_rule() {
    static inherited_rule_stop stop = [](std::string_view service) {
        std::fprintf(stderr,
                     "error: the game has its own rules, but has not replaced the rule \"%.*s\" of "
                     "the original games, "
                     "and the game has reached it\n",
                     static_cast<int>(service.size()), service.data());
        std::abort();
    };
    return stop;
}

/// What every rule of the original games is: it knows its service's name, and in a game with its
/// own rules reaching it stops the program.
class original_rule {
public:
    original_rule(std::string_view service, bool own_rules)
        : service_(service), own_rules_(own_rules) {}
    virtual ~original_rule() = default;
    /// The service this is the original's rule of.
    std::string_view service() const { return service_; }

protected:
    /// Called first by every method of an original rule: stops the program in a game with its own
    /// rules.
    void reached() const {
        if (own_rules_)
            stop_for_inherited_rule()(service_);
    }

    /// Called first by a rule that has a refusal to give instead of an answer (a fight's rules, a
    /// page): in a game with its own rules that has not replaced it, writes once, naming the
    /// service, that the rule is refused; the caller then gives its refusal (no rules, no page) and
    /// the game goes on. False for the originals' own games.
    bool refuses() const {
        if (!own_rules_)
            return false;
        if (!told_) {
            told_ = true;
            std::fprintf(stderr,
                         "warning: the game has its own rules, but has not replaced the rule "
                         "\"%.*s\" of the original games; it is refused (nothing is shown or "
                         "fought) wherever the game reaches it\n",
                         static_cast<int>(service_.size()), service_.data());
        }
        return true;
    }

private:
    std::string_view service_;
    bool own_rules_;
    mutable bool told_ = false;
};

class original_travel_rules final : public hooks::travel_rules, public original_rule {
public:
    explicit original_travel_rules(bool own_rules = false)
        : original_rule("travel_rules", own_rules) {}
    int fuel_for(int length, int working_pairs) const override {
        reached();
        return spindrive_fuel(length, working_pairs);
    }
    std::vector<int> legs(int distance) const override {
        reached();
        return journey_legs(distance);
    }
    // (The four below are the program's own, driven by the game's data: a game with its own rules may use them
    // as they are, in the flow of a journey, and so reaching them is no mistake.)
    encounter roll_encounter(const encounter_world& world) override {
        return common::roll_encounter(world);
    }
    bool attacks(int, hooks::species_number species, const attack_rule& rule, const hooks::standing_fn& standing,
                 const hooks::random15_fn& random) override {
        return species_attacks(rule, species, standing, random);
    }
    bool answers_hail(int, hooks::species_number, bool attacks) const override {
        return !attacks;
    }
    int meeting_seconds(int, hooks::species_number, int seconds) const override {
        return seconds;
    }
};

class original_trade_rules final : public hooks::trade_rules, public original_rule {
public:
    explicit original_trade_rules(bool own_rules = false)
        : original_rule("trade_rules", own_rules) {}
    trade::price_row prices(hooks::species_number,
                            const trade::price_row& standard) const override {
        reached();
        return standard;
    }
    bool acceptable(int offered, int requested) const override {
        reached();
        return trade::deal_is_fair(offered, requested);
    }
};

class original_combat_rules final : public hooks::combat_rules, public original_rule {
public:
    using damage_rule = std::int16_t (*)(int cluster, std::int64_t score);
    original_combat_rules(bool own_rules, damage_rule damage)
        : original_rule("combat_rules", own_rules), damage_(damage) {}
    std::int16_t damage_unit(int cluster, std::int64_t score) const override {
        reached();
        return damage_ ? damage_(cluster, score) : std::int16_t{0xC0};
    }
    int hit_amount(hooks::species_number, int amount) const override {
        reached();
        return amount;
    }
    int systems_hit(combat::ship_systems& ship, hooks::species_number, hooks::hit_effect effect,
                    int amount, core::rng& rng) const override {
        reached();
        return ship.hit(effect, amount, rng);
    }
    hooks::approach_rules approach(hooks::species_number,
                                   const hooks::approach_rules& standard) const override {
        reached();
        return standard;
    }

private:
    damage_rule damage_; ///< the side's numbers (side_makers.h)
};

/// The program's own arithmetic for a ship of a game's own shape: simple rules that read how many
/// parts work (`combat::standard_ship`), and the fuel of the original games' drive.
class original_ship_rules final : public hooks::ship_rules, public original_rule {
public:
    explicit original_ship_rules(bool own_rules = false) : original_rule("ship_rules", own_rules) {}
    int gun_delay(const combat::declared_ship& ship) const override {
        reached();
        return combat::standard_ship::gun_delay(ship);
    }
    int gun_damage(const combat::declared_ship& ship) const override {
        reached();
        return combat::standard_ship::gun_damage(ship);
    }
    int power_capacity(const combat::declared_ship& ship) const override {
        reached();
        return combat::standard_ship::power(ship);
    }
    int shield_front(const combat::declared_ship& ship) const override {
        reached();
        return combat::standard_ship::shield_front(ship);
    }
    int shield_back(const combat::declared_ship& ship) const override {
        reached();
        return combat::standard_ship::shield_back(ship);
    }
    int drive_working(const combat::declared_ship& ship) const override {
        reached();
        return combat::standard_ship::drive_working(ship);
    }
    int fuel_for(const combat::declared_ship& ship, int length) const override {
        reached();
        return spindrive_fuel(length, combat::standard_ship::drive_working(ship));
    }
    int hit(combat::declared_ship& ship, hooks::hit_effect effect, int amount,
            core::rng& rng) const override {
        reached();
        return combat::standard_ship::hit(ship, effect, amount, rng);
    }
    int demand(combat::declared_ship& ship, int count, core::rng& rng) const override {
        reached();
        return combat::standard_ship::demand(ship, count, rng);
    }
    void strip(combat::declared_ship& ship, core::rng& rng) const override {
        reached();
        combat::standard_ship::strip(ship, rng);
    }
    void surrender(combat::declared_ship& ship) const override {
        reached();
        combat::standard_ship::surrender(ship);
    }
    void restore(combat::declared_ship& ship, int bay) const override {
        reached();
        combat::standard_ship::restore(ship, bay);
    }
};

class original_fight_rules final : public hooks::fight_rules, public original_rule {
public:
    original_fight_rules(std::shared_ptr<const combat::species_makers> makers, bool own_rules)
        : original_rule("fight_rules", own_rules), makers_(std::move(makers)) {}
    std::shared_ptr<const combat::enemy_species>
    species(hooks::species_number number, const hooks::fight_data& data) const override {
        if (refuses())
            return nullptr; // (the fight does not open: the player stays where the journey was)
        const auto* traits = data.traits ? data.traits(number) : nullptr;
        if (!traits || traits->fight.empty())
            return nullptr;
        const auto& name = traits->fight;
        // (Ships' numbers under another name than the maker's are given to it under its own.)
        const auto& numbers = traits->stats;
        const auto stats =
            numbers.empty() || numbers == name ? data.stats : data.stats.serving(numbers, name);
        // (A registered maker comes before the one that builds from the game's files.)
        if (makers_->has(name))
            return makers_->make(name, stats);
        const auto file = data.files.find(name);
        return file == data.files.end() ? nullptr
                                        : makers_->make_from_files(name, file->second, stats);
    }

private:
    std::shared_ptr<const combat::species_makers> makers_;
};

class original_mining_rules final : public hooks::mining_rules, public original_rule {
public:
    explicit original_mining_rules(bool own_rules = false)
        : original_rule("mining_rules", own_rules) {}
    survey::mine_result mine(survey::mining_hold& hold, survey::mining_site& site,
                             trade::holdings* cargo) const override {
        reached();
        return survey::mine_into(hold, site, cargo);
    }
};

class original_ending_rules final : public hooks::ending_rules, public original_rule {
public:
    explicit original_ending_rules(bool own_rules = false)
        : original_rule("ending_rules", own_rules) {}
    hooks::ending_outcome outcome(hooks::campaign_view& view) override {
        reached();
        auto* const campaign = dynamic_cast<campaign_view_adapter*>(&view);
        return campaign ? campaign->original_ending_outcome() : hooks::ending_outcome{};
    }

    // The expedition is over when the page that tells of the goals met has been read (see the status page) and the
    // ship then arrives at a system where a colony site, a deposit of the fifth kind, has been mined: the colony
    // ship meets it there.
    bool ends_at(const entt::registry& world, entt::entity system) const override {
        reached();
        constexpr std::uint8_t mined_colony_site = 0x14;
        bool read = false;
        for (const auto p : world.view<variables>())
            read = read || world.get<variables>(p).get(world_var::congratulated) != 0;
        const auto* deposits = world.try_get<system_deposits>(system);
        return read && deposits &&
               std::find(deposits->slots.begin(), deposits->slots.end(), mined_colony_site) != deposits->slots.end();
    }
};

/// The originals' flow: no opinion on any event, so the campaign goes where it always has.
class original_game_flow final : public hooks::game_flow, public original_rule {
public:
    explicit original_game_flow(bool own_rules = false) : original_rule("game_flow", own_rules) {}
    std::optional<hooks::flow_step> next(hooks::campaign_view&, const hooks::flow_event&) override {
        reached();
        return std::nullopt;
    }
};

class original_species_rules final : public hooks::species_rules, public original_rule {
public:
    original_species_rules(std::shared_ptr<const hooks::species_handlers> handlers, bool own_rules)
        : original_rule("species_rules", own_rules), handlers_(std::move(handlers)) {}
    void start(hooks::campaign_view& view, hooks::variable_map& vars) override {
        reached();
        species_bytes bytes(vars);
        for (const auto& s : view.data().species_list)
            for (const auto& [offset, value] : s.starting_record)
                if (view.data().layout.positional)
                    bytes.set(species_record(s.number, static_cast<unsigned>(offset)), value);
                else // (a game with its own fields keeps them by name, not by place)
                    vars[view.data().layout.variable(s.number, static_cast<unsigned>(offset))] =
                        value;
    }
    void take_stock(hooks::campaign_view& view, hooks::variable_map& vars) override {
        reached();
        for (const auto& s : view.data().species_list)
            if (const auto* rule = handlers_->find_stock_rule(s.stock))
                (*rule)(view, vars);
        species_bytes bytes(vars);
        clear_tallies(bytes, view.data().last_species());
    }
    void settle_tally(hooks::campaign_view&, hooks::variable_map& vars,
                      hooks::species_number species) override {
        reached();
        species_bytes bytes(vars);
        settle_talk_tally(bytes, species);
    }

private:
    std::shared_ptr<const hooks::species_handlers> handlers_;
};

class original_talk_actions final : public hooks::talk_actions, public original_rule {
public:
    original_talk_actions(std::shared_ptr<const hooks::species_handlers> handlers, bool own_rules)
        : original_rule("talk_actions", own_rules), handlers_(std::move(handlers)) {}
    hooks::talk_result run(hooks::campaign_view& view, const hooks::talk_call& call) override {
        reached();
        // (What the game registered is asked first; an action it does not handle is the common
        // one.)
        const auto& extra = handlers_->talk().actions;
        if (const auto it = extra.find(call.name); it != extra.end())
            if (auto result = it->second(view, call); result.handled)
                return result;
        // (The originals' actions work on more of the campaign than a view shows.)
        auto* const campaign = dynamic_cast<campaign_view_adapter*>(&view);
        return campaign ? campaign->original_talk_action(call) : hooks::talk_result{};
    }
    void opened(hooks::campaign_view& view, hooks::species_number species) override {
        reached();
        const auto* const traits = view.traits(species);
        if (!traits || traits->contact_count != "by_score")
            return;
        // A contact is counted when the score has moved on by more than 50 since the last time the
        // species was talked to (the score of that time is kept).
        auto& vars = view.vars();
        const std::string last = traits->name + ".last_contact";
        if (vars["score.total"] - vars[last] > 0x32) {
            species_bytes(vars).add(species_record(species, 6), 1);
            vars[last] = vars["score.total"];
        }
    }
    std::function<std::string(int)> insert(hooks::campaign_view& view,
                                           hooks::species_number species) override {
        reached();
        auto* const campaign = dynamic_cast<campaign_view_adapter*>(&view);
        if (!campaign)
            return nullptr;
        // The species' own words are made first, whether or not they are the ones used (making
        // them may draw).
        std::function<std::string(int)> words;
        if (const auto* const traits = view.traits(species);
            traits && !traits->talk_insert.empty()) {
            const auto& inserts = handlers_->talk().inserts;
            if (const auto it = inserts.find(traits->talk_insert); it != inserts.end())
                words = it->second(view);
        }
        return campaign->original_talk_insert(species, std::move(words));
    }
    bool world_input(hooks::campaign_view& view, const std::string& name,
                     std::int64_t& value) override {
        reached();
        const auto& inputs = handlers_->talk().inputs;
        const auto it = inputs.find(name);
        if (it == inputs.end())
            return false;
        value = it->second(view);
        return true;
    }
    std::vector<dialog::colour_run> recolour(hooks::campaign_view& view,
                                             hooks::species_number species) override {
        reached();
        const auto& f = handlers_->talk().recolouring;
        return f ? f(view, species) : std::vector<dialog::colour_run>{};
    }

private:
    std::shared_ptr<const hooks::species_handlers> handlers_;
};

/// Each cluster's story events are those its data names.
class original_world_events final : public hooks::world_events, public original_rule {
public:
    original_world_events(std::shared_ptr<const hooks::species_handlers> handlers, bool own_rules)
        : original_rule("world_events", own_rules), handlers_(std::move(handlers)) {}
    void leg_flown(hooks::campaign_view& view, int time) override {
        reached();
        for (const auto& cluster : view.data().clusters)
            if (cluster.number == view.cluster())
                for (const auto& name : cluster.events)
                    if (const auto* event = handlers_->find_story_event(name))
                        (*event)(view, time);
    }
    void arrived(hooks::campaign_view&, entt::entity) override { reached(); }
    bool fight_won(hooks::campaign_view& view, hooks::species_number species, int level) override {
        reached();
        const auto* const sheet = handlers_->find_fight_sheet();
        return sheet && (*sheet)(view, species, level);
    }
    bool spares_base(hooks::campaign_view&, hooks::species_number, entt::entity) override {
        reached();
        return false;
    }
    void base_beaten(hooks::campaign_view&, entt::entity) override { reached(); }
    void ship_lost(hooks::campaign_view&) override { reached(); }
    hooks::home_refit_state home_visit(hooks::campaign_view& view,
                                       hooks::home_refit_state arriving) override {
        reached();
        return home_refit(arriving, view.data().numbers);
    }
    hooks::pod_trip pod(hooks::campaign_view&) override {
        reached();
        return {};
    }

private:
    std::shared_ptr<const hooks::species_handlers> handlers_;
};

} // namespace

namespace {
class original_game_pages final : public hooks::game_pages, public original_rule {
public:
    explicit original_game_pages(bool own_rules = false) : original_rule("game_pages", own_rules) {}
    std::unique_ptr<ui::screen> status_page(hooks::campaign_view& view) override {
        if (refuses())
            return nullptr;
        auto* const campaign = dynamic_cast<campaign_view_adapter*>(&view);
        return campaign ? campaign->original_status_page() : nullptr;
    }
    std::unique_ptr<ui::screen> ending(hooks::campaign_view& view,
                                       const hooks::ending_outcome& outcome) override {
        if (refuses())
            return nullptr;
        auto* const campaign = dynamic_cast<campaign_view_adapter*>(&view);
        return campaign ? campaign->original_ending(outcome) : nullptr;
    }
};
class original_menu_lines final : public hooks::menu_lines, public original_rule {
public:
    explicit original_menu_lines(bool own_rules = false) : original_rule("menu_lines", own_rules) {}
    std::vector<hooks::menu_line> below(hooks::campaign_view& view,
                                        std::string_view menu) override {
        reached();
        auto* const campaign = dynamic_cast<campaign_view_adapter*>(&view);
        return campaign ? campaign->original_menu_lines(menu) : std::vector<hooks::menu_line>{};
    }
};

class original_page_keys final : public hooks::page_keys, public original_rule {
public:
    explicit original_page_keys(bool own_rules = false) : original_rule("page_keys", own_rules) {}
    std::unique_ptr<ui::screen> pressed(hooks::campaign_view&, const input::input_state&) override {
        reached();
        return nullptr;
    }
};

class original_port_pages final : public hooks::port_pages, public original_rule {
public:
    explicit original_port_pages(bool own_rules = false) : original_rule("port_pages", own_rules) {}
    std::unique_ptr<ui::screen> title(hooks::campaign_view& view) override {
        reached();
        auto* const campaign = dynamic_cast<campaign_view_adapter*>(&view);
        return campaign ? campaign->original_title() : nullptr;
    }
    std::unique_ptr<ui::screen> pause_menu(hooks::campaign_view& view, pause_answer answer,
                                           bool practice, bool no_save) override {
        reached();
        auto* const campaign = dynamic_cast<campaign_view_adapter*>(&view);
        return campaign ? campaign->original_pause_menu(std::move(answer), practice, no_save)
                        : nullptr;
    }
    std::unique_ptr<ui::screen> settings(hooks::campaign_view& view) override {
        reached();
        auto* const campaign = dynamic_cast<campaign_view_adapter*>(&view);
        return campaign ? campaign->original_settings() : nullptr;
    }
    std::unique_ptr<ui::screen> file_dialog(hooks::campaign_view& view, bool saving,
                                            screen_sink sink) override {
        reached();
        auto* const campaign = dynamic_cast<campaign_view_adapter*>(&view);
        return campaign ? campaign->original_file_dialog(saving, std::move(sink)) : nullptr;
    }
};
} // namespace

void provide_side_makers(ext::context& context, side_makers makers) {
    if (makers.cockpits)
        context.provide<screens::cockpit_maker>(std::move(makers.cockpits));
    if (makers.openings)
        context.provide<screens::opening_maker>(std::move(makers.openings));
    if (makers.saves)
        context.provide<original_saves>(std::move(makers.saves));
    if (makers.wide_parts)
        context.provide<screens::wide_fight_parts>(std::move(makers.wide_parts));
    if (makers.scenes)
        context.provide<scenes_and_rooms>(std::move(makers.scenes));
    if (makers.endings)
        context.provide<ending_reckoner>(std::move(makers.endings));
}

inherited_rule_stop set_inherited_rule_stop(inherited_rule_stop stop) {
    auto& current = stop_for_inherited_rule();
    auto before = std::move(current);
    current = std::move(stop);
    return before;
}

void provide_default_rules(ext::context& context,
                           std::shared_ptr<const combat::species_makers> makers,
                           std::shared_ptr<const hooks::species_handlers> handlers, bool own_rules,
                           std::unique_ptr<present::presentation> drawing, side_makers sides) {
    if (drawing)
        context.provide<present::presentation>(std::move(drawing));
    const auto damage_unit = sides.damage_unit;
    provide_side_makers(context, std::move(sides));
    context.provide<hooks::travel_rules>(std::make_unique<original_travel_rules>(own_rules));
    context.provide<hooks::trade_rules>(std::make_unique<original_trade_rules>(own_rules));
    context.provide<hooks::combat_rules>(
        std::make_unique<original_combat_rules>(own_rules, damage_unit));
    context.provide<hooks::mining_rules>(std::make_unique<original_mining_rules>(own_rules));
    context.provide<hooks::ending_rules>(std::make_unique<original_ending_rules>(own_rules));
    context.provide<hooks::game_pages>(std::make_unique<original_game_pages>(own_rules));
    context.provide<hooks::port_pages>(std::make_unique<original_port_pages>(own_rules));
    context.provide<hooks::menu_lines>(std::make_unique<original_menu_lines>(own_rules));
    context.provide<hooks::page_keys>(std::make_unique<original_page_keys>(own_rules));
    context.provide<hooks::ship_rules>(std::make_unique<original_ship_rules>(own_rules));
    context.provide<hooks::fight_rules>(
        std::make_unique<original_fight_rules>(std::move(makers), own_rules));
    context.provide<hooks::species_rules>(
        std::make_unique<original_species_rules>(handlers, own_rules));
    context.provide<hooks::game_flow>(std::make_unique<original_game_flow>(own_rules));
    // (The sections a module's own state is saved in: none to begin with.)
    context.provide<hooks::save_sections>(std::make_unique<hooks::save_section_list>());
    context.provide<hooks::talk_actions>(
        std::make_unique<original_talk_actions>(handlers, own_rules));
    context.provide<hooks::world_events>(
        std::make_unique<original_world_events>(std::move(handlers), own_rules));
}

std::vector<std::string> inherited_rules(ext::registry& services) {
    std::vector<std::string> names;
    const auto look = [&]<class Service>() {
        if (!services.has<Service>())
            return;
        const Service& head = *ext::service_ref<Service>(services);
        if (const auto* const original = dynamic_cast<const original_rule*>(&head))
            names.emplace_back(original->service());
    };
    look.operator()<hooks::travel_rules>();
    look.operator()<hooks::trade_rules>();
    look.operator()<hooks::combat_rules>();
    look.operator()<hooks::fight_rules>();
    look.operator()<hooks::ship_rules>();
    look.operator()<hooks::mining_rules>();
    look.operator()<hooks::ending_rules>();
    look.operator()<hooks::game_flow>();
    look.operator()<hooks::species_rules>();
    look.operator()<hooks::talk_actions>();
    look.operator()<hooks::world_events>();
    look.operator()<hooks::game_pages>();
    look.operator()<hooks::menu_lines>();
    look.operator()<hooks::page_keys>();
    look.operator()<hooks::port_pages>();
    return names;
}

std::shared_ptr<ext::registry> default_rules(const std::function<void(ext::context&)>& more,
                                             std::shared_ptr<hooks::species_handlers> handlers,
                                             std::shared_ptr<const combat::species_makers> makers,
                                             bool own_rules,
                                             std::unique_ptr<present::presentation> drawing,
                                             side_makers sides) {
    if (!handlers) {
        handlers = std::make_shared<hooks::species_handlers>();
    }
    auto rules = std::make_shared<ext::registry>();
    ext::event_bus events;
    ext::context context(*rules, events);
    context.as_mod("starspeed.common", [&](ext::context& c) {
        provide_default_rules(
            c, makers ? std::move(makers) : std::make_shared<const combat::species_makers>(),
            handlers, own_rules, std::move(drawing), std::move(sides));
    });
    if (more)
        context.as_mod("starspeed.game", [&](ext::context& c) { more(c); });
    return rules;
}

} // namespace starspeed::games::common
