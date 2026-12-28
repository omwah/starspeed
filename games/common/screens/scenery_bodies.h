#pragma once

// What a game gives a fight of the bodies of a system (see `combat_screen::assets`): read by the
// screen of the world that places them (the wide one).
#include "games/common/combat/hit_boxes.h"

#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace starspeed::games::screens {

/// The bodies of a system as bodies of the fight's space, in the order they are placed (the world,
/// its still mesh, the sun): each by its mesh in the set `set`, its size in whole units, its place
/// in fine units from where the ship starts, its attitude (Q30, rows the world's axes, columns
/// right, nose, up), how long a turn takes (0: none), whether ships are kept out of it, and the
/// way its light comes from (world axes, used unless `eye_lit`). `list_radius` is the mesh's
/// radius in model units. The fight must allow them (`scenery_bodies`) or they are not placed.
struct wide_scenery_bodies {
    struct item {
        int mesh = 0, list_radius = 100;
        /// The model as the star system names it, whichever stands in for it now (empty: the
        /// mesh's own name): what is said of its lamps goes by it.
        std::string model;
        std::int32_t radius = 0;
        std::array<std::int32_t, 3> at{};
        std::array<std::int32_t, 9> facing{};
        int turn_seconds = 0;
        std::int32_t mass = 0; ///< what it weighs for gravity (mass units; 0: nothing)
        /// Its mark on the radar where the radar marks bodies: 0 none, 1 a dot, 2 the blip of a
        /// ship; in `radar_colour` (a colour of the palette; -1: the radar's own).
        int radar = 0, radar_colour = -1;
        bool solid = true, eye_lit = true;
        std::array<double, 3> light{0, 0, 1};
        /// Its hit boxes in the model's frame (empty: a sphere of its radius), and the places on
        /// it where the ship can dock (the terms are `dock_spec`'s).
        std::vector<combat::hit_box> hull;
        int hull_unit = 1; ///< each number of `hull` is this many units
        struct port_item {
            std::string id = "dock"; ///< unique on the body
            std::array<int, 3> at{}, turn{};
            int tolerance = 20, approach = 80, speed = 2, lined = 2048, hold = 15;
            int guide = 0; ///< where the readout begins (0: `approach`)
            /// How it holds and lets go: see `dock_spec`. `out` all zero: from the body's middle.
            bool clamp = false;
            int settle_frames = 15, release_speed = 13, release_frames = 30;
            std::array<int, 3> out{};
            std::string docked; ///< what the console says on docking here (empty: the usual)
            /// The cinematic view that shows the approach (empty: the first with `dock_approach`).
            std::string camera;
            /// The room the board action opens while the port holds the ship, and its entry
            /// (`port_rule::board_room`).
            std::string board_room, board_entry;
        };
        std::vector<port_item> ports;
        int bump_speed = 0, bump_percent = 100; ///< the hull's blow on a body with ports
        /// What the scripts call it: `sys.world`, `sys.world_still`, `sys.second` or `sys.sun`
        /// (told as its docking place is used, and the name a 3D scene gives it).
        std::string id;
        /// Where it is on the map of the system, and its radius there: whole units from the
        /// middle of the space, as a pack's layout places it (body_layout.h).
        std::array<int, 3> map_at{};
        std::int64_t map_radius = 0;
    };
    std::string set;
    std::vector<item> items;
};

/// The world and the sun of the system at their true size and distance, as bodies of the fight's
/// sky (`sky_bodies` of the fight's numbers must allow them, else they are not placed and the
/// bodies are as without): each by its mesh in the set `wide_scenery_bodies::set`, its size and
/// place in whole units (the place from where the ship starts), its attitude (as
/// `wide_scenery_bodies` has it), how long a turn takes (0: none), the way its light comes from
/// (unless `eye_lit`), what it weighs for gravity (`mass` times 2^`mass_shift`) and the colour of
/// its dot on the radar (a colour of the palette; -1: the radar's own). They are drawn by their
/// direction and angular size from the eye, in the ships' own pass, behind everything.
struct wide_sky_bodies {
    struct item {
        int mesh = 0, list_radius = 100;
        std::int64_t radius = 0;
        std::array<std::int64_t, 3> at{};
        std::array<std::int32_t, 9> facing{};
        int turn_seconds = 0;
        std::uint64_t mass = 0;
        int mass_shift = 0, radar_colour = -1;
        bool radar = true; ///< marked on the radar where it marks bodies
        bool eye_lit = true;
        std::array<double, 3> light{0, 0, 1};
        /// What the scripts call it: `sys.world`, `sys.world_still` or `sys.sun`.
        std::string id;
        /// As `wide_scenery_bodies::item` has them: a sky body stands farther off than the map
        /// shows it, in the same direction and looking as large.
        std::array<int, 3> map_at{};
        std::int64_t map_radius = 0;
    };
    std::vector<item> items;
};

/// The direction the world of the system named `name` (in small letters) lies in, out of the
/// scenery's `directions` (none: it gives none): a sum of the name's letters picks it, which does
/// not change from run to run or machine to machine.
inline std::optional<std::array<int, 3>>
system_direction(const std::vector<std::array<int, 3>>& directions, const std::string& name) {
    if (directions.empty())
        return std::nullopt;
    std::uint32_t sum = 2166136261u;
    for (const unsigned char ch : name)
        sum = (sum ^ ch) * 16777619u;
    return directions[sum % directions.size()];
}

/// A star system's bodies, as a flight there has them (both empty: the system shows none): see
/// system_look.h.
struct system_look {
    wide_scenery_bodies bodies;
    wide_sky_bodies sky;
};

} // namespace starspeed::games::screens
