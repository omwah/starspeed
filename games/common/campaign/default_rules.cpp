#include "games/common/campaign/default_rules.h"

#include "ext/event_bus.h"
#include "games/common/campaign/campaign_view_adapter.h"
#include "games/common/campaign/species.h"
#include "games/common/campaign/species_vars_of.h"
#include "games/common/campaign/travel.h"
#include "games/common/campaign/world_vars.h"
#include "games/common/combat/world.h"
#include "games/common/hooks/game_data.h"
#include "games/common/hooks/game_pages.h"
#include "games/common/hooks/menu_lines.h"
#include "games/common/hooks/page_keys.h"
#include "games/common/hooks/port_pages.h"
#include "games/common/hooks/traits.h"
#include "games/common/present/presentation.h"
#include "games/common/world/components.h"

#include <algorithm>
#include <cstdint>
#include <utility>
#include <vector>

namespace starspeed::games::common {

namespace {

class original_travel_rules final : public hooks::travel_rules {
public:
    int fuel_for(int length, int working_pairs) const override { return spindrive_fuel(length, working_pairs); }
    std::vector<int> legs(int distance) const override { return journey_legs(distance); }
    encounter roll_encounter(const encounter_world& world) override { return common::roll_encounter(world); }
    bool attacks(int, hooks::species_number species, const attack_rule& rule, const hooks::standing_fn& standing,
                 const hooks::random15_fn& random) override {
        return species_attacks(rule, species, standing, random);
    }
};

class original_trade_rules final : public hooks::trade_rules {
public:
    trade::price_row prices(hooks::species_number, const trade::price_row& standard) const override { return standard; }
    bool acceptable(int offered, int requested) const override { return trade::deal_is_fair(offered, requested); }
};

class original_combat_rules final : public hooks::combat_rules {
public:
    std::int16_t damage_unit(int cluster, std::int64_t score) const override {
        return combat::player_damage_unit(cluster, score);
    }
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

class original_fight_rules final : public hooks::fight_rules {
public:
    explicit original_fight_rules(std::shared_ptr<const combat::species_makers> makers) : makers_(std::move(makers)) {}
    std::shared_ptr<const combat::enemy_species>
    species(hooks::species_number number, const hooks::fight_data& data) const override {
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

class original_mining_rules final : public hooks::mining_rules {
public:
    survey::mine_result mine(survey::mining_hold& hold, survey::mining_site& site,
                             trade::holdings* cargo) const override {
        return survey::mine_into(hold, site, cargo);
    }
};

class original_ending_rules final : public hooks::ending_rules {
public:
    hooks::ending_outcome outcome(hooks::campaign_view& view) override {
        auto* const campaign = dynamic_cast<campaign_view_adapter*>(&view);
        return campaign ? campaign->original_ending_outcome() : hooks::ending_outcome{};
    }

    // The expedition is over when the page that tells of the goals met has been read (see the status page) and the
    // ship then arrives at a system where a colony site, a deposit of the fifth kind, has been mined: the colony
    // ship meets it there.
    bool ends_at(const entt::registry& world, entt::entity system) const override {
        constexpr std::uint8_t mined_colony_site = 0x14;
        bool read = false;
        for (const auto p : world.view<variables>())
            read = read || world.get<variables>(p).get(world_var::congratulated) != 0;
        const auto* deposits = world.try_get<system_deposits>(system);
        return read && deposits &&
               std::find(deposits->slots.begin(), deposits->slots.end(), mined_colony_site) != deposits->slots.end();
    }
};

class original_species_rules final : public hooks::species_rules {
public:
    explicit original_species_rules(std::shared_ptr<const hooks::species_handlers> handlers)
        : handlers_(std::move(handlers)) {}
    void start(hooks::campaign_view& view, hooks::variable_map& vars) override {
        species_bytes bytes(vars);
        for (const auto& s : view.data().species_list)
            for (const auto& [offset, value] : s.starting_record)
                bytes.set(species_record(s.number, static_cast<unsigned>(offset)), value);
    }
    void take_stock(hooks::campaign_view& view, hooks::variable_map& vars) override {
        for (const auto& s : view.data().species_list)
            if (const auto* rule = handlers_->find_stock_rule(s.stock))
                (*rule)(view, vars);
        species_bytes bytes(vars);
        clear_tallies(bytes, view.data().last_species());
    }
    void settle_tally(hooks::campaign_view&, hooks::variable_map& vars,
                      hooks::species_number species) override {
        species_bytes bytes(vars);
        settle_talk_tally(bytes, species);
    }

private:
    std::shared_ptr<const hooks::species_handlers> handlers_;
};

class original_talk_actions final : public hooks::talk_actions {
public:
    explicit original_talk_actions(std::shared_ptr<const hooks::species_handlers> handlers)
        : handlers_(std::move(handlers)) {}
    hooks::talk_result run(hooks::campaign_view& view, const hooks::talk_call& call) override {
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
        const auto& inputs = handlers_->talk().inputs;
        const auto it = inputs.find(name);
        if (it == inputs.end())
            return false;
        value = it->second(view);
        return true;
    }
    std::vector<dialog::colour_run> recolour(hooks::campaign_view& view,
                                             hooks::species_number species) override {
        const auto& f = handlers_->talk().recolouring;
        return f ? f(view, species) : std::vector<dialog::colour_run>{};
    }

private:
    std::shared_ptr<const hooks::species_handlers> handlers_;
};

/// Each cluster's story events are those its data names.
class original_world_events final : public hooks::world_events {
public:
    explicit original_world_events(std::shared_ptr<const hooks::species_handlers> handlers)
        : handlers_(std::move(handlers)) {}
    void leg_flown(hooks::campaign_view& view, int time) override {
        for (const auto& cluster : view.data().clusters)
            if (cluster.number == view.cluster())
                for (const auto& name : cluster.events)
                    if (const auto* event = handlers_->find_story_event(name))
                        (*event)(view, time);
    }
    void arrived(hooks::campaign_view&, entt::entity) override {}
    bool fight_won(hooks::campaign_view& view, hooks::species_number species, int level) override {
        const auto* const sheet = handlers_->find_fight_sheet();
        return sheet && (*sheet)(view, species, level);
    }
    bool spares_base(hooks::campaign_view&, hooks::species_number, entt::entity) override {
        return false;
    }
    void base_beaten(hooks::campaign_view&, entt::entity) override {}
    void ship_lost(hooks::campaign_view&) override {}

private:
    std::shared_ptr<const hooks::species_handlers> handlers_;
};

} // namespace

namespace {
class original_game_pages final : public hooks::game_pages {
public:
    std::unique_ptr<ui::screen> status_page(hooks::campaign_view& view) override {
        auto* const campaign = dynamic_cast<campaign_view_adapter*>(&view);
        return campaign ? campaign->original_status_page() : nullptr;
    }
    std::unique_ptr<ui::screen> ending(hooks::campaign_view& view,
                                       const hooks::ending_outcome& outcome) override {
        auto* const campaign = dynamic_cast<campaign_view_adapter*>(&view);
        return campaign ? campaign->original_ending(outcome) : nullptr;
    }
};
class original_menu_lines final : public hooks::menu_lines {
public:
    std::vector<hooks::menu_line> below(hooks::campaign_view& view,
                                        std::string_view menu) override {
        auto* const campaign = dynamic_cast<campaign_view_adapter*>(&view);
        return campaign ? campaign->original_menu_lines(menu) : std::vector<hooks::menu_line>{};
    }
};

class original_page_keys final : public hooks::page_keys {
public:
    std::unique_ptr<ui::screen> pressed(hooks::campaign_view&, const input::input_state&) override {
        return nullptr;
    }
};

class original_port_pages final : public hooks::port_pages {
public:
    std::unique_ptr<ui::screen> title(hooks::campaign_view& view) override {
        auto* const campaign = dynamic_cast<campaign_view_adapter*>(&view);
        return campaign ? campaign->original_title() : nullptr;
    }
    std::unique_ptr<ui::screen> pause_menu(hooks::campaign_view& view, pause_answer answer,
                                           bool practice, bool no_save) override {
        auto* const campaign = dynamic_cast<campaign_view_adapter*>(&view);
        return campaign ? campaign->original_pause_menu(std::move(answer), practice, no_save)
                        : nullptr;
    }
    std::unique_ptr<ui::screen> settings(hooks::campaign_view& view) override {
        auto* const campaign = dynamic_cast<campaign_view_adapter*>(&view);
        return campaign ? campaign->original_settings() : nullptr;
    }
    std::unique_ptr<ui::screen> file_dialog(hooks::campaign_view& view, bool saving,
                                            screen_sink sink) override {
        auto* const campaign = dynamic_cast<campaign_view_adapter*>(&view);
        return campaign ? campaign->original_file_dialog(saving, std::move(sink)) : nullptr;
    }
};
} // namespace

void add_story_events(hooks::species_handlers& handlers) {
    handlers.add_story_event("first_cluster", [](hooks::campaign_view& view, int time) {
        if (auto* const campaign = dynamic_cast<campaign_view_adapter*>(&view))
            campaign->first_cluster_events(time);
    });
    handlers.add_story_event("second_cluster", [](hooks::campaign_view& view, int) {
        if (auto* const campaign = dynamic_cast<campaign_view_adapter*>(&view))
            campaign->second_cluster_events();
    });
}

void provide_default_rules(ext::context& context,
                           std::shared_ptr<const combat::species_makers> makers,
                           std::shared_ptr<const hooks::species_handlers> handlers) {
    context.provide<present::presentation>(present::make_original_presentation());
    context.provide<hooks::travel_rules>(std::make_unique<original_travel_rules>());
    context.provide<hooks::trade_rules>(std::make_unique<original_trade_rules>());
    context.provide<hooks::combat_rules>(std::make_unique<original_combat_rules>());
    context.provide<hooks::mining_rules>(std::make_unique<original_mining_rules>());
    context.provide<hooks::ending_rules>(std::make_unique<original_ending_rules>());
    context.provide<hooks::game_pages>(std::make_unique<original_game_pages>());
    context.provide<hooks::port_pages>(std::make_unique<original_port_pages>());
    context.provide<hooks::menu_lines>(std::make_unique<original_menu_lines>());
    context.provide<hooks::page_keys>(std::make_unique<original_page_keys>());
    context.provide<hooks::fight_rules>(std::make_unique<original_fight_rules>(std::move(makers)));
    context.provide<hooks::species_rules>(std::make_unique<original_species_rules>(handlers));
    context.provide<hooks::talk_actions>(std::make_unique<original_talk_actions>(handlers));
    context.provide<hooks::world_events>(
        std::make_unique<original_world_events>(std::move(handlers)));
}

std::shared_ptr<ext::registry> default_rules(const std::function<void(ext::context&)>& more,
                                             std::shared_ptr<hooks::species_handlers> handlers,
                                             std::shared_ptr<const combat::species_makers> makers) {
    if (!handlers) {
        handlers = std::make_shared<hooks::species_handlers>();
    }
    add_story_events(*handlers);
    auto rules = std::make_shared<ext::registry>();
    ext::event_bus events;
    ext::context context(*rules, events);
    context.as_mod("starspeed.common", [&](ext::context& c) {
        provide_default_rules(
            c, makers ? std::move(makers) : std::make_shared<const combat::species_makers>(),
            handlers);
    });
    if (more)
        context.as_mod("starspeed.game", [&](ext::context& c) { more(c); });
    return rules;
}

} // namespace starspeed::games::common
