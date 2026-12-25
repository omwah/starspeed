#pragma once
#include "games/common/hooks/ids.h"
#include "games/common/trade/trade.h"

#include <memory>
#include <utility>
#include <vector>

namespace starspeed::games::hooks {

/// What a species trades at and which deals it takes. The campaign asks the service; the common module provides the
/// original's answers. Not settled yet.
class trade_rules {
public:
    virtual ~trade_rules() = default;

    /// The prices a species trades at, given the ones the game has for it (a talk's special offer is laid over the
    /// answer). A zero means "not traded". Draws nothing.
    virtual trade::price_row prices(species_number species, const trade::price_row& standard) const = 0;

    /// Whether a deal is made whose offer is worth `offered` and whose goods cost `requested`.
    virtual bool acceptable(int offered, int requested) const = 0;

    /// What a species will not trade while the trading table holds what it does (`offered` and
    /// `requested`: every unit on each side, as item numbers), given what the game's own rules
    /// refuse (`standard`, from `rules/trade_refusals.json`). Asked after every change of a page
    /// of one table, so it draws and changes nothing. The original games refuse nothing.
    virtual std::vector<trade::refusal>
    refusals(species_number species, const std::vector<int>& offered,
             const std::vector<int>& requested, const std::vector<trade::refusal>& standard) const {
        (void)species, (void)offered, (void)requested;
        return standard;
    }
};

/// The base of a decorator: whatever is not overridden is asked of the rules underneath.
class trade_rules_forward : public trade_rules {
public:
    /// `next` must not be null.
    explicit trade_rules_forward(std::unique_ptr<trade_rules> next) : next_(std::move(next)) {}

    trade::price_row prices(species_number species, const trade::price_row& standard) const override {
        return next_->prices(species, standard);
    }
    bool acceptable(int offered, int requested) const override { return next_->acceptable(offered, requested); }
    std::vector<trade::refusal>
    refusals(species_number species, const std::vector<int>& offered,
             const std::vector<int>& requested,
             const std::vector<trade::refusal>& standard) const override {
        return next_->refusals(species, offered, requested, standard);
    }

protected:
    /// The rules underneath.
    trade_rules& base() const { return *next_; }

private:
    std::unique_ptr<trade_rules> next_;
};

} // namespace starspeed::games::hooks
