#include "games/hyperspeed/hyperspeed_rules.h"

#include "games/common/campaign/default_rules.h"
#include "games/common/hooks/species_rules.h"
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

} // namespace

void decorate_rules(ext::context& context) {
    context.decorate<hooks::species_rules>(
        [](std::unique_ptr<hooks::species_rules> next) -> std::unique_ptr<hooks::species_rules> {
            return std::make_unique<event_species_rules>(std::move(next));
        });
}

std::shared_ptr<ext::registry> default_rules() {
    return common::default_rules([](ext::context& context) { decorate_rules(context); });
}

} // namespace starspeed::games::hyperspeed
