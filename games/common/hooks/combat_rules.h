#pragma once
#include "core/rng.h"
#include "games/common/combat/fight_traits.h"
#include "games/common/combat/ship_model.h"
#include "games/common/combat/ship_systems.h"
#include "games/common/hooks/ids.h"

#include <cstdint>
#include <memory>
#include <utility>

namespace starspeed::games::hooks {

using combat::approach_rules;
using combat::hit_effect;
using combat::refusal;

/// The arithmetic of a fight that is not a species' own behaviour: damage, hits on the ship's systems and the answer
/// to an approach. The campaign asks the service; the common module provides the original's answers. Not settled
/// yet.
class combat_rules {
public:
    virtual ~combat_rules() = default;

    /// How much damage breaks one point of the player's ship, by the cluster and the expedition's time so far.
    virtual std::int16_t damage_unit(int cluster, std::int64_t score) const = 0;

    /// How much of a hit of `amount` from a species' shot reaches the ship's systems (the original: all of it). The
    /// answer is what `systems_hit` is then given. Species 0: no enemy.
    virtual int hit_amount(species_number species, int amount) const = 0;

    /// Applies a hit to the ship's systems, drawing from `rng`. Returns what found nothing left to break.
    virtual int systems_hit(combat::ship_systems& ship, species_number species, hit_effect effect,
                            int amount, core::rng& rng) const = 0;

    /// The same for a ship held through the model: a ship of the original games' makes
    /// `systems_hit` above answer, as it always has; another is hit by its own rules.
    virtual int ship_hit(combat::ship_model& ship, species_number species, hit_effect effect,
                         int amount, core::rng& rng) const {
        if (auto* const original = ship.systems())
            return (dispatch_top() ? *dispatch_top() : *this)
                .systems_hit(*original, species, effect, amount, rng);
        return ship.hit(effect, amount, rng);
    }

    /// How a species answers being approached; a fight takes it as it begins. `standard` is what
    /// the game's data says of the species.
    virtual approach_rules approach(species_number species,
                                    const approach_rules& standard) const = 0;

protected:
    /// The layer a hit on a ship was first given to, while `ship_hit` is passed down through
    /// decorators (null otherwise): the ship of the original games is at last hit by that layer's
    /// `systems_hit`, so a layer that changes only that is asked for it however many layers lie
    /// beneath it, and a lower layer's own `ship_hit` is reached all the same.
    static const combat_rules*& dispatch_top() {
        thread_local const combat_rules* top = nullptr;
        return top;
    }
};

/// The base of a decorator: whatever is not overridden is asked of the rules underneath.
class combat_rules_forward : public combat_rules {
public:
    /// `next` must not be null.
    explicit combat_rules_forward(std::unique_ptr<combat_rules> next) : next_(std::move(next)) {}

    std::int16_t damage_unit(int cluster, std::int64_t score) const override {
        return next_->damage_unit(cluster, score);
    }
    int hit_amount(species_number species, int amount) const override { return next_->hit_amount(species, amount); }
    int systems_hit(combat::ship_systems& ship, species_number species, hit_effect effect,
                    int amount, core::rng& rng) const override {
        return next_->systems_hit(ship, species, effect, amount, rng);
    }
    int ship_hit(combat::ship_model& ship, species_number species, hit_effect effect, int amount,
                 core::rng& rng) const override {
        // (The hit goes down to the layer that has its own `ship_hit`, or to the rules at the
        // bottom, which ask the first layer's `systems_hit` of the original ship.)
        struct top_guard {
            const combat_rules*& top;
            bool set;
            ~top_guard() {
                if (set)
                    top = nullptr;
            }
        } guard{dispatch_top(), dispatch_top() == nullptr};
        if (guard.set)
            guard.top = this;
        return next_->ship_hit(ship, species, effect, amount, rng);
    }
    approach_rules approach(species_number species, const approach_rules& standard) const override {
        return next_->approach(species, standard);
    }

protected:
    /// The rules underneath.
    combat_rules& base() const { return *next_; }

private:
    std::unique_ptr<combat_rules> next_;
};

} // namespace starspeed::games::hooks
