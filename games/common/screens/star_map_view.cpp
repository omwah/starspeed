#include "games/common/screens/star_map_view.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <numbers>
#include <ranges>

namespace starspeed::games::screens::star_map {

namespace {

constexpr double ticks_a_second = 70;
constexpr int wait_after_push = 70; ///< ticks the turn by itself waits after the map was pushed
constexpr int tilts = 18; ///< the steps between the least tilt and the most the map is fitted at
constexpr int ticks_to_above = 28;               ///< and that the way to the view from above takes
constexpr double least_zoom = .2, most_zoom = 4; ///< of the distance the map starts from

orbit_view::orbit orbit_of(const camera& c) {
    return {c.target, c.turn, c.tilt, c.distance};
}

/// The difference between two turns, the short way round.
double short_way(double degrees) {
    return std::remainder(degrees, 360.0);
}

struct name_place {
    double x0 = 0, y0 = 0, x1 = 0, y1 = 0;
    bool meets(const name_place& o) const {
        return x0 < o.x1 && o.x0 < x1 && y0 < o.y1 && o.y0 < y1;
    }
};

} // namespace

view::view(const window& in, const camera& from)
    : window_(in), camera_(from), nearest_(std::max(from.distance * .02, 1e-3)) {
    const auto o = orbit_of(from);
    lens_ = {o.eye(),
             o.right(),
             o.up(),
             o.forward(),
             static_cast<double>(in.width),
             static_cast<double>(in.height),
             in.squash};
}

std::optional<seen> view::at(const vec3& place) const {
    const auto p = lens_.project(place, nearest_);
    if (!p)
        return std::nullopt;
    return seen{p->x - window_.width / 2.0 + window_.centre_x,
                p->y - window_.height / 2.0 + window_.centre_y, p->depth,
                camera_.depth == 1
                    ? std::clamp(camera_.distance / p->depth, .5, 2.5)
                    : std::clamp(std::pow(camera_.distance / p->depth, camera_.depth), .3, 3.0)};
}

std::optional<std::pair<seen, seen>> view::line(const vec3& a, const vec3& b) const {
    const auto ahead = [this](const vec3& p) {
        return orbit_view::dot(p - lens_.eye, lens_.forward);
    };
    // (A little ahead of the nearest, so that the end found is seen.)
    const double edge = nearest_ * 1.001, da = ahead(a), db = ahead(b);
    if (da < edge && db < edge)
        return std::nullopt;
    vec3 from = a, to = b;
    if (da < edge)
        from = a + (b - a) * ((edge - da) / (db - da));
    else if (db < edge)
        to = a + (b - a) * ((edge - da) / (db - da));
    const auto p = at(from), q = at(to);
    if (!p || !q)
        return std::nullopt;
    return std::pair{*p, *q};
}

extent extent_of(std::span<const vec3> places) {
    if (places.empty())
        return {};
    vec3 low = places.front(), high = low;
    for (const auto& p : places) {
        low = {std::min(low.x, p.x), std::min(low.y, p.y), std::min(low.z, p.z)};
        high = {std::max(high.x, p.x), std::max(high.y, p.y), std::max(high.z, p.z)};
    }
    extent out{(low + high) * .5};
    for (const auto& p : places)
        out.reach = std::max(out.reach, orbit_view::length(p - out.middle));
    return out;
}

namespace {

/// The least distance, up to `most` (0: as far as it takes), that shows all the places.
double fitting_distance(const window& in, camera from, std::span<const vec3> places, bool all_round,
                        double most) {
    // (The room left free at each edge: less at an edge the map's middle is near, where the whole
    // of it would leave the cluster no room.)
    const auto free_at = [](double size, double part, double room) {
        return std::min(size * part, std::max(room, 0.0) * part * 2);
    };
    const double left = free_at(in.width, .12, in.centre_x),
                 right = in.width - free_at(in.width, .12, in.width - in.centre_x),
                 top = free_at(in.height, .16, in.centre_y),
                 bottom = in.height - free_at(in.height, .16, in.height - in.centre_y);
    const auto fits = [&](double distance) {
        from.distance = distance;
        const double first = from.turn;
        for (int step = 0; step < (all_round ? 24 : 1); ++step) {
            auto turned = from;
            turned.turn = first + step * 15;
            const view v(in, turned);
            for (const auto& p : places) {
                const auto s = v.at(p);
                if (!s || s->x < left || s->x > right || s->y < top || s->y > bottom)
                    return false;
            }
        }
        return true;
    };
    // (Each place is nearer the middle the farther the eye, so the least distance is between one
    // that shows all and one that does not.)
    const double reach = extent_of(places).reach;
    double low = reach * .5, high = reach * 2;
    for (int n = 0; n < 24 && !fits(high); ++n)
        low = high, high *= 1.5;
    if (most > 0 && !fits(std::min(high, most)))
        return most;
    for (int n = 0; n < 24; ++n) {
        const double middle = (low + high) / 2;
        (fits(middle) ? high : low) = middle;
    }
    return high;
}

} // namespace

double distance_to_fit(const window& in, camera from, std::span<const vec3> places,
                       bool all_round) {
    auto centred = in;
    centred.centre_x = in.width / 2.0, centred.centre_y = in.height / 2.0;
    const double least = fitting_distance(centred, from, places, all_round, 0);
    return fitting_distance(in, from, places, all_round, least * most_farther);
}

namespace {

/// The least distance from `from.target` that shows the places with `free` at the edges.
double least_distance(const window& in, const camera& from, std::span<const vec3> places,
                      const margins& free, bool all_round) {
    orbit_view::lens lens;
    lens.width = in.width;
    const double focal = lens.focal();
    const auto room = [](double wanted, double size) { return std::max(wanted, size * .05); };
    const double left = room(in.centre_x - free.sides, in.width),
                 right = room(in.width - free.sides - in.centre_x, in.width),
                 up = room(in.centre_y - free.above, in.height),
                 down = room(in.height - free.below - in.centre_y, in.height);
    // (Never beside the systems, however few they are or near to each other.)
    double least = extent_of(places).reach * .5;
    auto turned = from;
    for (int step = 0; step < (all_round ? 72 : 1); ++step) {
        turned.turn = from.turn + step * 5;
        const auto o = orbit_of(turned);
        const auto ahead = o.forward(), across = o.right(), over = o.up();
        for (const auto& p : places) {
            const auto off = p - from.target;
            // (A place `x` across falls focal * x / (distance + depth) from the middle: at the edge
            // of the room there is, that gives the distance. And none is so near that it would be
            // drawn out of all measure.)
            const double depth = orbit_view::dot(off, ahead), x = orbit_view::dot(off, across),
                         y = orbit_view::dot(off, over);
            least =
                std::max({least, focal * std::max(x / right, -x / left) - depth,
                          focal * in.squash * std::max(y / up, -y / down) - depth, -depth / .6});
        }
    }
    return least * 1.002;
}

} // namespace

bool leaves_a_map(const window& in, const margins& free) {
    const double left = free.sides, right = in.width - free.sides, top = free.above,
                 bottom = in.height - free.below;
    return right - left >= in.width * least_part && bottom - top >= in.height * least_part &&
           left < in.centre_x && in.centre_x < right && top < in.centre_y && in.centre_y < bottom;
}

camera largest_fit(const window& in, camera from, std::span<const vec3> places, const margins& free,
                   bool all_round, bool upright_only) {
    const double reach = extent_of(places).reach;
    double lowest = from.target.z, highest = lowest;
    for (const auto& p : places)
        lowest = std::min(lowest, p.z), highest = std::max(highest, p.z);
    from.distance = least_distance(in, from, places, free, all_round);
    // (The distance has one hollow over the places looked at, so stepping down finds its bottom.)
    for (double step = reach / 2; step > reach / 400;) {
        auto best = from;
        for (int x = -1; x <= 1; ++x)
            for (int y = -1; y <= 1; ++y)
                for (int z = -1; z <= 1; ++z) {
                    if ((x == 0 && y == 0 && z == 0) || (upright_only && (x != 0 || y != 0)))
                        continue;
                    auto next = from;
                    next.target = from.target + vec3{x * step, y * step, z * step};
                    // (From above the height looked at hardly matters: it stays the cluster's.)
                    next.target.z = std::clamp(next.target.z, lowest, highest);
                    next.distance = least_distance(in, next, places, free, all_round);
                    if (next.distance < best.distance - 1e-9)
                        best = next;
                }
        if (best.distance < from.distance)
            from = best;
        else
            step /= 2;
    }
    return from;
}

std::vector<dust::light> dust_behind(int count) {
    // (About one in ten of those all round is in sight.)
    const int all = std::max(count, 0) * 10;
    std::vector<dust::light> out;
    out.reserve(static_cast<std::size_t>(all));
    std::uint32_t state = 20011;
    const auto part = [&] { // (0 to 1)
        state = state * 1664525u + 1013904223u;
        return (state >> 8) / 16777216.0;
    };
    // Along a spiral from pole to pole, which leaves no bare places, each a little off it.
    const double apart = std::sqrt(4 * std::numbers::pi / std::max(all, 1));
    for (int i = 0; i < all; ++i) {
        const double up = 1 - (2 * i + 1.0) / all, flat = std::sqrt(1 - up * up),
                     a = i * std::numbers::pi * (3 - std::sqrt(5.0));
        const auto off = [&] { return (part() - .5) * 1.6 * apart; };
        const vec3 way{std::cos(a) * flat + off(), std::sin(a) * flat + off(), up + off()};
        const double bright = part();
        out.push_back({way * (1 / orbit_view::length(way)), bright * bright});
    }
    return out;
}

bool inside(const window& in, double x, double y) {
    return x >= 0 && y >= 0 && x < in.width && y < in.height;
}

std::optional<std::size_t> under(const view& v, std::span<const system> systems, double x, double y,
                                 double reach) {
    if (!inside(v.in(), x, y))
        return std::nullopt;
    std::optional<std::size_t> on, near;
    double depth = 0, least = reach;
    for (std::size_t i = 0; i < systems.size(); ++i) {
        const auto s = v.at(systems[i].at);
        if (!s || !inside(v.in(), s->x, s->y))
            continue;
        const double off = std::hypot(s->x - x, s->y - y);
        if (off <= std::min(reach, systems[i].radius * s->size + 2 * v.in().scale()) &&
            (!on || s->depth < depth))
            on = i, depth = s->depth;
        if (off <= least)
            near = i, least = off;
    }
    return on ? on : near;
}

namespace {

render::view cut_to(const window& in) {
    render::view cut;
    cut.origin_x = in.x, cut.origin_y = in.y;
    cut.max_x = in.width - 1, cut.max_y = in.height - 1;
    return cut;
}

/// Where each system falls, and which of them do, the nearest first.
struct falls {
    std::vector<std::optional<seen>> places;
    std::vector<std::size_t> nearest;

    falls(const view& v, std::span<const system> systems) {
        for (std::size_t i = 0; i < systems.size(); ++i)
            if (places.push_back(v.at(systems[i].at)); places.back())
                nearest.push_back(i);
        std::ranges::stable_sort(nearest, {}, [&](std::size_t i) { return places[i]->depth; });
    }
};

/// How large a system's dot is drawn at a place: a picture near the eye grows to half the window's
/// height at the most (a larger one would hide the cluster, and take long to draw).
double drawn_radius(const window& in, const system& one, const seen& at) {
    const double radius = one.radius * at.size;
    return one.picture ? std::min(radius, in.height / 4.0) : radius;
}

/// A round number near `wanted`: 1, 2 or 5 and noughts.
double round_step(double wanted) {
    const double ten = std::pow(10, std::floor(std::log10(std::max(wanted, 1e-3))));
    for (const double step : {1.0, 2.0, 5.0})
        if (wanted <= step * ten * 1.5)
            return step * ten;
    return 10 * ten;
}

/// How near a place is told to be by how strongly it is drawn: 1 at the front of the cluster, 0 at
/// its back.
double nearness(const view& v, const picture& p, double depth) {
    const double front = v.from().distance - p.reach;
    return 1 - std::clamp((depth - front) / (2 * std::max(p.reach, 1e-6)), 0.0, 1.0);
}

/// The rings and spokes, or the ring with its marks, at height `level`.
void draw_round(render::renderer& r, const render::view& cut, const view& v, const picture& p,
                double level) {
    const double thin = v.in().scale();
    double wide = 0;
    for (const auto& s : p.systems)
        wide = std::max(wide, std::hypot(s.at.x - p.middle.x, s.at.y - p.middle.y));
    wide = std::max(wide * .97, 1.0);
    const auto on = [&](double degrees, double out) {
        const double a = orbit_view::rad(degrees);
        return vec3{p.middle.x + std::sin(a) * wide * out, p.middle.y + std::cos(a) * wide * out,
                    level};
    };
    const auto line = [&](const vec3& from, const vec3& to, double width, double strength) {
        if (const auto ends = v.line(from, to)) {
            const double near = nearness(v, p, (ends->first.depth + ends->second.depth) / 2);
            r.smooth_line(cut, p.level->colour, ends->first.x, ends->first.y, ends->second.x,
                          ends->second.y, width * (.6 + .8 * near) * thin,
                          strength * (.25 + .75 * near));
        }
    };
    const auto ring = [&](double out, double width, double strength) {
        for (int a = 0; a < 360; a += 5)
            line(on(a, out), on(a + 5, out), width, strength);
    };
    ring(1, 1, 1);
    if (p.level->form == grid::shape::disc) {
        ring(2 / 3.0, .75, .7), ring(1 / 3.0, .75, .7);
        for (int a = 0; a < 360; a += 30)
            for (int part = 1; part < 6; ++part) // (in parts, each as strong as it is near)
                line(on(a, part / 6.0), on(a, (part + 1) / 6.0), .75, .7);
        return;
    }
    for (int a = 0; a < 360; a += 10)
        line(on(a, 1), on(a, a % 30 == 0 ? .9 : .95), .9, 1);
}

/// The grid: squares of a round number of the cluster's units, under all the systems.
void draw_grid(render::renderer& r, const render::view& cut, const view& v, const picture& p) {
    if (!p.level || p.systems.empty())
        return;
    vec3 low = p.systems.front().at, high = low;
    for (const auto& s : p.systems) {
        low = {std::min(low.x, s.at.x), std::min(low.y, s.at.y), std::min(low.z, s.at.z)};
        high = {std::max(high.x, s.at.x), std::max(high.y, s.at.y), std::max(high.z, s.at.z)};
    }
    const double thin = v.in().scale();
    const double level = p.level->middle ? p.middle.z : low.z;
    const double step = round_step(std::max({high.x - low.x, high.y - low.y, 10.0}) / 8);
    const auto line = [&](const vec3& from, const vec3& to, double width, double strength) {
        if (const auto ends = v.line(from, to))
            r.smooth_line(cut, p.level->colour, ends->first.x, ends->first.y, ends->second.x,
                          ends->second.y, width, strength);
    };
    // (Told by whole steps, so that the lines stand where a round number of the cluster does.)
    const auto before = [&](double at) { return static_cast<long>(std::floor(at / step)) - 1; };
    const auto after = [&](double at) { return static_cast<long>(std::ceil(at / step)) + 1; };
    const long x0 = before(low.x), x1 = after(high.x), y0 = before(low.y), y1 = after(high.y);
    if (p.level->form != grid::shape::squares)
        draw_round(r, cut, v, p, level);
    else
        for (long x = x0; x <= x1; ++x)
            line({x * step, y0 * step, level}, {x * step, y1 * step, level}, .75 * thin, .8);
    if (p.level->form == grid::shape::squares)
        for (long y = y0; y <= y1; ++y)
            line({x0 * step, y * step, level}, {x1 * step, y * step, level}, .75 * thin, .8);
    if (!p.level->uprights)
        return;
    for (const auto& s : p.systems) {
        const vec3 foot{s.at.x, s.at.y, level};
        if (std::abs(s.at.z - level) > 1e-6)
            line(s.at, foot, thin, 1);
        if (const auto at = v.at(foot))
            r.smooth_dot(cut, p.level->colour, at->x, at->y, 1.5 * thin * at->size);
    }
}

/// Draws the systems, the far ones first, `part` as strongly as they are and, seen `through`
/// something, none more faintly than its least, in a view that begins `up` units below the window's
/// top.
void draw_dots(render::renderer& r, const render::view& cut, const view& v, const picture& p,
               double part, bool through = false, double up = 0) {
    const falls seen_now(v, p.systems);
    // What is at the back of the cluster is drawn half as strong as what is at its front, or less.
    const double lost = 1 - std::pow(.5, v.from().depth);
    for (const auto i : seen_now.nearest | std::views::reverse) {
        const auto& s = *seen_now.places[i];
        const auto& system = p.systems[i];
        const double strength = std::max((1 - (1 - nearness(v, p, s.depth)) * lost) *
                                             system.strength * part,
                                         through ? system.least_through : 0),
                     radius = drawn_radius(v.in(), system, s);
        if (const auto& shown = system.picture; shown && shown->width > 0)
            r.smooth_picture(cut, *shown, s.x, s.y - up, 2 * radius,
                             2 * radius * shown->height / shown->width, strength);
        else
            r.smooth_dot(cut, system.colour, s.x, s.y - up, radius, strength);
    }
}

} // namespace

std::vector<light_seen> lights_in_sight(const view& v, const picture& p) {
    std::vector<light_seen> out;
    if (!p.lights)
        return out;
    const falls systems(v, p.systems);
    const double farthest =
        systems.nearest.empty() ? v.from().distance : systems.places[systems.nearest.back()]->depth;
    // (On a round shell about the place looked at that goes well past the cluster, slid as far as
    // it can be, and grows as the eye goes back, so that they fill the view from any distance.)
    const double off = .6 * v.from().distance + 2 * p.reach;
    for (const auto& light : p.lights->all) {
        const auto at = v.at(v.from().target + light.way * off);
        if (!at || at->depth <= farthest || !inside(v.in(), at->x, at->y))
            continue;
        const bool hidden = std::ranges::any_of(systems.nearest, [&](std::size_t i) {
            const auto& s = *systems.places[i];
            return std::hypot(s.x - at->x, s.y - at->y) < drawn_radius(v.in(), p.systems[i], s);
        });
        if (!hidden)
            out.push_back({*at, light.bright});
    }
    return out;
}

void draw_cluster(render::renderer& r, const view& v, const picture& p) {
    const auto cut = cut_to(v.in());
    if (p.lights)
        for (const auto& light : lights_in_sight(v, p))
            r.smooth_dot(cut, p.lights->colour, light.at.x, light.at.y,
                         (.4 + .5 * light.bright) * v.in().scale(), .3 + .5 * light.bright);
    draw_grid(r, cut, v, p);
    for (const auto& l : p.links) {
        const auto part = [&](double from, double to) {
            const auto way = l.to - l.from;
            if (const auto ends = v.line(l.from + way * from, l.from + way * to))
                r.smooth_line(cut, l.colour, ends->first.x, ends->first.y, ends->second.x,
                              ends->second.y, l.width);
        };
        if (!l.dashed) {
            part(0, 1);
            continue;
        }
        // (Dashes as long as the gaps, told in the cluster: they do not run along the line as the
        // map turns.)
        const double dash = std::max(p.reach, 1.0) * .04;
        const int dashes = std::clamp(
            static_cast<int>(std::lround(orbit_view::length(l.to - l.from) / (2 * dash))), 2, 64);
        for (int i = 0; i < dashes; ++i)
            part(2.0 * i / (2 * dashes - 1), (2.0 * i + 1) / (2 * dashes - 1));
    }
    draw_dots(r, cut, v, p, 1);
}

void draw_over(render::renderer& r, const view& v, const picture& p, int top, double dots) {
    if (top >= v.in().height)
        return;
    top = std::max(top, 0);
    auto cut = cut_to(v.in());
    cut.origin_y += top, cut.max_y -= top;
    for (const auto& l : p.links) {
        if (!l.course)
            continue;
        const auto ends = v.line(l.from, l.to);
        if (!ends)
            continue;
        double x0 = ends->first.x, y0 = ends->first.y, x1 = ends->second.x, y1 = ends->second.y;
        const double far = std::hypot(x1 - x0, y1 - y0);
        // (From the edge of the one dot to that of the other.)
        const auto room = [&](const vec3& end) {
            double most = 0;
            for (const auto& s : p.systems)
                if (orbit_view::length(s.at - end) < 1e-9)
                    if (const auto at = v.at(s.at))
                        most = std::max(most, drawn_radius(v.in(), s, *at));
            return most;
        };
        const double before = room(l.from), after = room(l.to);
        if (far <= before + after)
            continue;
        const double right = (x1 - x0) / far, down = (y1 - y0) / far;
        x0 += right * before, y0 += down * before, x1 -= right * after, y1 -= down * after;
        r.smooth_line(cut, l.colour, x0, y0 - top, x1, y1 - top, l.width);
    }
    draw_dots(r, cut, v, p, dots, true, top);
}

void draw_signs(render::renderer& r, const content::font& font, const view& v, const picture& p,
                name_places* kept) {
    const auto& in = v.in();
    const auto cut = cut_to(in);
    const double thin = in.scale();
    auto [places, nearest] = falls(v, p.systems);
    // How far each system goes from its place: its dot, or the box about it.
    std::vector<double> girth(p.systems.size());
    for (std::size_t i = 0; i < p.systems.size(); ++i)
        if (places[i])
            girth[i] = drawn_radius(in, p.systems[i], *places[i]);
    for (const auto& b : p.boxes) {
        const auto s = v.at(b.at);
        if (!s)
            continue;
        const auto line = [&](double x0, double y0, double x1, double y1) {
            r.smooth_line(cut, b.colour, s->x + x0, s->y + y0, s->x + x1, s->y + y1, thin);
        };
        if (b.cross) {
            line(-2 * b.half, 0, 2 * b.half, 0);
            line(0, -2 * b.half, 0, 2 * b.half);
            continue;
        }
        // (A box lies about its system's dot, however large that is drawn.)
        double h = b.half;
        for (std::size_t i = 0; i < p.systems.size(); ++i)
            if (places[i] && orbit_view::length(p.systems[i].at - b.at) < 1e-9)
                h = std::max(h, drawn_radius(in, p.systems[i], *places[i]) + 2 * thin),
                girth[i] = std::max(girth[i], h);
        line(-h, -h, h, -h);
        line(h, -h, h, h);
        line(h, h, -h, h);
        line(-h, h, -h, -h);
    }
    // The chosen system's name first, then those with a note, then the nearest's. Each has a list
    // of places by its system, the first the one where it belongs. It keeps the place it had in the
    // picture before for as long as no other name comes there, else it goes to the first that is
    // free; and it goes back when there is room to spare, so that it does not go to and fro. A name
    // that finds none is left out. A note never is: without a place for both it goes alone to one,
    // else it is written where it belongs, over what is there.
    std::ranges::stable_partition(nearest,
                                  [&](std::size_t i) { return !p.systems[i].note.empty(); });
    if (p.chosen)
        if (const auto c = std::ranges::find(nearest, *p.chosen); c != nearest.end())
            std::rotate(nearest.begin(), c, c + 1);
    std::erase_if(nearest, [&](std::size_t i) {
        return !inside(in, places[i]->x, places[i]->y) || (!p.names && p.systems[i].note.empty());
    });
    const int high = font.units(font.rows()), step = high + 2;
    /// The words of a system: its name, its note, or the one over the other.
    struct words {
        bool name = false, note = false;
    };
    struct spot {
        int middle = 0, top = 0;
        name_place at;
    };
    // Eight round the system, then up to six lines farther up and down, of which the first two are
    // still by it.
    constexpr int around = 8, near_by = 12, spots = 20;
    const auto spot_of = [&](std::size_t i, words w, int number) {
        const auto& s = *places[i];
        const int name_w = w.name ? r.text_width(font, p.systems[i].name) : 0,
                  note_w = w.note ? r.text_width(font, p.systems[i].note) : 0;
        const int wide = std::max(name_w, note_w), lines = w.name && w.note ? 2 : 1,
                  tall = (lines - 1) * step + high;
        const int x = static_cast<int>(std::lround(s.x)), y = static_cast<int>(std::lround(s.y));
        const int over = x + (p.names ? p.name_x : 0),
                  own = y + (p.names ? p.name_y + (w.name ? 0 : step) : 0),
                  across = 2 * y - own - tall;
        const int beside = static_cast<int>(std::lround(girth[i])) + wide / 2 +
                           static_cast<int>(std::ceil(4 * thin));
        // Where it belongs; on the other side of the system; beside it, right and left; the four
        // corners; then farther up and down, a line at a time.
        const std::array<std::pair<int, int>, around> round{{{over, own},
                                                             {over, across},
                                                             {x + beside, y - tall / 2},
                                                             {x - beside, y - tall / 2},
                                                             {x + beside, own},
                                                             {x - beside, own},
                                                             {x + beside, across},
                                                             {x - beside, across}}};
        const int far = (number - around) / 2 + 1;
        auto [middle, top] = number < 8
                                 ? round[static_cast<std::size_t>(number)]
                                 : std::pair{over, own + (number % 2 == 0 ? -far : far) * step};
        // (Kept inside the window at its edges.)
        middle = std::clamp(middle, wide / 2, std::max(wide / 2, in.width - (wide - wide / 2)));
        top = std::clamp(top, 0, std::max(0, in.height - tall));
        const double left = middle - wide / 2.0;
        return spot{
            middle, top, {left - 2 * thin, top - thin, left + wide + 2 * thin, top + tall + thin}};
    };
    struct written {
        std::size_t system = 0;
        words what;
        int number = -1; ///< of its place (-1: a note where it belongs, over what is there)
        spot where;
    };
    std::vector<written> all;
    const double room_to_spare = 16 * thin;
    const auto free = [&](std::size_t i, const name_place& at, double room) {
        const name_place wide{at.x0 - room, at.y0 - room, at.x1 + room, at.y1 + room};
        return std::ranges::none_of(
            all, [&](const written& w) { return w.system != i && w.where.at.meets(wide); });
    };
    // Whether a place away from where the name belongs is clear of the other systems, whose name it
    // would seem to be: of `part` of each, from its middle out.
    const auto clear = [&](std::size_t i, const name_place& at, double part = 1) {
        for (const auto j : nearest) {
            const auto& s = *places[j];
            const double g = girth[j] * part;
            if (j != i && at.meets({s.x - g, s.y - g, s.x + g, s.y + g}))
                return false;
        }
        return true;
    };
    // Where the names that have not been dealt with yet were: one that needs a new place leaves
    // them theirs if it can.
    std::vector<std::optional<name_place>> held(p.systems.size());
    // The first of the places from `first` to `last` that is free: with room about it too, which
    // will stay free for longer, or only clear, or neither.
    enum class care { none, clear, roomy };
    const auto found = [&](std::size_t i, words w, int first, int last, care taken) {
        for (int number = first; number < last; ++number)
            if (const auto to = spot_of(i, w, number);
                free(i, to.at, taken == care::roomy && number > 0 ? room_to_spare : 0) &&
                (taken == care::none ||
                 ((number == 0 || clear(i, to.at)) &&
                  std::ranges::none_of(held, [&](const auto& h) { return h && h->meets(to.at); }))))
                return std::optional<written>({i, w, number, to});
        return std::optional<written>{};
    };
    const auto put_first = [&](std::size_t i, words w) {
        // (By the system, though over another's dot, before one so far from it that nobody would
        // know whose name it is.)
        auto one = found(i, w, 0, near_by, care::roomy);
        if (!one)
            one = found(i, w, 0, near_by, care::clear);
        if (!one)
            one = found(i, w, 0, near_by, care::none);
        if (!one)
            one = found(i, w, near_by, spots, care::none);
        if (one)
            all.push_back(*one);
        return one.has_value();
    };
    const auto words_of = [&](std::size_t i) { return words{p.names, !p.systems[i].note.empty()}; };
    name_places none;
    auto& had = (kept ? *kept : none).number;
    had.resize(p.systems.size(), -1);
    const auto rank = [&](std::size_t i) {
        return p.chosen && i == *p.chosen ? 0 : p.systems[i].note.empty() ? 2 : 1;
    };
    for (const auto i : nearest)
        if (had[i] >= 0)
            held[i] = spot_of(i, words_of(i), had[i]).at;
    for (int of_rank = 0; of_rank < 3; ++of_rank) {
        std::vector<std::size_t> moved;
        for (const auto i : nearest) {
            if (rank(i) != of_rank)
                continue;
            if (had[i] >= 0)
                if (const auto to = spot_of(i, words_of(i), had[i]); free(i, to.at, 0)) {
                    all.push_back({i, words_of(i), had[i], to});
                    held[i].reset();
                    continue;
                }
            held[i].reset();
            moved.push_back(i);
        }
        for (const auto i : moved) {
            const auto w = words_of(i);
            if (put_first(i, w) || !w.note || (w.name && put_first(i, {false, true})))
                continue;
            all.push_back({i, {false, true}, -1, spot_of(i, {false, true}, 0)});
        }
    }
    std::ranges::fill(had, -1);
    for (auto& w : all) {
        const bool whole = w.what.name == p.names;
        if (whole && w.number > 0) {
            // (Home; else, where another system's middle has come under it, to a place with plenty
            // of room.)
            if (const auto to = spot_of(w.system, w.what, 0); free(w.system, to.at, room_to_spare))
                w.number = 0, w.where = to;
            else if (w.number >= near_by || !clear(w.system, w.where.at, .3))
                if (const auto one = found(w.system, w.what, 1, near_by, care::roomy))
                    w = *one;
        }
        if (whole)
            had[w.system] = w.number;
        const auto& system = p.systems[w.system];
        render::text_style style;
        if (w.what.name) {
            style.fg = system.name_colour;
            r.draw_text({}, font, style,
                        in.x + w.where.middle - r.text_width(font, system.name) / 2,
                        in.y + w.where.top, system.name);
        }
        if (w.what.note) {
            style.fg = system.note_colour;
            r.draw_text(cut, font, style, w.where.middle - r.text_width(font, system.note) / 2,
                        w.where.top + (w.what.name ? step : 0), system.note);
        }
    }
}

void draw(render::renderer& r, const content::font& font, const view& v, const picture& p) {
    draw_cluster(r, v, p);
    draw_signs(r, font, v, p);
}

motion::motion(const window& in, std::vector<vec3> places, bool turning, const start& from)
    : window_(in), places_(std::move(places)), extent_(extent_of(places_)),
      seconds_round_(from.seconds_round), turning_(turning) {
    eye_ = {extent_.middle, from.turn, from.tilt, 1, from.depth};
    fill_ = from.fill;
    if (fill_ && !places_.empty()) {
        // The upright it turns about is the one that serves the tilt it opens with best.
        const auto best = largest_fit(window_, eye_, places_, *fill_, true, false);
        for (int i = 0; i <= tilts; ++i) {
            auto tilted = best;
            tilted.tilt = least_tilt + (most_tilt - least_tilt) * i / tilts;
            tilted = largest_fit(window_, tilted, places_, *fill_, true, true);
            targets_.push_back(tilted.target);
        }
    } else
        targets_ = {extent_.middle}, usual_ = distance_to_fit(window_, eye_, places_, true);
    const auto first = fit_at(eye_.tilt);
    eye_.target = middle_ = first.target, eye_.distance = first.distance;
}

vec3 motion::target_at(double tilt) const {
    if (targets_.size() < 2)
        return targets_.front();
    const double at = std::clamp((tilt - least_tilt) / (most_tilt - least_tilt), 0.0, 1.0) * tilts;
    const auto low = std::min(static_cast<std::size_t>(at), targets_.size() - 2);
    return targets_[low] + (targets_[low + 1] - targets_[low]) * (at - static_cast<double>(low));
}

motion::fit motion::fit_at(double tilt) const {
    const auto target = target_at(tilt);
    if (!fill_ || places_.empty())
        return {target, usual_};
    return {target, least_distance(window_, {target, 0, tilt, 1}, places_, *fill_, true)};
}

void motion::settle() {
    const double off = orbit_view::length(aside_);
    if (nearer_ == 1 && off == 0)
        return;
    const bool near = std::abs(1 - nearer_) < .002;
    const bool beside = off > extent_.reach * .002;
    const double next = near ? 1 : std::min(nearer_ + (1 - nearer_) * .08, nearer_ * 1.03);
    // (The way to the side goes with the way nearer, and by itself where there is none.)
    const double left = !near ? (1 - next) / (1 - nearer_) : beside ? .92 : 0;
    eye_.distance *= next / nearer_;
    eye_.target = eye_.target - aside_ * (1 - left);
    aside_ = aside_ * left, nearer_ = next;
}

void motion::tick() {
    settle();
    if (goal_) {
        const double part = 1.0 / std::max(1, steps_);
        eye_.target = eye_.target + (goal_->target - eye_.target) * part;
        eye_.turn += short_way(goal_->turn - eye_.turn) * part;
        eye_.tilt += (goal_->tilt - eye_.tilt) * part;
        eye_.distance += (goal_->distance - eye_.distance) * part;
        if (--steps_ <= 0)
            eye_ = *goal_, goal_.reset();
        return;
    }
    if (waits_ > 0) {
        --waits_;
        return;
    }
    if (turning_ && !above())
        eye_.turn = std::fmod(eye_.turn + 360 / (seconds_round_ * ticks_a_second), 360.0);
}

void motion::wait() {
    waits_ = wait_after_push;
}

void motion::leave_above() {
    // (The view from above is nearer than one that turns can be, and on the way to it or from it
    // the eye is somewhere between. Left there for a turn or a tilt, it goes little by little to
    // where the player had it: as near, and as far along, as before the view from above.)
    if (const auto& back = before_ ? before_ : goal_; fill_ && back) {
        const auto had = fit_at(back->tilt), usual = fit_at(eye_.tilt);
        nearer_ = eye_.distance / (usual.distance * (back->distance / had.distance));
        aside_ = eye_.target - (usual.target + (back->target - had.target));
    }
    before_.reset();
    goal_.reset();
}

void motion::push(double right, double down) {
    leave_above();
    wait();
    eye_.turn = std::fmod(eye_.turn + right, 360.0);
    const auto before = fit_at(eye_.tilt);
    eye_.tilt = std::clamp(eye_.tilt + down, least_tilt, most_tilt);
    const auto after = fit_at(eye_.tilt);
    eye_.distance *= after.distance / before.distance;
    eye_.target = eye_.target + (after.target - before.target);
}

void motion::drag(double right, double down) {
    const double degrees = 270.0 / window_.width; // (across the window: three quarters of a turn)
    push(right * degrees, down * degrees * .8);
}

void motion::slide(double right, double down) {
    if (goal_)
        eye_ = *goal_, goal_.reset();
    wait();
    // (What is at the place looked at goes as far as the pointer does.)
    const auto o = orbit_of(eye_);
    orbit_view::lens lens;
    lens.width = window_.width;
    const double along = eye_.distance / lens.focal();
    eye_.target =
        eye_.target - o.right() * (right * along) + o.up() * (down * along / window_.squash);
    const auto middle = fit_at(eye_.tilt).target, off = eye_.target - middle;
    if (const double far = orbit_view::length(off); far > extent_.reach)
        eye_.target = middle + off * (extent_.reach / far);
}

void motion::zoom(double by) {
    if (goal_)
        eye_ = *goal_, goal_.reset();
    const double fitted = fit_at(eye_.tilt).distance;
    eye_.distance = std::clamp(eye_.distance * by, fitted * least_zoom, fitted * most_zoom);
}

void motion::go_above() {
    steps_ = ticks_to_above;
    if (before_) {
        goal_ = *before_;
        before_.reset();
        return;
    }
    // (Pressed on the way back, it goes back to where that way was going.)
    before_ = goal_ ? *goal_ : eye_;
    // (Left a moment ago: it goes back to where that was going.)
    before_->distance /= nearer_, before_->target = before_->target - aside_;
    nearer_ = 1, aside_ = {};
    camera above{fit_at(most_tilt).target, 0, most_tilt, 1, eye_.depth};
    if (fill_)
        above = largest_fit(window_, above, places_, *fill_, false, false);
    else
        above.distance = distance_to_fit(window_, above, places_, false);
    goal_ = above;
}

} // namespace starspeed::games::screens::star_map
