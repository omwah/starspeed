#pragma once
// The star map of a pack, seen in three dimensions: where each system falls in the picture, which
// one is under a point, the drawing, and how the view turns and is moved. It knows nothing of the
// game's session nor of the studio's window: it is given the systems as places, names and colours,
// and a camera, so that whoever shows a cluster shows the same picture. (The original games' chart
// has sums of its own, chart_view.h.)

#include "content/content.h"
#include "core/layout.h"
#include "games/common/space3d/orbit_camera.h"
#include "render/renderer.h"

#include <cstddef>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace starspeed::games::screens::star_map {

using orbit_view::vec3;

/// A place of the cluster as the map has it: x across and, from straight above, y down the page (as
/// a pack's flat chart shows a cluster), the third number the height.
constexpr vec3 place_of(double x, double y, double z) {
    return {x, -y, z};
}

/// The part of the page the map is drawn in, in the page's units.
struct window {
    int x = 0, y = 0, width = 640, height = 360;
    double centre_x = 320, centre_y = 180; ///< the middle of the view, from the window's top left
    double squash = 1; ///< units down to a unit across (a page of tall units: 5/6)

    /// The size what is drawn is made for, for a window 640 units across.
    double scale() const { return width / 640.0; }
};
/// How many units down are as long as one across, for a page of such units.
constexpr double squash_of(core::layout_space::pixel_shape shape) {
    return shape == core::layout_space::pixel_shape::tall ? 5.0 / 6 : 1;
}

/// Where the map is looked at from: turned `turn` degrees about the upright, `tilt` degrees above
/// the level (90: from straight above), `distance` from the place looked at.
struct camera {
    vec3 target;
    double turn = 25, tilt = 30, distance = 400;
    /// How strongly near and far are told apart: 1 as they are, 2 a near dot as much larger again
    /// (and a far one as much smaller and fainter).
    double depth = 1;
};

/// Where a place falls in the picture, from the window's top left.
struct seen {
    double x = 0, y = 0;
    double depth = 0; ///< how far ahead of the eye it is
    double size = 1;  ///< how large what is there is drawn (1: as at the place looked at)
};

/// The sums of one picture: a window, and the camera it is seen from.
class view {
public:
    view(const window& in, const camera& from);
    /// Where a place falls in the picture (none: behind the eye, or as good as at it).
    std::optional<seen> at(const vec3& place) const;
    /// The ends of a line between two places, cut where it goes behind the eye (none: all of it
    /// is).
    std::optional<std::pair<seen, seen>> line(const vec3& a, const vec3& b) const;
    /// The place at the height `z` that lies under a point of the window (none: the view is nearly
    /// level there, or the point is over the edge of that plane).
    std::optional<vec3> on_level(double x, double y, double z) const {
        return lens_.on_level(x - window_.centre_x + window_.width / 2.0,
                              y - window_.centre_y + window_.height / 2.0, z);
    }
    const window& in() const { return window_; }
    const camera& from() const { return camera_; }

private:
    window window_;
    camera camera_;
    orbit_view::lens lens_;
    double nearest_;
};

/// The middle of the box that holds the places, and how far the farthest is from it (at least 25,
/// so that a cluster of one system is not looked at from beside it).
struct extent {
    vec3 middle;
    double reach = 25;
};
extent extent_of(std::span<const vec3> places);

/// The least distance from which every place is inside the window with room about it, however the
/// map is turned (`all_round`) or as `from` is turned. A middle so near an edge that this would be
/// more than `most_farther` times what the same map with its middle in the window's needs gets that
/// much: the cluster goes over the edge there, and is not a heap of dots in the corner.
inline constexpr double most_farther = 4;
double distance_to_fit(const window& in, camera from, std::span<const vec3> places, bool all_round);

/// Room left free at the window's edges, in its units, for what is drawn about the systems.
struct margins {
    double sides = 0, above = 0, below = 0;
};
/// The least part of the window, across and down, that the room left free leaves for the map.
inline constexpr double least_part = .25;
/// Whether that much is left, with the window's middle in it.
bool leaves_a_map(const window& in, const margins& free);
/// The place to look at, and the distance from it, that show the places as large as they can be
/// with `free` left at the edges: however the map is turned (`all_round`), else as `from` is. The
/// search begins at the place `from` looks at; `upright_only` moves it up and down alone, so that
/// the map goes on turning about the same upright.
camera largest_fit(const window& in, camera from, std::span<const vec3> places, const margins& free,
                   bool all_round, bool upright_only);

/// A system as the map shows it.
struct system {
    vec3 at;
    std::string_view name;
    render::ink colour = 15;              ///< its dot's
    double radius = 4;                    ///< its dot's, at the place looked at
    render::color_index name_colour = 15; ///< its name's
    /// The RGBA picture drawn for its dot, twice the radius wide (none: a dot in `colour`).
    std::shared_ptr<const content::image> picture = nullptr;
    double strength = 1; ///< how strongly it is drawn (less than 1: dimmed)
    /// The least strength it is drawn with through what lies over the map (`draw_over`).
    double least_through = 0;
    std::string note{}; ///< words under its name (a warning)
    render::color_index note_colour = 15;
};
/// A line between two places, `width` units wide.
struct link {
    vec3 from, to;
    render::ink colour = 15;
    double width = 1;
    bool dashed = false;
    bool course = false; ///< the ship's way: `draw_over` draws it too
};
/// A level grid: under the systems, at the height of the lowest, or through their middle.
struct grid {
    /// Squares of a round number of units; or, about the upright the map turns about, rings with
    /// spokes, or one ring with marks. (The last two are fainter at the back.)
    enum class shape { squares, disc, ring };
    render::ink colour = 15;
    bool uprights = true; ///< a thin line from each system down to it
    shape form = shape::squares;
    bool middle = false; ///< at the height of the map's middle, not under the lowest system
};
/// Small lights far behind the cluster, as distant stars: they turn with it, and none is ever
/// nearer than a system.
struct dust {
    /// One of them: the way to it from the place looked at, and how bright it is (0 to 1).
    struct light {
        vec3 way;
        double bright = 1;
    };
    render::ink colour = 15;
    std::vector<light> all; ///< every way round, so most are out of sight at any time
};
/// Enough of them, always the same, for about `count` to be in sight however the map is turned.
std::vector<dust::light> dust_behind(int count);
/// A box round a place, at least `half` units each way from it.
struct box {
    vec3 at;
    render::color_index colour = 15;
    double half = 6;
    bool cross = false; ///< a cross twice as wide in place of the box
};
/// All that is drawn of a cluster.
struct picture {
    std::vector<system> systems;
    std::optional<grid> level;
    std::optional<dust> lights;
    vec3 middle; ///< what the map turns about
    std::vector<link> links;
    std::vector<box> boxes;
    std::optional<std::size_t> chosen; ///< its name is shown whatever other name it lies over
    /// Where a name goes: centred `name_x` across from its system, its top `name_y` down.
    int name_x = 0, name_y = -20;
    bool names = true;
    double reach = 1; ///< how far the systems go from their middle: what is farther is fainter
};

/// A light as it is seen.
struct light_seen {
    seen at;
    double bright = 1;
};
/// The lights in sight: in the window, farther than every system, and not behind a system's dot.
std::vector<light_seen> lights_in_sight(const view& v, const picture& p);

/// Whether the point (x, y), from the window's top left, is in the window.
bool inside(const window& in, double x, double y);

/// The system under the point (x, y) of the window (none under a point outside it, and none that
/// falls outside it itself: what is not seen is not pointed at): of those whose dots the point is
/// on, the nearest to the eye; else the one that falls nearest the point, within `reach` units.
std::optional<std::size_t> under(const view& v, std::span<const system> systems, double x, double y,
                                 double reach);

/// Draws the grid, the lines and the systems (the far ones first, smaller and fainter).
void draw_cluster(render::renderer& r, const view& v, const picture& p);
/// Draws again what is to be seen through something that was drawn over the window from `top` units
/// down: the ship's way as it is, and the systems `dots` as strongly as they are, but none more
/// faintly than its `least_through`.
void draw_over(render::renderer& r, const view& v, const picture& p, int top, double dots);
/// Which of the places by its system each name had in the last picture (-1: none).
struct name_places {
    std::vector<int> number;
};
/// Draws the signs over them: the boxes, the names and the notes under the names. No name is drawn
/// over another: one that would be goes to another place by its system, and is left out only where
/// there is none. The chosen system's comes first, then those with a note, then the nearest's. With
/// `kept`, which is the caller's from one picture to the next, a name stays where it was while it
/// can.
void draw_signs(render::renderer& r, const content::font& font, const view& v, const picture& p,
                name_places* kept = nullptr);
/// Draws both.
void draw(render::renderer& r, const content::font& font, const view& v, const picture& p);

/// How the map moves: slowly round by itself, and as the player pushes it.
class motion {
public:
    static constexpr double least_tilt = 4, most_tilt = 90;

    /// How it begins, and how long a full turn by itself takes.
    struct start {
        double seconds_round = 40, turn = 25, tilt = 30, depth = 1;
        /// As large as the window lets it be with this much free at the edges (none: from the
        /// distance that shows it whole about the middle of its box).
        std::optional<margins> fill{};
    };

    motion(const window& in, std::vector<vec3> places, bool turning)
        : motion(in, std::move(places), turning, start{}) {}
    motion(const window& in, std::vector<vec3> places, bool turning, const start& from);
    const camera& eye() const { return eye_; }
    /// Puts the eye there at once.
    void look_from(const camera& eye) {
        leave_above();
        nearer_ = 1, aside_ = {};
        const double depth = eye_.depth; // (how near and far are told apart is the map's own)
        eye_ = eye, eye_.depth = depth;
    }
    view seen_now() const { return {window_, eye_}; }
    double reach() const { return extent_.reach; }
    /// The middle of the map as it opened, on the upright it turns about: the same at every tilt.
    const vec3& middle() const { return middle_; }

    /// One tick of the game goes by.
    void tick();
    /// The near side of the map is pushed to the right and down by degrees (a turn by itself waits
    /// a moment after it).
    void push(double right, double down);
    /// The map is pushed by units of the window: `slide` moves it along, `drag` turns and tips it
    /// as a pointer that holds its near side does.
    void slide(double right, double down);
    void drag(double right, double down);
    /// The eye goes nearer (`by` below 1) or farther.
    void zoom(double by);
    /// To the view from straight above, or from there back to where the map was looked at from.
    void go_above();
    bool above() const { return before_.has_value(); }
    /// The turn by itself waits (a pointer holds the map).
    void wait();

    /// Whether the map turns by itself (it waits while it is held, and seen from above).
    bool turning() const { return turning_; }
    void set_turning(bool on) { turning_ = on; }

private:
    void leave_above();
    void settle();
    /// Where the map is looked at from, not moved nearer nor along, when tilted so.
    struct fit {
        vec3 target;
        double distance = 1;
    };
    fit fit_at(double tilt) const;
    vec3 target_at(double tilt) const;

    window window_;
    std::vector<vec3> places_;
    extent extent_;
    vec3 middle_;
    camera eye_;
    std::vector<vec3> targets_; ///< from the least tilt to the most, evenly (one: for every tilt)
    double usual_ = 1;          ///< the distance of a map that does not fill its window
    std::optional<margins> fill_;
    /// How much nearer and to the side the eye was as the view from above, or the way to it or
    /// from it, was left: it goes little by little.
    double nearer_ = 1;
    vec3 aside_;
    double seconds_round_ = 40;
    bool turning_ = true;
    int waits_ = 0;                ///< ticks before it turns by itself again
    std::optional<camera> before_; ///< where the view from above goes back to
    std::optional<camera> goal_;   ///< where the eye is on its way to
    int steps_ = 0;                ///< in how many ticks it is there
};

} // namespace starspeed::games::screens::star_map
