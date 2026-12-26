#include "studio/core/camera_plan.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <numbers>

namespace starspeed::studio {

using json = nlohmann::ordered_json;

namespace {

constexpr double most_point = 4194304;
constexpr std::string_view prefix = "starspeed.camera_";

plan_point point_of(const json& values, const char* key) {
    plan_point out{};
    if (const auto found = values.find(key);
        found != values.end() && found->is_array() && found->size() == 3)
        for (std::size_t k = 0; k < 3; ++k)
            if ((*found)[k].is_number())
                out[k] = (*found)[k].get<double>();
    return out;
}

double number_of(const json& values, const char* key) {
    const auto found = values.find(key);
    return found != values.end() && found->is_number() ? found->get<double>() : 0;
}

std::int64_t held(double value, double least = -most_point, double most = most_point) {
    return std::llround(std::clamp(value, least, most));
}

/// Where the orbit is after `turned` degrees from its start.
plan_point on_orbit(const json& values, const plan_point& middle, double turned) {
    const double angle = (number_of(values, "start") + turned) * std::numbers::pi / 180;
    const double radius = number_of(values, "radius");
    return {middle[0] + radius * std::sin(angle), middle[1] + radius * std::cos(angle),
            middle[2] + number_of(values, "height")};
}

/// The points a movement names, by the keys of its values.
std::vector<const char*> keys_of(std::string_view kind) {
    if (kind == "hold")
        return {"at"};
    if (kind == "push_in" || kind == "pull_back")
        return {"from", "to"};
    if (kind == "pan")
        return {"at", "from", "to"};
    if (kind == "follow")
        return {"at", "look_at"};
    return {};
}

} // namespace

json camera_values(const json& movement, const json& params) {
    json out = json::object();
    for (const auto& param : movement.value("params", json::array()))
        if (param.contains("default"))
            out[param.value("name", std::string())] = param["default"];
    for (const auto& [key, value] : params.items())
        out[key] = value;
    return out;
}

std::optional<camera_plan> plan_camera(std::string_view name, const json& values,
                                       const plan_point& middle) {
    if (!name.starts_with(prefix))
        return std::nullopt;
    const std::string_view kind = name.substr(prefix.size());
    camera_plan out;
    if (kind == "orbit") {
        const double degrees = number_of(values, "degrees");
        const int steps = std::clamp(static_cast<int>(std::abs(degrees) / 5) + 1, 1, 144);
        // (More than a whole turn draws the same circle again.)
        const double drawn = std::clamp(degrees, -360.0, 360.0);
        for (int k = 0; k <= steps; ++k)
            out.path.push_back(on_orbit(values, middle, drawn * k / steps));
        out.handles = {{"start", on_orbit(values, middle, 0)},
                       {"end", on_orbit(values, middle, degrees)}};
        return out;
    }
    const auto keys = keys_of(kind);
    if (keys.empty())
        return std::nullopt;
    for (const char* key : keys)
        out.handles.emplace_back(key, point_of(values, key));
    if (kind == "hold" || kind == "follow")
        out.path = {point_of(values, "at")};
    else if (kind == "pan")
        out.path = {point_of(values, "at")};
    else
        out.path = {point_of(values, "from"), point_of(values, "to")};
    if (kind == "pan")
        out.aims = {point_of(values, "from"), point_of(values, "to")};
    if (values.contains("look_at"))
        out.aims = {point_of(values, "look_at")};
    if (kind != "follow" && kind != "pan" && values.contains("look_at"))
        out.handles.emplace_back("look_at", point_of(values, "look_at"));
    return out;
}

json move_camera_point(std::string_view name, const json& values, const plan_point& middle,
                       const std::string& handle, const plan_point& to, bool side) {
    json out = json::object();
    if (!name.starts_with(prefix))
        return out;
    if (name.substr(prefix.size()) != "orbit") {
        plan_point at = point_of(values, handle.c_str());
        for (std::size_t k = side ? 1 : 0; k < (side ? std::size_t{3} : std::size_t{2}); ++k)
            at[k] = to[k];
        out[handle] = json::array({held(at[0]), held(at[1]), held(at[2])});
        return out;
    }
    if (side) {
        out["height"] = held(to[2] - middle[2]);
        return out;
    }
    const double right = to[0] - middle[0], ahead = to[1] - middle[1];
    const double heading = std::atan2(right, ahead) * 180 / std::numbers::pi;
    if (handle == "start") {
        out["start"] = held(heading, -360, 360);
        out["radius"] = held(std::hypot(right, ahead), 1);
    } else {
        // (The turn nearest to the one it has, so that it can be drawn on past a whole turn.)
        const double now = number_of(values, "degrees");
        const double turned = heading - number_of(values, "start");
        out["degrees"] = held(turned + 360 * std::round((now - turned) / 360), -3600, 3600);
    }
    return out;
}

} // namespace starspeed::studio
