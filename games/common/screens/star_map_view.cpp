#include "games/common/screens/star_map_view.h"

#include <algorithm>
#include <cmath>
#include <ranges>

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
    for (long x = x0; x <= x1; ++x)
        line({x * step, y0 * step, low.z}, {x * step, y1 * step, low.z}, .75 * thin, .8);
    for (long y = y0; y <= y1; ++y)
        line({x0 * step, y * step, low.z}, {x1 * step, y * step, low.z}, .75 * thin, .8);
    if (!p.level->uprights)
        return;
    for (const auto& s : p.systems) {
        const vec3 foot{s.at.x, s.at.y, low.z};
        if (s.at.z - low.z > 1e-6)
            line(s.at, foot, thin, 1);
        if (const auto at = v.at(foot))
            r.smooth_dot(cut, p.level->colour, at->x, at->y, 1.5 * thin * at->size);
    }
}

} // namespace

void draw_cluster(render::renderer& r, const view& v, const picture& p) {
    const auto cut = cut_to(v.in());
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
    const falls seen_now(v, p.systems);
    // What is at the back of the cluster is drawn half as strong as what is at its front.
    const double front = v.from().distance - p.reach;
    for (const auto i : seen_now.nearest | std::views::reverse) {
        const auto& s = *seen_now.places[i];
        const auto& system = p.systems[i];
        const double back = std::clamp((s.depth - front) / (2 * std::max(p.reach, 1e-6)), 0.0, 1.0);
        const double strength = (1 - back / 2) * system.strength,
                     radius = drawn_radius(v.in(), system, s);
        if (const auto& shown = system.picture; shown && shown->width > 0)
            r.smooth_picture(cut, *shown, s.x, s.y, 2 * radius,
                             2 * radius * shown->height / shown->width, strength);
        else
            r.smooth_dot(cut, system.colour, s.x, s.y, radius, strength);
    }
}

void draw_signs(render::renderer& r, const content::font& font, const view& v, const picture& p) {
    const auto& in = v.in();
    const auto cut = cut_to(in);
    const double thin = in.scale();
    auto [places, nearest] = falls(v, p.systems);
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
                h = std::max(h, drawn_radius(in, p.systems[i], *places[i]) + 2 * thin);
        line(-h, -h, h, -h);
        line(h, -h, h, h);
        line(h, h, -h, h);
        line(-h, h, -h, -h);
    }
    // The chosen system's name first, then those with a note, then the nearest's: a name that would
    // lie over another is left out. A note never is: it goes with its name to the first place that
    // is free, else alone to one, else it is written where it belongs, over what is there.
    std::ranges::stable_partition(nearest,
                                  [&](std::size_t i) { return !p.systems[i].note.empty(); });
    if (p.chosen)
        if (const auto c = std::ranges::find(nearest, *p.chosen); c != nearest.end())
            std::rotate(nearest.begin(), c, c + 1);
    std::vector<name_place> taken;
    const int high = font.units(font.rows()), step = high + 2;
    for (const auto i : nearest) {
        const auto& s = *places[i];
        const auto& system = p.systems[i];
        const bool noted = !system.note.empty();
        if (!inside(in, s.x, s.y) || (!p.names && !noted))
            continue;
        const int name_w = p.names ? r.text_width(font, system.name) : 0,
                  note_w = noted ? r.text_width(font, system.note) : 0;
        const int x = static_cast<int>(std::lround(s.x)), y = static_cast<int>(std::lround(s.y));
        const int off_x = p.names ? p.name_x : 0, off_y = p.names ? p.name_y : 0;
        // Writes the name, the note or both about `middle` from `top` down, kept inside the window
        // at its edges; false if they would lie over another (unless `over`).
        const auto write = [&](bool name, bool note, int middle, int top, bool over) {
            const int w = std::max(name ? name_w : 0, note ? note_w : 0);
            const int lines = static_cast<int>(name) + static_cast<int>(note);
            middle = std::clamp(middle, w / 2, std::max(w / 2, in.width - (w - w / 2)));
            top = std::clamp(top, 0, std::max(0, in.height - high - (lines - 1) * step));
            const double left = middle - w / 2.0;
            const name_place at{left - 2 * thin, top - thin, left + w + 2 * thin,
                                top + (lines - 1) * step + high + thin};
            if (!over &&
                std::ranges::any_of(taken, [&](const name_place& t) { return t.meets(at); }))
                return false;
            taken.push_back(at);
            render::text_style style;
            if (name) {
                style.fg = system.name_colour;
                r.draw_text({}, font, style, in.x + middle - name_w / 2, in.y + top, system.name);
            }
            if (note) {
                style.fg = system.note_colour;
                r.draw_text(cut, font, style, middle - note_w / 2, top + (name ? step : 0),
                            system.note);
            }
            return true;
        };
        if (!noted) {
            write(true, false, x + off_x, y + off_y, false);
            continue;
        }
        const auto placed = [&](bool name) {
            const int w = std::max(name ? name_w : 0, note_w), lines = name ? 2 : 1;
            const int tall = (lines - 1) * step + high;
            // (Where it belongs; on the other side of the system; beside it; then farther up and
            // down, a line at a time.)
            const int own = y + off_y + (name || !p.names ? 0 : step);
            const int beside = static_cast<int>(std::lround(drawn_radius(in, system, s))) + w / 2 +
                               static_cast<int>(std::ceil(4 * thin));
            if (write(name, true, x + off_x, own, false) ||
                write(name, true, x + off_x, 2 * y - own - tall, false) ||
                write(name, true, x + beside, y - tall / 2, false) ||
                write(name, true, x - beside, y - tall / 2, false))
                return true;
            for (int far = 1; far <= 6; ++far)
                if (write(name, true, x + off_x, own - far * step, false) ||
                    write(name, true, x + off_x, own + far * step, false))
                    return true;
            return false;
        };
        if ((!p.names || !placed(true)) && !placed(false))
            write(false, true, x + off_x, y + off_y + (p.names ? step : 0), true);
    }
}

void draw(render::renderer& r, const content::font& font, const view& v, const picture& p) {
    draw_cluster(r, v, p);
    draw_signs(r, font, v, p);
}

motion::motion(const window& in, std::vector<vec3> places, bool turning, const start& from)
    : window_(in), places_(std::move(places)), extent_(extent_of(places_)),
      seconds_round_(from.seconds_round), turning_(turning) {
    eye_ = {extent_.middle, from.turn, from.tilt, 1};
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
        eye_.turn = std::fmod(eye_.turn + 360 / (seconds_round_ * ticks_a_second), 360.0);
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
