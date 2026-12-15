#pragma once
// A sky of stars at fixed directions and specks of dust near the ship, drawn through the camera the
// ships are drawn through: the stars turn with whatever is far off and show no movement as the ship
// goes forward, the dust has the parallax of things that are near.

#include "games/common/flight/attitude.h"

#include <array>
#include <cstdint>
#include <vector>

namespace starspeed::games::flight {

/// Stars at fixed directions on a sphere round the ship.
class sky {
public:
    /// What a sky is made of.
    struct options {
        int stars = 0;  ///< how many
        int seed = 1;   ///< the sky's own random seed (not the fight's)
        int bright = 4; ///< per cent drawn as a plus (and in the brightest colour)
        int band = 0;   ///< extra stars, per cent of `stars`, along a band across the sky
        int levels = 5; ///< how many brightnesses there are
    };
    /// One star in the view: where it is from the view's middle, and how bright it is.
    struct mark {
        int x = 0, y = 0;
        int level = 0;     ///< 0 (dim) to `levels - 1`
        bool plus = false; ///< drawn as a plus
        /// Where the star's line starts (from the view's middle), when the sky was told which
        /// way the ship goes (`streak`); `tail` says it is set.
        int tx = 0, ty = 0;
        bool tail = false;
        /// How far the star is past (`x`, `y`) finer than a unit, for a GPU to draw it there: in
        /// 256ths of a unit (`project_point_fine`'s place less theirs; 0 where it has none).
        std::int32_t fx = 0, fy = 0;
    };
    /// Which way the ship goes in the sky's own axes (any length, 16-bit numbers or less; none is
    /// no motion) and how much of the way from each star to the point it streams from the lines
    /// are drawn, in ten thousandths. With it a star's line starts where the star was before the
    /// ship's last move, whichever way the camera looks: the lines of the stars of a view that
    /// looks ahead start nearer its middle (as a line from the vanishing point does), those of a
    /// view that looks astern start farther from it, and those of a view across the way the ship
    /// goes are all along the same way. Looking straight ahead it is the line a star has from the
    /// middle of the view.
    struct streak {
        std::int32_t x = 0, y = 0, z = 0;
        int share = 0;
    };

    /// Puts the stars in their places: an even lattice over the sphere, each moved a little by
    /// chance, and the band's extra stars along a great circle.
    void scatter(const options& o);
    int size() const { return static_cast<int>(stars_.size()); }
    /// The stars that are in front of `camera` (the rotation the ships are drawn through), as they
    /// are seen through a picture plane `focal` away, relative to the view's middle. They are
    /// appended to `out`.
    /// With `going`, each mark also has its line's start (`mark::tail`). `square_pixels` as for
    /// `project_point`.
    void project(const matrix& camera, int focal, std::vector<mark>& out,
                 const streak* going = nullptr, bool square_pixels = false) const;

    /// Where a star is, a direction as three numbers of magnitude about `magnitude` (the game's
    /// axes: z up), and how bright it is.
    static constexpr int magnitude = 8192;
    struct star {
        std::int16_t x = 0, y = 0, z = 0;
        std::uint8_t level = 0;
        bool plus = false;
    };
    const std::vector<star>& stars() const { return stars_; }

private:
    std::vector<star> stars_;
};

/// Specks of dust in a cube round the eye, in the world's own axes.
class dust {
public:
    struct options {
        int count = 0;
        int seed = 1;
        int box = 512;  ///< half the cube's side (a power of two)
        int near = 32;  ///< a speck nearer than this is left out
        int trail = 0;  ///< per cent of the last move drawn as a line
        int levels = 5; ///< how many brightnesses there are
    };
    /// One speck in the view.
    struct speck {
        int x = 0, y = 0;   ///< from the view's middle
        int tx = 0, ty = 0; ///< where its trail starts (the same, with no trail)
        int level = 0;      ///< 0 (far) to `levels - 1` (near)
        /// How far the speck is past (`x`, `y`) finer than a unit, for a GPU to draw it there: in
        /// 256ths of a unit (`project_point_fine`'s place, from where the eye is finer than the
        /// units the specks move by, less theirs; 0 where it has none).
        std::int32_t fx = 0, fy = 0;
    };
    /// The longest trail, in pixels.
    static constexpr int longest_trail = 24;

    /// Scatters the specks through the cube.
    void scatter(const options& o);
    int size() const { return static_cast<int>(specks_.size()); }
    /// The eye has moved by (dx, dy, dz): the specks move the other way, and one that leaves the
    /// cube comes in at the other side. The trails are drawn from the move as `trail_of` over
    /// `trail_per` of it (a move that is a part of a frame's, made for the picture between frames,
    /// has the trail of the whole frame's).
    void advance(int dx, int dy, int dz, int trail_of = 1, int trail_per = 1);
    /// The specks in front of `camera` that are not too near, appended to `out`. `square_pixels`
    /// as for `project_point`. `eye_beyond` (256ths of a unit, each way) is how far the eye is past
    /// the place the specks were last moved about (`advance`: by whole units), for the specks'
    /// finer places (`speck::fx`, `fy`) alone. With `shift`, each speck is first seen that many
    /// whole units further along the world's axes (the cube wrapped as `advance` wraps it), and
    /// nothing is changed: a picture drawn between the ticks from an eye that is not yet where the
    /// specks were last moved to; `eye_beyond` is then from the place so shifted (the specks were
    /// last moved about the eye's place less `shift`), so the two never count the same move twice.
    void project(const matrix& camera, int focal, std::vector<speck>& out,
                 bool square_pixels = false, const std::array<std::int32_t, 3>& eye_beyond = {},
                 std::array<int, 3> shift = {}) const;

    struct point {
        std::int16_t x = 0, y = 0, z = 0;
        bool wrapped = false; ///< it came in at the other side in the last move
    };
    const std::vector<point>& specks() const { return specks_; }

private:
    std::vector<point> specks_;
    options options_;
    int move_[3] = {0, 0, 0}; ///< the last move of the eye
};

} // namespace starspeed::games::flight
