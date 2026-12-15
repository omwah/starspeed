#pragma once
// What the cockpit is drawn from: its pictures' names, and the tables of its stars, radar, lights,
// gauges and blinking colours.

#include "games/common/combat/combat.h"
#include "games/common/flight/palette_cycle.h"
#include "games/common/flight/radar.h"
#include "games/common/flight/starfield.h"
#include "games/common/screens/screens.h"

#include <array>
#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <vector>

namespace starspeed::games::supply {

/// Content a game does not have is empty: a name, a list, or a table without a value.
struct cockpit_content {
    std::string picture;         ///< the cockpit's picture file
    std::string bracket_picture; ///< the picture the target bracket is cut from
    std::optional<flight::starfield::tables> stars;
    std::optional<flight::radar::tables> radar;
    std::optional<flight::palette_blink::tables> blink;
    std::vector<screens::combat_screen::assets::light_rect> lights;
    std::vector<int> gauge_bars;           ///< the width of each of the gauges' bars
    std::vector<std::string> system_names; ///< the ship's systems as the cockpit names them
    std::vector<int> glow_shades;          ///< palette entries
    /// A far-off body drawn in the view of a system the ship has come to: the picture
    /// `pictures/<folder>/<the system's name in lower case>.png` as a disc of `radius` pixels, its
    /// middle `dx` across and `dy` down from the middle of the view. Without a `folder` there is
    /// none.
    struct scenery_look {
        std::string folder;
        int radius = 0, dx = 0, dy = 0;
        /// The pack's world directions for the body (a system takes one by its name), the
        /// distances of its apparent size and whether it fades: see `scenery_view` of the
        /// combat screen's assets. No directions: the fixed disc.
        std::vector<std::array<int, 3>> directions;
        struct placing {
            std::int64_t body_radius = 0, distance = 0, arrival = 0, departure = 0;
            bool fade = false;
        } view;
        /// The system's world, when it is not the whole of the body: the folder of its picture
        /// (empty: `folder`) and the way from the world to its sun on that picture (x right, y
        /// down; its radius in world units is `view.body_radius`).
        std::string world_folder;
        std::array<int, 2> light{-1, 0};
        /// The system's sun, drawn small and far off beside the world, under it: the folder of its
        /// pictures, its radius in world units (at the world's distance), how far from the world
        /// it stands in whole degrees (`offsets` has a system's own, by its name in lower case) and
        /// how long its model takes to turn once (not read by the discs).
        struct sun_look {
            bool present = false;
            std::string folder;
            std::int64_t body_radius = 0;
            int offset_degrees = 0;
            std::map<std::string, int> offsets;
            int turn_seconds = 0;
        } sun;
        /// The bodies as models (meshes of a set) in place of their discs, by a system's name in
        /// lower case. Absent: the discs, as they were. Each place has its world's mesh, an
        /// optional second mesh that does not turn, its sun's mesh, the way the world's +y points
        /// and the way to its light, both as a level ship that faces the world sees them (x right,
        /// y up, z towards the ship), how long a turn takes and how far it is turned at the start
        /// (65536 to a whole turn).
        struct models_look {
            struct place {
                std::string model, still, sun;
                std::array<int, 3> axis{0, 1, 0};
                std::array<int, 3> light{0, 0, 1};
                bool lit_from_eye = true;
                int turn_seconds = 0, turned = 0;
                /// What the place's world and sun weigh for the fight's gravity, mass units; -1:
                /// what `bodies` gives (the same for every system).
                std::int32_t world_mass = -1, sun_mass = -1;
                /// The colour of the world's and the sun's dots on the radar where they are bodies
                /// of the fight's space (0 to 255; -1: the radar's own).
                int world_radar_colour = -1, sun_radar_colour = -1;
            };
            bool present = false;
            std::string set;
            std::map<std::string, place> places;
        } models;
        /// A second body in a system, smaller than its world and nearer the ship (Harbour's ark),
        /// by the system's name in lower case; needs `models` (its mesh is in the set) and
        /// `distances`. Each place has its picture's name (for a disc; the fight's space does not
        /// use it), its mesh, its radius in world units, where its middle lies from the world's
        /// (`at`: to the right and above a level ship that faces the world from where it arrives,
        /// and towards the ship, under 0 where it lies beyond the world's place, in the units the
        /// disc's distances are in) and the mesh's axis,
        /// light, turn time and start as `models_look::place` has them.
        struct second_look {
            struct place {
                std::string picture, model;
                std::int64_t body_radius = 0;
                std::array<int, 3> at{};
                std::array<int, 3> axis{0, 1, 0};
                std::array<int, 3> light{0, 0, 1};
                bool lit_from_eye = true;
                int turn_seconds = 0, turned = 0;
                /// What it weighs for the fight's gravity (mass units; 0: it pulls nothing).
                std::int32_t body_mass = 0;
                /// The colour of its blip on the radar (0 to 255; -1: a ship's).
                int radar_colour = -1;
                /// Its hit boxes in the model's own frame (whole fight units; a box may be
                /// turned): ships are kept out of them and not out of the sphere. Empty: the
                /// sphere.
                std::vector<combat::hit_box> hull;
                /// Each number of `hull` is this many fight units (1 to 64; a body larger than
                /// 16-bit boxes reach, a station, holds its boxes in units of 16).
                int hull_unit = 1;
                /// Where the ship can dock on it (the model's frame), as `dock_spec` has it.
                struct dock_look {
                    std::array<int, 3> at{};
                    std::array<int, 3> turn{};
                    int tolerance = 20, approach = 80, speed = 2, lined = 2048, hold = 15;
                    /// What the console says on docking here (empty: the pack's `docked` word).
                    std::string docked;
                };
                std::optional<dock_look> dock;
            };
            bool present = false;
            std::string folder;
            std::map<std::string, place> places;
        } second;
        /// The bodies as bodies of the fight's own space (`rules/fight_world.json` must allow
        /// them with `scenery_bodies`), needs `models`: the world stands `world_distance` units
        /// from where the ship comes in, in its direction, of the world's `body_radius`; the sun
        /// stands `sun_distance` units away in its direction, of the sun's `body_radius` in the
        /// ratio of the two distances (so that it looks as large as it does at the world's).
        struct bodies_look {
            bool present = false;
            int world_distance = 0, sun_distance = 0;
            /// What the world and the sun weigh for the fight's gravity (`gravity_constant` of
            /// `rules/fight_world.json`), mass units, 0 to 2^31 - 1; 0: it pulls nothing.
            std::int32_t world_mass = 0, sun_mass = 0;
        } bodies;
        /// The world and the sun of a system at their true size, as bodies of the fight's sky
        /// (`rules/fight_world.json` must allow them with `sky_bodies`; needs `bodies`): by the
        /// system's name in lower case, the world's and the sun's `radius` in whole units (1 to
        /// 2^40), each standing as far off as makes it look as large as `bodies` makes it look (the
        /// world's `radius` times `world_distance` over the distances' `body_radius`; the sun's the
        /// same over its apparent radius at `sun_distance`), and not solid; with them a system's
        /// world and sun are not scenery bodies of the fight's space. `mass` (0 to 2^48) times 2^
        /// `mass_shift` (0 to 24) is what each weighs for the fight's gravity (0 or left out: it
        /// pulls nothing), `radar_colour` (0 to 255) the colour of its dot on the radar (-1: that
        /// most of its picture has).
        struct sky_look {
            struct body {
                std::int64_t radius = 0;
                std::uint64_t mass = 0;
                int mass_shift = 0, radar_colour = -1;
            };
            struct place {
                bool has_world = false, has_sun = false;
                body world, sun;
            };
            bool present = false;
            std::map<std::string, place> places;
        } sky;
    } scenery;
};

} // namespace starspeed::games::supply
