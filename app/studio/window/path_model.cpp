// The paths the window draws with handles. A camera movement's is worked out from its values
// (camera_plan.h). A ship's is the way the game itself flies it: the scene is played through the
// clip and the body's places are kept; its handles are the places the movement is given, the place
// it sets out from where the set file says that, and the end of an orbit.

#include "studio/core/ship_plan.h"
#include "studio/window/app.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <numbers>

namespace starspeed::studio {

namespace {

constexpr int trail_pieces = 48;

/// What a path's points are measured from, and where the target is in those axes.
void camera_frame(stage* on, const json& set, const json& values, path_model& out) {
    const std::string target = values.value("target", std::string());
    if (values.value("with_target", true)) {
        if (on)
            if (const auto body = on->body(target))
                out.frame = *body;
        return;
    }
    // (The world's points: the target stands where the set puts it.)
    for (const auto& body : set.value("bodies", json::array()))
        if (body.value("id", std::string()) == target && body.contains("at") &&
            body["at"].is_array() && body["at"].size() == 3)
            for (std::size_t k = 0; k < 3; ++k)
                out.middle[k] = body["at"][k].get<double>();
}

/// The axes the numbers of `place` are measured in, at the tick the stage is at.
place_axes axes_of(stage& on, const json& place) {
    place_axes out;
    if (!place.is_object())
        return out;
    if (place.contains("toward")) {
        // (Asked for by the place itself, as a body of the sky has no place of its own.)
        json one = place;
        one["distance"] = 1 << 20;
        if (const auto at = on.where(one.dump())) {
            const double far = std::hypot((*at)[0], (*at)[1], (*at)[2]);
            if (far > 0)
                out.ahead = {(*at)[0] / far, (*at)[1] / far, (*at)[2] / far};
        }
        return out;
    }
    const bool dock = place.contains("dock");
    if (!dock && !place.contains("of"))
        return out;
    constexpr int far = 4096;
    const auto probe = [&](int right, int ahead, int up) {
        json one = place;
        one[dock ? "offset" : "at"] = json::array({right, ahead, up});
        return on.where(one.dump());
    };
    const auto zero = probe(0, 0, 0), right = probe(far, 0, 0), ahead = probe(0, far, 0),
               up = probe(0, 0, far);
    if (!zero || !right || !ahead || !up)
        return out;
    out.origin = *zero;
    for (std::size_t k = 0; k < 3; ++k) {
        out.right[k] = ((*right)[k] - (*zero)[k]) / far;
        out.ahead[k] = ((*ahead)[k] - (*zero)[k]) / far;
        out.up[k] = ((*up)[k] - (*zero)[k]) / far;
    }
    return out;
}

/// The beat of the scene at which the clip `id` starts first (none: it is in no used list).
std::optional<double> beat_of_clip(const json& model, std::int64_t id) {
    std::optional<double> first;
    for (const auto& clip : model["clips"])
        if (clip.value("id", std::int64_t{0}) == id)
            return clip.value("at", 0.0);
    for (const auto& [name, pattern] : model["patterns"].items())
        for (const auto& inner : pattern["clips"])
            if (inner.value("id", std::int64_t{0}) == id)
                for (const auto& use : model["clips"])
                    if (use.value("pattern", std::string()) == name) {
                        const double at = use.value("at", 0.0) + inner.value("at", 0.0);
                        first = std::min(first.value_or(at), at);
                    }
    return first;
}

/// Whether no other movement of the body starts before the beat `at`: the body then stands where
/// the set file puts it.
bool first_movement(const json& model, const std::string& body, std::int64_t id, double at) {
    const auto earlier = [&](const json& clips) {
        return std::ranges::any_of(clips, [&](const json& other) {
            if (other.value("kind", std::string()) != "move" ||
                other.value("body", std::string()) != body ||
                other.value("id", std::int64_t{0}) == id)
                return false;
            const auto starts = beat_of_clip(model, other.value("id", std::int64_t{0}));
            return starts && *starts < at;
        });
    };
    if (earlier(model["clips"]))
        return false;
    for (const auto& [name, pattern] : model["patterns"].items())
        if (earlier(pattern["clips"]))
            return false;
    return true;
}

} // namespace

/// The ship's path and what can be taken of it, found by playing the scene through the clip; the
/// stage is left at the tick it was at.
void app::read_ship_path(const json& clip, const json& movement) {
    const auto id = clip.value("id", std::int64_t{0});
    std::string key = std::to_string(id) + model_.dump() + set_.dump();
    if (ship_path_.key == key)
        return;
    ship_path_ = {};
    if (!stage_)
        return;
    const auto starts = beat_of_clip(model_, id);
    if (!starts)
        return;
    ship_path_.key = std::move(key);
    const double tempo = model_.value("tempo", 120.0);
    const auto tick_of = [&](double beats) {
        return static_cast<std::int64_t>(std::llround(beats * ticks_a_second * 60.0 / tempo));
    };
    const std::string body = clip.value("body", std::string());
    const std::int64_t before = std::max<std::int64_t>(stage_->at(), 0);
    const std::int64_t from = tick_of(*starts);
    // (A movement may run past the scene's end, where nothing is left to look at.)
    const std::int64_t to =
        std::max(from, std::min(tick_of(*starts + clip.value("beats", 0.0)),
                                tick_of(model_.value("beats", 0.0)) - 1));
    stage_->listen({});

    const json values = camera_values(movement, clip.value("params", json::object()));
    const std::string name = movement.value("name", std::string());
    using kind = ship_handle::kind;
    const auto hold = [&](kind what, const std::string& handle, const json& place,
                          const plan_point& at, const place_axes& axes) {
        ship_path_.handles.push_back({what, handle, at, place, axes});
    };
    const auto places = [&](const auto& each) {
        for (const auto& param : movement["params"])
            if (const std::string held = param["name"];
                param["type"] == "place" && values.contains(held))
                each(held, values[held]);
    };
    // (A place found from another body is found as that body is when the place is taken: the set
    // file's as the scene begins, a movement's as its clip starts.)
    if (first_movement(model_, body, id, *starts) && stage_->seek(0))
        for (const auto& one : set_.value("bodies", json::array()))
            if (one.value("id", std::string()) == body) {
                const json place = one.value("at", json::array({0, 0, 0}));
                if (const auto at = stage_->where(place.dump()))
                    hold(kind::start, "start", place, *at, axes_of(*stage_, place));
            }
    plan_point centre{};
    const json around{{"of", values.value("of", json())}, {"at", {0, 0, 0}}};
    if (stage_->seek(from)) {
        places([&](const std::string& held, const json& value) {
            // (A pack's movement may have a value of the name of the set file's place.)
            if (held == "start")
                std::erase_if(ship_path_.handles,
                              [](const auto& one) { return one.what == kind::start; });
            if (held == "offset" && values.contains("of"))
                return;
            if (const auto at = stage_->where(value.dump()))
                hold(kind::place, held, value, *at, axes_of(*stage_, value));
        });
        if (name == "starspeed.dock") {
            for (const char* other : {"sys.world", "sys.world_still", "sys.second", "sys.sun"}) {
                const json place{{"dock", std::string(other) + ".dock"}, {"optional", true}};
                if (const auto at = stage_->where(place.dump()))
                    ship_path_.docks.emplace_back(other, *at);
            }
            for (const auto& [other, at] : ship_path_.docks)
                if (values.value("at", std::string()) == other)
                    hold(kind::dock, "at", json(), at, {});
        }
        if (name == "starspeed.orbit")
            centre = stage_->where(around.dump()).value_or(centre);
    }

    for (int k = 0; k <= trail_pieces; ++k) {
        if (!stage_->seek(from + (to - from) * k / trail_pieces))
            break;
        if (const auto at = stage_->body(body))
            ship_path_.trail.push_back(at->origin);
        if (stage_->ended())
            break;
    }

    // (Kept beside another body to the end, along that body's axes.)
    places([&](const std::string& held, const json& value) {
        if (held != "offset" || !values.contains("of") || !value.is_array())
            return;
        const json place{{"of", values["of"]}, {"at", value}};
        if (const auto at = stage_->where(place.dump()))
            hold(kind::offset, held, place, *at, axes_of(*stage_, place));
    });
    if (name == "starspeed.orbit" && !ship_path_.trail.empty()) {
        if (const auto last = stage_->where(around.dump())) {
            const plan_point& first = ship_path_.trail.front();
            const double right = first[0] - centre[0], ahead = first[1] - centre[1];
            ship_path_.centre = *last;
            ship_path_.start = std::atan2(right, ahead) * 180 / std::numbers::pi;
            const double radius = values.contains("radius") ? values["radius"].get<double>()
                                                            : std::hypot(right, ahead);
            const double end = (ship_path_.start + values.value("degrees", 90.0)) *
                               std::numbers::pi / 180;
            hold(kind::turn, "end", json(),
                 {(*last)[0] + radius * std::sin(end), (*last)[1] + radius * std::cos(end),
                  first[2]},
                 {});
        }
    }
    static_cast<void>(stage_->seek(before));
    shown_ = -1;
}

std::optional<path_model> app::movement_path(const json& clip, const json& movement) {
    const std::string kind = clip.value("kind", std::string());
    const auto id = clip.value("id", std::int64_t{0});
    const json params = clip.value("params", json::object());
    const json values = camera_values(movement, params);
    path_model out;
    if (kind == "camera_move") {
        const std::string name = movement.value("name", std::string());
        if (!plan_camera(name, values, {}))
            return std::nullopt;
        camera_frame(stage_.get(), set_, values, out);
        const plan_point middle = out.middle;
        out.planned = [=](const json& changed) {
            json now = values;
            for (const auto& [key, value] : changed.items())
                now[key] = value;
            return *plan_camera(name, now, middle);
        };
        out.moved = [=](const std::string& handle, const plan_point& to, bool side) {
            return move_camera_point(name, values, middle, handle, to, side);
        };
        out.done = [=](const json& changed) -> std::optional<path_edit> {
            json next = params;
            for (const auto& [key, value] : changed.items())
                next[key] = value;
            if (next == params)
                return std::nullopt;
            return path_edit{"clip.set", {{"id", id}, {"values", {{"params", next}}}}};
        };
        return out;
    }
    if (kind != "move")
        return std::nullopt;
    read_ship_path(clip, movement);
    if (ship_path_.trail.empty())
        return std::nullopt;
    out.ship = true;
    out.middle = ship_path_.trail.front();
    const ship_path held = ship_path_;
    const std::string body = clip.value("body", std::string());
    // (How near a dock a handle is to be let go to be at it again: a small part of the path.)
    double reach = 0;
    for (const auto& handle : held.handles)
        for (std::size_t k = 0; k < 3; ++k)
            reach = std::max(reach, std::abs(handle.at[k] - out.middle[k]));
    const double snap = std::max(reach / 50, 40.0);
    out.planned = [held](const json& changed) {
        camera_plan plan;
        plan.path = held.trail;
        for (const auto& handle : held.handles) {
            plan_point at = handle.at;
            if (changed.contains(handle.name))
                for (std::size_t k = 0; k < 3; ++k)
                    at[k] = changed[handle.name][k].get<double>();
            plan.handles.emplace_back(handle.name, at);
        }
        // (With a handle held the way is not flown again until it is let go: straight lines.)
        if (!changed.empty()) {
            plan.path = {held.trail.front()};
            for (const auto& [name, at] : plan.handles)
                if (name == "start")
                    plan.path.front() = at;
                else
                    plan.path.push_back(at);
        }
        return plan;
    };
    out.moved = [held](const std::string& handle, const plan_point& to, bool side) {
        json changed = json::object();
        for (const auto& one : held.handles)
            if (one.name == handle) {
                plan_point at = one.at;
                for (std::size_t k = side ? 1 : 0;
                     k < (side ? std::size_t{3} : std::size_t{2}); ++k)
                    at[k] = to[k];
                changed[handle] = json::array({at[0], at[1], at[2]});
            }
        return changed;
    };
    out.done = [=](const json& changed) -> std::optional<path_edit> {
        for (const auto& handle : held.handles) {
            if (!changed.contains(handle.name))
                continue;
            plan_point to{};
            for (std::size_t k = 0; k < 3; ++k)
                to[k] = changed[handle.name][k].get<double>();
            json next = params;
            if (handle.what == ship_handle::kind::start) {
                const json place = moved_place(handle.place, to, handle.axes, snap);
                if (place == handle.place)
                    return std::nullopt;
                return path_edit{"scene.set_body", {{"id", body}, {"values", {{"at", place}}}}};
            }
            if (handle.what == ship_handle::kind::dock) {
                // (The dock nearest to where it is let go.)
                const auto apart = [&](const std::pair<std::string, plan_point>& dock) {
                    return std::hypot(dock.second[0] - to[0], dock.second[1] - to[1],
                                      dock.second[2] - to[2]);
                };
                next["at"] = std::ranges::min_element(held.docks, {}, apart)->first;
            } else if (handle.what == ship_handle::kind::turn) {
                const double right = to[0] - held.centre[0], ahead = to[1] - held.centre[1];
                const double turned =
                    std::atan2(right, ahead) * 180 / std::numbers::pi - held.start;
                const double now = values.value("degrees", 90.0);
                next["degrees"] = std::clamp<std::int64_t>(
                    std::llround(turned + 360 * std::round((now - turned) / 360)), -3600, 3600);
                next["radius"] = std::clamp<std::int64_t>(
                    std::llround(std::hypot(right, ahead)), 1, 4000000);
            } else if (handle.what == ship_handle::kind::offset) {
                next[handle.name] = moved_place(handle.place, to, handle.axes, snap)["at"];
            } else {
                next[handle.name] = moved_place(handle.place, to, handle.axes, snap);
            }
            if (next == params)
                return std::nullopt;
            return path_edit{"clip.set", {{"id", id}, {"values", {{"params", next}}}}};
        }
        return std::nullopt;
    };
    return out;
}

} // namespace starspeed::studio
