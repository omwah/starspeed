// A picture of a 3D scene between two ticks (see the header).
#include "games/wide/scene3d/scene3d_between.h"

#include "games/wide/scene3d/scene3d_director.h"

#include <algorithm>

namespace starspeed::games::scene3d {

namespace {

namespace wide = combat::wide;

constexpr std::int64_t whole = 65536;

wide::vec part_way(const wide::vec& from, const wide::vec& to, std::int64_t part) {
    const auto one = [part](std::int32_t a, std::int32_t b) {
        return static_cast<std::int32_t>(a + (std::int64_t{b} - a) * part / whole);
    };
    return {one(from.x, to.x), one(from.y, to.y), one(from.z, to.z)};
}

/// Whether the two attitudes are so near (each axis within about 20 degrees) that one is a tick
/// of turning from the other, and not a new attitude put on at once.
bool near(const wide::mat& a, const wide::mat& b) {
    for (std::size_t axis = 0; axis < 3; ++axis) {
        double dot = 0, aa = 0, bb = 0;
        for (std::size_t k = 0; k < 3; ++k) {
            const double x = a[axis + 3 * k], y = b[axis + 3 * k];
            dot += x * y, aa += x * x, bb += y * y;
        }
        if (dot <= 0 || dot * dot < 0.88 * aa * bb)
            return false;
    }
    return true;
}

wide::mat part_way(const wide::mat& from, const wide::mat& to, std::int64_t part) {
    if (!near(from, to))
        return to;
    wide::mat out{};
    for (std::size_t k = 0; k < out.size(); ++k)
        out[k] = static_cast<std::int32_t>(from[k] + (std::int64_t{to[k]} - from[k]) * part / whole);
    return out;
}

} // namespace

void between::keep(const director& scene) {
    const auto& world = scene.bodies();
    const auto& now = world.fight().world_ref();
    bodies_.assign(static_cast<std::size_t>(std::max(0, now.count)), {});
    for (std::size_t i = 0; i < bodies_.size(); ++i)
        bodies_[i] = {world.serial(static_cast<int>(i)), now.bodies[i].at, now.bodies[i].facing};
    seen_ = {scene.eye(), scene.fov()};
    camera_ = scene.viewing();
    cockpit_ = scene.viewing_cockpit();
    kept_ = true;
}

between::picture::picture(const between* from, director& scene, std::int32_t part)
    : scene_(&scene), seen_{scene.eye(), scene.fov()} {
    if (!from || !from->kept_ || part < 0 || part >= whole)
        return;
    auto& world = scene.bodies();
    auto& now = world.fight().world_ref();
    bool jumped = false;
    const auto count = std::min(from->bodies_.size(), static_cast<std::size_t>(std::max(0, now.count)));
    for (std::size_t i = 0; i < count; ++i) {
        const auto& was = from->bodies_[i];
        const int slot = static_cast<int>(i);
        auto& body = now.bodies[i];
        if (was.serial == 0 || world.serial(slot) != was.serial)
            continue;
        const auto went = world.went(slot);
        const bool moved_there = went.x != 0 || went.y != 0 || went.z != 0 || world.blast(slot) ||
                                 world.shot(slot);
        const bool elsewhere =
            body.at.x != was.at.x || body.at.y != was.at.y || body.at.z != was.at.z;
        if (elsewhere && !moved_there) {
            jumped = true; // (put somewhere: shown there at once)
            continue;
        }
        back_.push_back({i, body.at, body.facing});
        if (elsewhere)
            body.at = part_way(was.at, body.at, part);
        body.facing = part_way(was.facing, body.facing, part);
    }
    // (The camera too, but not across a cut, nor after a body that was put somewhere, which it may
    // be watching.)
    if (jumped || scene.viewing() != from->camera_ || scene.viewing_cockpit() != from->cockpit_ ||
        !near(from->seen_.eye.facing, seen_.eye.facing))
        return;
    seen_.eye.at = part_way(from->seen_.eye.at, seen_.eye.at, part);
    seen_.eye.facing = part_way(from->seen_.eye.facing, seen_.eye.facing, part);
    seen_.fov = static_cast<int>(from->seen_.fov +
                                 (std::int64_t{seen_.fov} - from->seen_.fov) * part / whole);
}

between::picture::~picture() {
    auto& now = scene_->bodies().fight().world_ref();
    for (const auto& one : back_) {
        now.bodies[one.slot].at = one.at;
        now.bodies[one.slot].facing = one.facing;
    }
}

} // namespace starspeed::games::scene3d
