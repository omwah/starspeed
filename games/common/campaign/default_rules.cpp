#include "games/common/campaign/default_rules.h"

#include "ext/event_bus.h"
#include "games/common/campaign/travel.h"

#include <vector>

namespace starspeed::games::common {

namespace {

class original_travel_rules final : public hooks::travel_rules {
public:
    int fuel_for(int length, int working_pairs) const override { return spindrive_fuel(length, working_pairs); }
    std::vector<int> legs(int distance) const override { return journey_legs(distance); }
    encounter roll_encounter(const encounter_world& world) override { return common::roll_encounter(world); }
    bool attacks(int cluster, hooks::species_number species, const hooks::standing_fn& standing,
                 const hooks::random15_fn& random) override {
        return species_attacks(cluster, species, standing, random);
    }
};

class original_trade_rules final : public hooks::trade_rules {
public:
    trade::price_row prices(hooks::species_number, const trade::price_row& standard) const override { return standard; }
    bool acceptable(int offered, int requested) const override { return trade::deal_is_fair(offered, requested); }
};

} // namespace

void provide_default_rules(ext::context& context) {
    context.provide<hooks::travel_rules>(std::make_unique<original_travel_rules>());
    context.provide<hooks::trade_rules>(std::make_unique<original_trade_rules>());
}

std::shared_ptr<ext::registry> default_rules() {
    auto rules = std::make_shared<ext::registry>();
    ext::event_bus events;
    ext::context context(*rules, events);
    context.as_mod("starspeed.common", [](ext::context& c) { provide_default_rules(c); });
    return rules;
}

} // namespace starspeed::games::common
