#include "games/wide/present/mesh_pose.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace starspeed::games::present {

namespace {

using formats::affine;

/// The model's space as the painters have it (`make_mesh_model`: the file's, `scale` times as
/// large, half a turn about the up axis) from the file's, and back.
affine to_model(double scale) {
    affine out;
    out.m = {-scale, 0, 0, 0, scale, 0, 0, 0, -scale, 0, 0, 0};
    return out;
}

/// The axes right, ahead and up, in units `scale` to one of the file's, from the file's (whose left
/// is x, up y and ahead z), and back.
affine to_ahead(double scale) {
    affine out;
    out.m = {-scale, 0, 0, 0, 0, scale, 0, scale, 0, 0, 0, 0};
    return out;
}
affine from_ahead(double scale) {
    affine out;
    out.m = {-1 / scale, 0, 0, 0, 0, 1 / scale, 0, 1 / scale, 0, 0, 0, 0};
    return out;
}

/// The parts a pose turns and moves, as the file's space has them.
std::vector<formats::part_change> changes_of(const formats::model_motion& motion, double scale,
                                             const model_pose& pose) {
    std::vector<formats::part_change> out;
    for (const auto& part : pose.parts) {
        const int node = motion.node(part.part);
        if (node < 0)
            continue;
        affine turn;
        for (std::size_t r = 0; r < 3; ++r)
            for (std::size_t c = 0; c < 3; ++c)
                turn.m[3 * r + c] = part.turn[c][r];
        formats::part_change change;
        change.node = node;
        change.turn = from_ahead(1) * turn * to_ahead(1);
        change.slide = from_ahead(scale).at(part.slide);
        out.push_back(std::move(change));
    }
    return out;
}

/// The moments of the clips of a pose, which are `clips`'.
std::vector<formats::clip_moment> moments_of(const formats::model_motion& clips,
                                             const model_pose& pose) {
    const auto clip = [&clips](const std::string& name) {
        return name.empty() ? nullptr : clips.clip(name);
    };
    std::vector<formats::clip_moment> moments;
    moments.reserve(pose.from.size() + 1);
    for (const auto& one : pose.from)
        moments.push_back({clip(one.clip), one.seconds, one.share, one.over});
    moments.push_back({clip(pose.clip), pose.seconds, pose.share});
    return moments;
}

std::vector<affine> places_of(const formats::model_motion& motion,
                              const formats::model_motion* clips, double scale,
                              const model_pose& pose) {
    if (!clips)
        clips = &motion;
    return formats::places_at(motion, moments_of(*clips, pose), changes_of(motion, scale, pose),
                              clips);
}

/// How much more of each shape of the rig a pose has than the points already have, and whether of
/// any.
struct shape_levels {
    std::vector<float> of;
    float most = 0; ///< of the farthest from 0
    bool any() const { return most > 0; }
};

shape_levels shapes_in(const mesh_rig& rig, const formats::model_motion* clips,
                       const model_pose& pose) {
    shape_levels out;
    if (rig.shapes.empty())
        return out;
    const auto& motion = *rig.motion;
    if (!clips)
        clips = &motion;
    const auto levels = formats::shapes_at(motion, moments_of(*clips, pose), clips);
    out.of.reserve(rig.shapes.size());
    for (const auto& shape : rig.shapes) {
        const auto node = static_cast<std::size_t>(shape.node),
                   number = static_cast<std::size_t>(shape.number);
        double level = levels[node][number], lo = std::min(level, 0.0), hi = std::max(level, 1.0);
        for (const auto& more : pose.shapes)
            if (more.shape == motion.nodes[node].shapes[number] && std::isfinite(more.level)) {
                level += more.level;
                lo = std::min(lo, more.level), hi = std::max(hi, more.level);
            }
        constexpr double farthest = 1e6; // (as a file's own: what comes of it is a number)
        const auto past = static_cast<float>(std::clamp(
            std::clamp(level, lo, hi) - motion.nodes[node].levels[number], -farthest, farthest));
        out.of.push_back(past);
        out.most = std::max(out.most, std::abs(past));
    }
    return out;
}

/// The point `p`, whose shapes do `n` to it, and its normal, with so much of each of them.
render::gpu_vertex in_shapes(render::gpu_vertex p, const mesh_rig& rig, std::uint32_t n,
                             const shape_levels& levels) {
    for (auto k = rig.shifts_from[n]; k < rig.shifts_from[n + 1]; ++k) {
        const auto& shift = rig.shifts[k];
        const float level = levels.of[shift.shape];
        p.x += level * shift.by[0], p.y += level * shift.by[1], p.z += level * shift.by[2];
        p.nx += level * shift.tip[0], p.ny += level * shift.tip[1], p.nz += level * shift.tip[2];
    }
    return p;
}

/// Where a holder takes the points it has, in single precision, and how it turns their normals.
struct mover {
    std::array<float, 12> m{};
    std::array<float, 9> n{};
    bool still = false, mirrored = false;
};

mover mover_of(const affine& a) {
    mover out;
    for (std::size_t k = 0; k < 12; ++k)
        out.m[k] = static_cast<float>(a.m[k]);
    // (A normal goes by the cofactors: a stretch along it leaves it, a stretch across it tips it.)
    const auto& m = a.m;
    out.mirrored = formats::determinant(a) < 0;
    const double sign = out.mirrored ? -1 : 1;
    const std::array<double, 9> cofactors{
        m[4] * m[8] - m[5] * m[7], m[5] * m[6] - m[3] * m[8], m[3] * m[7] - m[4] * m[6],
        m[2] * m[7] - m[1] * m[8], m[0] * m[8] - m[2] * m[6], m[1] * m[6] - m[0] * m[7],
        m[1] * m[5] - m[2] * m[4], m[2] * m[3] - m[0] * m[5], m[0] * m[4] - m[1] * m[3]};
    for (std::size_t k = 0; k < 9; ++k)
        out.n[k] = static_cast<float>(cofactors[k] * sign);
    return out;
}

/// `v`, held to where the points of a model's file must be (`supply::farthest_point`): a clip may
/// send a part anywhere, and what is worked out from a point is to stay a number.
float in_reach(float v) {
    constexpr float farthest = 1e12f;
    return v > -farthest ? std::min(v, farthest) : -farthest; // (no number: as if far below)
}

std::array<float, 3> moved_to(const mover& by, const std::array<float, 3>& p) {
    const auto& m = by.m;
    return {in_reach(m[0] * p[0] + m[3] * p[1] + m[6] * p[2] + m[9]),
            in_reach(m[1] * p[0] + m[4] * p[1] + m[7] * p[2] + m[10]),
            in_reach(m[2] * p[0] + m[5] * p[1] + m[8] * p[2] + m[11])};
}

/// Where each holder takes its points (in the painters' space of the model), and whether it leaves
/// them as they are.
std::vector<std::pair<affine, bool>>
holders_at(const mesh_rig& rig, const formats::model_motion* clips, const model_pose& pose) {
    const auto now = places_of(*rig.motion, clips, static_cast<double>(rig.scale), pose);
    const auto rest = formats::rest_places(*rig.motion);
    const auto out_of = to_model(static_cast<double>(rig.scale)),
               in_to = to_model(1 / static_cast<double>(rig.scale));
    std::vector<std::pair<affine, bool>> out;
    out.reserve(rig.holders.size());
    for (const auto& holder : rig.holders) {
        const auto node = static_cast<std::size_t>(holder.node);
        if (!holder.joint && now[node] == rest[node])
            out.emplace_back(affine{}, true);
        else
            out.emplace_back(out_of * (now[node] * holder.before) * in_to, false);
    }
    return out;
}

void grow(std::array<float, 3>& lo, std::array<float, 3>& hi, bool& any,
          const std::array<float, 3>& p) {
    if (!any)
        lo = hi = p;
    any = true;
    for (std::size_t k = 0; k < 3; ++k)
        lo[k] = std::min(lo[k], p[k]), hi[k] = std::max(hi[k], p[k]);
}

std::uint32_t way_held(const mesh_model::part& part, std::size_t point) {
    return part.holds.empty() ? part.hold : part.holds[point];
}

} // namespace

std::uint32_t mesh_rig::add(std::span<const pull> held) {
    pulls.insert(pulls.end(), held.begin(), held.end());
    from.push_back(static_cast<std::uint32_t>(pulls.size()));
    return static_cast<std::uint32_t>(from.size() - 2);
}

std::uint32_t mesh_rig::between(std::uint32_t a, std::uint32_t b) {
    if (a == b || a == mesh_model::not_held || b == mesh_model::not_held)
        return a;
    std::map<std::uint32_t, float> both;
    for (const auto way : {a, b})
        for (auto n = from[way]; n < from[way + 1]; ++n)
            both[pulls[n].holder] += pulls[n].weight / 2;
    std::vector<pull> held;
    for (const auto& [holder, weight] : both)
        held.push_back({holder, weight});
    return add(held);
}

std::uint32_t mesh_rig::add_shifts(std::span<const shift> of) {
    shifts.insert(shifts.end(), of.begin(), of.end());
    shifts_from.push_back(static_cast<std::uint32_t>(shifts.size()));
    return static_cast<std::uint32_t>(shifts_from.size() - 2);
}

std::uint32_t mesh_rig::shifted_between(std::uint32_t a, std::uint32_t b) {
    if (a == b)
        return a;
    std::map<std::uint32_t, shift> both;
    for (const auto way : {a, b}) {
        if (way == mesh_model::not_held)
            continue;
        for (auto n = shifts_from[way]; n < shifts_from[way + 1]; ++n) {
            auto& sum = both[shifts[n].shape];
            sum.shape = shifts[n].shape;
            for (std::size_t k = 0; k < 3; ++k)
                sum.by[k] += shifts[n].by[k] / 2, sum.tip[k] += shifts[n].tip[k] / 2;
        }
    }
    std::vector<shift> made;
    for (const auto& [shape, sum] : both)
        made.push_back(sum);
    return add_shifts(made);
}

namespace {

/// Gives `part` what the shapes of `mesh`, of the part `node`, do to its points. `numbers`: where
/// the shapes of each node begin in those of the rig.
void give_shapes(mesh_model::part& part, const formats::gltf_mesh& mesh, float scale,
                 std::map<int, std::uint32_t>& numbers, mesh_rig& rig) {
    if (mesh.shifts.empty() || mesh.shifts_from.size() != part.points.size() + 1)
        return;
    const auto [at, added] =
        numbers.try_emplace(mesh.node, static_cast<std::uint32_t>(rig.shapes.size()));
    if (added) {
        const auto& named = rig.motion->nodes[static_cast<std::size_t>(mesh.node)].shapes;
        for (std::size_t n = 0; n < named.size(); ++n)
            rig.shapes.push_back({mesh.node, static_cast<int>(n)});
    }
    part.shifts.reserve(part.points.size());
    std::vector<mesh_rig::shift> made;
    for (std::size_t i = 0; i < part.points.size(); ++i) {
        made.clear();
        // (As the points and the normals are laid: half a turn about the up axis.)
        for (auto n = mesh.shifts_from[i]; n < mesh.shifts_from[i + 1]; ++n) {
            const auto& s = mesh.shifts[n];
            made.push_back({at->second + s.shape,
                            {-s.by[0] * scale, s.by[1] * scale, -s.by[2] * scale},
                            {-s.tip[0], s.tip[1], -s.tip[2]}});
        }
        part.shifts.push_back(made.empty() ? mesh_model::not_held : rig.add_shifts(made));
    }
}

} // namespace

void give_rig(mesh_model& out, const formats::gltf_model& model, float scale) {
    if (!model.motion || model.motion->nodes.empty() || !(scale > 0))
        return;
    auto rig = std::make_shared<mesh_rig>();
    rig->motion = model.motion;
    rig->scale = scale;
    const auto rest = formats::rest_places(*model.motion);
    std::map<std::array<int, 3>, std::uint32_t>
        joints; // (the mesh's part, or one laid by itself, a skin and its joint)
    std::map<int, std::uint32_t> own;                   // a part's way of holding its own mesh
    std::map<int, std::uint32_t> shapes;                // where a part's shapes begin
    std::map<std::vector<mesh_rig::pull>, std::uint32_t> ways;
    for (std::size_t p = 0; p < model.meshes.size() && p < out.parts.size(); ++p) {
        const auto& mesh = model.meshes[p];
        auto& part = out.parts[p];
        if (mesh.node < 0)
            continue;
        const auto back = formats::inverse(rest[static_cast<std::size_t>(mesh.node)]);
        const auto from = mesh.laid ? formats::inverse(*mesh.laid) : back;
        if (!back || !from)
            continue;
        give_shapes(part, mesh, scale, shapes, *rig);
        const auto own_hold = [&] {
            const auto [at, added] = own.try_emplace(mesh.node, 0u);
            if (added) {
                rig->holders.push_back({mesh.node, *back, false, {}, {}, false, {}});
                const mesh_rig::pull whole{static_cast<std::uint32_t>(rig->holders.size() - 1), 1};
                at->second = rig->add({&whole, 1});
            }
            return at->second;
        };
        if (mesh.skin < 0) {
            part.hold = own_hold();
            continue;
        }
        const auto& skin = model.motion->skins[static_cast<std::size_t>(mesh.skin)];
        part.holds.reserve(part.points.size());
        std::vector<mesh_rig::pull> held;
        for (std::size_t i = 0; i < part.points.size(); ++i) {
            held.clear();
            for (auto n = mesh.pulls_from[i]; n < mesh.pulls_from[i + 1]; ++n) {
                const auto& pull = mesh.pulls[n];
                // (The same joint of two skins is taken to two places: told apart by the skin.)
                const auto [at, added] =
                    joints.try_emplace(std::array{mesh.laid ? -1 - static_cast<int>(p) : mesh.node,
                                                  mesh.skin, static_cast<int>(pull.joint)},
                                       0u);
                if (added) {
                    at->second = static_cast<std::uint32_t>(rig->holders.size());
                    rig->holders.push_back({skin.joints[pull.joint],
                                            skin.binds[pull.joint] * *from,
                                            true,
                                            {},
                                            {},
                                            false,
                                            {}});
                }
                held.push_back({at->second, pull.weight});
            }
            if (held.empty()) {
                part.holds.push_back(own_hold());
                continue;
            }
            std::ranges::sort(held);
            const auto [at, added] = ways.try_emplace(held, 0u);
            if (added)
                at->second = rig->add(held);
            part.holds.push_back(at->second);
        }
    }
    if (!rig->holders.empty())
        out.rig = std::move(rig);
}

void bound_rig(mesh_model& model) {
    if (!model.rig)
        return;
    auto& rig = *model.rig;
    for (auto& holder : rig.holders)
        holder.any = false, holder.shifted = {};
    for (const auto* parts : {&model.parts, &model.panes})
        for (const auto& part : *parts)
            for (std::size_t i = 0; i < part.points.size(); ++i) {
                const auto way = way_held(part, i);
                if (way == mesh_model::not_held)
                    continue;
                const auto& p = part.points[i];
                std::array<float, 3> shifted{};
                if (!part.shifts.empty() && part.shifts[i] != mesh_model::not_held)
                    for (auto n = rig.shifts_from[part.shifts[i]];
                         n < rig.shifts_from[part.shifts[i] + 1]; ++n)
                        for (std::size_t k = 0; k < 3; ++k)
                            shifted[k] += std::abs(rig.shifts[n].by[k]);
                for (auto n = rig.from[way]; n < rig.from[way + 1]; ++n) {
                    auto& holder = rig.holders[rig.pulls[n].holder];
                    grow(holder.lo, holder.hi, holder.any, {p.x, p.y, p.z});
                    for (std::size_t k = 0; k < 3; ++k)
                        holder.shifted[k] = std::max(holder.shifted[k], shifted[k]);
                }
            }
}

bool pose_mesh(const mesh_model& of, const formats::model_motion* clips, const model_pose& pose,
               posed_mesh& out) {
    if (!of.rig)
        return false;
    const auto& rig = *of.rig;
    if (out.of != &of || out.rig != of.rig || out.model.parts.size() != of.parts.size() ||
        out.model.panes.size() != of.panes.size()) {
        out.of = &of;
        out.rig = of.rig;
        out.model.parts = of.parts;
        out.model.panes = of.panes;
        out.model.patterns = of.patterns;
        out.model.glows = of.glows;
        out.moved.clear();
    }
    out.pose = pose;
    out.model.closed = of.closed;
    const auto held = holders_at(rig, clips, pose);
    const auto shapes = shapes_in(rig, clips, pose);
    // Where each way of being held takes a point.
    std::vector<mover> ways(rig.from.size() - 1);
    for (std::size_t w = 0; w < ways.size(); ++w) {
        const auto first = rig.from[w], last = rig.from[w + 1];
        bool still = true;
        affine sum;
        sum.m.fill(0);
        for (auto n = first; n < last; ++n) {
            const auto& [place, stays] = held[rig.pulls[n].holder];
            still = still && stays;
            for (std::size_t k = 0; k < 12; ++k)
                sum.m[k] += place.m[k] * static_cast<double>(rig.pulls[n].weight);
        }
        ways[w] = mover_of(sum);
        ways[w].still = still;
        // (A part turned inside out shows the backs of its faces: none is left out.)
        if (!still && ways[w].mirrored)
            out.model.closed = false;
    }
    const auto had = out.moved;
    out.moved.assign(of.parts.size(), false);
    const auto pose_part = [&](const mesh_model::part& from, mesh_model::part& to, bool as_it_was) {
        bool moved = false;
        const bool shaped = shapes.any() && !from.shifts.empty();
        if (as_it_was && !shaped && from.holds.empty() &&
            (from.hold == mesh_model::not_held || ways[from.hold].still))
            return false;
        if (to.points.size() != from.points.size())
            to.points = from.points;
        for (std::size_t i = 0; i < from.points.size(); ++i) {
            const auto way = way_held(from, i);
            auto& q = to.points[i];
            const bool shifts = shaped && from.shifts[i] != mesh_model::not_held;
            const bool still = way == mesh_model::not_held || ways[way].still;
            if (still && !shifts) {
                q = from.points[i];
                continue;
            }
            moved = true;
            const auto p =
                shifts ? in_shapes(from.points[i], rig, from.shifts[i], shapes) : from.points[i];
            static constexpr mover as_it_is{{1, 0, 0, 0, 1, 0, 0, 0, 1, 0, 0, 0},
                                            {1, 0, 0, 0, 1, 0, 0, 0, 1}};
            const auto& by = still ? as_it_is : ways[way];
            const auto at = moved_to(by, {p.x, p.y, p.z});
            q.x = at[0], q.y = at[1], q.z = at[2];
            const auto& n = by.n;
            const float nx = n[0] * p.nx + n[3] * p.ny + n[6] * p.nz,
                        ny = n[1] * p.nx + n[4] * p.ny + n[7] * p.nz,
                        nz = n[2] * p.nx + n[5] * p.ny + n[8] * p.nz;
            const float length = std::sqrt(nx * nx + ny * ny + nz * nz);
            // (Folded flat, or stretched past all numbers: it has none.)
            const bool any = length > 0 && length <= std::numeric_limits<float>::max();
            q.nx = any ? nx / length : 0;
            q.ny = any ? ny / length : 0;
            q.nz = any ? nz / length : 0;
        }
        // (A lamp's own points go with the first corner of it: a lamp is one piece.)
        for (std::size_t l = 0; l < from.lamps.size() && l < to.lamps.size(); ++l) {
            const auto& lamp = from.lamps[l];
            auto& placed = to.lamps[l];
            placed.lo = lamp.lo, placed.hi = lamp.hi, placed.sights = lamp.sights;
            if (!moved || lamp.triangles.empty())
                continue;
            bool any = false;
            for (const auto first : lamp.triangles)
                for (std::size_t n = 0; n < 3; ++n) {
                    const auto& p = to.points[from.indices[first + n]];
                    grow(placed.lo, placed.hi, any, {p.x, p.y, p.z});
                }
            const auto way = way_held(from, from.indices[lamp.triangles.front()]);
            if (way != mesh_model::not_held && !ways[way].still)
                for (auto& sight : placed.sights)
                    sight = moved_to(ways[way], sight);
        }
        return moved;
    };
    for (std::size_t p = 0; p < of.parts.size(); ++p)
        out.moved[p] = pose_part(of.parts[p], out.model.parts[p], p < had.size() && !had[p]);
    for (std::size_t p = 0; p < of.panes.size(); ++p)
        pose_part(of.panes[p], out.model.panes[p], false);
    if (of.box)
        bound_mesh(out.model);
    return true;
}

std::optional<mesh_model::mesh_box>
posed_box(const mesh_model& of, const formats::model_motion* clips, const model_pose& pose) {
    if (!of.rig || !of.box)
        return std::nullopt;
    mesh_model::mesh_box out;
    bool any = false;
    const auto held = holders_at(*of.rig, clips, pose);
    const float most = shapes_in(*of.rig, clips, pose).most;
    for (std::size_t h = 0; h < held.size(); ++h) {
        const auto& holder = of.rig->holders[h];
        if (!holder.any)
            continue;
        const auto by = mover_of(held[h].first);
        const auto reach = [&](int high, std::size_t k) {
            const float more = most * holder.shifted[k];
            return high ? holder.hi[k] + more : holder.lo[k] - more;
        };
        for (int corner = 0; corner < 8; ++corner)
            grow(out.lo, out.hi, any,
                 moved_to(by, {reach(corner & 1, 0), reach(corner & 2, 1), reach(corner & 4, 2)}));
    }
    // (What nothing holds is where the file leaves it.)
    for (const auto* parts : {&of.parts, &of.panes})
        for (const auto& part : *parts)
            if (part.holds.empty() && part.hold == mesh_model::not_held)
                grow(out.lo, out.hi, any, of.box->lo), grow(out.lo, out.hi, any, of.box->hi);
    if (!any)
        return std::nullopt;
    double sum = 0;
    for (std::size_t k = 0; k < 3; ++k) {
        const double half = (static_cast<double>(out.hi[k]) - static_cast<double>(out.lo[k])) / 2;
        sum += half * half;
    }
    out.radius = static_cast<float>(std::sqrt(sum));
    return out;
}

void posed_meshes::begin(const std::function<void(const posed_mesh&)>& gone) {
    // (Kept for some pictures: a body out of sight for a moment comes back to it.)
    constexpr std::uint64_t pictures_kept = 120;
    ++picture_;
    std::erase_if(kept_, [&](const kept& one) {
        if (one.mesh.use_count() > 1 || one.used + pictures_kept >= picture_)
            return false;
        if (gone)
            gone(*one.mesh);
        return true;
    });
}

std::shared_ptr<const posed_mesh> posed_meshes::take(const mesh_model& of,
                                                     const formats::model_motion* clips,
                                                     const model_pose& pose) {
    if (!of.rig)
        return nullptr;
    kept* free = nullptr;
    for (auto& one : kept_) {
        if (one.mesh->of != &of)
            continue;
        if (one.mesh->rig == of.rig && one.mesh->pose == pose) {
            one.used = picture_;
            return one.mesh;
        }
        if (one.mesh.use_count() == 1 && (!free || one.used < free->used))
            free = &one;
    }
    if (!free)
        free = &kept_.emplace_back(kept{std::make_shared<posed_mesh>(), 0});
    if (!pose_mesh(of, clips, pose, *free->mesh))
        return nullptr;
    free->mesh->version = ++versions_;
    free->used = picture_;
    return free->mesh;
}

std::array<float, 3> part_carry::place(const std::array<float, 3>& p) const {
    std::array<float, 3> out{};
    for (std::size_t c = 0; c < 3; ++c)
        out[c] = in_reach(static_cast<float>(turn[c][0] * static_cast<double>(p[0]) +
                                             turn[c][1] * static_cast<double>(p[1]) +
                                             turn[c][2] * static_cast<double>(p[2]) + move[c]));
    return out;
}

std::array<float, 3> part_carry::way(const std::array<float, 3>& d) const {
    std::array<double, 3> to{};
    for (std::size_t c = 0; c < 3; ++c)
        for (std::size_t r = 0; r < 3; ++r)
            to[c] += turn[c][r] * static_cast<double>(d[r]);
    const double was = std::hypot(d[0], d[1], d[2]), is = std::hypot(to[0], to[1], to[2]);
    const double k = is > 0 && std::isfinite(is) ? was / is : 0;
    if (!(k > 0))
        return d;
    return {static_cast<float>(to[0] * k), static_cast<float>(to[1] * k),
            static_cast<float>(to[2] * k)};
}

carried_parts::carried_parts(const formats::model_motion& motion, float scale,
                             const model_pose& pose)
    : motion_(motion), scale_(static_cast<double>(scale)), rest_(formats::rest_places(motion)),
      now_(places_of(motion, nullptr, scale_, pose)) {}

std::optional<part_carry> carried_parts::hung_on(std::string_view name) const {
    const int node = motion_.node(name);
    if (node < 0 || !(scale_ > 0))
        return std::nullopt;
    const auto whole = to_ahead(scale_) * now_[static_cast<std::size_t>(node)] * from_ahead(1);
    // (The ways its ahead and its right go, squared: a part may be stretched, or folded flat.)
    using way = std::array<double, 3>;
    const auto made_one = [](way v) -> std::optional<way> {
        const double length = std::hypot(v[0], v[1], v[2]);
        if (!(length > 0) || !std::isfinite(length))
            return std::nullopt;
        return way{v[0] / length, v[1] / length, v[2] / length};
    };
    const auto& m = whole.m;
    const auto ahead = made_one({m[3], m[4], m[5]});
    part_carry out;
    for (std::size_t c = 0; c < 3; ++c)
        out.move[c] = std::isfinite(m[9 + c]) ? std::clamp(m[9 + c], -1e12, 1e12) : 0;
    if (!ahead)
        return out;
    const auto& a = *ahead;
    const double along = m[0] * a[0] + m[1] * a[1] + m[2] * a[2];
    const auto right = made_one({m[0] - along * a[0], m[1] - along * a[1], m[2] - along * a[2]});
    if (!right)
        return out;
    const auto& r = *right;
    const way up{r[1] * a[2] - r[2] * a[1], r[2] * a[0] - r[0] * a[2], r[0] * a[1] - r[1] * a[0]};
    for (std::size_t c = 0; c < 3; ++c)
        out.turn[c] = {r[c], a[c], up[c]};
    return out;
}

std::optional<part_carry> carried_parts::of(std::string_view name) const {
    const int node = motion_.node(name);
    if (node < 0 || !(scale_ > 0))
        return std::nullopt;
    const auto back = formats::inverse(rest_[static_cast<std::size_t>(node)]);
    if (!back)
        return std::nullopt;
    const auto whole =
        to_ahead(scale_) * (now_[static_cast<std::size_t>(node)] * *back) * from_ahead(scale_);
    part_carry out;
    for (std::size_t r = 0; r < 3; ++r)
        for (std::size_t c = 0; c < 3; ++c)
            out.turn[c][r] = whole.m[3 * r + c];
    out.move = whole.origin();
    return out;
}

} // namespace starspeed::games::present
