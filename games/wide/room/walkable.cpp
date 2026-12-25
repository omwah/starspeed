// Where actors may walk in a room (see the header). Written from the published algorithm alone.
#include "games/wide/room/walkable.h"

#include <algorithm>
#include <limits>
#include <optional>

namespace starspeed::games::room {

namespace {

using i64 = std::int64_t;
using ring = std::vector<walk_point>;

/// Which side of the line from `o` through `a` the point `b` is on: twice the signed area of the
/// triangle (positive: to the left, as y grows down: clockwise on the screen).
i64 cross(walk_point o, walk_point a, walk_point b) {
    return (static_cast<i64>(a.first) - o.first) * (static_cast<i64>(b.second) - o.second) -
           (static_cast<i64>(a.second) - o.second) * (static_cast<i64>(b.first) - o.first);
}

i64 dot(walk_point o, walk_point a, walk_point b) {
    return (static_cast<i64>(a.first) - o.first) * (static_cast<i64>(b.first) - o.first) +
           (static_cast<i64>(a.second) - o.second) * (static_cast<i64>(b.second) - o.second);
}

int sign(i64 v) {
    return (v > 0) - (v < 0);
}

/// `a` divided by `b` (above 0), rounded down.
i64 floor_div(i64 a, i64 b) {
    return a >= 0 ? a / b : -((-a + b - 1) / b);
}

/// Whether `p`, on the line through `a` and `b`, is between them (their ends counted in).
bool between(walk_point a, walk_point b, walk_point p) {
    return std::min(a.first, b.first) <= p.first && p.first <= std::max(a.first, b.first) &&
           std::min(a.second, b.second) <= p.second && p.second <= std::max(a.second, b.second);
}

/// Whether the segments `a`-`b` and `c`-`d` have any point in common.
bool touch(walk_point a, walk_point b, walk_point c, walk_point d) {
    const int o1 = sign(cross(a, b, c)), o2 = sign(cross(a, b, d));
    const int o3 = sign(cross(c, d, a)), o4 = sign(cross(c, d, b));
    if (o1 != 0 && o2 != 0 && o3 != 0 && o4 != 0)
        return o1 != o2 && o3 != o4;
    // (One end on the other's line: they meet only where it lies between that one's ends.)
    return (o1 == 0 && between(a, b, c)) || (o2 == 0 && between(a, b, d)) ||
           (o3 == 0 && between(c, d, a)) || (o4 == 0 && between(c, d, b));
}

/// Whether the segments cross at a point inside both (neither touching the other's line at an
/// end).
bool cross_properly(walk_point a, walk_point b, walk_point c, walk_point d) {
    const int o1 = sign(cross(a, b, c)), o2 = sign(cross(a, b, d));
    const int o3 = sign(cross(c, d, a)), o4 = sign(cross(c, d, b));
    return o1 * o2 < 0 && o3 * o4 < 0;
}

/// Twice the signed area of the polygon.
i64 area2(const ring& r) {
    i64 sum = 0;
    for (std::size_t i = 0, j = r.size() - 1; i < r.size(); j = i++)
        sum +=
            static_cast<i64>(r[j].first) * r[i].second - static_cast<i64>(r[i].first) * r[j].second;
    return sum;
}

enum class place { outside, edge, inside };

/// Where the point (`x2`, `y2`), in halves of a unit, is of the polygon `r`.
place locate(const ring& r, i64 x2, i64 y2) {
    bool in = false;
    for (std::size_t i = 0, j = r.size() - 1; i < r.size(); j = i++) {
        const i64 xi = 2 * static_cast<i64>(r[i].first), yi = 2 * static_cast<i64>(r[i].second);
        const i64 xj = 2 * static_cast<i64>(r[j].first), yj = 2 * static_cast<i64>(r[j].second);
        // (On the edge: on its line, between its ends.)
        if ((xj - xi) * (y2 - yi) - (yj - yi) * (x2 - xi) == 0 && std::min(xi, xj) <= x2 &&
            x2 <= std::max(xi, xj) && std::min(yi, yj) <= y2 && y2 <= std::max(yi, yj))
            return place::edge;
        if ((yi > y2) == (yj > y2))
            continue;
        const i64 left = (x2 - xi) * (yj - yi);
        const i64 right = (xj - xi) * (y2 - yi);
        if (yj > yi ? left < right : left > right)
            in = !in;
    }
    return in ? place::inside : place::outside;
}

/// Counts `n` edge tests to `work` (where one is kept): whether the work may go on.
bool spend(walk_work* work, std::size_t n) {
    if (!work)
        return true;
    work->spent += n;
    return !work->over();
}

/// Whether the straight line from `a` to `b` stays where `keep` (a point in halves of a unit)
/// says, crossing none of the edges of `rings`: split at every corner of theirs it passes through,
/// the middle of each piece is asked. False too where `work` runs past its most.
template <typename keep_t>
bool stays(const std::vector<const ring*>& rings, walk_point a, walk_point b, keep_t keep,
           walk_work* work) {
    for (const ring* r : rings) {
        if (!spend(work, 2 * r->size()))
            return false;
        for (std::size_t i = 0, j = r->size() - 1; i < r->size(); j = i++)
            if (cross_properly(a, b, (*r)[j], (*r)[i]))
                return false;
    }
    const i64 length2 = dot(a, b, b);
    std::vector<std::pair<i64, walk_point>> cuts;
    for (const ring* r : rings)
        for (const auto& v : *r)
            if (cross(a, b, v) == 0) {
                const i64 t = dot(a, b, v);
                if (t > 0 && t < length2)
                    cuts.emplace_back(t, v);
            }
    std::ranges::sort(cuts);
    walk_point from = a;
    for (const auto& [t, v] : cuts) {
        if (v == from)
            continue;
        if (!keep(static_cast<i64>(from.first) + v.first, static_cast<i64>(from.second) + v.second))
            return false;
        from = v;
    }
    return keep(static_cast<i64>(from.first) + b.first, static_cast<i64>(from.second) + b.second);
}

/// Whether an edge of `a` and one of `b` have a point in common.
bool edges_meet(const ring& a, const ring& b) {
    for (std::size_t i = 0, j = a.size() - 1; i < a.size(); j = i++)
        for (std::size_t k = 0, l = b.size() - 1; k < b.size(); l = k++)
            if (touch(a[j], a[i], b[l], b[k]))
                return true;
    return false;
}

/// Whether the closed polygons `a` and `b` have a point in common (an edge's, or one inside the
/// other).
bool meet(const ring& a, const ring& b) {
    if (edges_meet(a, b))
        return true;
    const auto in = [](const ring& r, walk_point p) {
        return locate(r, 2 * static_cast<i64>(p.first), 2 * static_cast<i64>(p.second)) !=
               place::outside;
    };
    return in(a, b.front()) || in(b, a.front());
}

std::string corner_words(walk_point p) {
    return "[" + std::to_string(p.first) + ", " + std::to_string(p.second) + "]";
}

} // namespace

bool polygon_holds(const std::vector<walk_point>& corners, std::int64_t x2, std::int64_t y2) {
    return corners.size() >= 3 && locate(corners, x2, y2) != place::outside;
}

std::vector<unit_run> polygon_row(const std::vector<walk_point>& r, int y) {
    // (The row's middle, y + 1/2, in halves of a unit: 2y + 1, never a corner's. Each edge that
    // crosses it does so at num / den halves across; a unit's middle, 2x + 1, is to the right of
    // it from x = floor((num - den) / 2den) + 1 on. The units between the first and the second
    // crossing so found are inside, and between the third and the fourth...)
    std::vector<std::int64_t> firsts;
    const i64 y2 = 2 * static_cast<i64>(y) + 1;
    for (std::size_t i = 0, j = r.size() - 1; i < r.size(); j = i++) {
        const i64 xi = 2 * static_cast<i64>(r[i].first), yi = 2 * static_cast<i64>(r[i].second);
        const i64 xj = 2 * static_cast<i64>(r[j].first), yj = 2 * static_cast<i64>(r[j].second);
        if ((yi > y2) == (yj > y2))
            continue;
        i64 num = xi * (yj - yi) + (y2 - yi) * (xj - xi);
        i64 den = yj - yi;
        if (den < 0)
            num = -num, den = -den;
        firsts.push_back(floor_div(num - den, 2 * den) + 1);
    }
    std::ranges::sort(firsts);
    std::vector<unit_run> out;
    for (std::size_t k = 0; k + 1 < firsts.size(); k += 2)
        if (firsts[k] < firsts[k + 1])
            out.emplace_back(firsts[k], firsts[k + 1]);
    return out;
}

std::uint64_t whole_root(std::uint64_t v) {
    std::uint64_t root = 0;
    std::uint64_t bit = std::uint64_t{1} << 62;
    while (bit > v)
        bit >>= 2;
    while (bit != 0) {
        if (v >= root + bit) {
            v -= root + bit;
            root = (root >> 1) + bit;
        } else {
            root >>= 1;
        }
        bit >>= 2;
    }
    return root;
}

std::int64_t sixteenths(walk_point a, walk_point b) {
    const i64 dx = static_cast<i64>(b.first) - a.first, dy = static_cast<i64>(b.second) - a.second;
    return static_cast<i64>(whole_root(static_cast<std::uint64_t>(dx * dx + dy * dy) << 8));
}

std::string polygon_fault(const std::vector<walk_point>& r) {
    const std::size_t n = r.size();
    if (n < 3)
        return "has fewer than 3 corners";
    for (std::size_t i = 0; i < n; ++i)
        if (r[i] == r[(i + 1) % n])
            return "gives the corner " + corner_words(r[i]) + " twice in a row";
    if (area2(r) == 0)
        return "has no area (its corners are all on one line, or its parts cancel out)";
    for (std::size_t i = 0; i < n; ++i) {
        const auto& a = r[i];
        const auto& b = r[(i + 1) % n];
        // (Neighbours meet at their corner only: not folded back along each other.)
        const auto& c = r[(i + 2) % n];
        if (cross(a, b, c) == 0 && dot(b, a, c) > 0)
            return "folds back on itself at the corner " + corner_words(b);
        for (std::size_t j = i + 2; j < n; ++j) {
            if (i == 0 && j == n - 1)
                continue; // (neighbours, round the end)
            if (touch(a, b, r[j], r[(j + 1) % n]))
                return "has edges that cross or touch: from " + corner_words(a) + " and from " +
                       corner_words(r[j]);
        }
    }
    return {};
}

core::result<walk_map> walk_map::make(std::vector<walk_area> areas, std::uint64_t most) {
    std::size_t corners = 0;
    for (const auto& a : areas) {
        corners += a.outline.size();
        for (const auto& h : a.holes)
            corners += h.size();
    }
    for (std::size_t k = 0; k < areas.size(); ++k)
        if (areas[k].holes.size() > static_cast<std::size_t>(walk_ceilings::holes))
            return core::fail(core::errc::invalid, "walkable[" + std::to_string(k) +
                                                       "]: more than " +
                                                       std::to_string(walk_ceilings::holes) +
                                                       " holes (a technical ceiling)");
    if (corners > static_cast<std::size_t>(walk_ceilings::corners))
        return core::fail(core::errc::invalid,
                          "walkable: the areas have more than " +
                              std::to_string(walk_ceilings::corners) +
                              " corners all told, their holes' counted (a technical ceiling)");
    walk_map out;
    for (std::size_t k = 0; k < areas.size(); ++k) {
        const auto& a = areas[k];
        const std::string area = "walkable[" + std::to_string(k) + "]";
        if (auto why = polygon_fault(a.outline); !why.empty())
            return core::fail(core::errc::invalid, area + ".outline: " + why);
        for (std::size_t h = 0; h < a.holes.size(); ++h) {
            const std::string hole = area + ".holes[" + std::to_string(h) + "]";
            if (auto why = polygon_fault(a.holes[h]); !why.empty())
                return core::fail(core::errc::invalid, hole + ": " + why);
            const auto& r = a.holes[h];
            // (Inside its outline, touching it nowhere: its first corner inside, and no edge of
            // its meeting one of the outline's.)
            const bool apart = std::ranges::none_of(r, [&](walk_point p) {
                return locate(a.outline, 2 * static_cast<i64>(p.first),
                              2 * static_cast<i64>(p.second)) != place::inside;
            });
            if (!apart || edges_meet(r, a.outline))
                return core::fail(core::errc::invalid,
                                  hole + ": is not inside the area's outline, apart from it (a "
                                         "hole touches neither its outline nor another hole: "
                                         "where it would, draw the outline round it)");
            for (std::size_t other = 0; other < h; ++other)
                if (meet(r, a.holes[other]))
                    return core::fail(core::errc::invalid,
                                      hole + ": overlaps or touches " + area + ".holes[" +
                                          std::to_string(other) +
                                          "] (holes are apart from each other: draw one hole "
                                          "round both)");
        }
    }
    out.areas_ = std::move(areas);
    // Each area's corners a way may bend at, and which of them see which.
    walk_work work;
    work.most = most;
    for (std::size_t k = 0; k < out.areas_.size(); ++k) {
        const auto& a = out.areas_[k];
        graph g;
        const auto add = [&](const ring& r, bool hole) {
            const int turn = sign(area2(r));
            for (std::size_t i = 0; i < r.size(); ++i) {
                const auto& prev = r[(i + r.size() - 1) % r.size()];
                const auto& v = r[i];
                const auto& next = r[(i + 1) % r.size()];
                const int bend = sign(cross(prev, v, next));
                // (An outline bends a way at its corners that point into the area; a hole at
                // those that point out of it.)
                if (bend == 0 || (hole ? bend != turn : bend == turn))
                    continue;
                if (std::ranges::find(g.nodes, v) != g.nodes.end() ||
                    !out.inside(static_cast<int>(k), v))
                    continue;
                g.nodes.push_back(v);
            }
        };
        add(a.outline, false);
        for (const auto& h : a.holes)
            add(h, true);
        g.edges.resize(g.nodes.size());
        for (std::size_t i = 0; i < g.nodes.size(); ++i)
            for (std::size_t j = i + 1; j < g.nodes.size(); ++j)
                if (out.sees(static_cast<int>(k), g.nodes[i], g.nodes[j], &work)) {
                    const i64 cost = sixteenths(g.nodes[i], g.nodes[j]);
                    g.edges[i].emplace_back(static_cast<int>(j), cost);
                    g.edges[j].emplace_back(static_cast<int>(i), cost);
                }
        if (work.over())
            return core::fail(core::errc::invalid,
                              "walkable[" + std::to_string(k) +
                                  "]: finding which of its corners see which would take more "
                                  "than " +
                                  std::to_string(most) +
                                  " edge tests (a technical ceiling): give it fewer corners, or "
                                  "fewer of them on one straight line");
        out.graphs_.push_back(std::move(g));
    }
    out.build_spent_ = work.spent;
    return out;
}

bool walk_map::inside_halves(int area, std::int64_t x2, std::int64_t y2, walk_work* work) const {
    const auto& a = areas_[static_cast<std::size_t>(area)];
    std::size_t edges = a.outline.size();
    for (const auto& h : a.holes)
        edges += h.size();
    if (!spend(work, edges))
        return false;
    if (locate(a.outline, x2, y2) == place::outside)
        return false;
    return std::ranges::none_of(a.holes,
                                [&](const ring& h) { return locate(h, x2, y2) == place::inside; });
}

bool walk_map::inside(int area, walk_point p) const {
    return inside_halves(area, 2 * static_cast<i64>(p.first), 2 * static_cast<i64>(p.second));
}

int walk_map::area_of(walk_point p) const {
    for (std::size_t k = 0; k < areas_.size(); ++k)
        if (inside(static_cast<int>(k), p))
            return static_cast<int>(k);
    return -1;
}

bool walk_map::sees(int area, walk_point a, walk_point b, walk_work* work) const {
    if (a == b)
        return inside_halves(area, 2 * static_cast<i64>(a.first), 2 * static_cast<i64>(a.second),
                             work);
    const auto& ar = areas_[static_cast<std::size_t>(area)];
    std::vector<const ring*> rings{&ar.outline};
    for (const auto& h : ar.holes)
        rings.push_back(&h);
    return stays(
        rings, a, b, [&](i64 x2, i64 y2) { return inside_halves(area, x2, y2, work); }, work);
}

walk_point walk_map::nearest_in(int area, walk_point p, walk_work* work) const {
    if (inside(area, p))
        return p;
    const auto& ar = areas_[static_cast<std::size_t>(area)];
    std::vector<const ring*> rings{&ar.outline};
    for (const auto& h : ar.holes)
        rings.push_back(&h);
    std::size_t edges = 0;
    i64 top = std::numeric_limits<i64>::max(), bottom = std::numeric_limits<i64>::min();
    for (const ring* r : rings) {
        edges += r->size();
        for (const auto& q : *r)
            top = std::min<i64>(top, q.second), bottom = std::max<i64>(bottom, q.second);
    }
    // The whole points of each row that are in the area: between the edges that cross it, by the
    // even and odd count of all its rings together (the holes standing apart inside the
    // outline), and on its edges. Rows are taken outward from the place's, until no nearer point
    // can be found; of points as near, the higher up, then the further left.
    std::optional<walk_point> best;
    i64 best_d = std::numeric_limits<i64>::max();
    const i64 px = p.first, py = p.second;
    const auto offer = [&](i64 x, i64 y) {
        const i64 d = (x - px) * (x - px) + (y - py) * (y - py);
        if (!best || d < best_d ||
            (d == best_d && (y < best->second || (y == best->second && x < best->first)))) {
            best_d = d;
            best = walk_point{static_cast<int>(x), static_cast<int>(y)};
        }
    };
    struct cut {
        i64 num, den; // num / den across, den above 0
    };
    std::vector<cut> cuts;
    const auto row = [&](i64 y) {
        if (!spend(work, edges))
            return;
        cuts.clear();
        for (const ring* r : rings)
            for (std::size_t i = 0, j = r->size() - 1; i < r->size(); j = i++) {
                const i64 ux = (*r)[j].first, uy = (*r)[j].second;
                const i64 vx = (*r)[i].first, vy = (*r)[i].second;
                if (uy == vy) {
                    if (uy == y)
                        offer(std::clamp(px, std::min(ux, vx), std::max(ux, vx)), y);
                    continue;
                }
                if (y < std::min(uy, vy) || y > std::max(uy, vy))
                    continue;
                i64 num = ux * (vy - uy) + (y - uy) * (vx - ux), den = vy - uy;
                if (den < 0)
                    num = -num, den = -den;
                if (num % den == 0)
                    offer(num / den, y); // (on the edge)
                if ((uy > y) != (vy > y))
                    cuts.push_back({num, den});
            }
        std::ranges::sort(cuts,
                          [](const cut& a, const cut& b) { return a.num * b.den < b.num * a.den; });
        for (std::size_t k = 0; k + 1 < cuts.size(); k += 2) {
            // (The whole points strictly between a cut and the next: inside.)
            const i64 low = floor_div(cuts[k].num, cuts[k].den) + 1;
            const i64 high = -floor_div(-cuts[k + 1].num, cuts[k + 1].den) - 1;
            if (low <= high)
                offer(std::clamp(px, low, high), y);
        }
    };
    for (i64 dy = 0;; ++dy) {
        if (best && dy * dy > best_d)
            break;
        if (py - dy < top && py + dy > bottom)
            break; // (every row of the area taken)
        if (work && work->over())
            break;
        if (py - dy >= top && py - dy <= bottom)
            row(py - dy);
        if (dy != 0 && py + dy >= top && py + dy <= bottom)
            row(py + dy);
    }
    return best.value_or(ar.outline.front());
}

int walk_map::nearest_area(walk_point p, walk_work* work) const {
    int best = -1;
    i64 best_d = std::numeric_limits<i64>::max();
    for (std::size_t k = 0; k < areas_.size(); ++k) {
        const auto q = nearest_in(static_cast<int>(k), p, work);
        if (const i64 d = dot(p, q, q); d < best_d) {
            best_d = d;
            best = static_cast<int>(k);
        }
    }
    return best;
}

std::size_t walk_map::bends(int area) const {
    return graphs_[static_cast<std::size_t>(area)].nodes.size();
}

bool clear_of(const std::vector<std::vector<walk_point>>& bars, walk_point a, walk_point b,
              walk_work* work) {
    return std::ranges::all_of(bars, [&](const ring& bar) {
        const auto outside = [&](i64 x2, i64 y2) { return locate(bar, x2, y2) != place::inside; };
        return a == b ? outside(2 * static_cast<i64>(a.first), 2 * static_cast<i64>(a.second))
                      : stays({&bar}, a, b, outside, work);
    });
}

walk_map::graph walk_map::barred(int area, const std::vector<std::vector<walk_point>>& bars,
                                 walk_work& work) const {
    const auto& whole = graphs_[static_cast<std::size_t>(area)];
    graph out;
    std::vector<int> now(whole.nodes.size(), -1);
    for (std::size_t i = 0; i < whole.nodes.size(); ++i)
        if (clear_of(bars, whole.nodes[i], whole.nodes[i], &work)) {
            now[i] = static_cast<int>(out.nodes.size());
            out.nodes.push_back(whole.nodes[i]);
        }
    const std::size_t corners = out.nodes.size();
    out.edges.resize(corners);
    for (std::size_t i = 0; i < whole.nodes.size(); ++i) {
        if (now[i] < 0)
            continue;
        for (const auto& [next, cost] : whole.edges[i]) {
            const int to = now[static_cast<std::size_t>(next)];
            if (to >= 0 &&
                clear_of(bars, whole.nodes[i], whole.nodes[static_cast<std::size_t>(next)], &work))
                out.edges[static_cast<std::size_t>(now[i])].emplace_back(to, cost);
        }
    }
    for (const auto& bar : bars)
        for (const auto& corner : bar)
            if (inside(area, corner) && clear_of(bars, corner, corner, &work))
                out.nodes.push_back(corner);
    out.edges.resize(out.nodes.size());
    for (std::size_t i = corners; i < out.nodes.size(); ++i)
        for (std::size_t k = 0; k < i && !work.over(); ++k)
            if (sees(area, out.nodes[i], out.nodes[k], &work) &&
                clear_of(bars, out.nodes[i], out.nodes[k], &work)) {
                const i64 cost = sixteenths(out.nodes[i], out.nodes[k]);
                out.edges[i].emplace_back(static_cast<int>(k), cost);
                out.edges[k].emplace_back(static_cast<int>(i), cost);
            }
    return out;
}

walk_path walk_map::find(walk_point from, walk_point to, walk_work& work,
                         const std::vector<std::vector<walk_point>>& bars) const {
    walk_path out;
    const auto given_up = [] {
        walk_path none;
        none.given_up = true;
        return none;
    };
    int area = area_of(from);
    walk_point start = from;
    if (area < 0) {
        area = nearest_area(from, &work);
        if (area < 0)
            return out;
        start = nearest_in(area, from, &work);
        out.points.push_back(start);
    }
    const walk_point target = inside(area, to) ? to : nearest_in(area, to, &work);
    if (work.over())
        return given_up();
    const bool exact = target == to;
    if (start == target) {
        out.reaches = exact;
        return out;
    }
    const auto open = [&](walk_point a, walk_point b) {
        return sees(area, a, b, &work) && clear_of(bars, a, b, &work);
    };
    const bool straight = open(start, target);
    if (work.over())
        return given_up();
    if (straight) {
        out.points.push_back(target);
        out.reaches = exact;
        return out;
    }
    // The shortest way over the corners, from the start (`n`) to the target (`n + 1`): each step
    // the nearest node not yet settled (the first listed, of nodes as near).
    const graph with_bars = bars.empty() ? graph{} : barred(area, bars, work);
    if (work.over())
        return given_up();
    const auto& g = bars.empty() ? graphs_[static_cast<std::size_t>(area)] : with_bars;
    const std::size_t n = g.nodes.size();
    const std::size_t s = n, t = n + 1;
    const auto node = [&](std::size_t i) { return i < n ? g.nodes[i] : i == s ? start : target; };
    std::vector<i64> from_start(n, -1), to_target(n, -1);
    for (std::size_t i = 0; i < n; ++i) {
        if (open(start, g.nodes[i]))
            from_start[i] = sixteenths(start, g.nodes[i]);
        if (open(g.nodes[i], target))
            to_target[i] = sixteenths(g.nodes[i], target);
        if (work.over())
            return given_up();
    }
    // (Settling the nodes looks at each of their edges once: counted as the work it is.)
    std::size_t links = 0;
    for (const auto& e : g.edges)
        links += e.size();
    if (!spend(&work, (n + 2) * (n + 2) + links))
        return given_up();
    constexpr i64 far = std::numeric_limits<i64>::max();
    std::vector<i64> dist(n + 2, far);
    std::vector<int> back(n + 2, -1);
    std::vector<bool> settled(n + 2, false);
    dist[s] = 0;
    for (;;) {
        std::size_t at = n + 2;
        for (std::size_t i = 0; i < n + 2; ++i)
            if (!settled[i] && dist[i] != far && (at == n + 2 || dist[i] < dist[at]))
                at = i;
        if (at == n + 2 || at == t)
            break;
        settled[at] = true;
        const auto relax = [&](std::size_t to_node, i64 cost) {
            if (!settled[to_node] && dist[at] + cost < dist[to_node]) {
                dist[to_node] = dist[at] + cost;
                back[to_node] = static_cast<int>(at);
            }
        };
        if (at == s) {
            for (std::size_t i = 0; i < n; ++i)
                if (from_start[i] >= 0)
                    relax(i, from_start[i]);
        } else {
            for (const auto& [next, cost] : g.edges[at])
                relax(static_cast<std::size_t>(next), cost);
            if (to_target[at] >= 0)
                relax(t, to_target[at]);
        }
    }
    std::size_t end = t;
    if (dist[t] == far) {
        // (No way to it: to the place reached nearest to it, the nearer by the way of those as
        // near, then the first listed.)
        end = s;
        i64 best = dot(target, start, start);
        for (std::size_t i = 0; i < n; ++i) {
            if (!settled[i])
                continue;
            const i64 d = dot(target, g.nodes[i], g.nodes[i]);
            if (d < best || (d == best && dist[i] < dist[end])) {
                best = d;
                end = i;
            }
        }
    }
    std::vector<walk_point> way;
    for (std::size_t i = end; i != s; i = static_cast<std::size_t>(back[i]))
        way.push_back(node(i));
    std::ranges::reverse(way);
    out.points.insert(out.points.end(), way.begin(), way.end());
    out.reaches = end == t && exact;
    return out;
}

} // namespace starspeed::games::room
