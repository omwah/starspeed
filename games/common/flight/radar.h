#pragma once

#include "games/common/flight/attitude.h"
#include "games/common/flight/flight_math.h"

#include <algorithm>
#include <array>
#include <cstdint>

namespace starspeed::games::flight {

/// Where the radar puts its marks: a field of the radar's size (100 x 75 in the original games).
class radar_canvas {
public:
    virtual ~radar_canvas() = default;
    virtual void plot(int x, int y, int colour) = 0;
    virtual void line(int x0, int y0, int x1, int y1, int colour) = 0;
};

/// The radar under the view: rings round the ship, and for each thing near, a mark on the field
/// with a line to the spot below it (the field is the plane the ship is in, seen from above at a
/// slant). It has three ranges (levels 6, 7 and 8), each twice as far as the one below.
class radar {
public:
    static constexpr int width = 100, height = 75;
    static constexpr int lowest_level = 6, highest_level = 8, default_level = 7;
    /// What the game keeps in its data: how far the radar sees at each level, and the size of the
    /// box round the chosen mark by kind of thing.
    struct tables {
        std::array<std::int16_t, 3> range{3800, 6400, 16384}; ///< levels 6..8
        std::array<std::int16_t, 7> box_width{0, 0, 0, 0, 1, 1, 1};
        std::array<std::int16_t, 7> box_height{0, 0, 0, 0, 0, 1, 1};
        /// 1: the bodies of a system (its worlds, suns and second bodies, in the scenery) are
        /// marked too, as dots, a body past the range at the rim of the field in its direction (see
        /// `contact::dot`, `contact_wide::clamp`). 0 (the default, and the original games'): they
        /// are not.
        int mark_bodies = 0;
        /// What it is drawn in: its rings, the line under a mark nearer than the middle of the
        /// field and under one farther, a friend's mark, a missile's, and any other ship's (and the
        /// box round the chosen one).
        struct colour_set {
            int rings = 2, near_mark = 2, far_mark = 10, friendly = 9, missile = 13, ship = 15;
        } colours;
    };

    /// One thing the radar might show: where it is from the ship (the game's axes), what kind it is
    /// (the low byte of its state) and whether it is the chosen target.
    struct contact {
        std::int16_t dx = 0, dy = 0, dz = 0;
        int category = 0;
        bool chosen = false;
        /// A colour of the cockpit's palette for its mark (-1: the kind's own).
        int colour = -1;
        /// A dot of two by two points in `colour`, with no line to the field below it (a world or a
        /// sun); `category` is then not used.
        bool dot = false;
        /// A colour for the box round the chosen mark (-1: the radar's brightest).
        int box_colour = -1;
    };

    /// A thing as a wide world places it: offsets of any 32-bit size, in whole units.
    struct contact_wide {
        std::int64_t dx = 0, dy = 0, dz = 0;
        int category = 0;
        bool chosen = false;
        int colour = -1;  ///< as `contact::colour`
        bool dot = false; ///< as `contact::dot`
        /// A thing past the range is drawn at the rim of the field, in its direction, and not
        /// left out (a sun, which is too far off for any range).
        bool clamp = false;
        int box_colour = -1; ///< as `contact::box_colour`
    };

    radar() = default;
    explicit radar(tables t) : tables_(t) {}
    /// The field the marks go on: its middle is the ship's place.
    void set_field(int field_width, int field_height) {
        field_w_ = field_width, field_h_ = field_height;
    }
    int field_width() const { return field_w_; }
    int field_height() const { return field_h_; }
    int level() const { return level_; }
    /// Whether the radar marks the bodies of a system (`tables::mark_bodies`).
    bool marks_bodies() const { return tables_.mark_bodies != 0; }
    /// How far the radar sees as a percent of its tables' ranges (100: as they are; more where the
    /// ship's fittings lengthen it). The field shows the longer range in the same size: a mark is
    /// that much nearer the middle, and a thing is out of sight past the longer range.
    void set_reach(int percent) { reach_percent_ = percent < 1 ? 1 : percent; }
    int reach() const { return reach_percent_; }
    /// The pace of the fight in percent (100: none): the radar sees that much farther again, and
    /// shows it in the same field, as the things of such a fight are that much farther off.
    void set_pace(int percent) { pace_percent_ = percent < 1 ? 1 : percent; }
    /// How far the radar sees at its level now, along any axis.
    int range() const;
    void zoom_out() { level_ = level_ < highest_level ? level_ + 1 : highest_level; }
    void zoom_in() { level_ = level_ > lowest_level ? level_ - 1 : lowest_level; }

    /// The rings and the mark for the ship itself.
    void draw_rings(radar_canvas& out) const;
    /// One thing, seen through `camera` (the matrix the view uses).
    void draw_contact(radar_canvas& out, const flight_math& math, const matrix& camera,
                      const contact& c) const;

    /// Whether a thing with wide offsets is within the radar's range (as `draw_contact_wide` does
    /// not leave it out); a thing to be clamped is drawn whether it is or not.
    bool sees(const contact_wide& c) const;
    /// Whether `sees` at the radar's longest range (level 8), whatever level it is set to: the
    /// range of "near" that does not depend on how the player has zoomed.
    bool sees_at_longest(const contact_wide& c) const;
    /// One thing with wide offsets: one beyond the radar's range on any axis is out of sight (it is
    /// not drawn); the others are narrowed and drawn as `draw_contact` does.
    void draw_contact_wide(radar_canvas& out, const flight_math& math, const matrix& camera,
                           const contact_wide& c) const;

private:
    void ellipse(radar_canvas& out, int a, int b, int cx, int cy) const;
    /// The mark of a thing that is in range.
    void place(radar_canvas& out, const flight_math& math, const matrix& camera,
               const contact& c) const;
    tables tables_;
    int field_w_ = width, field_h_ = height;
    int level_ = default_level;
    int reach_percent_ = 100;
    int pace_percent_ = 100;
    /// The fittings' reach and the pace together, in percent.
    std::int64_t seen_percent() const {
        return std::max<std::int64_t>(1, std::int64_t{reach_percent_} * pace_percent_ / 100);
    }
};

} // namespace starspeed::games::flight
