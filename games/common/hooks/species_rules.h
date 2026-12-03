#pragma once
#include "games/common/hooks/campaign_view.h"

#include <memory>
#include <utility>

namespace starspeed::games::hooks {

/// How the species' records start, and change outside fights. The campaign asks the service; the
/// common module provides the first game's answers, and a game whose species differ wraps them. Not
/// settled yet.
class species_rules {
public:
    virtual ~species_rules() = default;

    /// The species' records as a new game starts. Draws nothing.
    virtual void start(campaign_view& view, variable_map& vars) = 0;
    /// The species take stock of what the ship has done to them.
    virtual void take_stock(campaign_view& view, variable_map& vars) = 0;
    /// What a conversation with a species has tallied is folded into the species' record.
    virtual void settle_tally(campaign_view& view, variable_map& vars, species_number species) = 0;
    /// A fight won against `species` (a fleet of this `level`) has just been counted: what it
    /// changes in the game's records and in the ship's hold. It is asked before the species take
    /// stock. The originals' answer does nothing.
    virtual void after_fight(campaign_view& view, variable_map& vars, species_number species,
                             int level) {
        (void)view;
        (void)vars;
        (void)species;
        (void)level;
    }
};

/// The base of a decorator: whatever is not overridden is asked of the rules underneath.
class species_rules_forward : public species_rules {
public:
    /// `next` must not be null.
    explicit species_rules_forward(std::unique_ptr<species_rules> next) : next_(std::move(next)) {}

    void start(campaign_view& view, variable_map& vars) override { next_->start(view, vars); }
    void take_stock(campaign_view& view, variable_map& vars) override {
        next_->take_stock(view, vars);
    }
    void settle_tally(campaign_view& view, variable_map& vars, species_number species) override {
        next_->settle_tally(view, vars, species);
    }
    void after_fight(campaign_view& view, variable_map& vars, species_number species,
                     int level) override {
        next_->after_fight(view, vars, species, level);
    }

protected:
    /// The rules underneath.
    species_rules& base() const { return *next_; }

private:
    std::unique_ptr<species_rules> next_;
};

} // namespace starspeed::games::hooks
