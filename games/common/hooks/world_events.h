#pragma once
#include "games/common/campaign/home_refit.h"
#include "games/common/combat/ship_systems.h"
#include "games/common/hooks/campaign_view.h"
#include "games/common/hooks/ids.h"
#include "games/common/screens/chart_overlay.h"
#include "games/common/screens/instruments.h"

#include <entt/entt.hpp>
#include <memory>
#include <string>
#include <utility>

namespace starspeed::games::hooks {

using common::home_refit_state;

/// What the escape pod's trip does. The defaults are the original games': a new ship waits at the
/// home base with the starting goods, the trip takes two thousand days (which take the place of the
/// days since the ship was last at home) and the new ship's armour is fifteen. A game whose loss
/// ends the game gives `replaces_ship` false and `restocks` false and ends it from `ship_lost`. A
/// game whose home base is a people's other than the player's names it in `home_species`.
struct pod_trip {
    bool replaces_ship = true; ///< a new ship, as the escape ship's fitting says
    bool restocks = true;      ///< the hold holds the starting goods
    int days = 2000;           ///< what the trip adds to the score's time (0 for none)
    int armour = combat::ship_systems::new_ship_armour; ///< the new ship's armour once home
    /// The species whose system the pod goes to as home (the player's own people's, as the original
    /// games have it); with no such system the pod has nowhere to go and is refused.
    int home_species = player_species;
    friend bool operator==(const pod_trip&, const pod_trip&) = default;
};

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
    /// A visit to the home base: given the ship's state as it arrives, answers what it is when the
    /// visit is done (what is refilled, and how the days away become armour). Draws nothing.
    virtual home_refit_state home_visit(campaign_view& view, home_refit_state arriving) = 0;
    /// What the pod's trip does, asked before `ship_lost` is told. Draws nothing.
    virtual pod_trip pod(campaign_view& view) = 0;

    // (The ones below are optional: the original games' answer is none.)

    /// A saved game has been loaded and the world is as it was saved: a game may set what it keeps
    /// beside the save (its own variables) that a save from before it was kept lacks.
    virtual void loaded(campaign_view& view) { (void)view; }

    /// Whether `refuse_journey` ever says anything. A game that does not says false, so that the
    /// number of legs of a journey (which a game's travel rules work out) is not asked for it.
    virtual bool refuses_journeys() const { return false; }
    /// Why a journey cannot be set out on, in the words the chart or the cockpit gives as the drive
    /// is asked for (empty: it can). `from` is the system the ship is at (null in open space), `to`
    /// the one chosen and `legs` the number of legs the journey has. Draws nothing, changes
    /// nothing.
    virtual std::string refuse_journey(campaign_view& view, entt::entity from, entt::entity to,
                                       int legs) {
        (void)view, (void)from, (void)to, (void)legs;
        return {};
    }
    /// Whether `journey_note` ever says anything (a game that does not says false, so that the
    /// legs of a journey are not worked out for it).
    virtual bool notes_journeys() const { return false; }
    /// A line of warning for a journey that may begin (empty: none), asked as the chart shows the
    /// system chosen and as the drive starts: the journey is not refused by it. The arguments are
    /// those of `refuse_journey`. Draws nothing, changes nothing.
    virtual std::string journey_note(campaign_view& view, entt::entity from, entt::entity to,
                                     int legs) {
        (void)view, (void)from, (void)to, (void)legs;
        return {};
    }
    /// The ship is at `system`: asked as a cockpit is made while it is there, before the ship is
    /// copied for it, and as a journey sets out from it (`departing`). A game may restock what the
    /// hold holds (the ship's own counts of its loose things follow). Draws nothing.
    virtual void at_system(campaign_view& view, entt::entity system, bool departing) {
        (void)view, (void)system, (void)departing;
    }
    /// A line the cockpit says as it is made at `system`, and again every twenty seconds while the
    /// ship stays (empty: none). Draws nothing, changes nothing.
    virtual std::string cockpit_warning(campaign_view& view, entt::entity system) {
        (void)view, (void)system;
        return {};
    }
    /// A line the cockpit says once as it is made, for something that has come to pass since the
    /// last one (empty: none). Unlike the warning it is not said again, so the game marks what it
    /// has told (in its variables, which a saved game keeps); the line takes the greeting's place
    /// and is put up over the warning. It may change the game's own variables only.
    virtual std::string cockpit_notice(campaign_view& view) {
        (void)view;
        return {};
    }
    /// What is put over the star chart, asked each time round its loop. Draws nothing, changes
    /// nothing.
    virtual screens::chart_overlay chart_marks(campaign_view& view) {
        (void)view;
        return {};
    }
    /// What the cockpit's clock dial (a dial of the source `ebb_days`) reads: the day of the run,
    /// and whether to light its lamp. Asked every frame. Draws nothing, changes nothing.
    virtual screens::clock_reading cockpit_clock(campaign_view& view) {
        (void)view;
        return {};
    }
    /// The word of the stage the game is at, which chooses the cockpit's tunes (`early`, say, for
    /// the cues `music.flight.early` and `music.fight.early`); empty: the cockpit has no tune.
    /// Asked as a cockpit's tune is about to start. Draws nothing, changes nothing.
    virtual std::string music_stage(campaign_view& view) {
        (void)view;
        return {};
    }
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
    home_refit_state home_visit(campaign_view& view, home_refit_state arriving) override {
        return next_->home_visit(view, arriving);
    }
    pod_trip pod(campaign_view& view) override { return next_->pod(view); }
    bool refuses_journeys() const override { return next_->refuses_journeys(); }
    std::string refuse_journey(campaign_view& view, entt::entity from, entt::entity to,
                               int legs) override {
        return next_->refuse_journey(view, from, to, legs);
    }
    bool notes_journeys() const override { return next_->notes_journeys(); }
    std::string journey_note(campaign_view& view, entt::entity from, entt::entity to,
                             int legs) override {
        return next_->journey_note(view, from, to, legs);
    }
    void at_system(campaign_view& view, entt::entity system, bool departing) override {
        next_->at_system(view, system, departing);
    }
    std::string cockpit_warning(campaign_view& view, entt::entity system) override {
        return next_->cockpit_warning(view, system);
    }
    std::string cockpit_notice(campaign_view& view) override { return next_->cockpit_notice(view); }
    void loaded(campaign_view& view) override { next_->loaded(view); }
    screens::chart_overlay chart_marks(campaign_view& view) override {
        return next_->chart_marks(view);
    }
    screens::clock_reading cockpit_clock(campaign_view& view) override {
        return next_->cockpit_clock(view);
    }
    std::string music_stage(campaign_view& view) override { return next_->music_stage(view); }

protected:
    /// The rules underneath.
    world_events& base() const { return *next_; }

private:
    std::unique_ptr<world_events> next_;
};

} // namespace starspeed::games::hooks
