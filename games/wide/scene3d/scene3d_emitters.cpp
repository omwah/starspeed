#include "games/wide/scene3d/scene3d_emitters.h"

#include "games/wide/scene3d/scene3d_director.h"

#include <array>

namespace starspeed::games::scene3d {

namespace {

namespace wide = combat::wide;
using moment = present::particle_sources::moment;
using vec = present::particle_sources::vec;

/// A place in fine units, in whole ones and parts of them.
vec units(const wide::vec& v) {
    return {v.x / 256.0, v.y / 256.0, v.z / 256.0};
}

/// Fine units in whole ones.
std::array<float, 3> units(const vec64& v) {
    return {static_cast<float>(v.x) / 256, static_cast<float>(v.y) / 256,
            static_cast<float>(v.z) / 256};
}

/// `at` on a body and the way `facing` from there, both in the body's axes, in the world's.
moment on_body(const wide::vec& body, const wide::mat& turned, const std::array<float, 3>& at,
               const std::array<float, 3>& facing, float level) {
    const auto turn = [&turned](const std::array<float, 3>& v) {
        const auto out = wide::rotate(turned, {static_cast<std::int64_t>(v[0] * 256.0),
                                               static_cast<std::int64_t>(v[1] * 256.0),
                                               static_cast<std::int64_t>(v[2] * 256.0)});
        return vec{static_cast<double>(out.x) / 256, static_cast<double>(out.y) / 256,
                   static_cast<double>(out.z) / 256};
    };
    const auto place = turn(at);
    const auto here = units(body);
    // (The way is made a thousand long first: it may be given as short as [0, 0, 1].)
    return {{here[0] + place[0], here[1] + place[1], here[2] + place[2]},
            turn({facing[0] * 1000, facing[1] * 1000, facing[2] * 1000}),
            level};
}

} // namespace

emitters::emitters(const director& scene)
    : sources_(scene.setup().particles, scene.bodies().ticks_per_second()) {}

void emitters::note(const director& scene, std::int64_t tick) {
    const auto& bodies = scene.bodies();
    const auto& world = bodies.fight().world_ref();
    decltype(were_) are;
    for (int slot = 0; slot < bodies.slots(); ++slot) {
        const auto* const on_model = scene.emitters_of(slot);
        if (!on_model || !bodies.shown(slot) || bodies.blast(slot) || bodies.shot(slot))
            continue;
        const auto& b = world.bodies[static_cast<std::size_t>(slot)];
        const auto serial = bodies.serial(slot);
        are[slot] = {serial, b.at};
        // (Put somewhere, not moved there.)
        const auto was = were_.find(slot);
        const auto went = bodies.went(slot);
        const bool elsewhere = was != were_.end() && was->second.first == serial &&
                               (was->second.second.x != b.at.x || was->second.second.y != b.at.y ||
                                was->second.second.z != b.at.z);
        const bool jumped = elsewhere && went.x == 0 && went.y == 0 && went.z == 0;
        for (const auto& e : *on_model)
            sources_.note(bodies.id_of(slot) + "/" + e.id, e.effect, tick,
                          on_body(b.at, b.facing, e.at, e.facing,
                                  static_cast<float>(scene.emitting(slot, e))),
                          jumped);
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
        const auto went = bodies.went(burst.body);
        const double a_second = bodies.ticks_per_second() / 256.0;
        sources_.burst(burst.effect, tick,
                       on_body(b.at, b.facing, units(burst.offset), units(burst.facing),
                               static_cast<float>(burst.level)),
                       {static_cast<double>(went.x) * a_second,
                        static_cast<double>(went.y) * a_second,
                        static_cast<double>(went.z) * a_second});
    }
    sources_.forget_before(tick);
}

std::vector<present::view_particle> emitters::at(double now, const wide::vec& eye,
                                                 double density) const {
    return sources_.at(now, units(eye), density);
}

} // namespace starspeed::games::scene3d
