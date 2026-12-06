#pragma once

#include "core/bytes.h"
#include "core/rng.h"
#include "games/common/flight/attitude.h"
#include "games/common/flight/flight_math.h"
#include "games/common/space3d/trig.h"

#include <array>
#include <cstdint>
#include <functional>
#include <optional>
#include <span>
#include <vector>

namespace starspeed::games::combat {

/// What the combat rules need to know about anything in space: ships, shots, wreckage and the parts
/// that ride on a ship. Positions are in the game's space units, x east, y ahead at heading zero
/// and z up; angles are 16-bit fractions of a turn.
struct object {
    std::uint16_t model = 0; ///< object number in the low byte, which model file in the high byte
    std::int16_t x = 0, y = 0, z = 0;
    std::int16_t previous_x = 0, previous_y = 0, previous_z = 0;
    std::uint16_t step = 0; ///< how far it moved in its last frame
    std::uint16_t heading = 0, pitch = 0, roll = 0;
    std::int16_t speed = 0;
    std::int16_t want_yaw = 0, want_pitch = 0; ///< turn still to do (the AI asks, steering spends)
    std::uint16_t turn_rate = 0;               ///< most it may turn in one frame
    std::int16_t top_speed = 0;
    std::int16_t timer = 0;    ///< frames left to live (shots, explosions)
    std::int16_t cooldown = 0; ///< frames until it may fire again
    std::int16_t radius = 0;   ///< for collisions
    std::int16_t damage_taken = 0;
    std::int16_t damage_dealt = 0; ///< what a shot does when it hits
    std::int16_t hull = 0;
    std::int16_t target = -1; ///< index of what it is after
    std::uint8_t category =
        0; ///< 0 free; 1 the player's own craft; 2 shots; 5 ships; 7 parts that ride along
    std::uint8_t owner = 0; ///< which side it is on (1 the player's); bit 7: being destroyed
    std::uint8_t flag_36 = 0, mode = 0, light = 0, flash = 0, weapons = 0, kind = 0;
    std::int8_t launch_type = -1; ///< for a craft the player launched: which kind (-1: not one)
    std::int16_t grace = 0; ///< frames in which a craft just launched passes through its own ship
    std::array<std::int16_t, 3>
        part_offset{}; ///< for a part: where it sits relative to its ship (x, y, z)
    /// `category` and `owner` as the original keeps them in one word.
    std::uint16_t state() const { return static_cast<std::uint16_t>(category | owner << 8); }
    void set_state(std::uint16_t s) {
        category = s & 0xFF;
        owner = static_cast<std::uint8_t>(s >> 8);
    }
};

/// One solid box of a model's collision shape (in the model's own frame).
struct hit_box {
    std::int16_t x = 0, y = 0, z = 0, dx = 0, dy = 0, dz = 0;
    /// What the box weighs against the others of its model, for the wide world's centre of mass
    /// and inertia when the pack asks for part masses (`part_mass`); the original games' boxes
    /// give none. 0: not given (a box weighs its volume).
    std::uint16_t mass = 0;
    /// How the box is turned in the model's frame, about its own middle, as the flat world's three
    /// angles in 16-bit units (65536 to the turn; yaw about the model's up, then pitch, then roll
    /// about the box's own line of flight). Only the wide world reads them (the flat world's
    /// boxes stay axis-aligned); 0, 0, 0 is a box square to the model, as before. `x y z` and
    /// `dx dy dz` are the box before the turn.
    std::int16_t yaw = 0, pitch = 0, roll = 0;
};

/// The collision shapes the game ships in its program file: for each model file, per object number,
/// a short list of boxes. A block of the program's tables; `base` is
/// what the pointers inside it count its first byte as.
class hit_boxes {
public:
    /// `pointers` is where the program keeps the table of the files' box lists (the player's, then one for each enemy species).
    hit_boxes(core::byte_view data, std::uint16_t base, std::uint16_t pointers);
    /// The boxes as lists instead of a block of the program's tables: `player[object]` is a
    /// model's boxes in the player's file, and `species[s][object]` those of enemy species `s`.
    /// An object or a species the lists do not reach has no boxes.
    struct lists {
        std::vector<std::vector<hit_box>> player;
        std::vector<std::vector<std::vector<hit_box>>> species;
    };
    explicit hit_boxes(lists given);
    /// The boxes for `model` (object in the low 7 bits, file in the high byte). File 0 is the
    /// player's own; file 1 belongs to the enemy species `species`.
    std::vector<hit_box> boxes_for(std::uint16_t model, int species) const;

private:
    std::int16_t word(std::uint16_t address) const;
    std::vector<std::uint8_t> data_;
    std::uint16_t base_ = 0, pointers_ = 0;
    std::optional<lists> listed_; ///< the boxes if they were given as lists
};

/// How a ship sees its target.
struct aim {
    std::int16_t dx = 0, dy = 0, dz = 0;
    std::int16_t yaw_error = 0, pitch_error = 0; ///< how far to turn to point at it
    std::int16_t gap = 0;                        ///< distance between the surfaces
};
aim aim_at(const object& self, const object& target);

/// Can `self` (a turret, looking along its heading and pitch) reach `target`? The target must be
/// within `range` plus both radii, and the angle between the turret's line of sight and the target
/// must have a cosine above `cone` (a Q15 number: 0 is a quarter turn each way). The distances are
/// the game's estimates.
bool in_line_of_fire(const flight::flight_math& math, const object& self, const object& target,
                     std::int16_t range, std::int16_t cone);

/// One frame of turning toward `want_yaw` and `want_pitch`: at most `turn_rate` (spread over
/// `frame_ticks`) each.
void steer(object& o, std::int16_t frame_ticks);

/// Do the two objects' paths this frame come near each other (a box test of where each went, grown
/// by the radii)?
bool paths_cross(const object& a, const object& b);
/// Is `a` (a point with the radius and travelled distance of its own) inside any of `b`'s boxes?
bool touches(const flight::flight_math& math, const space3d::trig& trig, const object& a,
             const object& b, std::span<const hit_box> boxes, bool later_rounding = false);

/// A forward offset from a craft turned by `m` (`x` to its right, `y` ahead, `z` up).
struct offset {
    std::int16_t x = 0, y = 0, z = 0;
};
offset rotate_offset(const flight::matrix& m, std::int16_t x, std::int16_t y, std::int16_t z);

} // namespace starspeed::games::combat
