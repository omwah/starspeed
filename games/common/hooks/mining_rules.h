#pragma once
#include "games/common/survey/survey.h"
#include "games/common/trade/trade.h"

#include <memory>
#include <utility>

namespace starspeed::games::hooks {

/// Mining a deposit, with everything it does: the pod used, the ore stock, the deposit marked and what goes into the
/// hold. The campaign asks the service; the common module provides the original's answer. Not settled yet.
class mining_rules {
public:
    virtual ~mining_rules() = default;

    /// Tries to mine. On `mined`, `site.deposit` carries the mark and one unit of its resource has gone into `cargo`
    /// (null: the ship has none); otherwise nothing changes. Draws nothing.
    virtual survey::mine_result mine(survey::mining_hold& hold, survey::mining_site& site,
                                     trade::holdings* cargo) const = 0;
};

/// The base of a decorator: whatever is not overridden is asked of the rules underneath.
class mining_rules_forward : public mining_rules {
public:
    /// `next` must not be null.
    explicit mining_rules_forward(std::unique_ptr<mining_rules> next) : next_(std::move(next)) {}

    survey::mine_result mine(survey::mining_hold& hold, survey::mining_site& site,
                             trade::holdings* cargo) const override {
        return next_->mine(hold, site, cargo);
    }

protected:
    /// The rules underneath.
    mining_rules& base() const { return *next_; }

private:
    std::unique_ptr<mining_rules> next_;
};

} // namespace starspeed::games::hooks
