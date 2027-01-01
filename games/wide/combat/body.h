#pragma once

#include "games/wide/combat/wide_math.h"

#include <array>
#include <cstdint>

/// The record of one thing in the wide world: what the flat world's `object` holds, with whole
/// numbers wide enough that nothing wraps, a place in fine units, an attitude that can point
/// anywhere, and the velocity, spin and mass that bumps need.
namespace starspeed::games::combat::wide {

/// What the last bump did to a body, for the screen and for the ships' own rules.
struct bump_record {
    std::int32_t strength = 0; ///< how hard, 0 to 255
    std::int32_t other = -1;   ///< what it bumped (-1: nothing in the table)
    bool scrape = false;       ///< the two slid along each other
    bool damaging = false;     ///< it cost something
    vec normal;                ///< the way the body was pushed (Q30, world axes)
    std::int32_t frames = -1;  ///< frames since it happened (-1: none yet)
};

/// A thing in space: a ship, a shot, a craft, wreckage, a part riding on a ship, or scenery.
///
/// Places are in fine units (1/256 of a unit; the flat world counts whole units). A body's speed
/// is in the fight's speed units along its nose; its `drift` is a velocity of its own in fine
/// units a frame (world axes), what a bump left it with. Angles written into `want_*`,
/// `turn_rate`, `bank_*` and read from `heading16` and the like are 16-bit units of a turn, as the
/// flat world's.
struct body {
    std::uint16_t model = 0; ///< object number in the low byte, which model file in the high byte
    vec at, previous;        ///< the place now and at the start of the frame (fine units)
    vec drift;               ///< velocity apart from the nose's (fine units a frame, world axes)
    mat facing = identity(); ///< the attitude: body to world (Q30)
    /// The attitude's three angles (kept with `facing`; change one only through `set_facing` or
    /// `set_angles`).
    angle heading = 0, pitch = 0, roll = 0;
    vec spin; ///< the turn it keeps (2^32 to the turn, a frame, about its own x, y and z)
    /// The spin the attitude hold brings `spin` to (same units). Reserved: it is 0 in every fight
    /// today, nothing in a game sets it, and only the unit tests do.
    vec spin_aim;
    /// The part of `spin` below its whole units, in 2^-16 of one (0 to 65535 on each axis), which
    /// the gyroscopic terms keep so that a spin precesses without rounding away; 0 in every fight
    /// without them.
    vec spin_frac;
    /// The part of the velocity below a fine unit a frame that gravity has added, in 2^-16 of one
    /// (0 to 65535 on each axis, world axes), so that a pull far below a fine unit a frame adds up
    /// instead of rounding away; 0 in every fight without gravity.
    vec drift_frac;
    /// With `gravity_through_thrust`: the part of `drift` that pulls have given (fine units a
    /// frame, whole), which thrust cancelling, the drift decays and the flight assist leave alone.
    /// 0 in every fight without it.
    vec fall;
    /// The boxes of the body's model that it has lost (bit `i` for box `i` of the model's list;
    /// see `wide_world::lose_part`). 0: it has them all.
    std::uint64_t parts_lost = 0;
    std::int32_t speed = 0, top_speed = 0; ///< along the nose (speed units)
    std::int32_t want_speed = 0;           ///< the speed it chases when `accel` is above 0
    std::int32_t accel = 0;                ///< speed units a frame it chases by; 0: `speed` as set
    std::int32_t step = 0;                 ///< whole units moved in the last frame
    std::int32_t want_yaw = 0, want_pitch = 0; ///< turn still to do (16-bit units; the AI asks)
    std::int32_t turn_rate = 0;                ///< most it may turn in a frame (16-bit units)
    /// A ship that banks rolls into its turns: the roll eases toward `bank_gain` times the yaw
    /// turned in a frame, held to `bank_limit` (both 16-bit units; a gain of 0 never banks).
    std::int32_t bank_gain = 0, bank_limit = 0;
    std::int32_t bank = 0; ///< the roll it has banked now (16-bit units)
    std::int32_t timer = 0, cooldown = 0, radius = 0;
    std::int32_t damage_taken = 0, damage_dealt = 0, hull = 0;
    std::int32_t mass = 0; ///< mass units, 1 to 65535 for a ship, craft or shot (a body of scenery
                           ///< holds up to 2^31 - 1); 0: from the hull
    /// For a bolt: its mass in thousandths of a mass unit where it is not the pack's `bolt_mass`
    /// (a flown craft's blasters with `blaster_bolt_mass`); 0 for everything else.
    std::int32_t shot_mass = 0;
    /// The mass the attitude hold's torque is worked out against in place of the body's own, so
    /// that a light ship's hold need not be as much stronger as it is light; 0: its own.
    std::int32_t hold_mass = 0;
    std::int32_t target = -1;  ///< index of what it is after
    /// 0 free; 1 shots; 2 missiles; 3 craft; 5 ships; 7 parts; 8 scenery
    /// (`wide_world::add_scenery`: `model` is the mesh drawn, `radius` its size and the keep-out
    /// sphere's in whole units, `kind` 1 if it is solid, `spin.z` its turn about its own up in a
    /// frame; it never moves)
    std::uint8_t category = 0;
    std::uint8_t owner = 0;    ///< which side (1 the player's); bit 7: being destroyed
    std::uint8_t flag_36 = 0, mode = 0, light = 0, flash = 0, weapons = 0, kind = 0;
    /// For a ship (category 5): 1 when its velocity is its own and its engines change it by at
    /// most `accel` speed units a frame toward `want_speed` along its nose, so that a turn leaves
    /// the velocity where it was. 0: speed-set flight (`speed` chases `want_speed` along the nose).
    std::uint8_t thrust_flight = 0;
    std::int8_t launch_type = -1; ///< for a craft the player launched: which kind
    std::int32_t grace = 0;       ///< frames in which a craft just launched passes through its ship
    /// 1 once the player has been told that the craft strayed out of range (until it comes back).
    std::uint8_t leash_told = 0;
    /// Frames left of a recall (a craft that steers itself into its bay); 0 for everything else.
    std::int32_t recall = 0;
    /// 0: on the way to the place below the bay; 1: in the funnel under the bay, rising into it
    /// (the ship's hull does not bump it).
    std::int8_t recall_stage = 0;
    /// 1 once the player has had the view of this fighter, so that it is one they can leave (kept
    /// only where a left fighter keeps station, `craft_station`).
    std::uint8_t flown = 0;
    /// Frames still to go in which a craft pushed out of its bay has its drive off and its
    /// steering locked (it is held at speed 0 and its drift is left alone); 0 for everything else.
    std::int32_t eject = 0;
    /// A craft whose push is to be taken back once `eject` runs out: the frames left to do it in
    /// and the push still to take (a velocity in fine units, in the world's axes); 0 for the rest.
    std::int32_t release_left = 0;
    vec release_push;
    std::array<std::int32_t, 3> part_offset{}; ///< for a part: where it sits from its ship (units)
    bump_record last_bump;                     ///< what happened to it last
    /// How many times a body has been set down in this slot: put somewhere rather than moved there
    /// (a new body made in it, one sent to the origin, the player's ship held at the world's edge).
    /// The drawing reads it so as never to draw a body between two places it did not move between;
    /// it counts on even when a frame is not drawn. Nothing in the fight reads it, and the hash
    /// leaves it out.
    std::uint32_t set_downs = 0;
    /// For a part: its ship's `set_downs` when it last followed it (a ship set down sets its parts
    /// down with it). Nothing in the fight reads it, and the hash leaves it out.
    std::uint32_t ship_set_downs = 0;
    /// What has happened with the slot and its body, each only ever counted up, for the movements
    /// of the models in flight (screens/flight_moves.h): the bodies made in the slot, and of this
    /// one the shots it has fired, what it has launched and the blows it has taken. Nothing in the
    /// fight reads them, and the hash leaves them out.
    std::uint32_t made = 0, shots = 0, launches = 0, blows = 0;

    /// `category` and `owner` in one word, as the original keeps them.
    std::uint16_t state() const { return static_cast<std::uint16_t>(category | owner << 8); }
    void set_state(std::uint16_t s) {
        category = s & 0xFF;
        owner = static_cast<std::uint8_t>(s >> 8);
    }

    /// An angle of 32 bits as the 16-bit angle the rest of the game uses.
    static std::uint16_t angle16(angle a) {
        return static_cast<std::uint16_t>((a + 0x8000u) >> 16);
    }
    std::uint16_t heading16() const { return angle16(heading); }
    std::uint16_t pitch16() const { return angle16(pitch); }
    std::uint16_t roll16() const { return angle16(roll); }

    /// Sets the attitude (and the angles that go with it).
    void set_facing(const mat& m) {
        facing = m;
        angles_of(facing, heading, pitch, roll);
    }
    /// Sets the attitude from three angles (as `from_angles` takes them).
    void set_angles(angle h, angle p, angle r) {
        heading = h, pitch = p, roll = r;
        facing = from_angles(h, p, r);
    }
};

} // namespace starspeed::games::combat::wide
