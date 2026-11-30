#include "games/hyperspeed/hyperspeed_rules.h"

#include "games/common/campaign/default_rules.h"
#include "games/common/campaign/species.h"
#include "games/common/hooks/species_rules.h"
#include "games/common/hooks/talk_actions.h"
#include "games/common/world/components.h"
#include "games/hyperspeed/hyperspeed_events.h"

namespace starspeed::games::hyperspeed {

namespace {

/// The species are driven by what has happened: they take stock from the table of events, and a
/// talk's tally is kept in it.
class event_species_rules final : public hooks::species_rules_forward {
public:
    using species_rules_forward::species_rules_forward;

    void take_stock(hooks::campaign_view&, hooks::variable_map& vars) override {
        hyperspeed_species_events(vars);
    }
    void settle_tally(hooks::campaign_view&, hooks::variable_map& vars,
                      hooks::species_number species) override {
        hyperspeed_settle_tally(vars, species);
    }
};

/// In the third and fourth clusters a species may have been named as one to keep away from, by
/// itself (the third cluster) or by its world (the fourth). A talk with it costs two points of the
/// standing of whoever named it, once.
class sought_species_talk final : public hooks::talk_actions_forward {
public:
    using talk_actions_forward::talk_actions_forward;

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
            const int named = bytes.get("species.22.f0d") & 0xFF;
            const int here =
                view.cluster() == 3 ? species : world.get<star_system_info>(at).header_fields[1];
            if (named != here)
                continue;
            bytes.set("species.22.f0d", 0xFF);
            bytes.add("species.22.standing", -2);
        }
    }
};

} // namespace

void decorate_rules(ext::context& context) {
    context.decorate<hooks::species_rules>(
        [](std::unique_ptr<hooks::species_rules> next) -> std::unique_ptr<hooks::species_rules> {
            return std::make_unique<event_species_rules>(std::move(next));
        });
    context.decorate<hooks::talk_actions>(
        [](std::unique_ptr<hooks::talk_actions> next) -> std::unique_ptr<hooks::talk_actions> {
            return std::make_unique<sought_species_talk>(std::move(next));
        });
}

std::shared_ptr<ext::registry> default_rules() {
    return common::default_rules([](ext::context& context) { decorate_rules(context); });
}

} // namespace starspeed::games::hyperspeed
