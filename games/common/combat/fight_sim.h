#pragma once

#include "games/common/combat/approach.h"
#include "games/common/combat/enemy_species.h"
#include "games/common/combat/fight_environment.h"
#include "games/common/combat/fight_event.h"
#include "games/common/combat/fight_traits.h"

#include <array>
#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <vector>

namespace starspeed::games::combat {
class dos_fight;
class wide_fight;

/// A copy of what the screen reads of one object (never the simulation's own record).
struct sim_object {
    std::uint16_t model = 0;
    std::uint8_t category = 0, owner = 0, kind = 0, flash = 0, light = 0, weapons = 0;
    std::int8_t launch_type = -1;
    std::int32_t speed = 0, top_speed = 0, hull = 0, damage_taken = 0, radius = 0;
    /// Where it is, where it was a frame ago and how far it went (whole units; the original's
    /// 16-bit words widened).
    std::int32_t x = 0, y = 0, z = 0, previous_x = 0, previous_y = 0, previous_z = 0, step = 0;
    std::int16_t target = -1;
    std::uint16_t heading = 0, pitch = 0, roll = 0; ///< 16-bit angles
    /// A craft still being pushed out of its bay (the wide world's `eject`): its speed is 0 and its
    /// drive comes on when the push ends. False in the original's world and for everything else.
    bool ejecting = false;
    /// `category` and `owner` as the original keeps them in one word.
    std::uint16_t state() const { return static_cast<std::uint16_t>(category | owner << 8); }
};

/// The throttle a craft flown from now on starts at: its own speed, or (while it is being pushed
/// out of its bay, with no speed yet) the speed its drive will take it to. Without the push the
/// speed is what it is, 0 included.
inline std::int16_t flown_craft_throttle(const sim_object& m) {
    return static_cast<std::int16_t>(m.ejecting ? m.top_speed : m.speed);
}

/// How `from` sees `to`: offsets in whole units (the 16-bit wrapped differences, widened), the
/// turns still to make in 16-bit angle units, and the gap between their surfaces.
struct sim_aim {
    std::int32_t dx = 0, dy = 0, dz = 0, yaw_error = 0, pitch_error = 0, gap = 0;
};

/// What the screen's constructor decides before the first frame.
struct fight_setup {
    std::int16_t damage_unit = 0x40;
    std::optional<approach_rules> answer;
    int system_number = 0, level = 2;
    bool treaty = false, approach = false, empty = false; ///< approach or empty: phase 0
    std::array<std::uint8_t, 8> salvage{0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};
    /// Where the player's eye is from the ship's centre, along the ship's own axes (x right, y
    /// ahead, z up).
    std::array<std::int16_t, 3> eye{};
    /// What the wreckage of each species of `environment::allies` can give, in that order.
    std::vector<std::array<std::uint8_t, 8>> ally_salvage{};
};

/// What a frame brings in from the ship.
struct frame_input {
    int shield_front = 0, shield_back = 0;
    /// The percent of all hits from ahead, and from astern, turned aside over and above what the
    /// shields do (the wide world only; 0: none).
    int shield_front_extra = 0, shield_back_extra = 0;
    std::uint8_t fifth_group_third = 0;
    bool power = true; ///< the ship moves (the approach warns only a moving ship)
};

/// What the screen reads of the fight as a whole.
struct fight_status {
    int phase = 2, level = 2, score = 0, absorbed = 0, last_struck = 0, system_number = 0;
    int shield_front = 0, shield_back = 0, alarm_frames = 0, fade_stretch = 0;
    int shield_front_extra = 0, shield_back_extra = 0; ///< as `frame_input`'s
    std::array<std::int16_t, 2> fade_level{-1, -1};
    std::uint16_t beat = 0xFFFF;
    bool held = false, over = false, fired_now = false, probe_out = false;
};

/// A blow that landed on the ship or craft being flown, for the screen to shake the whole picture,
/// play a cue or kick the ship's spin by. A simulation that does not keep such blows reports none.
struct impact {
    int object = 0;   ///< the object that was struck
    int other = -1;   ///< what struck it (-1: nothing in the table, or not known)
    int strength = 0; ///< how hard, in speed units of the two closing on each other
    /// Where the blow came from, from the struck object's centre, in its own axes (x right, y
    /// ahead, z up): only the direction of the vector means anything.
    std::array<std::int32_t, 3> direction{};
};

/// A blow that struck a body of the wide world and did harm or was turned aside, for the screen to
/// show where it struck. The fight keeps them only when its numbers say (`hit_effects`), and does
/// not hash them.
struct strike {
    /// What struck: a bolt (the lance is the ship's), a missile, a ram (a ship's, or a craft's
    /// own), a beam of the enemy ships, a ray of an enemy part.
    enum class weapon : std::uint8_t { bolt, missile, ram, beam, ray };
    /// What it did: the hull took it, the shields took it (a body that cannot be hurt flashes), or
    /// the armour turned it aside and it did nothing.
    enum class result : std::uint8_t { hull, shield, turned };
    weapon how = weapon::bolt;
    result what = result::hull;
    int victim = 0;   ///< the object struck
    int shooter = -1; ///< what struck it (-1: not known)
    int damage = 0;   ///< the harm it did, in the points of the fight's damage
    int box = -1;     ///< the box of the victim's model it struck (-1: not known)
    /// Where it struck, from the victim's place, in the world's axes (fine units).
    std::array<std::int32_t, 3> offset{};
    /// The same in the victim's own axes (x right, y ahead, z up): which side it came to.
    std::array<std::int32_t, 3> direction{};
    /// The victim is the player's ship or one of its craft.
    bool ours = false;
};

/// The things of a fight in space and the rules that move them, as the combat screen sees them. The
/// original games' world is one (`dos_fight`); a game that wants wider numbers brings another. The
/// screen reads the table through copies and gives orders through the functions below, and never
/// touches the simulation's own records.
class fight_sim {
public:
    virtual ~fight_sim() = default;
    /// An independent copy of the whole fight, for a frame drawn before it settles. (A copy shares
    /// the fight's random generator: it is for drawing, not for running on.)
    virtual std::unique_ptr<fight_sim> clone() const = 0;
    virtual dos_fight* dos() { return nullptr; }
    virtual const dos_fight* dos() const { return nullptr; }
    virtual wide_fight* wide() { return nullptr; }
    virtual const wide_fight* wide() const { return nullptr; }

    /// Writes the fight's start into the world: the player's two objects, the setup's fields, the
    /// phase and the species' encounter (`species` is null for an empty cockpit).
    virtual void begin(const fight_setup& setup, const enemy_species* species) = 0;

    /// Puts the player's ship at a place (whole units) with a heading and pitch, after `begin`
    /// (the wide world only).
    virtual void place_player(const std::array<int, 3>&, std::uint16_t, std::uint16_t) {}

    // The table.
    virtual int count() const = 0;
    virtual int capacity() const = 0;
    virtual sim_object at(int index) const = 0;
    virtual sim_aim aim(int from, int to) const = 0;
    /// As `aim`, but from where the eye of `from` is (the ship's centre for all but the player's
    /// ship, whose layout may place the eye elsewhere).
    virtual sim_aim aim_from_eye(int from, int to) const = 0;
    virtual sighting in_sight(int eye) const = 0;
    virtual int next_target(int current, const fight_traits& traits, int species) const = 0;
    virtual bool target_held(const fight_traits& traits, int species) const = 0;
    /// The player's unguided missiles in flight, oldest first.
    virtual std::span<const int> unguided() const = 0;
    virtual fight_status status() const = 0;

    // What is flown.
    virtual int viewpoint() const = 0;
    virtual void set_viewpoint(int index) = 0; ///< the view goes to `index`; a throw back stops
    virtual void set_speed(int index, int speed) = 0;
    virtual void set_top_speed(int index, int top) = 0;
    virtual void face(int index, std::uint16_t heading, std::uint16_t pitch,
                      std::uint16_t roll) = 0;
    virtual void to_origin(int index) = 0; ///< place 0, angles 0, speed 0
    virtual int matching_speed(int craft, int target) const = 0;

    /// One frame: the approach, the beat, every object's move, every ship's thinking and the end of
    /// the frame, in that order.
    virtual void step(const frame_input& in, const enemy_species* species) = 0;
    virtual void clear_lights() = 0;
    virtual std::span<const event> events() const = 0;
    virtual void clear_events() = 0;
    /// The blows of the frames since the last `clear_impacts`.
    virtual std::span<const impact> impacts() const { return {}; }
    virtual void clear_impacts() {}
    /// The blows that struck since the last `clear_strikes` (none from a world that keeps none).
    virtual std::span<const strike> strikes() const { return {}; }
    virtual void clear_strikes() {}

    // Orders.
    virtual bool weapon_chosen(int weapon) = 0;
    virtual int fire_main_gun(int damage) = 0;
    virtual void fire_cannon(int index, int side, int range, bool heavy) = 0;
    virtual void fire_blasters(int index, int count, int range) = 0;
    virtual int launch_missile(int type, int target) = 0;
    virtual int launch_pod() = 0;
    virtual int launch_probe() = 0;
    virtual bool give_up(int craft) = 0;
    /// The recall key for a craft flown: 0 when this fight has no recall (the craft is given up at
    /// once, as always), 1 when the craft has begun to fly itself into its bay, 2 when the recall
    /// was cancelled.
    virtual int recall(int craft) {
        (void)craft;
        return 0;
    }
    virtual int surrender() = 0;
    virtual int take_back_unguided(std::array<int, weapon_stats::types>* by_type) = 0;
    virtual void absorb(int amount) = 0;

    /// A hash of everything the fight decides (tests, replays). Not part of the campaign's state
    /// hash.
    virtual std::uint64_t hash() const = 0;
};

} // namespace starspeed::games::combat
