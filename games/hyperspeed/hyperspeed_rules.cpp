#include "games/hyperspeed/hyperspeed_rules.h"

#include "games/common/campaign/campaign_view_adapter.h"
#include "games/common/campaign/default_rules.h"
#include "games/common/campaign/species.h"
#include "games/common/campaign/species_vars_of.h"
#include "games/common/hooks/ending_rules.h"
#include "games/common/hooks/game_data.h"
#include "games/common/hooks/game_pages.h"
#include "games/common/hooks/species_rules.h"
#include "games/common/hooks/talk_actions.h"
#include "games/common/hooks/traits.h"
#include "games/common/hooks/world_events.h"
#include "games/common/world/components.h"
#include "games/hyperspeed/colony.h"
#include "games/hyperspeed/hyperspeed_aftermath.h"
#include "games/hyperspeed/hyperspeed_events.h"
#include "games/hyperspeed/hyperspeed_pages.h"
#include "games/hyperspeed/hyperspeed_world.h"
#include "games/originals/events.h"
#include "games/originals/originals.h"

namespace starspeed::games::hyperspeed {

namespace {

/// The species are driven by what has happened: they take stock from the table of events, and a
/// talk's tally is kept in it.
class event_species_rules final : public hooks::species_rules_forward {
public:
    event_species_rules(std::unique_ptr<hooks::species_rules> next,
                        std::shared_ptr<const hooks::species_handlers> handlers)
        : species_rules_forward(std::move(next)), handlers_(std::move(handlers)) {}

    void take_stock(hooks::campaign_view& view, hooks::variable_map& vars) override {
        for (const auto& s : view.data().species_list)
            if (const auto* rule = handlers_->find_stock_rule(s.stock))
                (*rule)(view, vars);
        clear_events(vars);
    }
    void settle_tally(hooks::campaign_view&, hooks::variable_map& vars,
                      hooks::species_number species) override {
        hyperspeed_settle_tally(vars, species);
    }

private:
    std::shared_ptr<const hooks::species_handlers> handlers_;
};

/// In the third and fourth clusters a species may have been named as one to keep away from, by
/// itself (the third cluster) or by its world (the fourth). A talk with it costs two points of the
/// standing of whoever named it, once.
class sought_species_talk final : public hooks::talk_actions_forward {
public:
    using talk_actions_forward::talk_actions_forward;

    /// The installations the Humans ask for (`colony:...`) are run here; any other action is the
    /// rules underneath's.
    hooks::talk_result run(hooks::campaign_view& view, const hooks::talk_call& call) override {
        if (call.name != "colony" || !call.vars)
            return talk_actions_forward::run(view, call);
        colony_action(call.arg, *call.vars, common::species_vars_of(view));
        return {true, {}, {}};
    }

    void opened(hooks::campaign_view& view, hooks::species_number species) override {
        talk_actions_forward::opened(view, species);
        if (view.cluster() != 3 && view.cluster() != 4)
            return;
        auto& world = view.world();
        for (const auto player : world.view<player_tag, location>()) {
            const auto at = world.get<location>(player).system;
            if (at == entt::null || !world.all_of<star_system_info>(at))
                continue;
            common::species_bytes bytes(view.vars());
            const int named = bytes.get(common::species_vars_of(view)("thoth", "f0d")) & 0xFF;
            const int here =
                view.cluster() == 3 ? species : world.get<star_system_info>(at).header_fields[1];
            if (named != here)
                continue;
            bytes.set(common::species_vars_of(view)("thoth", "f0d"), 0xFF);
            bytes.add(common::species_vars_of(view)("thoth", "standing"), -2);
        }
    }
};

/// The third and fourth clusters' events, what an arrival raises (the trajans may be landed, and
/// the species note that the ship has come where they asked), and this game's own sheets of what a
/// fight leaves.
class later_world_events final : public hooks::world_events_forward {
public:
    later_world_events(std::unique_ptr<hooks::world_events> next,
                       std::shared_ptr<const hooks::species_handlers> handlers)
        : world_events_forward(std::move(next)), handlers_(std::move(handlers)) {}

    void arrived(hooks::campaign_view& view, entt::entity system) override {
        world_events_forward::arrived(view, system);
        if (auto* const campaign = dynamic_cast<common::campaign_view_adapter*>(&view))
            arrival_events(*campaign, system);
        view.vars()[common::species_vars_of(view)("archzeveult", "f0d")] = 0;
    }
    bool fight_won(hooks::campaign_view& view, hooks::species_number species, int level) override {
        static const std::vector<std::string> none;
        auto* const campaign = dynamic_cast<common::campaign_view_adapter*>(&view);
        return fight_aftermath(view, species, level,
                               campaign ? campaign->fourth_cluster_names() : none, *handlers_);
    }
    bool spares_base(hooks::campaign_view& view, hooks::species_number species,
                     entt::entity system) override {
        const auto* const traits = view.traits(species);
        const auto* const own = traits ? handlers_->find_spared_base(traits->spared_base) : nullptr;
        if (!own || !view.world().valid(system) || !view.world().all_of<star_system_info>(system))
            return world_events_forward::spares_base(view, species, system);
        return (*own)(view, species, system);
    }
    void base_beaten(hooks::campaign_view& view, entt::entity system) override {
        world_events_forward::base_beaten(view, system);
        if (auto* const campaign = dynamic_cast<common::campaign_view_adapter*>(&view))
            land_trajans(*campaign, system);
    }
    void ship_lost(hooks::campaign_view& view) override {
        world_events_forward::ship_lost(view);
        view.vars()["hs_has_trajans"] = 0; // (who rode in the old ship are lost with it)
    }

private:
    std::shared_ptr<const hooks::species_handlers> handlers_;
};

/// A base kept while the tenth species has a world and has chosen no circuit (it is noted instead).
bool spared_while_the_tenth_may_choose(hooks::campaign_view& view, hooks::species_number species,
                                       entt::entity) {
    auto& vars = view.vars();
    if (vars[common::species_vars_of(view)("automata", "circuit_chosen")] != 0 ||
        view.live_worlds(view.species_of("automata")) <= 0)
        return false;
    vars["species." + std::to_string(species) + ".f1a"] = 1;
    return true;
}

/// Outside the fourth cluster, a base whose system is not marked is kept.
bool spared_unmarked_outside_the_fourth(hooks::campaign_view& view, hooks::species_number,
                                        entt::entity system) {
    return view.cluster() != 4 && view.world().get<star_system_info>(system).trailer[4] == 0;
}

class later_ending_rules final : public hooks::ending_rules_forward {
public:
    using ending_rules_forward::ending_rules_forward;
    hooks::ending_outcome outcome(hooks::campaign_view& view) override {
        auto* const campaign = dynamic_cast<common::campaign_view_adapter*>(&view);
        if (!campaign)
            return ending_rules_forward::outcome(view);
        return hyperspeed_outcome(ending_state_of_world(campaign->game()),
                                  static_cast<int>(view.ticks()));
    }
};

class later_game_pages final : public hooks::game_pages_forward {
public:
    using game_pages_forward::game_pages_forward;
    std::unique_ptr<ui::screen> status_page(hooks::campaign_view& view) override {
        auto* const campaign = dynamic_cast<common::campaign_view_adapter*>(&view);
        return campaign ? status_page_for(campaign->game()) : game_pages_forward::status_page(view);
    }
    std::unique_ptr<ui::screen> ending(hooks::campaign_view& view,
                                       const hooks::ending_outcome& outcome) override {
        auto* const campaign = dynamic_cast<common::campaign_view_adapter*>(&view);
        if (!campaign)
            return game_pages_forward::ending(view, outcome);
        return ending_screen_for(campaign->game(), ending_state_of_world(campaign->game()),
                                 outcome);
    }
};

} // namespace

hooks::species_handlers shipped_species_handlers() {
    hooks::species_handlers handlers;
    add_aftermath_sheets(handlers);
    originals::add_story_events(handlers); // (the first two clusters are as in the first game)
    handlers.add_story_event("third_cluster", [](hooks::campaign_view& view, int) {
        if (auto* const campaign = dynamic_cast<common::campaign_view_adapter*>(&view))
            third_cluster_events(*campaign);
    });
    handlers.add_story_event("fourth_cluster", [](hooks::campaign_view& view, int) {
        if (auto* const campaign = dynamic_cast<common::campaign_view_adapter*>(&view))
            fourth_cluster_events(*campaign);
    });
    using rule = void (*)(hooks::variable_map&, const common::species_vars&);
    for (const auto& [name, takes] :
         {std::pair<const char*, rule>{"event_brood", event_brood_takes_stock},
          {"event_cicisbeo", event_cicisbeo_takes_stock},
          {"event_fel", event_fel_takes_stock}})
        handlers.add_stock_rule(name,
                                [takes](hooks::campaign_view& view, hooks::variable_map& vars) {
                                    takes(vars, common::species_vars_of(view));
                                });
    handlers.add_spared_base("while_the_tenth_may_choose", spared_while_the_tenth_may_choose);
    handlers.add_spared_base("unmarked_outside_the_fourth", spared_unmarked_outside_the_fourth);
    return handlers;
}

void decorate_rules(ext::context& context,
                    std::shared_ptr<const hooks::species_handlers> handlers) {
    context.decorate<hooks::species_rules>([handlers](std::unique_ptr<hooks::species_rules> next)
                                               -> std::unique_ptr<hooks::species_rules> {
        return std::make_unique<event_species_rules>(std::move(next), handlers);
    });
    context.decorate<hooks::talk_actions>(
        [](std::unique_ptr<hooks::talk_actions> next) -> std::unique_ptr<hooks::talk_actions> {
            return std::make_unique<sought_species_talk>(std::move(next));
        });
    context.decorate<hooks::ending_rules>(
        [](std::unique_ptr<hooks::ending_rules> next) -> std::unique_ptr<hooks::ending_rules> {
            return std::make_unique<later_ending_rules>(std::move(next));
        });
    context.decorate<hooks::game_pages>(
        [](std::unique_ptr<hooks::game_pages> next) -> std::unique_ptr<hooks::game_pages> {
            return std::make_unique<later_game_pages>(std::move(next));
        });
    context.decorate<hooks::world_events>([handlers](std::unique_ptr<hooks::world_events> next)
                                              -> std::unique_ptr<hooks::world_events> {
        return std::make_unique<later_world_events>(std::move(next), handlers);
    });
}

std::shared_ptr<ext::registry> default_rules() {
    const auto handlers = std::make_shared<hooks::species_handlers>(shipped_species_handlers());
    return originals::default_rules(
        [&](ext::context& context) { decorate_rules(context, handlers); }, handlers);
}

} // namespace starspeed::games::hyperspeed
