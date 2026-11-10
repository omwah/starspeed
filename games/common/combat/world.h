#pragma once

#include "games/common/combat/combat.h"

#include <array>
#include <string>
#include <vector>

namespace starspeed::games::combat {

/// Things that happen during a frame that the screen may want to show or play.
struct event {
    enum class kind {
        sound,
        ship_destroyed,
        player_struck,
        player_hit,
        cleared
    } what = kind::sound;
    int value = 0; ///< sound number, object index or damage
};

/// What the rules need from outside.
struct environment {
    const flight::flight_math* math = nullptr;
    const space3d::trig* trig = nullptr;
    const hit_boxes* boxes = nullptr;
    core::rng* rng = nullptr;
    int race = 2;        ///< the enemy race (numbered from 2; the player's people are 1)
    int frame_ticks = 4; ///< the ticks of a frame as the AI counts them
    int move_ticks = 4;  ///< ticks that passed since the last frame (movement is scaled by it)
};

/// The things in space: a fixed table of 30 objects, the first two the player's.
class world {
public:
    static constexpr int capacity = 30;

    explicit world(environment env) : env_(env) {}

    std::array<object, capacity> objects{};
    int count = 0;
    std::vector<event> events;
    int score = 0;
    /// How well the player's ship is shielded against a hit from the front and from behind (0..8: a
    /// hit gets through when a random 0..7 reaches the number) and how much damage makes one point
    /// of ship damage.
    int shield_front = 0, shield_back = 0, damage_unit = 0x40;

    environment& env() { return env_; }
    const environment& env() const { return env_; }

    /// A free object, cleared, or -1 when full.
    int allocate();
    /// Removes an object (and the parts riding on it); updates the score for an enemy ship.
    void remove(int index);

    /// Everything moves one frame along its heading (parts follow the ship they ride on).
    void move_all();
    /// What each object decides and does in a frame, then turns toward what it was asked.
    void think_all();

    /// The player's cannon: a bolt from 30 units to the left (`side` even) or right (odd) of the
    /// ship at `index`, aimed to cross the ship's line of fire `range` units ahead.
    void fire_cannon(int index, int side, int range);

    /// A shot's frame: homing, whatever it hits, and the end of its life.
    void shot_step(int index);

    /// A destroyed object is replaced by an explosion at its position.
    void explode(int victim);

    /// The model to draw for an explosion's next frame (6 plus the frame counter); advances it.
    std::uint16_t next_explosion_model(int index);

    /// Is any object still on the given side?
    bool side_alive(int owner) const;

    /// Called with an enemy ship's index to let its race's AI decide.
    std::function<void(world&, int)> enemy_ai;

    /// The player's ship is hit by `damage` from the direction `from` (relative to its heading).
    void hit_player(std::int16_t damage, std::int16_t from);

    void emit(event::kind what, int value = 0) { events.push_back({what, value}); }

private:
    environment env_;
    void part_follows(int index, int parent);
};

} // namespace starspeed::games::combat
