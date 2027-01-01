#include "games/wide/present/surface_looks.h"

#include "games/wide/present/mesh_pose.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <numbers>
#include <optional>
#include <queue>
#include <tuple>
#include <utility>

namespace starspeed::games::present {

namespace {

using vec3 = std::array<double, 3>;

double dot(const vec3& a, const vec3& b) {
    return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
}
vec3 minus(const vec3& a, const vec3& b) {
    return {a[0] - b[0], a[1] - b[1], a[2] - b[2]};
}
vec3 crossed(const vec3& a, const vec3& b) {
    return {a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]};
}
/// `a` of length 1 (as it is where it has none).
vec3 unit(vec3 a) {
    const double length = std::sqrt(dot(a, a));
    if (length > 0)
        for (auto& c : a)
            c /= length;
    return a;
}
/// A place or a way told to the right, ahead and up, in the model's own axes (x right, y up, z
/// astern).
vec3 on_model(const std::array<float, 3>& told) {
    return {told[0], told[2], -static_cast<double>(told[1])};
}

constexpr vec3 ahead{0, 0, -1}, right{1, 0, 0}, up{0, 1, 0};

vec3 place_of(const render::gpu_vertex& p) {
    return {p.x, p.y, p.z};
}

/// A triangle's corners and the way it faces (of length 1, or none).
struct face {
    std::array<vec3, 3> p{};
    vec3 n{};
    vec3 middle() const {
        vec3 m{};
        for (const auto& c : p)
            for (std::size_t k = 0; k < 3; ++k)
                m[k] += c[k] / 3;
        return m;
    }
};
face face_of(const mesh_model::part& part, std::size_t first) {
    face f;
    vec3 facing{};
    for (std::size_t n = 0; n < 3; ++n) {
        const auto& v = part.points[part.indices[first + n]];
        f.p[n] = place_of(v);
        facing = {facing[0] + v.nx, facing[1] + v.ny, facing[2] + v.nz};
    }
    f.n = unit(crossed(minus(f.p[1], f.p[0]), minus(f.p[2], f.p[0])));
    // (Turned to face the way its points' normals do.)
    if (dot(f.n, facing) < 0)
        for (auto& c : f.n)
            c = -c;
    return f;
}

bool well_formed(const mesh_model::part& part) {
    return !part.indices.empty() && part.indices.size() % 3 == 0 &&
           std::ranges::all_of(part.indices, [&](auto i) { return i < part.points.size(); });
}

/// Triangles of a part that follow each other in it and are of one kind: their first indices.
struct face_run {
    int kind = 0;
    std::vector<std::size_t> firsts;
};
/// Adds the triangle at `first` to `runs`: to the last of them where that is of its kind.
void add_to(std::vector<face_run>& runs, int kind, std::size_t first) {
    if (runs.empty() || runs.back().kind != kind)
        runs.push_back({kind, {}});
    runs.back().firsts.push_back(first);
}

/// The triangles of `from` whose first indices are `firsts`, as a part of its own.
mesh_model::part taken(const mesh_model::part& from, const std::vector<std::size_t>& firsts) {
    mesh_model::part out;
    static_cast<render::surface&>(out) = from;
    out.texture = from.texture;
    out.cutoff = from.cutoff;
    out.glow = from.glow;
    out.raised = from.raised;
    out.pattern = from.pattern, out.mark = from.mark;
    out.lay = from.lay, out.strength = from.strength;
    out.hold = from.hold;
    std::map<std::uint32_t, std::uint32_t> kept;
    for (const auto first : firsts) {
        if (!from.faces.empty())
            out.faces.push_back(from.faces[first / 3]);
        for (std::size_t n = 0; n < 3; ++n) {
            const auto index = from.indices[first + n];
            const auto [at, added] =
                kept.try_emplace(index, static_cast<std::uint32_t>(out.points.size()));
            if (added) {
                out.points.push_back(from.points[index]);
                if (!from.holds.empty())
                    out.holds.push_back(from.holds[index]);
                if (!from.shifts.empty())
                    out.shifts.push_back(from.shifts[index]);
            }
            out.indices.push_back(at->second);
        }
    }
    return out;
}

/// A marking placed on the model: the point `p` is at `(p . across + at_across, p . down +
/// at_down)` of its picture.
struct placed_mark {
    int pattern = -1;
    vec3 at{}, facing{}, across{}, down{};
    double at_across = 0, at_down = 0, reach = 0;
    const std::vector<std::string>* parts = nullptr;

    std::array<double, 2> on(const vec3& p) const {
        return {dot(p, across) + at_across, dot(p, down) + at_down};
    }
    bool takes(const mesh_model::part& part) const {
        return !part.lamp && part.texture < 0 &&
               (parts->empty() || std::ranges::find(*parts, part.material) != parts->end());
    }
    /// Whether some of it falls on `f`, by more than an edge.
    bool falls_on(const face& f) const {
        const double turned = dot(f.n, facing);
        if (turned < 0.5 || std::abs(dot(minus(f.p[0], at), f.n) / turned) > reach)
            return false;
        std::array<std::array<double, 2>, 3> t{};
        for (std::size_t n = 0; n < 3; ++n)
            t[n] = on(f.p[n]);
        const std::array<std::array<double, 2>, 4> square{{{0, 0}, {1, 0}, {1, 1}, {0, 1}}};
        // (Apart where a line along an edge of either has them on its two sides.)
        const auto apart = [&](double ax, double ay) {
            double a_lo = 1e300, a_hi = -1e300, b_lo = 1e300, b_hi = -1e300;
            for (const auto& c : t) {
                const double v = c[0] * ax + c[1] * ay;
                a_lo = std::min(a_lo, v), a_hi = std::max(a_hi, v);
            }
            for (const auto& c : square) {
                const double v = c[0] * ax + c[1] * ay;
                b_lo = std::min(b_lo, v), b_hi = std::max(b_hi, v);
            }
            const double slack = 1e-6 * (std::abs(ax) + std::abs(ay));
            return a_hi <= b_lo + slack || b_hi <= a_lo + slack;
        };
        if (apart(1, 0) || apart(0, 1))
            return false;
        for (std::size_t n = 0; n < 3; ++n) {
            const auto& a = t[n];
            const auto& b = t[(n + 1) % 3];
            if (apart(a[1] - b[1], b[0] - a[0]))
                return false;
        }
        return true;
    }
};

/// The part of the flat shape `of` where `value`, even across it, is not below nothing.
template <class Value> std::vector<vec3> cut_where(const std::vector<vec3>& of, Value&& value) {
    std::vector<vec3> kept;
    for (std::size_t n = 0; n < of.size(); ++n) {
        const auto &from = of[n], &to = of[(n + 1) % of.size()];
        const double a = value(from), b = value(to);
        if (a >= 0)
            kept.push_back(from);
        if ((a >= 0) != (b >= 0)) {
            const double k = a / (a - b);
            vec3 between{};
            for (std::size_t c = 0; c < 3; ++c)
                between[c] = from[c] + k * (to[c] - from[c]);
            kept.push_back(between);
        }
    }
    return kept;
}

/// Whether the squares of two markings lie over each other on the face `f`, by more than an edge.
bool lie_over_each_other(const placed_mark& a, const placed_mark& b, const face& f) {
    std::vector<vec3> left(f.p.begin(), f.p.end());
    // (Pulled in a little, so that two side by side do not.)
    constexpr double edge = 1e-4;
    for (const auto* mark : {&a, &b})
        for (std::size_t k = 0; k < 2; ++k) {
            left = cut_where(left, [&](const vec3& p) { return mark->on(p)[k] - edge; });
            left = cut_where(left, [&](const vec3& p) { return 1 - edge - mark->on(p)[k]; });
        }
    return left.size() > 2;
}

/// Cuts the faces that several markings fall on beside each other, until each has one alone. A cut
/// halves an edge of the model and with it every triangle that has it, so that no corner is left
/// against the middle of another's edge; the second half of a triangle comes right after the first
/// in its part, so the faces keep their order.
class face_cutter {
public:
    /// `rig` is what holds the parts' points (null: nothing does).
    face_cutter(std::vector<mesh_model::part>& parts, const std::vector<placed_mark>& marks,
                mesh_rig* rig)
        : parts_(parts), marks_(marks), rig_(rig) {}

    void run() {
        for (std::size_t p = 0; p < parts_.size(); ++p)
            if (!parts_[p].lamp && well_formed(parts_[p]))
                for (std::size_t t = 0; t < parts_[p].indices.size(); t += 3)
                    look_at({p, t});
        if (waiting_.empty())
            return;
        after_.resize(parts_.size());
        for (std::size_t p = 0; p < parts_.size(); ++p) {
            if (parts_[p].lamp || !well_formed(parts_[p]))
                continue;
            for (std::size_t t = 0; t < parts_[p].indices.size(); t += 3) {
                after_[p].push_back(t + 3);
                for (std::size_t n = 0; n < 3; ++n)
                    with_[edge_of({p, t}, n)].push_back({p, t});
            }
        }
        while (!waiting_.empty() && added_ < most_added) {
            const auto next = waiting_.top();
            waiting_.pop();
            // (It may have been cut since, from another's edge.)
            if (const auto n = to_cut(next.of); n && length_of(next.of, *n) == next.length)
                cut(edge_of(next.of, *n));
        }
        in_order();
    }

private:
    using place = std::array<float, 3>;
    using edge = std::array<place, 2>;
    struct triangle {
        std::size_t part = 0, first = 0; ///< the first of its indices
    };
    struct wait {
        double length = 0;
        triangle of;
        bool operator<(const wait& o) const {
            // (The longest edge first; of two as long, the first in the model.)
            return std::tuple(length, o.of.part, o.of.first) <
                   std::tuple(o.length, of.part, of.first);
        }
    };
    /// The most triangles a model is given more than its file has, and how small a piece of a
    /// marking's longer side an edge is still cut (markings that touch are never quite apart).
    static constexpr int most_added = 1024;
    static constexpr double least_edge = 1.0 / 16;

    const render::gpu_vertex& corner(triangle t, std::size_t n) const {
        const auto& part = parts_[t.part];
        return part.points[part.indices[t.first + n % 3]];
    }
    edge edge_of(triangle t, std::size_t n) const {
        const auto &p = corner(t, n), &q = corner(t, n + 1);
        const place a{p.x, p.y, p.z}, b{q.x, q.y, q.z};
        return a < b ? edge{a, b} : edge{b, a};
    }
    double length_of(triangle t, std::size_t n) const {
        const auto way = minus(place_of(corner(t, n + 1)), place_of(corner(t, n)));
        return std::sqrt(dot(way, way));
    }

    /// The longest edge of a face with two markings that a cut can part (none: it needs no cut).
    std::optional<std::size_t> to_cut(triangle t) const {
        const auto& part = parts_[t.part];
        const auto f = face_of(part, t.first);
        double least = 0;
        std::vector<const placed_mark*> on;
        for (const auto& mark : marks_) {
            if (!mark.takes(part) || !mark.falls_on(f))
                continue;
            for (const auto* other : on)
                if (!lie_over_each_other(*other, mark, f)) {
                    const double small = std::min(other->reach, mark.reach) * least_edge;
                    least = least > 0 ? std::min(least, small) : small;
                }
            on.push_back(&mark);
        }
        if (!(least > 0))
            return {};
        std::size_t longest = 0;
        for (std::size_t n = 1; n < 3; ++n)
            if (length_of(t, n) > length_of(t, longest))
                longest = n;
        return length_of(t, longest) > least ? std::optional(longest) : std::nullopt;
    }
    void look_at(triangle t) {
        if (const auto n = to_cut(t))
            waiting_.push({length_of(t, *n), t});
    }

    void cut(const edge& at) {
        // (Taken out: no triangle has it once it is cut.)
        const auto had = with_.extract(at);
        if (had.empty())
            return;
        for (const auto t : had.mapped())
            for (std::size_t n = 0; n < 3; ++n) {
                if (edge_of(t, n) != at)
                    continue;
                auto& part = parts_[t.part];
                const auto p = corner(t, n), q = corner(t, n + 1);
                const auto half = [](float x, float y) { return (x + y) / 2; };
                const auto m = static_cast<std::uint32_t>(part.points.size());
                part.points.push_back({half(p.x, q.x), half(p.y, q.y), half(p.z, q.z),
                                       half(p.nx, q.nx), half(p.ny, q.ny), half(p.nz, q.nz),
                                       half(p.u, q.u), half(p.v, q.v), half(p.s, q.s),
                                       half(p.t, q.t)});
                if (!part.holds.empty() && rig_)
                    part.holds.push_back(
                        rig_->between(part.holds[part.indices[t.first + n]],
                                      part.holds[part.indices[t.first + (n + 1) % 3]]));
                if (!part.shifts.empty() && rig_)
                    part.shifts.push_back(
                        rig_->shifted_between(part.shifts[part.indices[t.first + n]],
                                              part.shifts[part.indices[t.first + (n + 1) % 3]]));
                const auto j = part.indices[t.first + (n + 1) % 3];
                const auto k = part.indices[t.first + (n + 2) % 3];
                const triangle second{t.part, part.indices.size()};
                part.indices[t.first + (n + 1) % 3] = m;
                part.indices.insert(part.indices.end(), {m, j, k});
                if (!part.faces.empty())
                    part.faces.push_back(std::array(part.faces[t.first / 3]));
                auto& after = after_[t.part];
                after.push_back(after[t.first / 3]);
                after[t.first / 3] = second.first;
                for (const auto piece : {t, second}) {
                    for (std::size_t side = 0; side < 3; ++side)
                        with_[edge_of(piece, side)].push_back(piece);
                    look_at(piece);
                }
                ++added_;
                break;
            }
    }

    /// Puts each part's triangles in their order.
    void in_order() {
        for (std::size_t p = 0; p < parts_.size(); ++p) {
            auto& had = parts_[p].indices;
            if (after_[p].empty() || added_ == 0)
                continue;
            std::vector<std::uint32_t> now;
            now.reserve(had.size());
            auto& faces = parts_[p].faces;
            std::vector<std::array<float, 4>> faces_now;
            faces_now.reserve(faces.size());
            for (std::size_t t = 0; now.size() < had.size(); t = after_[p][t / 3]) {
                now.insert(now.end(), {had[t], had[t + 1], had[t + 2]});
                if (!faces.empty())
                    faces_now.push_back(faces[t / 3]);
            }
            had = std::move(now);
            faces = std::move(faces_now);
        }
    }

    std::vector<mesh_model::part>& parts_;
    const std::vector<placed_mark>& marks_;
    mesh_rig* rig_;
    std::priority_queue<wait> waiting_;
    std::map<edge, std::vector<triangle>> with_;  ///< the triangles with an edge (or that had it)
    std::vector<std::vector<std::size_t>> after_; ///< by a part's triangle, the one after it
    int added_ = 0;
};

/// The model's patterns, each once.
int pattern_number(mesh_model& model, const std::shared_ptr<const render::pattern>& p) {
    const auto at = std::ranges::find(model.patterns, p);
    if (at != model.patterns.end())
        return static_cast<int>(at - model.patterns.begin());
    model.patterns.push_back(p);
    return static_cast<int>(model.patterns.size()) - 1;
}

/// Gives each face of `part` places of its own on the pattern, `size` units of the model a repeat.
void lay_on_faces(mesh_model::part& part, const supply::texture_look& look, double size) {
    const double angle = look.turn * std::numbers::pi / 180;
    const double c = std::cos(angle), s = std::sin(angle);
    std::vector<render::gpu_vertex> points;
    std::vector<std::uint32_t> holds, shifts;
    std::vector<std::uint32_t> indices;
    points.reserve(part.indices.size());
    std::map<std::tuple<std::uint32_t, float, float>, std::uint32_t> kept;
    for (std::size_t t = 0; t + 2 < part.indices.size(); t += 3) {
        const auto f = face_of(part, t);
        // (Along the model's length as the length itself has it, not the face, so that the faces
        // about a hull agree; a face that leans more than half way to the bow or the stern would
        // stretch it too far.)
        vec3 along = ahead, across{};
        if (std::abs(dot(f.n, ahead)) < 0.75) {
            across = unit(crossed(ahead, f.n));
        } else {
            along = right, across = {-up[0], -up[1], -up[2]};
            if (dot(f.n, ahead) > 0)
                along = {-1, 0, 0};
        }
        for (std::size_t n = 0; n < 3; ++n) {
            const auto index = part.indices[t + n];
            const double a = dot(f.p[n], along) / size, b = dot(f.p[n], across) / size;
            const auto u = static_cast<float>(a * c + b * s + look.shift[0]);
            const auto v = static_cast<float>(b * c - a * s + look.shift[1]);
            const auto [at, added] =
                kept.try_emplace({index, u, v}, static_cast<std::uint32_t>(points.size()));
            if (added) {
                auto p = part.points[index];
                p.s = u, p.t = v;
                points.push_back(p);
                if (!part.holds.empty())
                    holds.push_back(part.holds[index]);
                if (!part.shifts.empty())
                    shifts.push_back(part.shifts[index]);
            }
            indices.push_back(at->second);
        }
    }
    part.points = std::move(points);
    part.holds = std::move(holds);
    part.shifts = std::move(shifts);
    part.indices = std::move(indices);
}

/// Lays the texture `look` names on `part`.
void lay(mesh_model& model, mesh_model::part& part, const supply::texture_look& look, float scale,
         const texture_source& find) {
    using way = supply::texture_look::way;
    if (look.texture.empty() || part.lamp || !well_formed(part))
        return;
    const auto found = find(look.texture);
    if (!found.pattern || found.pattern->what == render::pattern::kind::mark)
        return;
    const auto lay = look.lay.value_or(found.pattern->round ? way::round : way::faces);
    const bool round = lay == way::round || lay == way::sun;
    if (round != found.pattern->round || (model.ball && !round))
        return;
    const bool on_run = !part.run.empty() || model.ball.has_value();
    part.pattern = pattern_number(model, found.pattern);
    const int strength =
        look.strength.value_or(on_run ? supply::usual_strength_on_run : supply::usual_strength);
    part.strength =
        static_cast<float>(on_run ? strength : std::min(strength, supply::most_strength_on_plain)) /
        100.0f;
    if (round) {
        part.lay = lay == way::sun ? render::pattern_lay::sun : render::pattern_lay::round;
        part.gives_light = lay == way::sun;
        return;
    }
    if (lay == way::file)
        return; // (the points have the file's places: see `dress_model`)
    lay_on_faces(part, look, std::max(1e-6, static_cast<double>(look.size.value_or(found.size)) * scale));
}

} // namespace

dressed dress_model(mesh_model& model, const model_dress& dress, float scale,
                    const texture_source& find) {
    dressed out;
    out.marked.assign(dress.marks.size(), 0);
    out.shown.assign(dress.marks.size(), 0);
    out.areas.assign(dress.areas.size(), 0);
    if (dress.empty())
        return out;
    const auto look_of = [&](const std::string& material) -> const supply::texture_look* {
        auto at = dress.parts.find(material);
        if (at == dress.parts.end())
            at = dress.parts.find(supply::all_parts);
        return at == dress.parts.end() ? nullptr : &at->second;
    };
    if (model.ball) {
        // (A ball has one part, painted from its picture.)
        if (const auto* look = look_of(supply::all_parts))
            for (auto& part : model.parts)
                lay(model, part, *look, scale, find);
        return out;
    }
    // (Where the file has each point on a texture, kept for a pattern laid so: a marking takes the
    // place of `u` and `v`.)
    for (auto& part : model.parts)
        for (auto& p : part.points)
            p.s = p.u, p.t = p.v;
    // The pieces of parts that look otherwise. (The faces keep the file's order, here and below: of
    // two in one place, as the sides of a plate are, the first is the one seen.)
    std::vector<mesh_model::part> parts;
    std::vector<const supply::texture_look*> looks;
    for (auto& part : model.parts) {
        const auto* usual = part.lamp ? nullptr : look_of(part.material);
        std::vector<face_run> in_area; // (the kind: its number and 1; 0: in none)
        if (!part.lamp && well_formed(part))
            for (std::size_t t = 0; t < part.indices.size(); t += 3) {
                const auto m = face_of(part, t).middle();
                std::size_t in = 0;
                for (std::size_t a = 0; a < dress.areas.size() && !in; ++a) {
                    const auto& area = dress.areas[a];
                    if (area.part != part.material && area.part != supply::all_parts)
                        continue;
                    const std::array<double, 3> told{m[0] / scale, -m[2] / scale, m[1] / scale};
                    bool inside = true;
                    for (std::size_t k = 0; k < 3; ++k)
                        inside = inside && told[k] >= area.min[k] && told[k] <= area.max[k];
                    if (inside)
                        in = a + 1, ++out.areas[a];
                }
                add_to(in_area, static_cast<int>(in), t);
            }
        if (in_area.size() <= 1 && (in_area.empty() || in_area.front().kind == 0)) {
            parts.push_back(std::move(part));
            looks.push_back(usual);
            continue;
        }
        for (const auto& [area, firsts] : in_area) {
            parts.push_back(taken(part, firsts));
            looks.push_back(area ? &dress.areas[static_cast<std::size_t>(area) - 1].look : usual);
        }
    }
    // The markings, placed.
    std::vector<placed_mark> marks;
    std::vector<std::size_t> number;
    for (std::size_t m = 0; m < dress.marks.size(); ++m) {
        const auto& told = dress.marks[m];
        const auto found = find(told.texture);
        if (!found.pattern || found.pattern->what != render::pattern::kind::mark)
            continue;
        placed_mark p;
        p.pattern = pattern_number(model, found.pattern);
        p.at = on_model(told.at);
        for (auto& c : p.at)
            c *= scale;
        p.facing = unit(on_model(told.facing));
        p.parts = &told.parts;
        const double wide = std::max(1e-6, static_cast<double>(told.size[0]) * scale);
        const double high = std::max(1e-6, static_cast<double>(told.size[1]) * scale);
        p.reach = std::max(wide, high);
        // (Upright as it is looked at; one that looks up or down has its top ahead.)
        const vec3 upward = std::abs(p.facing[1]) < 0.9 ? up : ahead;
        const vec3 side = unit(crossed(upward, p.facing));
        const vec3 top = crossed(p.facing, side);
        const double angle = told.turn * std::numbers::pi / 180;
        for (std::size_t k = 0; k < 3; ++k) {
            p.across[k] = (side[k] * std::cos(angle) - top[k] * std::sin(angle)) / wide;
            p.down[k] = (-top[k] * std::cos(angle) - side[k] * std::sin(angle)) / high;
        }
        p.at_across = 0.5 - dot(p.at, p.across);
        p.at_down = 0.5 - dot(p.at, p.down);
        marks.push_back(p);
        number.push_back(m);
    }
    if (marks.size() > 1)
        face_cutter(parts, marks, model.rig.get()).run();
    // The faces with a marking, a part for each that follow each other.
    model.parts.clear();
    std::vector<const supply::texture_look*> worn;
    for (std::size_t p = 0; p < parts.size(); ++p) {
        auto& part = parts[p];
        std::vector<face_run> by_mark; // (the kind: the marking's number, -1: none)
        if (!marks.empty() && well_formed(part))
            for (std::size_t t = 0; t < part.indices.size(); t += 3) {
                const auto f = face_of(part, t);
                int first = -1;
                for (std::size_t m = 0; m < marks.size(); ++m)
                    if (marks[m].takes(part) && marks[m].falls_on(f)) {
                        ++out.marked[number[m]];
                        if (first < 0)
                            first = static_cast<int>(m), ++out.shown[number[m]];
                    }
                add_to(by_mark, first, t);
            }
        if (by_mark.empty() || (by_mark.size() == 1 && by_mark.front().kind < 0)) {
            model.parts.push_back(std::move(part));
            worn.push_back(looks[p]);
            continue;
        }
        for (const auto& [m, firsts] : by_mark) {
            auto made = taken(part, firsts);
            if (m >= 0) {
                const auto& mark = marks[static_cast<std::size_t>(m)];
                made.mark = mark.pattern;
                for (auto& v : made.points) {
                    const auto on = mark.on(place_of(v));
                    v.u = static_cast<float>(on[0]), v.v = static_cast<float>(on[1]);
                }
            }
            model.parts.push_back(std::move(made));
            worn.push_back(looks[p]);
        }
    }
    for (std::size_t p = 0; p < model.parts.size(); ++p)
        if (worn[p])
            lay(model, model.parts[p], *worn[p], scale, find);
    return out;
}

} // namespace starspeed::games::present
