#include "games/common/screens/star_map_view.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <numeric>

namespace starspeed::games::screens::star_map {

namespace {

constexpr double ticks_a_second = 70;
constexpr int wait_after_push = 70; ///< ticks the turn by itself waits after the map was pushed
constexpr int ticks_to_above = 28;  ///< and that the way to the view from above takes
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
                std::clamp(camera_.distance / p->depth, .5, 2.5)};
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

void draw(render::renderer& r, const content::font& font, const view& v, const picture& p) {
    const auto& in = v.in();
    render::view cut;
    cut.origin_x = in.x, cut.origin_y = in.y;
    cut.max_x = in.width - 1, cut.max_y = in.height - 1;
    const double thin = in.scale();
    for (const auto& l : p.links)
        if (const auto ends = v.line(l.from, l.to))
            r.smooth_line(cut, l.colour, ends->first.x, ends->first.y, ends->second.x,
                          ends->second.y, l.width);
    std::vector<std::optional<seen>> places;
    places.reserve(p.systems.size());
    for (const auto& s : p.systems)
        places.push_back(v.at(s.at));
    std::vector<std::size_t> nearest(p.systems.size());
    std::iota(nearest.begin(), nearest.end(), std::size_t{0});
    std::erase_if(nearest, [&](std::size_t i) { return !places[i]; });
    std::ranges::stable_sort(nearest, {}, [&](std::size_t i) { return places[i]->depth; });
    // What is at the back of the cluster is drawn half as strong as what is at its front.
    const double front = v.from().distance - p.reach;
    for (auto i = nearest.rbegin(); i != nearest.rend(); ++i) {
        const auto& s = *places[*i];
        const double back = std::clamp((s.depth - front) / (2 * std::max(p.reach, 1e-6)), 0.0, 1.0);
        r.smooth_dot(cut, p.systems[*i].colour, s.x, s.y, p.systems[*i].radius * s.size,
                     1 - back / 2);
    }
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
                h = std::max(h, p.systems[i].radius * places[i]->size + 2 * thin);
        line(-h, -h, h, -h);
        line(h, -h, h, h);
        line(h, h, -h, h);
        line(-h, h, -h, -h);
    }
    if (!p.names)
        return;
    // The chosen system's name first, then the nearest's: one that would lie over another is left
    // out.
    if (p.chosen)
        if (const auto c = std::ranges::find(nearest, *p.chosen); c != nearest.end())
            std::rotate(nearest.begin(), c, c + 1);
    std::vector<name_place> taken;
    const int high = font.units(font.rows());
    for (const auto i : nearest) {
        const auto& s = *places[i];
        if (!inside(in, s.x, s.y))
            continue;
        const auto& system = p.systems[i];
        const int w = r.text_width(font, system.name);
        // (Kept inside the window at its edges.)
        const int x = std::clamp(static_cast<int>(std::lround(s.x)) + p.name_x - w / 2, 0,
                                 std::max(0, in.width - w));
        const int y = std::clamp(static_cast<int>(std::lround(s.y)) + p.name_y, 0,
                                 std::max(0, in.height - high));
        const name_place at{x - 2 * thin, y - thin, x + w + 2 * thin, y + high + thin};
        if (std::ranges::any_of(taken, [&](const name_place& t) { return t.meets(at); }))
            continue;
        taken.push_back(at);
        render::text_style style;
        style.fg = system.name_colour;
        r.draw_text({}, font, style, in.x + x, in.y + y, system.name);
    }
}

motion::motion(const window& in, std::vector<vec3> places, bool turning)
    : window_(in), places_(std::move(places)), extent_(extent_of(places_)), turning_(turning) {
    eye_ = {extent_.middle, first_turn, first_tilt, 1};
    fitted_ = eye_.distance = distance_to_fit(window_, eye_, places_, true);
}

void motion::tick() {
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
        eye_.turn = std::fmod(eye_.turn + 360 / (seconds_round * ticks_a_second), 360.0);
}

void motion::wait() {
    waits_ = wait_after_push;
}

void motion::leave_above() {
    before_.reset();
    goal_.reset();
}

void motion::push(double right, double down) {
    leave_above();
    wait();
    eye_.turn = std::fmod(eye_.turn + right, 360.0);
    eye_.tilt = std::clamp(eye_.tilt + down, least_tilt, most_tilt);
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
    const auto off = eye_.target - extent_.middle;
    if (const double far = orbit_view::length(off); far > extent_.reach)
        eye_.target = extent_.middle + off * (extent_.reach / far);
}

void motion::zoom(double by) {
    if (goal_)
        eye_ = *goal_, goal_.reset();
    eye_.distance = std::clamp(eye_.distance * by, fitted_ * least_zoom, fitted_ * most_zoom);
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
    camera above{extent_.middle, 0, most_tilt, 1};
    above.distance = distance_to_fit(window_, above, places_, false);
    goal_ = above;
}

} // namespace starspeed::games::screens::star_map
