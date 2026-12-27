// The particles of a room (see the header).
#include "games/wide/room/room_particles.h"

#include "games/wide/present/particles.h"
#include "render/particles.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>
#include <optional>
#include <utility>

namespace starspeed::games::room {

namespace {

using supply::particle_effect;
using point = std::array<double, 2>;

/// The most times as many particles as a kind gives that are ever drawn.
constexpr double most_density = 4;
/// The most rows a polygon is cut into, and the most of its corners times its rows.
constexpr int most_rows = 2048, most_crossings = 65536;
/// After how many ticks the particles come round again (a year or so of play).
constexpr std::int64_t round_again = std::int64_t{1} << 31;

/// What each scattered number of a particle is for.
enum use : std::uint32_t { rank, moment_of, turn, fast, large, gust, wander, pace, across, down };

/// How far a speed of 1 takes a particle in `age` seconds, and how far a fall of 1 does.
std::pair<double, double> travelled(double drag, double age) {
    // (Under a small drag the sums below are a small number out of two large ones.)
    if (drag * age < 1e-3)
        return {age, age * age / 2};
    const double way = (1 - std::exp(-drag * age)) / drag;
    return {way, (age - way) / drag};
}

/// The box an emitter's particles leave from: x, y, width and height.
std::array<double, 4> box_of(const emitter_record& e) {
    if (!e.area)
        return {static_cast<double>(e.x), static_cast<double>(e.y), 0, 0};
    const auto& a = *e.area;
    if (a.what != area_record::kind::poly || a.points.empty())
        return {static_cast<double>(e.x + a.x), static_cast<double>(e.y + a.y),
                static_cast<double>(a.w), static_cast<double>(a.h)};
    auto [left, top] = a.points.front();
    int right = left, bottom = top;
    for (const auto& [x, y] : a.points) {
        left = std::min(left, x), right = std::max(right, x);
        top = std::min(top, y), bottom = std::max(bottom, y);
    }
    return {static_cast<double>(e.x + left), static_cast<double>(e.y + top),
            static_cast<double>(right - left), static_cast<double>(bottom - top)};
}

/// The rows of the polygon `corners`, which lies from `box[1]` down over `box[3]` units (none: the
/// polygon has no inside).
std::vector<area_row> rows_of(const emitter_record& e, const std::array<double, 4>& box) {
    std::vector<area_row> out;
    const auto& corners = e.area->points;
    const int rows =
        std::clamp(static_cast<int>(box[3]), 1,
                   std::clamp(most_crossings / static_cast<int>(corners.size()), 1, most_rows));
    std::vector<double> crossed;
    double upto = 0;
    for (int row = 0; row < rows; ++row) {
        const double y = box[1] - e.y + box[3] * (row + 0.5) / rows;
        crossed.clear();
        for (std::size_t i = 0, j = corners.size() - 1; i < corners.size(); j = i++) {
            const double ax = corners[i].first, ay = corners[i].second;
            const double bx = corners[j].first, by = corners[j].second;
            if ((ay > y) != (by > y))
                crossed.push_back((bx - ax) * (y - ay) / (by - ay) + ax);
        }
        std::ranges::sort(crossed);
        for (std::size_t i = 0; i + 1 < crossed.size(); i += 2) {
            if (crossed[i] >= crossed[i + 1])
                continue;
            upto += crossed[i + 1] - crossed[i];
            out.push_back({static_cast<float>(e.y + y), static_cast<float>(e.x + crossed[i]),
                           static_cast<float>(e.x + crossed[i + 1]), upto});
        }
    }
    return out;
}

/// Where particle `k` leaves from.
point left_from(const placed_emitter& e, const std::array<double, 4>& box, std::uint32_t number,
                std::int64_t k) {
    const double along = present::scattered(number, k, across);
    if (e.rows.empty())
        return {box[0] + box[2] * along, box[1] + box[3] * present::scattered(number, k, down)};
    // (As likely from any part of the polygon: a long row has more of it than a short one.)
    const double at = e.rows.back().upto * present::scattered(number, k, down);
    const auto row = std::ranges::upper_bound(e.rows, at, {}, &area_row::upto);
    const auto& one = row == e.rows.end() ? e.rows.back() : *row;
    return {one.left + (one.right - one.left) * along, one.y};
}

/// The units a particle of the kind may be from where it left, at the most: to any side, and down
/// and up beside that.
std::array<double, 3> reach_of(const particle_effect& kind) {
    const auto [way, fallen] = travelled(kind.drag, kind.life);
    const double about = kind.speed[1] * way + 2 * kind.sway + kind.length +
                         1.25 * std::max(kind.size[0], kind.size[1]) + 2;
    return {about, std::max(0.0, kind.fall * fallen), std::max(0.0, -kind.fall * fallen)};
}

} // namespace

std::vector<emitter_group> groups_of(std::span<const emitter_record> emitters,
                                     const supply::particle_effects& effects,
                                     const core::layout_space& space) {
    struct extent {
        double left, top, right, bottom;
    };
    std::vector<emitter_group> out;
    std::vector<extent> extents;
    for (const auto& e : emitters) {
        const auto kind = effects.find(e.effect);
        if (kind == effects.end() || kind->second.rate <= 0 || kind->second.colours.empty())
            continue;
        const auto box = box_of(e);
        const auto [about, down, up] = reach_of(kind->second);
        const extent own{std::max(0.0, box[0] - about), std::max(0.0, box[1] - about - up),
                         std::min<double>(space.width, box[0] + box[2] + about),
                         std::min<double>(space.height, box[1] + box[3] + about + down)};
        if (own.left >= own.right || own.top >= own.bottom)
            continue;
        placed_emitter placed{e, {}};
        if (e.area && e.area->what == area_record::kind::poly) {
            placed.rows = rows_of(e, box);
            if (placed.rows.empty()) // (a line, which nothing leaves from inside)
                continue;
        }
        const auto same = std::ranges::find(out, e.baseline, &emitter_group::baseline);
        if (same == out.end()) {
            out.push_back({e.baseline, {}, {}});
            out.back().emitters.push_back(std::move(placed));
            extents.push_back(own);
        } else {
            same->emitters.push_back(std::move(placed));
            auto& all = extents[static_cast<std::size_t>(same - out.begin())];
            all = {std::min(all.left, own.left), std::min(all.top, own.top),
                   std::max(all.right, own.right), std::max(all.bottom, own.bottom)};
        }
    }
    for (std::size_t i = 0; i < out.size(); ++i) {
        const auto& all = extents[i];
        auto& r = out[i].reach;
        r.x = static_cast<int>(std::floor(all.left));
        r.y = static_cast<int>(std::floor(all.top));
        r.w = static_cast<int>(std::ceil(all.right)) - r.x;
        r.h = static_cast<int>(std::ceil(all.bottom)) - r.y;
    }
    std::ranges::stable_sort(out, [](const emitter_group& a, const emitter_group& b) {
        return a.baseline && (!b.baseline || *a.baseline < *b.baseline);
    });
    return out;
}

double density_held(std::span<const emitter_group> groups, const supply::particle_effects& effects,
                    const core::layout_space& space, const particle_amount& amount) {
    double density = std::clamp(amount.density, 0.0, most_density);
    double count = 0, covered = 0;
    for (const auto& group : groups)
        for (const auto& e : group.emitters) {
            const auto& kind = effects.at(e.of.effect);
            const double alive = density * kind.rate * kind.life;
            const double wide = kind.size[0] + kind.size[1]; // (its width, halfway)
            count += alive;
            covered += alive * wide * (wide + kind.length);
        }
    const double most = std::max(0, amount.most);
    // (As much of the picture as a 3D scene's may cover: see `present::particle_marks`.)
    const double room = 0.75 * space.width * space.height * std::min(1.0, most / 1000);
    double share = 1;
    if (count > most)
        share = most / count;
    if (covered * share > room)
        share = room / covered;
    return density * share;
}

std::vector<render::gpu_particle> marks_of(const emitter_group& group,
                                           const supply::particle_effects& effects,
                                           std::int64_t tick, int ticks_per_second, double density,
                                           int per_unit) {
    std::vector<render::gpu_particle> out;
    const double now = static_cast<double>((tick % round_again + round_again) % round_again);
    const double share = std::clamp(density, 0.0, most_density) / most_density;
    for (const auto& placed : group.emitters) {
        const auto& e = placed.of;
        const auto box = box_of(e);
        const auto& kind = effects.at(e.effect);
        const auto number = present::scatter_number(e.id);
        // Particles might leave every `apart` ticks: each does whose own number is under `share`.
        const double apart = ticks_per_second / (static_cast<double>(kind.rate) * most_density);
        const double lasts = static_cast<double>(kind.life) * ticks_per_second;
        const double ahead = std::atan2(e.facing[1], e.facing[0]);
        const auto first = static_cast<std::int64_t>(std::floor((now - lasts) / apart)) - 1;
        const auto last = static_cast<std::int64_t>(std::floor(now / apart));
        for (auto k = first; k <= last; ++k) {
            const auto number_for = [&](std::uint32_t what) {
                return present::scattered(number, k, what);
            };
            if (number_for(rank) >= share)
                continue;
            const double left = (static_cast<double>(k) + number_for(moment_of)) * apart;
            if (left > now || now - left >= lasts)
                continue;
            if (kind.gusts > 0 && present::scattered(number,
                                                     static_cast<std::int64_t>(std::floor(
                                                         left * kind.gusts / ticks_per_second)),
                                                     gust) >= 1.0 / 3)
                continue;
            const auto from = left_from(placed, box, number, k);
            const double age = (now - left) / ticks_per_second;
            const double way =
                ahead + (2 * number_for(turn) - 1) * kind.spread * std::numbers::pi / 180;
            const double speed = kind.speed[0] + (kind.speed[1] - kind.speed[0]) * number_for(fast);
            const auto [gone, fallen] = travelled(kind.drag, age);
            point at{from[0] + std::cos(way) * speed * gone,
                     from[1] + std::sin(way) * speed * gone + kind.fall * fallen};
            if (kind.sway > 0) {
                // (Across, and half as far up and down: a turn or so in its life, from where it
                // left.)
                const double begun = 2 * std::numbers::pi * number_for(wander);
                const double turned =
                    begun + 2 * std::numbers::pi * (0.5 + number_for(pace)) * age / kind.life;
                at[0] += kind.sway * (std::sin(turned) - std::sin(begun));
                at[1] += kind.sway / 2 * (std::cos(turned) - std::cos(begun));
            }
            const double through = std::clamp(age / kind.life, 0.0, 1.0);
            point tail = at;
            if (kind.form == particle_effect::shape::streak) {
                // (Behind it along its way now, and never longer than the way it has come.)
                const double slowed = std::exp(-kind.drag * age);
                const point going{std::cos(way) * speed * slowed,
                                  std::sin(way) * speed * slowed + kind.fall * gone};
                const double fastness = std::hypot(going[0], going[1]);
                const double come = std::hypot(at[0] - from[0], at[1] - from[1]);
                if (fastness > 0)
                    for (std::size_t c = 0; c < 2; ++c)
                        tail[c] -= going[c] / fastness * std::min<double>(kind.length, come);
            }
            double radius = (kind.size[0] + (kind.size[1] - kind.size[0]) * through) *
                            (0.75 + 0.5 * number_for(large)) * per_unit;
            render::gpu_particle mark;
            mark.rgba = present::colour_at(kind, through);
            // (Fainter in place of smaller than a pixel.)
            if (radius < 0.5) {
                mark.rgba[3] = static_cast<std::uint8_t>(mark.rgba[3] * radius / 0.5);
                radius = 0.5;
            }
            if (mark.rgba[3] == 0)
                continue;
            mark.radius = static_cast<float>(radius);
            mark.shape = kind.form == particle_effect::shape::streak
                             ? render::particle_shape::streak
                         : kind.form == particle_effect::shape::puff ? render::particle_shape::puff
                                                                     : render::particle_shape::dot;
            for (std::size_t c = 0; c < 2; ++c) {
                const double origin = c == 0 ? group.reach.x : group.reach.y;
                mark.from[c] = static_cast<float>((at[c] - origin) * per_unit);
                mark.to[c] = static_cast<float>((tail[c] - origin) * per_unit);
            }
            out.push_back(mark);
        }
    }
    return out;
}

render::rect trimmed(const render::rect& reach, int per_unit,
                     std::vector<render::gpu_particle>& marks) {
    const auto on = render::particles_box(marks, {0, 0, reach.w * per_unit, reach.h * per_unit});
    if (on.w <= 0 || on.h <= 0)
        return {reach.x, reach.y, 0, 0};
    const int left = on.x / per_unit, top = on.y / per_unit;
    const int right = (on.x + on.w + per_unit - 1) / per_unit,
              bottom = (on.y + on.h + per_unit - 1) / per_unit;
    for (auto& mark : marks)
        for (auto* end : {&mark.from, &mark.to})
            (*end)[0] -= static_cast<float>(left * per_unit),
                (*end)[1] -= static_cast<float>(top * per_unit);
    return {reach.x + left, reach.y + top, right - left, bottom - top};
}

void put_marks(render::mesh_layer& layer, const render::rect& reach, int per_unit,
               std::vector<render::gpu_particle> marks) {
    layer.start(reach.w * per_unit, reach.h * per_unit);
    render::mesh_layer::pass pass;
    pass.scissor = {0, 0, layer.width(), layer.height()};
    pass.on_gpu = true;
    pass.particles = std::move(marks);
    pass.particles_alone = true;
    pass.paint = [](const render::mesh_layer::pass&, std::uint8_t*, int, int, std::vector<float>&) {
    };
    layer.add(std::move(pass));
}

} // namespace starspeed::games::room
