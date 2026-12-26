#include "studio/core/ship_plan.h"

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace starspeed::studio {

using json = nlohmann::ordered_json;

json moved_place(const json& place, const plan_point& to, const place_axes& axes, double snap) {
    const auto held = [](double v) {
        constexpr double most = 4194304;
        return std::llround(std::clamp(v, -most, most));
    };
    plan_point from{};
    for (std::size_t k = 0; k < 3; ++k)
        from[k] = to[k] - axes.origin[k];
    const auto along = [&](const plan_point& axis) {
        const double length = axis[0] * axis[0] + axis[1] * axis[1] + axis[2] * axis[2];
        return length > 0 ? (from[0] * axis[0] + from[1] * axis[1] + from[2] * axis[2]) / length
                          : 0.0;
    };
    const auto local = [&] {
        return json{held(along(axes.right)), held(along(axes.ahead)), held(along(axes.up))};
    };
    if (place.is_object() && place.contains("toward")) {
        json out = place;
        out["distance"] = held(std::max(along(axes.ahead), 0.0));
        return out;
    }
    if (place.is_object() && place.contains("of")) {
        json out = place;
        out["at"] = local();
        return out;
    }
    if (place.is_object() && place.contains("dock")) {
        json out = place;
        const json offset = local();
        if (std::hypot(offset[0].get<double>(), offset[1].get<double>(),
                       offset[2].get<double>()) < snap)
            out.erase("offset");
        else
            out["offset"] = offset;
        return out;
    }
    return json{held(to[0]), held(to[1]), held(to[2])};
}

} // namespace starspeed::studio
