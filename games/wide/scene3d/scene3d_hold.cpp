// The bodies of a 3D scene that are held (see the header).
#include "games/wide/scene3d/scene3d_hold.h"

#include "core/words.h"
#include "games/wide/scene3d/scene3d_director.h"
#include "games/wide/scene3d/scene3d_poses.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <nlohmann/json.hpp>
#include <optional>
#include <type_traits>

namespace starspeed::games::scene3d {

namespace {

namespace wide = combat::wide;

} // namespace

core::result<hold_order> read_hold(const nlohmann::json& one, const std::string& what) {
    const auto wrong = [&] {
        return core::fail(core::errc::invalid, core::tr("scene3d_hold.must_be", {what}));
    };
    const auto text = [&](const char* key) {
        const auto at = one.find(key);
        return at != one.end() && at->is_string() ? at->get<std::string>() : std::string();
    };
    if (!one.is_object())
        return wrong();
    for (const auto& [key, value] : one.items())
        if (key != "by" && key != "part" && key != "offset" && key != "turn")
            return wrong();
    hold_order out;
    out.by = text("by"), out.part = text("part");
    if (!scene_name(out.by) || out.part.empty())
        return wrong();
    const auto three = [&](const char* key, double most, double times, auto& to) {
        const auto at = one.find(key);
        if (at == one.end())
            return true;
        if (!at->is_array() || at->size() != 3)
            return false;
        for (std::size_t k = 0; k < 3; ++k) {
            const auto& v = (*at)[k];
            if (!v.is_number() || !(std::abs(v.get<double>()) <= most))
                return false;
            to[k] = static_cast<std::remove_reference_t<decltype(to[k])>>(
                std::llround(v.get<double>() * times));
        }
        return true;
    };
    if (!three("offset", static_cast<double>(ceilings::place), 256, out.offset) ||
        !three("turn", 360, 1, out.turn))
        return wrong();
    return out;
}

held_in_place::held_in_place(director& scene, double now) : scene_(&scene) {
    auto& bodies = scene.bodies();
    if (!bodies.any_held())
        return;
    auto& placed = bodies.fight().world_ref().bodies;
    std::vector<char> seen(static_cast<std::size_t>(bodies.slots()), 0); // (1: looked at; 2: moved)
    // (Each after the one it follows. Of a ring of followers, the last keeps its place.)
    const auto place = [&](const auto& again, int slot) -> bool {
        if (slot < 0 || slot >= bodies.slots())
            return false;
        auto& mark = seen[static_cast<std::size_t>(slot)];
        if (mark != 0)
            return mark == 2;
        mark = 1;
        const auto* const track = bodies.following(slot);
        if (!track)
            return false;
        const bool carried = again(again, track->leader);
        if (!carried && track->part.empty())
            return false;
        const auto& by = placed[static_cast<std::size_t>(track->leader)];
        auto& body = placed[static_cast<std::size_t>(slot)];
        vec64 offset = track->offset;
        wide::mat facing = by.facing;
        if (!track->part.empty()) {
            const auto parts = parts_of_model(scene, track->leader, now);
            const auto hand = parts ? parts->hung_on(track->part) : std::nullopt;
            if (!hand)
                return false; // (the model is another now)
            const auto q30 = [](double v) {
                return static_cast<std::int32_t>(
                    std::llround(std::clamp(v, -1.0, 1.0) * static_cast<double>(wide::one)));
            };
            wide::mat turn{};
            for (std::size_t row = 0; row < 3; ++row)
                for (std::size_t column = 0; column < 3; ++column)
                    turn[3 * row + column] = q30(hand->turn[row][column]);
            const auto fine = [](double v) -> std::int64_t {
                constexpr double farthest = 1 << 30;
                return std::llround(std::clamp(v * 256, -farthest, farthest));
            };
            const auto off = wide::rotate(turn, track->offset);
            offset = {fine(hand->move[0]) + off.x, fine(hand->move[1]) + off.y,
                      fine(hand->move[2]) + off.z};
            facing = wide::orthonormal(wide::multiply(
                by.facing, wide::multiply(turn, wide::from_angles(track->held[0], track->held[1],
                                                                  track->held[2]))));
        } else if (bodies.turning(slot)) {
            facing = body.facing; // (it turns by itself: only its place is carried)
        }
        back_.push_back({static_cast<std::size_t>(slot), body.at, body.facing});
        const auto at = held_place(in_axes_of({by.at.x, by.at.y, by.at.z}, by.facing, offset));
        body.at = {static_cast<std::int32_t>(at.x), static_cast<std::int32_t>(at.y),
                   static_cast<std::int32_t>(at.z)};
        body.facing = facing;
        mark = 2;
        return true;
    };
    for (int slot = 0; slot < bodies.slots(); ++slot)
        place(place, slot);
}

held_in_place::~held_in_place() {
    auto& bodies = scene_->bodies().fight().world_ref().bodies;
    for (const auto& one : back_) {
        bodies[one.slot].at = one.at;
        bodies[one.slot].facing = one.facing;
    }
}

} // namespace starspeed::games::scene3d
