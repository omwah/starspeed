#pragma once
#include "games/common/campaign/travel.h"
#include "games/common/hooks/ids.h"

#include <memory>
#include <utility>
#include <vector>

namespace starspeed::games::hooks {

/// How journeys are flown and what they meet. The campaign asks the service for each of these; the common module
/// provides the original's answers. Not settled yet.
class travel_rules {
public:
    virtual ~travel_rules() = default;

    /// What the spindrive burns for a stretch of `length` with `working_pairs` pairs of turbines and
    /// accelerators working. Draws nothing.
    virtual int fuel_for(int length, int working_pairs) const = 0;

    /// The stretches a journey of this distance is flown in, in flying order. Draws nothing.
    virtual std::vector<int> legs(int distance) const = 0;

    /// What the ship meets at the end of a leg (species -1: nothing), drawn from `world.random`.
    virtual common::encounter roll_encounter(const common::encounter_world& world) = 0;

    /// Whether a species met attacks. `rule` is what the game's data says of it in this cluster; `standing` reads the
    /// species' records; `random` is the game's stream.
    virtual bool attacks(int cluster, species_number species, const common::attack_rule& rule,
                         const standing_fn& standing, const random15_fn& random) = 0;

    /// In a game with the rule `journey_meetings`: whether a fleet of `species` met in `cluster` answers a hail,
    /// `attacks` being what it decided when it was met. The original's answer: it does if it does not attack.
    /// What the talk then decides is the conversation's own. Draws nothing.
    virtual bool answers_hail(int cluster, species_number species, bool attacks) const = 0;

    /// In a game with the rule `journey_meetings`: how many seconds a meeting with `species` lasts when it is not
    /// hailed; `seconds` is the cluster's number (`meeting_seconds` of its encounters). Draws nothing.
    virtual int meeting_seconds(int cluster, species_number species, int seconds) const = 0;
};

/// The base of a decorator: whatever is not overridden is asked of the rules underneath.
class travel_rules_forward : public travel_rules {
public:
    /// `next` must not be null.
    explicit travel_rules_forward(std::unique_ptr<travel_rules> next) : next_(std::move(next)) {}

    int fuel_for(int length, int working_pairs) const override { return next_->fuel_for(length, working_pairs); }
    std::vector<int> legs(int distance) const override { return next_->legs(distance); }
    common::encounter roll_encounter(const common::encounter_world& world) override {
        return next_->roll_encounter(world);
    }
    bool attacks(int cluster, species_number species, const common::attack_rule& rule, const standing_fn& standing,
                 const random15_fn& random) override {
        return next_->attacks(cluster, species, rule, standing, random);
    }
    bool answers_hail(int cluster, species_number species, bool attacks) const override {
        return next_->answers_hail(cluster, species, attacks);
    }
    int meeting_seconds(int cluster, species_number species, int seconds) const override {
        return next_->meeting_seconds(cluster, species, seconds);
    }

protected:
    /// The rules underneath.
    travel_rules& base() const { return *next_; }

private:
    std::unique_ptr<travel_rules> next_;
};

} // namespace starspeed::games::hooks
