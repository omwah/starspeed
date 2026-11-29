#include "games/common/campaign/default_rules.h"

#include "ext/event_bus.h"
#include "games/common/campaign/travel.h"
#include "games/common/combat/world.h"

#include <utility>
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

class original_combat_rules final : public hooks::combat_rules {
public:
    std::int16_t damage_unit(int cluster, std::int64_t score) const override {
        return combat::player_damage_unit(cluster, score);
    }
    int hit_amount(hooks::species_number, int amount) const override { return amount; }
    int systems_hit(combat::ship_systems& ship, hooks::species_number species, int amount,
                    core::rng& rng) const override {
        return ship.hit(species, amount, rng);
    }
    hooks::approach_rules approach(hooks::species_number species, bool later_rules) const override {
        return combat::original_approach(species, later_rules);
    }
};

class original_fight_rules final : public hooks::fight_rules {
public:
    explicit original_fight_rules(std::shared_ptr<const combat::species_makers> makers) : makers_(std::move(makers)) {}
    std::shared_ptr<const combat::enemy_species> species(hooks::species_number number,
                                                         const hooks::fight_data& data) const override {
        const auto name = combat::original_fight(number);
        // (A registered maker comes before the one the game built from its files.)
        return makers_->has(name) ? makers_->make(name, data.stats) : data.from_game.make(name, data.stats);
    }

private:
    std::shared_ptr<const combat::species_makers> makers_;
};

} // namespace

void provide_default_rules(ext::context& context, std::shared_ptr<const combat::species_makers> makers) {
    context.provide<hooks::travel_rules>(std::make_unique<original_travel_rules>());
    context.provide<hooks::trade_rules>(std::make_unique<original_trade_rules>());
    context.provide<hooks::combat_rules>(std::make_unique<original_combat_rules>());
    context.provide<hooks::fight_rules>(std::make_unique<original_fight_rules>(std::move(makers)));
}

std::shared_ptr<ext::registry> default_rules() {
    auto rules = std::make_shared<ext::registry>();
    ext::event_bus events;
    ext::context context(*rules, events);
    context.as_mod("starspeed.common", [](ext::context& c) {
        provide_default_rules(c, std::make_shared<const combat::species_makers>(combat::species_makers::shipped()));
    });
    return rules;
}

} // namespace starspeed::games::common
