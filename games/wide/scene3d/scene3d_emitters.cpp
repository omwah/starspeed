#include "games/wide/scene3d/scene3d_emitters.h"

#include "games/wide/scene3d/scene3d_director.h"
#include "games/wide/scene3d/scene3d_poses.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>

namespace starspeed::games::scene3d {

namespace {

namespace wide = combat::wide;
using moment = present::particle_sources::moment;
using vec = present::particle_sources::vec;

/// A place in fine units, in whole ones and parts of them.
vec units(const wide::vec& v) {
    return {v.x / 256.0, v.y / 256.0, v.z / 256.0};
}

/// The emitters followed in a scene: those past it, in the order of the bodies, give nothing off.
constexpr int most_emitters = 128;
/// The farthest a body put somewhere each tick goes in one (units) and is still moving.
constexpr double far_step = 256;

/// Fine units in whole ones.
std::array<float, 3> units(const vec64& v) {
    return {static_cast<float>(v.x) / 256, static_cast<float>(v.y) / 256,
            static_cast<float>(v.z) / 256};
}

/// `v` of a body's axes, in whole units, in the world's.
vec turned(const wide::mat& facing, const vec& v) {
    const auto out = wide::rotate(facing, {static_cast<std::int64_t>(v[0] * 256.0),
                                           static_cast<std::int64_t>(v[1] * 256.0),
                                           static_cast<std::int64_t>(v[2] * 256.0)});
    return {static_cast<double>(out.x) / 256, static_cast<double>(out.y) / 256,
            static_cast<double>(out.z) / 256};
}

/// `at` on a body and the way `facing` from there, both in the body's axes, in the world's.
moment on_body(const wide::vec& body, const wide::mat& how, const std::array<float, 3>& at,
               const std::array<float, 3>& facing, float level) {
    const auto place = turned(how, {at[0], at[1], at[2]});
    const auto here = units(body);
    // (The way is made a thousand long first: it may be given as short as may be.)
    const float length = std::hypot(facing[0], facing[1], facing[2]);
    const float by = length > 0 ? 1000 / length : 0;
    return {{here[0] + place[0], here[1] + place[1], here[2] + place[2]},
            turned(how, {facing[0] * by, facing[1] * by, facing[2] * by}),
            level};
}

} // namespace

emitters::emitters(const director& scene)
    : sources_(scene.setup().particles, scene.bodies().ticks_per_second()) {}

void emitters::note(const director& scene, std::int64_t tick) {
    const auto& bodies = scene.bodies();
    const auto& world = bodies.fight().world_ref();
    decltype(were_) are;
    int followed = 0;
    for (int slot = 0; slot < bodies.slots(); ++slot) {
        const auto* const on_model = scene.emitters_of(slot);
        if (!on_model || !bodies.shown(slot) || bodies.blast(slot) || bodies.shot(slot))
            continue;
        const auto& b = world.bodies[static_cast<std::size_t>(slot)];
        const auto serial = bodies.serial(slot);
        const auto was = were_.find(slot);
        const auto went = bodies.went(slot);
        auto& is = are[slot] = {
            serial,
            b.at,
            {static_cast<double>(went.x), static_cast<double>(went.y), static_cast<double>(went.z)},
            false};
        // (Put somewhere, not moved there: one put a little farther on every tick is moving.)
        bool jumped = false;
        if (was != were_.end() && was->second.serial == serial && is.step == vec{}) {
            const auto from = units(was->second.at), to = units(b.at);
            is.step = {(to[0] - from[0]) * 256, (to[1] - from[1]) * 256, (to[2] - from[2]) * 256};
            is.put = is.step != vec{};
            jumped = is.put && (!was->second.put ||
                                std::hypot(is.step[0], is.step[1], is.step[2]) > far_step * 256);
        }
        const bool fixed = std::ranges::any_of(
            *on_model, [](const supply::model_emitter& e) { return !e.node.empty(); });
        const auto parts = fixed ? carried_of(scene, slot, static_cast<double>(tick)) : nullptr;
        for (const auto& on_rest : *on_model) {
            if (followed++ >= most_emitters)
                break;
            auto e = on_rest;
            if (const auto carry = parts && !e.node.empty() ? parts->of(e.node) : std::nullopt)
                e.at = carry->place(e.at), e.facing = carry->way(e.facing);
            auto now = on_body(b.at, b.facing, e.at, e.facing,
                               static_cast<float>(scene.emitting(slot, e)));
            const auto edges = present::nozzle_edges(e);
            now.across = turned(b.facing, edges[0]), now.up = turned(b.facing, edges[1]);
            now.square = e.square_nozzle;
            sources_.note(bodies.id_of(slot) + "/" + e.id, e.effect, tick, now, jumped);
        }
    }
    were_ = std::move(are);
    for (const auto& burst : scene.bursts()) {
        if (burst.tick != tick)
            continue;
        if (burst.body < 0) {
            sources_.burst(burst.effect, tick,
                           on_body({static_cast<std::int32_t>(burst.at.x),
                                    static_cast<std::int32_t>(burst.at.y),
                                    static_cast<std::int32_t>(burst.at.z)},
                                   wide::identity(), {}, units(burst.facing),
                                   static_cast<float>(burst.level)),
                           {});
            continue;
        }
        if (bodies.serial(burst.body) != burst.serial)
            continue;
        const auto& b = world.bodies[static_cast<std::size_t>(burst.body)];
        // (A body put a little farther on every tick goes as fast as that.)
        const auto went = bodies.went(burst.body);
        const auto is = were_.find(burst.body);
        const auto step = is != were_.end()
                              ? is->second.step
                              : vec{static_cast<double>(went.x), static_cast<double>(went.y),
                                    static_cast<double>(went.z)};
        const double a_second = bodies.ticks_per_second() / 256.0;
        sources_.burst(burst.effect, tick,
                       on_body(b.at, b.facing, units(burst.offset), units(burst.facing),
                               static_cast<float>(burst.level)),
                       {step[0] * a_second, step[1] * a_second, step[2] * a_second});
    }
    sources_.forget_before(tick);
}

std::vector<present::view_particle> emitters::at(double now, const wide::vec& eye, double density,
                                                 int most) const {
    return sources_.at(now, units(eye), density, most);
}

} // namespace starspeed::games::scene3d
