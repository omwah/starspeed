#pragma once
// Where actors may walk in a room, and the way they walk there: walkable areas (polygons with
// holes, in the room's units) and the shortest way between two points of one, in whole numbers
// only, so that a walk is the same on every machine and in every replay.
//
// Written for starspeed from the published algorithm alone (no code was read or ported): a
// visibility graph over the corners a way can bend at (the reflex corners of an area's outline and
// the convex corners of its holes), with the shortest way over it found by Dijkstra's method. A
// straight line between two points is walkable where it crosses no edge, and each piece of it
// between the corners it passes through lies inside the area (an edge itself is walkable: an actor
// may walk along a wall). Distances are whole sixteenths of a unit (a whole square root of the
// squared distance): a way is the shortest as lengths are so counted (within a sixteenth a line
// of the shortest), and ties go to the corner settled first, so the way found never depends on
// the machine. The work is counted in edge tests and held to named ceilings. What the files say is
// told in docs/modding/experimental/rooms.md.

#include "core/error.h"

#include <cstdint>
#include <string>
#include <utility>
#include <vector>

namespace starspeed::games::room {

using walk_point = std::pair<int, int>;

/// A walkable area: its outline (3 or more corners, in order, either way round), and the holes cut
/// out of it (the same; each lies inside the outline, touching neither it nor another hole).
struct walk_area {
    std::vector<walk_point> outline;
    std::vector<std::vector<walk_point>> holes;
};

/// The technical ceilings of walking, in one place.
namespace walk_ceilings {
constexpr int corners = 256; ///< corners of a room's walkable areas, their holes' counted too
constexpr int holes = 85;    ///< holes of one area (each of 3 corners at least, of the 256)
constexpr int paths = 16;    ///< ways found in one tick of a room (each walk asked for finds one)
/// The work of finding which corners see which, as a room is entered (or its set file read), in
/// edge tests: an edge or a corner looked at once.
constexpr std::uint64_t build_work = 16'000'000;
/// The work of finding the ways asked for in one tick of a room, all of them together, in edge
/// tests.
constexpr std::uint64_t tick_work = 4'000'000;
} // namespace walk_ceilings

/// The work spent finding ways, in edge tests (an edge or a corner looked at once), and the most
/// that may be: past it, what is being found is given up. The count is the same on every
/// machine, so where it is reached is too.
struct walk_work {
    std::uint64_t spent = 0;
    std::uint64_t most = ~std::uint64_t{0};
    bool over() const { return spent > most; }
};

/// Why the polygon `corners` cannot be an outline or a hole (empty: it can): fewer than 3
/// corners, a corner given twice in a row, no area (its corners all on one line), or two of its
/// edges that cross or touch (other than neighbours, at the corner they share).
std::string polygon_fault(const std::vector<walk_point>& corners);

/// Whether the point (`x2`, `y2`), given in halves of a unit, is inside the polygon `corners` or on
/// one of its edges.
bool polygon_holds(const std::vector<walk_point>& corners, std::int64_t x2, std::int64_t y2);

/// The runs of whole units of the row `y` whose middles (x + 1/2, y + 1/2) are inside the polygon
/// `corners` (its edges as it likes), each [from, to), from left to right: found from the edges
/// crossing the row, without asking of each unit.
using unit_run = std::pair<std::int64_t, std::int64_t>;
std::vector<unit_run> polygon_row(const std::vector<walk_point>& corners, int y);

/// The whole square root of `v`, rounded down.
std::uint64_t whole_root(std::uint64_t v);

/// The distance from `a` to `b` in sixteenths of a unit, rounded down.
std::int64_t sixteenths(walk_point a, walk_point b);

/// A way found: the points to go through in turn (the last the place arrived at; none: the walker
/// stays where it is), and whether it ends at the place asked for.
struct walk_path {
    std::vector<walk_point> points;
    bool reaches = false;
    bool given_up = false; ///< the work ran past its most: nothing was found
};

/// Whether the straight line from `a` to `b` goes through the inside of none of `bars` (along an
/// edge it may).
bool clear_of(const std::vector<std::vector<walk_point>>& bars, walk_point a, walk_point b,
              walk_work* work = nullptr);

class walk_map {
public:
    walk_map() = default;
    /// Takes the areas, judged (each outline and hole as `polygon_fault` says, each hole inside
    /// its outline touching neither it nor another hole, the ceilings of corners and holes), and
    /// finds which corners see which (within the ceiling of that work): why not, naming the area
    /// and the hole.
    static core::result<walk_map> make(std::vector<walk_area> areas,
                                       std::uint64_t most = walk_ceilings::build_work);

    bool empty() const { return areas_.empty(); }
    const std::vector<walk_area>& areas() const { return areas_; }
    /// The first area `p` is in (its outline's edges counted in, its holes' counted out but for
    /// their edges), or -1.
    int area_of(walk_point p) const;
    bool inside(int area, walk_point p) const;
    /// The point of area `area` taken for `p`: `p` itself, where it is in the area; else the
    /// whole point in the area nearest to it (of points as near, the higher up, then the further
    /// left), found row by row from the edges that cross each row.
    walk_point nearest_in(int area, walk_point p, walk_work* work = nullptr) const;
    /// The area whose point `nearest_in` takes is nearest to `p` (the first listed, of areas as
    /// near); -1: there are none.
    int nearest_area(walk_point p, walk_work* work = nullptr) const;
    /// Whether the straight line from `a` to `b` lies in area `area` all the way.
    bool sees(int area, walk_point a, walk_point b, walk_work* work = nullptr) const;
    /// The shortest way from `from` to `to`, in the area `from` is in (or, from outside every area,
    /// first straight to the nearest point of the nearest one). A `to` outside that area is taken
    /// as the area's point `nearest_in` gives. Shortest as lengths are counted: each line in
    /// whole sixteenths of a unit, rounded down. Of ways as short, the one through the corner
    /// settled first (the corners are settled nearest first by the way to them, and of corners
    /// as near in the order the areas list them, outline first, then the holes). Where no way
    /// reaches it, the way goes to the corner it reaches (or `from`) nearest to it in a straight
    /// line (of those as near, the one with the shorter way, then the one listed first).
    /// `reaches` says whether it ends at `to` itself; past `work`'s most it is given up.
    /// With `bars` (convex polygons: the ground others keep), the way goes round each of them too,
    /// by its corners that are in the area: along its edge, never inside it. A `from` inside a bar
    /// is not let out of it (give a smaller one); a `to` inside one is a place no way reaches.
    walk_path find(walk_point from, walk_point to, walk_work& work,
                   const std::vector<std::vector<walk_point>>& bars = {}) const;
    walk_path find(walk_point from, walk_point to) const {
        walk_work unbounded;
        return find(from, to, unbounded);
    }
    /// The corners a way may bend at, of each area (for tests and the pack tool).
    std::size_t bends(int area) const;
    /// The edge tests finding which corners see which took.
    std::uint64_t build_spent() const { return build_spent_; }

private:
    struct graph {
        std::vector<walk_point> nodes;
        /// For each node, the nodes it sees and the distance to each, in sixteenths.
        std::vector<std::vector<std::pair<int, std::int64_t>>> edges;
    };
    /// The graph of area `area` with the bars in it: the corners not inside one, then the bars'
    /// own.
    graph barred(int area, const std::vector<std::vector<walk_point>>& bars, walk_work& work) const;
    /// Whether `p2`, a point in halves of a unit, is in the area.
    bool inside_halves(int area, std::int64_t x2, std::int64_t y2, walk_work* work = nullptr) const;
    std::vector<walk_area> areas_;
    std::vector<graph> graphs_;
    std::uint64_t build_spent_ = 0;
};

} // namespace starspeed::games::room
