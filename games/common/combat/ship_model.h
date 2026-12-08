#pragma once
/// The player's ship as the rest of the program sees it: a model that holds what is fitted, worked
/// and carried, and answers what the fittings give (the gun's delay and damage, the power gauge,
/// the shields, the drive), what a hit does, what a demand takes and what a talk takes or restores.
///
/// `original_ship_model` holds the original games' ship (`ship_systems`) and answers as its
/// routines do, with the same random draws in the same order. `declared_ship_model` holds a ship of
/// a game's own shape (`ship_shape`) and asks the game's `ship_rules` for the arithmetic.
#include "games/common/combat/fight_traits.h"
#include "games/common/combat/ship_shape.h"
#include "games/common/combat/ship_systems.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <string_view>

namespace starspeed::games::combat {

/// What a game says of its ship's arithmetic: what the fittings give, what a hit and a demand do,
/// what a talk takes and restores. A game with its own ship supplies these (a service); the
/// program's own answer is `standard_ship`'s. Not settled.
class ship_rules {
public:
    virtual ~ship_rules() = default;

    /// What the fittings give. The delay between main-gun shots (in timer ticks), the damage of one
    /// shot, the capacity of the power gauge, how well the ship is shielded from the front and from
    /// behind, and how many working parts the drive has (what the fuel of a leg is asked by).
    virtual int gun_delay(const declared_ship& ship) const = 0;
    virtual int gun_damage(const declared_ship& ship) const = 0;
    virtual int power_capacity(const declared_ship& ship) const = 0;
    virtual int shield_front(const declared_ship& ship) const = 0;
    virtual int shield_back(const declared_ship& ship) const = 0;
    virtual int drive_working(const declared_ship& ship) const = 0;
    /// How far the radar sees with these fittings, as a percent of its usual range (100: no
    /// fitting changes it).
    virtual int radar_reach(const declared_ship&) const { return 100; }
    /// The fuel a leg of this length takes; any number above what the tank holds means the ship
    /// cannot go.
    virtual int fuel_for(const declared_ship& ship, int length) const = 0;

    /// A hit of `amount` points: what it breaks or upsets. Returns what found nothing left to
    /// break.
    virtual int hit(declared_ship& ship, hit_effect effect, int amount, core::rng& rng) const = 0;
    /// A demand for `count` parts, met from the ship: returns how many could not be found.
    virtual int demand(declared_ship& ship, int count, core::rng& rng) const = 0;
    /// The ship picked clean by a species that meets it in its own cluster.
    virtual void strip(declared_ship& ship, core::rng& rng) const = 0;
    /// What a talk's price takes out of the ship.
    virtual void surrender(declared_ship& ship) const = 0;
    /// What a talk's refit of a bay leaves.
    virtual void restore(declared_ship& ship, int bay) const = 0;
};

/// What a light on the cockpit's panels shows of a socket: its `state` (0 nothing fitted there, 1
/// fitted, 2 or more once it was hit) and `item` (what the fitted part works as: 0 when it does
/// not work).
struct panel_light {
    int state = 0;
    int item = 0;
};

/// The turret's barrels as the fight reads them: how a volley goes (`mode`: 0 none, 1 one barrel
/// after another, 2 two at a time, 3 all four) and each of the four barrels.
struct turret_barrels {
    struct barrel {
        bool present = false; ///< whether the barrel works
        bool cooled = false;  ///< whether it never runs hot
        bool heavy = false;   ///< whether it fires the heavier bolt
    };
    int mode = 0;
    std::array<barrel, 4> barrels{};
    bool mind = false; ///< whether a part that works the turret by itself is fitted and works
};

/// What a conversation counts of the ship that is carried and not fitted.
enum class unfitted_count { parts, kept, cleared };

/// How the emergency spindrive's navigator stands: ready, missing with spares in the hold for it,
/// or missing with none to fit.
enum class navigator_state { ready, missing, none_spare };

/// The model of the player's ship. The program reads and changes the ship only through it; the
/// places that need the original games' block of bytes (the engine room, the original saved game)
/// ask for `systems()`, which a game of its own shape does not have.
class ship_model {
public:
    virtual ~ship_model() = default;
    /// A copy of the ship as it is.
    virtual std::unique_ptr<ship_model> clone() const = 0;
    /// Makes this ship what `other` is, when the two are of the same kind; false otherwise (nothing
    /// is changed).
    virtual bool assign(const ship_model& other) = 0;
    /// The ship a species gives: fitted all through, nothing in the hold (the original: what its
    /// `gifted` makes with this ship's table of hits).
    virtual std::unique_ptr<ship_model> gifted() const = 0;

    /// The original games' ship, or null for another.
    virtual ship_systems* systems() { return nullptr; }
    virtual const ship_systems* systems() const { return nullptr; }
    /// A ship of a game's own shape, or null for another.
    virtual declared_ship* declared() { return nullptr; }
    virtual const declared_ship* declared() const { return nullptr; }

    /// The ship's bays, their sockets, and what each holds: whether something is fitted, whether it
    /// works, and whether it was knocked out by a hit.
    virtual int bay_count() const = 0;
    virtual int socket_count(int bay) const = 0;
    virtual bool is_fitted(int bay, int socket) const = 0;
    virtual bool is_working(int bay, int socket) const = 0;
    virtual bool was_hit(int bay, int socket) const = 0;
    /// How many sockets hold something.
    virtual int fitted_count() const = 0;

    /// What the fittings give (see `ship_rules`).
    virtual int main_gun_delay() const = 0;
    virtual int main_gun_damage() const = 0;
    virtual int power_capacity() const = 0;
    /// How far the radar sees, as a percent of its usual range.
    virtual int radar_reach() const { return 100; }
    virtual int shield_front() const = 0;
    virtual int shield_back() const = 0;
    /// The top speed with the main drive's acceleration, and the turn rate, as percents of what
    /// they are with no part above its count (100: nothing is added).
    virtual int drive_percent() const { return 100; }
    virtual int turn_percent() const { return 100; }
    /// The percent of all hits from ahead, and from astern, that parts above their count turn
    /// aside, over and above what the shields do.
    virtual int shield_front_extra() const { return 0; }
    virtual int shield_back_extra() const { return 0; }
    /// How many working parts the drive has: what the fuel of a leg is asked by.
    virtual int drive_working() const = 0;
    /// The fuel a leg takes when the ship's own rules say (empty: the game's travel rules do, from
    /// `drive_working`).
    virtual std::optional<int> fuel_for(int length) const = 0;

    /// A hit of `amount` points that breaks or upsets; returns what found nothing left to break.
    virtual int hit(hit_effect effect, int amount, core::rng& rng) = 0;
    /// What took the last hit: a bay's number, or the number of bays for the plating and spares.
    virtual int last_hit() const = 0;
    /// A demand for `count` parts; returns how many could not be found.
    virtual int jettison(int count, core::rng& rng) = 0;
    /// The ship picked nearly clean.
    virtual void strip(core::rng& rng) = 0;
    /// A talk's price, a talk's taking of one socket's part or a bay's, and a talk's refit.
    virtual void surrender() = 0;
    virtual void take(int bay, int socket) = 0;
    virtual void strip_bay(int bay) = 0;
    virtual void restore(int bay) = 0;
    /// An item picked up (salvage) joins the spares; `item` is the number in the game's list of
    /// items.
    virtual void add_spare(int item, int count) = 0;
    /// The plating (the original: the armour reserve) that is carried, and sets it.
    virtual int plating() const = 0;
    virtual void set_plating(int value) = 0;

    /// What the cockpit reads of the ship that depends on which place does what (the defaults of a
    /// ship of the game's own shape are those of `ship_shape::roles`). The panels' lights: how many
    /// of a panel's `rects` lights the ship drives, and what light `i` shows.
    virtual int light_count(std::size_t rects) const = 0;
    virtual panel_light light_at(int i) const = 0;
    /// The working total that bar `bar` of the cockpit's gauges is drawn from (none: the bar is
    /// never dark).
    virtual std::optional<int> gauge_total(int bar) const = 0;
    /// The turret's barrels, and what a species that a part jams reads (2: the jamming part is
    /// fitted, 1: something else is, 0: nothing).
    virtual turret_barrels turret() const = 0;
    /// Whether a part that flies a launched fighter craft by itself is fitted and works.
    virtual bool flies_craft() const { return false; }
    virtual int weapon_lock() const = 0;
    /// Whether the emergency spindrive's navigator works.
    virtual navigator_state navigator() const = 0;
    /// What a conversation counts as carried and not fitted.
    virtual std::int64_t unfitted(unfitted_count which) const = 0;

    /// A ramming ship breaks one of the places on the panels that it has not broken yet: returns
    /// the place (or -1), and says how many it has broken. The panels are mended all at once. A
    /// ship with no such places answers -1 and 0.
    virtual int break_panel(core::rng& rng) = 0;
    virtual int panels_broken() const = 0;
    virtual void mend_panels() = 0;
};

/// The original games' ship behind the interface: every answer is `ship_systems`' own.
class original_ship_model final : public ship_model {
public:
    original_ship_model() = default;
    explicit original_ship_model(ship_systems ship) : ship_(std::move(ship)) {}
    std::unique_ptr<ship_model> clone() const override;
    bool assign(const ship_model& other) override;
    std::unique_ptr<ship_model> gifted() const override;
    ship_systems* systems() override { return &ship_; }
    const ship_systems* systems() const override { return &ship_; }
    int bay_count() const override { return ship_systems::group_count; }
    int socket_count(int bay) const override;
    bool is_fitted(int bay, int socket) const override;
    bool is_working(int bay, int socket) const override;
    bool was_hit(int bay, int socket) const override;
    int fitted_count() const override { return ship_.fitted_count(); }
    int main_gun_delay() const override { return ship_.main_gun_delay(); }
    int main_gun_damage() const override { return ship_.main_gun_damage(); }
    int power_capacity() const override { return ship_.power_capacity(); }
    int shield_front() const override { return ship_.shield_front(); }
    int shield_back() const override { return ship_.shield_back(); }
    int drive_working() const override { return ship_.working_in_fourth_group(); }
    std::optional<int> fuel_for(int) const override { return std::nullopt; }
    int hit(hit_effect effect, int amount, core::rng& rng) override {
        return ship_.hit(effect, amount, rng);
    }
    int last_hit() const override { return ship_.last_hit; }
    int jettison(int count, core::rng& rng) override { return ship_.jettison(count, rng); }
    void strip(core::rng& rng) override { ship_.strip(rng); }
    void surrender() override { ship_.surrender_set(); }
    void take(int bay, int socket) override { ship_.take(bay, socket); }
    void strip_bay(int bay) override { ship_.strip_group(bay); }
    void restore(int bay) override { ship_.restore(bay); }
    void add_spare(int item, int count) override { ship_.add_spare(item, count); }
    int plating() const override { return ship_.armour(); }
    void set_plating(int value) override { ship_.armour() = static_cast<std::int16_t>(value); }
    int break_panel(core::rng& rng) override { return ship_.break_panel(rng); }
    int panels_broken() const override { return ship_.panels_broken; }
    void mend_panels() override { ship_.mend_panels(); }
    int light_count(std::size_t rects) const override { return rects == 55 ? 55 : 0; }
    panel_light light_at(int i) const override;
    std::optional<int> gauge_total(int bar) const override;
    turret_barrels turret() const override;
    int weapon_lock() const override { return ship_.fitted_at(4, 2); }
    navigator_state navigator() const override;
    std::int64_t unfitted(unfitted_count which) const override;

private:
    ship_systems ship_;
};

/// A ship of a game's own shape; the arithmetic is the game's `ship_rules`, which must outlive it.
class declared_ship_model final : public ship_model {
public:
    /// A new ship of the layout, answering by `rules`.
    declared_ship_model(std::shared_ptr<const ship_layout> layout, const ship_rules& rules);
    declared_ship_model(declared_ship ship, const ship_rules& rules)
        : ship_(std::move(ship)), rules_(&rules) {}
    std::unique_ptr<ship_model> clone() const override;
    bool assign(const ship_model& other) override;
    std::unique_ptr<ship_model> gifted() const override;
    declared_ship* declared() override { return &ship_; }
    const declared_ship* declared() const override { return &ship_; }
    int bay_count() const override { return ship_.bay_count(); }
    int socket_count(int bay) const override;
    bool is_fitted(int bay, int socket) const override;
    bool is_working(int bay, int socket) const override;
    bool was_hit(int bay, int socket) const override;
    int fitted_count() const override { return ship_.fitted_count(); }
    /// The rules' delay, shortened by the parts above their count (`quicker_delay`).
    int main_gun_delay() const override;
    int main_gun_damage() const override { return rules_->gun_damage(ship_); }
    int power_capacity() const override { return rules_->power_capacity(ship_); }
    int radar_reach() const override { return rules_->radar_reach(ship_); }
    int shield_front() const override { return rules_->shield_front(ship_); }
    int shield_back() const override { return rules_->shield_back(ship_); }
    int drive_percent() const override;
    int turn_percent() const override;
    int shield_front_extra() const override;
    int shield_back_extra() const override;
    int drive_working() const override { return rules_->drive_working(ship_); }
    std::optional<int> fuel_for(int length) const override {
        return rules_->fuel_for(ship_, length);
    }
    int hit(hit_effect effect, int amount, core::rng& rng) override {
        return rules_->hit(ship_, effect, amount, rng);
    }
    int last_hit() const override { return ship_.last_hit; }
    int jettison(int count, core::rng& rng) override { return rules_->demand(ship_, count, rng); }
    void strip(core::rng& rng) override { rules_->strip(ship_, rng); }
    void surrender() override { rules_->surrender(ship_); }
    void take(int bay, int socket) override;
    void strip_bay(int bay) override;
    void restore(int bay) override { rules_->restore(ship_, bay); }
    void add_spare(int item, int count) override;
    int plating() const override { return ship_.plating; }
    void set_plating(int value) override {
        ship_.plating = std::clamp(value, 0, ship_shape::most_count);
    }
    int break_panel(core::rng&) override { return -1; }
    int panels_broken() const override { return 0; }
    void mend_panels() override {}
    int light_count(std::size_t rects) const override;
    panel_light light_at(int i) const override;
    std::optional<int> gauge_total(int bar) const override;
    turret_barrels turret() const override;
    bool flies_craft() const override;
    int weapon_lock() const override;
    navigator_state navigator() const override;
    std::int64_t unfitted(unfitted_count which) const override;

private:
    /// The socket light `i` shows (bay -1: none).
    ship_shape::place light_place(int i) const;
    declared_ship ship_;
    const ship_rules* rules_;
};

/// A ship held by value: copying it copies the ship it holds. It begins as the original games'
/// ship.
class ship_holder {
public:
    ship_holder() : model_(std::make_unique<original_ship_model>()) {}
    explicit ship_holder(std::unique_ptr<ship_model> model) : model_(std::move(model)) {}
    ship_holder(ship_systems ship)
        : model_(std::make_unique<original_ship_model>(std::move(ship))) {}
    ship_holder(const ship_holder& other) : model_(other.model_->clone()) {}
    ship_holder(ship_holder&&) noexcept = default;
    /// The ship becomes a copy of the other's: it keeps this ship's own object where it can be set
    /// from the other's, and takes a copy of the other's where it cannot.
    ship_holder& operator=(const ship_holder& other) {
        if (this != &other && !model_->assign(*other.model_))
            model_ = other.model_->clone();
        return *this;
    }
    ship_holder& operator=(ship_holder&&) noexcept = default;
    ship_model& operator*() const { return *model_; }
    ship_model* operator->() const { return model_.get(); }
    /// The original games' ship held (null for a game's own shape).
    ship_systems* systems() const { return model_->systems(); }
    /// The ship of a game's own shape held (null for the original games').
    declared_ship* declared() const { return model_->declared(); }

private:
    std::unique_ptr<ship_model> model_;
};

} // namespace starspeed::games::combat
