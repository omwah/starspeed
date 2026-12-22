#pragma once
// An enemy species as both worlds' fights and the campaign see it: its number, and the rules its
// ships fly by in the original games' fight (dos_species, in world.h), in the wide world
// (games/wide/combat/wide_species.h), or in both.

namespace starspeed::games::combat {

class dos_species;
class wide_species;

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
    /// The rules of its ships in the original games' fight (the flat world), or null where it has
    /// none (a fight there then has none of its ships).
    virtual const dos_species* dos() const { return nullptr; }
    /// The rules of its ships in the wide world, or null where it has none.
    virtual const wide_species* wide() const { return nullptr; }
    /// Whether the species has rules for the wide world (a game that flies it needs them; the
    /// original games' species do not have them). A species that does not fly wide has no such
    /// rules, and asking for them is a mistake (the pack check refuses a wide fight whose species
    /// do not).
    virtual bool flies_wide() const { return wide() != nullptr; }
};

} // namespace starspeed::games::combat
