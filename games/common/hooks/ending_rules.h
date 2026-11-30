#pragma once
#include "games/common/campaign/ending_report.h"
#include "games/common/hooks/campaign_view.h"

#include <entt/entt.hpp>
#include <memory>
#include <utility>

namespace starspeed::games::hooks {

using common::ending_outcome;

/// Where the game ends and how it went. The campaign asks the service; the common module provides
/// the original's answer. Not settled yet: what it is given will grow.
class ending_rules {
public:
    virtual ~ending_rules() = default;

    /// Whether reaching `system` ends the game. Draws nothing.
    virtual bool ends_at(const entt::registry& world, entt::entity system) const = 0;
    /// How the expedition went, for the game as it stands. Draws nothing: its chance comes from the
    /// clock.
    virtual ending_outcome outcome(campaign_view& view) = 0;
};

/// The base of a decorator: whatever is not overridden is asked of the rules underneath.
class ending_rules_forward : public ending_rules {
public:
    /// `next` must not be null.
    explicit ending_rules_forward(std::unique_ptr<ending_rules> next) : next_(std::move(next)) {}

    bool ends_at(const entt::registry& world, entt::entity system) const override {
        return next_->ends_at(world, system);
    }
    ending_outcome outcome(campaign_view& view) override { return next_->outcome(view); }

protected:
    /// The rules underneath.
    ending_rules& base() const { return *next_; }

private:
    std::unique_ptr<ending_rules> next_;
};

} // namespace starspeed::games::hooks
