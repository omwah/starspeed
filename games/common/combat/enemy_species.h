#pragma once

#include "games/common/combat/world.h"

namespace starspeed::games::combat {

/// What the enemy ships notice about the player: the main gun alarms them (the cannon and missiles
/// do not). A shot was fired within the last few frames (`player_firing`), or this frame
/// (`may_dodge`, which lets a ship in range swerve).
struct senses {
    bool player_firing = false;
    bool may_dodge = false;
};

/// One enemy species: how its fights are set up and how its ships think. The fight's ships are
/// objects of the world whose owner is the species' number.
class enemy_species {
public:
    virtual ~enemy_species() = default;
    /// The species' number (2 and up; the player's own people are 1).
    virtual int number() const = 0;
    /// The ships of a practice fight at `level` (0..3, the original's four difficulty levels). The
    /// world's `level` should be the same. `stage` is a game variable (not decoded) that
    /// some set-ups read.
    virtual void spawn_encounter(world& w, int level, int stage = 0) const = 0;
    /// One frame's decision for the ship (or part) at `index`.
    virtual void think(world& w, int index, const senses& s) const = 0;
    /// A ship of the species is about to be removed from the fight (it still stands).
    virtual void before_remove(world&, int) const {}
};

/// A turret (a part riding on a ship) looks for the player's missiles in reach and wears one down
/// at a time. Every species' turrets work the same way; their reach and cone come from the part's own
/// fields (top speed times sixteen, and turn rate).
void think_turret(world& w, int index);

} // namespace starspeed::games::combat
