#pragma once
#include "games/common/hooks/campaign_view.h"
#include "games/common/hooks/ids.h"

#include <entt/entt.hpp>
#include <memory>
#include <utility>

namespace starspeed::games::hooks {

/// The world's own events: what happens as time passes, on arriving at a system and after a fight
/// is won. The campaign asks the service; the common module provides what both games run, and a
/// game or a mod wraps it. Each method may draw from the view's stream. Not settled yet.
class world_events {
public:
    virtual ~world_events() = default;

    /// After a leg of a journey; `time` is what the leg added to the expedition's time.
    virtual void leg_flown(campaign_view& view, int time) = 0;
    /// A journey has reached a system.
    virtual void arrived(campaign_view& view, entt::entity system) = 0;
    /// A fight outside the first cluster, one that counts, has been won. True when the ship's
    /// broken panels are to be mended.
    virtual bool fight_won(campaign_view& view, species_number species, int level) = 0;
    /// Whether a beaten base of `species` at `system` keeps its system.
    virtual bool spares_base(campaign_view& view, species_number species, entt::entity system) = 0;
    /// A base's fight has been won at a system, and what the fight leaves has been done.
    virtual void base_beaten(campaign_view& view, entt::entity system) = 0;
    /// The ship has been left behind: the escape pod has brought the player home.
    virtual void ship_lost(campaign_view& view) = 0;
};

/// The base of a decorator: whatever is not overridden is asked of the rules underneath.
class world_events_forward : public world_events {
public:
    /// `next` must not be null.
    explicit world_events_forward(std::unique_ptr<world_events> next) : next_(std::move(next)) {}

    void leg_flown(campaign_view& view, int time) override { next_->leg_flown(view, time); }
    void arrived(campaign_view& view, entt::entity system) override {
        next_->arrived(view, system);
    }
    bool fight_won(campaign_view& view, species_number species, int level) override {
        return next_->fight_won(view, species, level);
    }
    bool spares_base(campaign_view& view, species_number species, entt::entity system) override {
        return next_->spares_base(view, species, system);
    }
    void base_beaten(campaign_view& view, entt::entity system) override {
        next_->base_beaten(view, system);
    }
    void ship_lost(campaign_view& view) override { next_->ship_lost(view); }

protected:
    /// The rules underneath.
    world_events& base() const { return *next_; }

private:
    std::unique_ptr<world_events> next_;
};

} // namespace starspeed::games::hooks
