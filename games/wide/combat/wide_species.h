#pragma once
// The rules an enemy species' ships fly by in the wide world.
#include "games/common/combat/enemy_species.h"
#include "games/common/combat/placed_ship.h"

#include <span>
#include <stdexcept>

namespace starspeed::games::combat {

namespace wide {
class wide_world;
}

/// How a species' fights are set up and how its ships think in the wide world: the same as the
/// flat world's `spawn_encounter`, `think` and `before_remove`.
class wide_species {
public:
    virtual ~wide_species() = default;
    virtual void spawn_wide(wide::wide_world& w, int level, int stage = 0) const = 0;
    virtual void think_wide(wide::wide_world& w, int index, const senses& s) const = 0;
    virtual void before_remove_wide(wide::wide_world&, int) const {}
    /// The kinds of ship it can place one by one (none: it places no ships).
    virtual std::span<const fleet_kind> kinds() const { return {}; }
    /// Whether `place_wide` sets its ships up.
    virtual bool places() const { return false; }
    /// Sets up exactly these ships, all of this species, in place of `spawn_wide`.
    virtual void place_wide(wide::wide_world&, std::span<const placed_ship>) const {}
};

/// A species that flies the wide world only.
class wide_enemy_species : public enemy_species, public wide_species {
public:
    const wide_species* wide() const override { return this; }
};

/// The wide world's rules of `species`; a species that has none is a mistake here (a wide fight
/// against it cannot be flown).
inline const wide_species& wide_rules_of(const enemy_species& species) {
    if (const auto* rules = species.wide())
        return *rules;
    throw std::logic_error("the species has no rules for a wide fight");
}

} // namespace starspeed::games::combat
