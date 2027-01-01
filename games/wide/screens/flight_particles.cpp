// The particles of a flight (see the header).
#include "games/wide/screens/flight_particles.h"

#include "games/wide/combat/wide_math.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <utility>

namespace starspeed::games::screens {

namespace {

namespace wide = combat::wide;
using moment = present::particle_sources::moment;
using vec = present::particle_sources::vec;

/// The emitters followed in a flight: those past it, in the order of the fight's table, give
/// nothing off.
constexpr int most_emitters = 256;
/// The widest a streak and a dot are seen, as the share of how far away they are their radius is:
/// one right before the eye is still a fine line or a speck (about 3 and 6 pixels across in a view
/// of 1080 lines), not a bar or a ball.
constexpr double widest_streak = 0.0014, widest_dot = 0.003;

/// `v` of the body's axes, in whole units, in the world's.
vec turned(const wide::mat& facing, const std::array<float, 3>& v) {
    const auto out = wide::rotate(facing, {static_cast<std::int64_t>(v[0] * 256.0),
                                           static_cast<std::int64_t>(v[1] * 256.0),
                                           static_cast<std::int64_t>(v[2] * 256.0)});
    return {static_cast<double>(out.x) / 256, static_cast<double>(out.y) / 256,
            static_cast<double>(out.z) / 256};
}

std::array<float, 3> in_floats(const std::array<double, 3>& v) {
    return {static_cast<float>(v[0]), static_cast<float>(v[1]), static_cast<float>(v[2])};
}

/// `v` made a thousand long.
std::array<float, 3> made_long(const std::array<double, 3>& v) {
    const double length = std::hypot(v[0], v[1], v[2]);
    const double by = length > 0 ? 1000 / length : 0;
    return {static_cast<float>(v[0] * by), static_cast<float>(v[1] * by),
            static_cast<float>(v[2] * by)};
}

/// Fine units a frame in units a second.
vec a_second(const std::array<std::int32_t, 3>& v) {
    constexpr double by = flight_particles::frames_a_second / 256.0;
    return {v[0] * by, v[1] * by, v[2] * by};
}

} // namespace

int drive_level(const wide::wide_world& world, int index) {
    const auto& b = world.bodies[static_cast<std::size_t>(index)];
    if (b.eject > 0 || (index == 0 && world.clamped_to()))
        return 0;
    std::int64_t asked = b.accel > 0 || b.thrust_flight != 0 ? b.want_speed : b.speed;
    if (index == 0 && world.numbers().thrust_accel > 0)
        asked = world.thrust_of_player() > 0 ? world.player_throttle : 0;
    if (asked <= 0)
        return 0;
    return b.top_speed <= 0 ? 100
                            : static_cast<int>(std::min<std::int64_t>(
                                  100, asked * 100 / std::int64_t{b.top_speed}));
}

int hull_damage(const wide::wide_world& world, int index) {
    const auto& b = world.bodies[static_cast<std::size_t>(index)];
    const std::int64_t whole =
        std::int64_t{b.hull} * std::int64_t{world.env().numbers.damage_per_hull};
    return whole <= 0 ? 0
                      : static_cast<int>(std::clamp<std::int64_t>(
                            std::int64_t{b.damage_taken} * 100 / whole, 0, 100));
}

int leak_level(int from, int damage) {
    return damage < from ? 0 : 25 + 75 * (std::min(damage, 100) - from) / std::max(1, 100 - from);
}

std::array<double, 3> way_out(const std::array<std::int32_t, 3>& at,
                              const std::optional<combat::hit_box>& box) {
    const std::array<double, 3> from{at[0] / 256.0, at[1] / 256.0, at[2] / 256.0};
    if (!box)
        return from;
    const std::array<double, 3> half{box->dx / 2.0, box->dy / 2.0, box->dz / 2.0};
    const std::array<double, 3> off{from[0] - box->x - half[0], from[1] - box->y - half[1],
                                    from[2] - box->z - half[2]};
    // (A box turned in the model's frame has no side along its axes: away from its middle.)
    if (box->yaw != 0 || box->pitch != 0 || box->roll != 0)
        return off;
    // The side it is on is the one it is the farthest out towards.
    std::size_t side = 0;
    double farthest = -1;
    for (std::size_t k = 0; k < 3; ++k)
        if (const double out = std::abs(off[k]) / std::max(1.0, half[k]); out > farthest)
            farthest = out, side = k;
    std::array<double, 3> out{};
    out[side] = off[side] < 0 ? -1 : 1;
    return out;
}

void flight_particles::set_lighting(std::shared_ptr<const supply::pack_lighting> lighting) {
    lighting_ = std::move(lighting);
    clear();
}

void flight_particles::clear() {
    sources_.reset();
    if (lighting_ && !lighting_->effects.empty())
        sources_.emplace(lighting_->effects, frames_a_second);
    were_.clear();
    told_ = false;
}

void flight_particles::note(const wide::wide_world& world, std::int64_t frame, int ship_damage,
                            const emitters_of& of, const parts_of& parts) {
    if (!sources_)
        return;
    decltype(were_) are;
    int followed = 0;
    for (int i = 0; i < world.count; ++i) {
        const auto& b = world.bodies[static_cast<std::size_t>(i)];
        // (What no view draws gives nothing off, nor what is being destroyed, nor the scenery.)
        if (b.state() == 0 || (b.owner & 0x80) || b.category == 8 || (b.model & 0x80))
            continue;
        const auto* const on_model = of(b.model);
        if (!on_model)
            continue;
        are[i] = {b.set_downs, b.model, b.category};
        const auto was = were_.find(i);
        const bool here = was != were_.end();
        // (Set down somewhere, not moved there; and a body made since the frame before, which was
        // nowhere until now. A slot's count goes up for a new body in it too.)
        const bool jumped = here && was->second.set_downs != b.set_downs;
        const bool made =
            (told_ && !here) ||
            (here && (was->second.model != b.model || was->second.category != b.category));
        const bool fixed =
            parts && std::ranges::any_of(*on_model, [](const auto& e) { return !e.node.empty(); });
        const auto carried = fixed ? parts(i) : nullptr;
        for (const auto& on_rest : *on_model) {
            if (followed++ >= most_emitters)
                break;
            auto e = on_rest;
            if (const auto carry = carried && !e.node.empty() ? carried->of(e.node) : std::nullopt)
                e.at = carry->place(e.at), e.facing = carry->way(e.facing);
            const int level =
                e.drive ? drive_level(world, i)
                : e.from_damage
                    ? leak_level(*e.from_damage, i == 0 ? ship_damage : hull_damage(world, i))
                    : 100;
            const auto place = turned(b.facing, e.at);
            const auto edges = present::nozzle_edges(e);
            const moment now{
                {b.at.x / 256.0 + place[0], b.at.y / 256.0 + place[1], b.at.z / 256.0 + place[2]},
                turned(b.facing, made_long({e.facing[0], e.facing[1], e.facing[2]})),
                static_cast<float>(level),
                turned(b.facing, in_floats(edges[0])),
                turned(b.facing, in_floats(edges[1])),
                e.square_nozzle};
            const auto name = std::to_string(i) + "/" + e.id;
            if (made)
                sources_->begin(name, e.effect, frame, now, i);
            else
                sources_->note(name, e.effect, frame, now, jumped, i);
        }
    }
    were_ = std::move(are);
    told_ = true;
    sources_->forget_before(frame);
}

void flight_particles::blow(const std::vector<std::string>& kinds, const combat::strike& blow,
                            const wide::wide_world& world,
                            const std::optional<combat::hit_box>& box, std::int64_t frame) {
    if (!sources_ || kinds.empty())
        return;
    const auto& victim = world.bodies[static_cast<std::size_t>(blow.victim)];
    const auto v = world.velocity_of(victim);
    const moment from{{(static_cast<double>(victim.at.x) + blow.offset[0]) / 256.0,
                       (static_cast<double>(victim.at.y) + blow.offset[1]) / 256.0,
                       (static_cast<double>(victim.at.z) + blow.offset[2]) / 256.0},
                      turned(victim.facing, made_long(way_out(blow.direction, box))),
                      100};
    for (const auto& kind : kinds)
        sources_->burst(kind, frame, from, a_second({v.x, v.y, v.z}));
}

void flight_particles::blast(const combat::burst_look& look, const std::array<std::int64_t, 3>& at,
                             const std::array<std::int32_t, 3>& going, std::int64_t frame) {
    if (!sources_)
        return;
    // (They leave with the flash, `before` frames on, from where the blast is then.)
    moment from{{}, {0, 0, 1}, 100};
    for (std::size_t k = 0; k < 3; ++k)
        from.at[k] = static_cast<double>(at[k] + std::int64_t{going[k]} * look.before) / 256.0;
    for (const auto& kind : look.particles)
        sources_->burst(kind, frame + look.before, from, a_second(going));
}

void flight_particles::blasts(const combat::fight_effects& effects, const burst_effects& shown,
                              std::int64_t frame) {
    for (const auto& it : shown.items())
        if (it.age == 0 && it.look < effects.destroyed.size())
            blast(effects.destroyed[it.look], it.where, it.velocity, frame);
}

std::vector<present::view_particle>
flight_particles::at(double now, const wide::vec& eye, double density, int most, int inside) const {
    if (!sources_)
        return {};
    auto seen =
        sources_->at(now, {eye.x / 256.0, eye.y / 256.0, eye.z / 256.0}, density, most, inside);
    for (auto& p : seen) {
        if (p.shape == render::particle_shape::puff)
            continue;
        const double away = std::hypot(p.at[0], p.at[1], p.at[2]);
        const double widest =
            away * (p.shape == render::particle_shape::streak ? widest_streak : widest_dot);
        p.radius = std::min(p.radius, static_cast<float>(widest));
    }
    return seen;
}

} // namespace starspeed::games::screens
