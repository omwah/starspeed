#pragma once
// How a game's star map in three dimensions looks (`content/star_map.json`): its systems' dots,
// their colours, the lines between them, the grid under them, their names and how it turns.

#include "content/content.h"

#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace starspeed::games::supply {

struct star_map_look {
    enum class shape { dot, ball, ring, square, star, picture };
    enum class frame { square, round };

    /// How a system's dot looks. What is not given is that of `dots`, or automatic.
    struct dot_look {
        std::optional<shape> form;
        std::optional<double> size; ///< across, in the chart's units, at the place looked at
        std::string picture;        ///< pictures/<picture>.png
        std::optional<frame> framed;
        std::optional<content::rgb> frame_colour;
    };
    struct dots_look : dot_look {
        /// Whether a system's automatic colour is its holder's before its sun's.
        bool holder_first = false;
        /// How strongly near and far are told apart by size and brightness (1: as they are).
        double depth = 1;
    } dots;
    struct system_look : dot_look {
        std::optional<content::rgb> colour;
    };
    /// By what the game's files call the system, in small letters.
    std::map<std::string, system_look, std::less<>> systems;

    /// Which lines there are between systems: none, those of the list, or one between every two
    /// that are one leg of a journey apart (those of the list drawn as the list says).
    enum class which_lines { none, listed, near };
    struct line {
        std::string from, to; ///< as `systems` has them
        std::optional<content::rgb> colour;
        std::optional<double> width;
        std::optional<bool> dashed;
    };
    struct lines_look {
        content::rgb colour{70, 90, 120};
        std::optional<double> width; ///< in the chart's units
        bool dashed = false;
        which_lines which = which_lines::none;
        std::vector<line> list;
    } lines;

    struct course_look {
        std::optional<content::rgb> colour;
        std::optional<double> width;
    } course;

    struct grid_look {
        bool show = false;
        content::rgb colour{40, 50, 60};
        bool uprights = true; ///< a thin line from each system down to the grid
        /// Squares; rings with spokes; or one ring with marks (star_map::grid says how).
        enum class shape { squares, disc, ring } form = shape::squares;
        bool middle = false; ///< through the systems' middle, not under the lowest
    } grid;

    /// Small lights far behind the cluster that turn with it: about `count` are in sight.
    struct dust_look {
        int count = 0;
        content::rgb colour{120, 130, 160};
    } dust;

    struct names_look {
        std::optional<content::rgb> colour, chosen_colour;
    } names;

    struct turn_look {
        double seconds = 40, yaw = 25, tilt = 30;
        double height_drawn = 100; ///< per cent of the systems' heights
        /// The room left free at the view's edges, in the chart's units: with it the map is as
        /// large as it can be (none: it keeps well away from the edges).
        struct margins {
            double sides = 0, above = 0, below = 0;
        };
        std::optional<margins> room;
    } turn;

    /// The shape a system is drawn in, `own` being what the file says of it (null: nothing).
    shape shape_of(const system_look* own) const {
        return own && own->form               ? *own->form
               : own && !own->picture.empty() ? shape::picture
               : dots.form                    ? *dots.form
               : !dots.picture.empty()        ? shape::picture
                                              : shape::ball;
    }
    /// What the file says of the system the game's files call `key` (null: nothing).
    const system_look* of(std::string_view key) const {
        const auto found = systems.find(key);
        return found == systems.end() ? nullptr : &found->second;
    }
};

} // namespace starspeed::games::supply
