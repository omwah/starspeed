#pragma once
// The collision boxes of the models: what both worlds' fights, the views and the readers of a
// game's tables share. (The flat world's record of a thing in its fight is the original games'
// side's own.)
#include "core/bytes.h"

#include <cstdint>
#include <optional>
#include <vector>

namespace starspeed::games::combat {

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
    /// `pointers` is where the program keeps the table of the files' box lists (the player's, then
    /// one for each enemy species).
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

} // namespace starspeed::games::combat
