#pragma once
// The tables the flight, the fights and the ship pages work from.

#include "core/bytes.h"
#include "formats/original/model.h"
#include "games/common/combat/fight_environment.h"
#include "games/common/combat/fight_object.h"
#include "games/common/combat/ship_systems.h"
#include "games/common/flight/flight_math.h"
#include "games/common/screens/screens.h"
#include "games/common/space3d/trig.h"

#include <cstdint>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace starspeed::games::supply {

/// The arithmetic of angles that the 3D models are drawn with.
struct angle_tables {
    std::shared_ptr<const space3d::trig> trig; ///< null if the tables are short
};

/// The boxes shots are tested against, as one block: where it begins in what it was cut from, which
/// its own references are counted by.
struct hit_box_block {
    core::byte_vector bytes;
    std::uint16_t base = 0;
    /// The boxes as lists, where a game gives them so (then `bytes` and `base` are not used).
    std::optional<combat::hit_boxes::lists> listed;
};

/// The numbers some species fight by, each as its rules read it, by the name of the maker that
/// builds the species from them (`combat::species_makers::add_from_files`).
struct species_fight_tables {
    std::map<std::string, core::byte_vector> data;
    /// Whether the numbers the first species fights by are there, so that a fight can be made at
    /// all.
    bool fights = false;
};

/// The ships the ship viewer shows, by species, and the eye's slant.
struct viewer_list {
    std::vector<std::vector<screens::ship_view_screen::shot>> species;
    std::uint16_t pitch = 0;
    bool loop = false; ///< after the last ship the first comes again, and only Escape leaves
    bool hand = false; ///< the left mouse button turns the ship by hand and the wheel zooms
    core::layout_space
        space{}; ///< the space the viewer's page is laid out in (the original's: 320 by 200)
};

/// Content a game does not have is empty.
struct ship_tables {
    std::optional<angle_tables> angles;
    std::shared_ptr<const flight::flight_math> flight_math;
    std::shared_ptr<const formats::model_catalog> shield_box;
    std::optional<hit_box_block> hit_boxes;
    std::shared_ptr<const combat::weapon_stats> weapons;
    species_fight_tables species;
    std::string ship_stats;                       ///< the book of the species' ships (JSON of
                                                  ///< `combat::stats_book::from_text`'s form)
    std::optional<combat::ship_systems> new_ship; ///< a new ship's fittings
    viewer_list viewer;
};

} // namespace starspeed::games::supply
