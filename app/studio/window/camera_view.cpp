// A camera movement's path over the preview: the scene at the moment shown, looked at from
// outside, with the path, a level grid at the target, a line dropped to it from each point, and
// the points as circles to drag.

#include "studio/core/camera_plan.h"
#include "studio/window/app.h"
#include "studio/window/strings.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace starspeed::studio {

namespace {

constexpr float handle_size = 7;
constexpr int view_fov = 50;

double radians(double degrees) {
    return degrees * std::numbers::pi / 180;
}

/// A place in the axes of `frame` as a place of the world.
stage_point in_world(const stage_frame& frame, const plan_point& p) {
    stage_point out{};
    for (std::size_t k = 0; k < 3; ++k)
        out[k] =
            frame.origin[k] + frame.right[k] * p[0] + frame.ahead[k] * p[1] + frame.up[k] * p[2];
    return out;
}

/// What a path's points are measured from, and where the target is in those axes.
struct path_frame {
    stage_frame frame;
    plan_point middle{};
};

path_frame frame_of(stage& on, const json& set, const json& values) {
    path_frame out;
    const std::string target = values.value("target", std::string());
    if (values.value("with_target", true)) {
        if (const auto body = on.body(target))
            out.frame = *body;
        return out;
    }
    // (The world's points: the target stands where the set puts it, as in the inspector.)
    for (const auto& body : set.value("bodies", json::array()))
        if (body.value("id", std::string()) == target && body.contains("at") &&
            body["at"].is_array() && body["at"].size() == 3)
            for (std::size_t k = 0; k < 3; ++k)
                out.middle[k] = body["at"][k].get<double>();
    return out;
}

} // namespace

std::optional<ImVec2> app::preview_handle(const std::string& handle) const {
    const auto found = preview_handles_.find(handle);
    if (found == preview_handles_.end())
        return std::nullopt;
    return found->second;
}

const json* app::path_shown() const {
    if (chosen_.what != selection::kind::clip || model_.is_null())
        return nullptr;
    const json* clip = nullptr;
    for (const auto& one : model_["clips"])
        if (one.value("id", std::int64_t{0}) == chosen_.clip)
            clip = &one;
    for (const auto& [name, pattern] : model_["patterns"].items())
        for (const auto& one : pattern["clips"])
            if (one.value("id", std::int64_t{0}) == chosen_.clip)
                clip = &one;
    if (!clip || clip->value("kind", std::string()) != "camera_move" ||
        !plan_camera(clip->value("movement", std::string()), json::object(), {}))
        return nullptr;
    return clip;
}

void app::aim_preview() {
    const json* const clip = path_view_.on && !playing_ ? path_shown() : nullptr;
    const json* movement = nullptr;
    if (clip)
        for (const auto& m : movements_)
            if (m["name"] == clip->value("movement", std::string()) &&
                m["version"] == clip->value("version", std::int64_t{1}))
                movement = &m;
    if (!movement) {
        stage_->look_from(std::nullopt);
        return;
    }
    const std::string name = movement->value("name", std::string());
    const json values = camera_values(*movement, clip->value("params", json::object()));
    const auto from = frame_of(*stage_, set_, values);
    // Fitted once to a clip, so that nothing shifts under the pointer as it is changed.
    if (path_view_.clip != chosen_.clip || path_view_.movement != name) {
        const auto plan = plan_camera(name, values, from.middle);
        plan_point low = from.middle, high = from.middle;
        const auto hold = [&](const plan_point& p) {
            for (std::size_t k = 0; k < 3; ++k) {
                low[k] = std::min(low[k], p[k]);
                high[k] = std::max(high[k], p[k]);
            }
        };
        for (const auto& p : plan->path)
            hold(p);
        for (const auto& [handle, p] : plan->handles)
            hold(p);
        double reach = 0;
        for (std::size_t k = 0; k < 3; ++k) {
            path_view_.centre[k] = (low[k] + high[k]) / 2;
            reach += (high[k] - low[k]) * (high[k] - low[k]);
        }
        path_view_.distance = std::max(std::sqrt(reach) * 2.1, 1800.0);
        path_view_.clip = chosen_.clip;
        path_view_.movement = name;
        path_view_.handle.clear();
    }
    const double yaw = radians(path_view_.yaw), down = radians(path_view_.down);
    plan_point eye = path_view_.centre;
    eye[0] -= std::sin(yaw) * std::cos(down) * path_view_.distance;
    eye[1] -= std::cos(yaw) * std::cos(down) * path_view_.distance;
    eye[2] += std::sin(down) * path_view_.distance;
    stage_->look_from(stage_viewpoint{in_world(from.frame, eye),
                                      in_world(from.frame, path_view_.centre), view_fov});
}

void app::camera_over_preview(ImVec2 at, ImVec2 size) {
    preview_handles_.clear();
    const json* const clip = path_shown();
    if (!clip)
        return;
    const json* movement = nullptr;
    for (const auto& m : movements_)
        if (m["name"] == clip->value("movement", std::string()) &&
            m["version"] == clip->value("version", std::int64_t{1}))
            movement = &m;
    if (!movement)
        return;
    const std::string name = movement->value("name", std::string());
    const json params = clip->value("params", json::object());
    json values = camera_values(*movement, params);
    for (const auto& [key, value] : path_view_.changed.items())
        if (!path_view_.handle.empty())
            values[key] = value;
    const auto from = frame_of(*stage_, set_, values);
    const auto plan = plan_camera(name, values, from.middle);
    if (!plan)
        return;

    ImGuiIO& io = ImGui::GetIO();
    ImGui::SetCursorScreenPos(at);
    ImGui::InvisibleButton("##path", size,
                           ImGuiButtonFlags_MouseButtonLeft | ImGuiButtonFlags_MouseButtonRight);
    const bool hovered = ImGui::IsItemHovered(), active = ImGui::IsItemActive();

    const auto seen = [&](const plan_point& p) -> std::optional<ImVec2> {
        const auto share = stage_->on_picture(in_world(from.frame, p));
        if (!share)
            return std::nullopt;
        return ImVec2(at.x + static_cast<float>((*share)[0]) * size.x,
                      at.y + static_cast<float>((*share)[1]) * size.y);
    };
    ImDrawList* const d = ImGui::GetWindowDrawList();
    const auto line = [&](const plan_point& a, const plan_point& b, ImU32 ink, float thick = 1) {
        // (In pieces, so that only the part behind the eye is lost.)
        constexpr int pieces = 16;
        std::optional<ImVec2> last = seen(a);
        for (int i = 1; i <= pieces; ++i) {
            plan_point p{};
            for (std::size_t k = 0; k < 3; ++k)
                p[k] = a[k] + (b[k] - a[k]) * i / pieces;
            const auto next = seen(p);
            if (last && next)
                d->AddLine(*last, *next, ink, thick);
            last = next;
        }
    };
    d->PushClipRect(at, ImVec2(at.x + size.x, at.y + size.y), true);

    // A level grid at the target.
    const plan_point middle = from.middle;
    const double reach = path_view_.distance * .5;
    double step = 100;
    while (step * 8 < reach)
        step *= 2;
    for (double v = -step * 6; v <= step * 6 + 1; v += step) {
        const ImU32 ink = faded(colour::dim, std::abs(v) < 1 ? .5f : .2f);
        line({middle[0] + v, middle[1] - step * 6, middle[2]},
             {middle[0] + v, middle[1] + step * 6, middle[2]}, ink);
        line({middle[0] - step * 6, middle[1] + v, middle[2]},
             {middle[0] + step * 6, middle[1] + v, middle[2]}, ink);
    }
    // The lines dropped to it.
    const auto drop = [&](const plan_point& p, ImU32 ink) {
        const plan_point foot{p[0], p[1], middle[2]};
        line(p, foot, faded(ink, .8f), 1.5f);
        line({foot[0] - step * .08, foot[1], foot[2]}, {foot[0] + step * .08, foot[1], foot[2]},
             ink, 2);
        line({foot[0], foot[1] - step * .08, foot[2]}, {foot[0], foot[1] + step * .08, foot[2]},
             ink, 2);
    };
    for (std::size_t i = 0; i + 1 < plan->path.size(); ++i)
        line(plan->path[i], plan->path[i + 1], colour::camera, 3);
    // What it looks at, from each end of its way.
    if (!plan->path.empty()) {
        for (const auto& aim : plan->aims)
            line(plan->path.front(), aim, faded(colour::camera, .4f));
        if (plan->aims.empty()) {
            line(plan->path.front(), middle, faded(colour::camera, .4f));
            line(plan->path.back(), middle, faded(colour::camera, .4f));
        }
    }
    // The scene's own camera at this moment.
    if (const auto eye = stage_->own_eye()) {
        const auto share = stage_->on_picture(*eye);
        if (share) {
            const ImVec2 c(at.x + static_cast<float>((*share)[0]) * size.x,
                           at.y + static_cast<float>((*share)[1]) * size.y);
            d->AddRect(ImVec2(c.x - 8, c.y - 6), ImVec2(c.x + 8, c.y + 6), colour::cream, 2, 2.0f);
            // (Under its mark, clear of the name of a circle it stands on.)
            d->AddText(ImVec2(c.x - 12, c.y + 9), colour::cream, tr("path.camera").c_str());
        }
    }
    const ImVec2 mouse = io.MousePos;
    for (const auto& [handle, p] : plan->handles) {
        drop(p, colour::camera);
        const auto c = seen(p);
        if (!c)
            continue;
        preview_handles_[handle] = *c;
        const bool under = hovered && std::hypot(mouse.x - c->x, mouse.y - c->y) <= handle_size + 3;
        d->AddCircleFilled(*c, handle_size,
                           path_view_.handle == handle || under ? colour::cream : colour::camera);
        d->AddCircle(*c, handle_size, colour::back);
        d->AddText(ImVec2(c->x + handle_size + 3, c->y - 8), colour::text, handle.c_str());
        if (under && path_view_.handle.empty() && ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
            path_view_.handle = handle;
            path_view_.changed = json::object();
        }
    }
    d->AddText(nullptr, 0, ImVec2(at.x + 8, at.y + 6), colour::dim, tr("path.over").c_str(),
               nullptr, size.x - 16);
    d->PopClipRect();

    // Turning and nearing.
    if (active && path_view_.handle.empty() && ImGui::IsMouseDown(ImGuiMouseButton_Right)) {
        path_view_.yaw += static_cast<double>(io.MouseDelta.x) * .4;
        path_view_.down =
            std::clamp(path_view_.down + static_cast<double>(io.MouseDelta.y) * .3, 5.0, 85.0);
    }
    if (hovered && io.MouseWheel != 0)
        path_view_.distance =
            std::clamp(path_view_.distance * std::pow(0.87, static_cast<double>(io.MouseWheel)),
                       300.0, 4000000.0);

    if (path_view_.handle.empty())
        return;
    // The point under the pointer: found by trying, at the height the circle had (with Shift, at
    // the place on the level it had).
    const auto start = plan_camera(name, camera_values(*movement, params), from.middle);
    if (ImGui::IsMouseDragging(ImGuiMouseButton_Left, 2))
        for (const auto& [handle, was] : start->handles) {
            if (handle != path_view_.handle)
                continue;
            const bool raise = io.KeyShift;
            plan_point now = was;
            for (const auto& [key, held] : plan->handles)
                if (key == handle)
                    now = held;
            const double nudge = std::max(path_view_.distance / 20, 50.0);
            bool found = false;
            for (int i = 0; i < 8; ++i) {
                const auto here = seen(now);
                plan_point a = now, b = now;
                a[raise ? 2 : 0] += nudge;
                b[1] += nudge;
                const auto along = seen(a), ahead = seen(b);
                if (!here || !along || !ahead)
                    break;
                const double mx = mouse.x - here->x, my = mouse.y - here->y;
                if (raise) {
                    const double per = (along->y - here->y) / nudge;
                    if (std::abs(per) < 1e-4)
                        break;
                    now[2] += std::clamp(my / per, -path_view_.distance, path_view_.distance);
                    found = true;
                    continue;
                }
                const double ax = (along->x - here->x) / nudge, ay = (along->y - here->y) / nudge;
                const double bx = (ahead->x - here->x) / nudge, by = (ahead->y - here->y) / nudge;
                const double det = ax * by - ay * bx;
                if (std::abs(det) < 1e-7)
                    break;
                const double limit = path_view_.distance / 2;
                now[0] += std::clamp((mx * by - my * bx) / det, -limit, limit);
                now[1] += std::clamp((ax * my - ay * mx) / det, -limit, limit);
                found = true;
            }
            if (found)
                for (const auto& [key, value] :
                     move_camera_point(name, camera_values(*movement, params), from.middle, handle,
                                       now, raise)
                         .items())
                    path_view_.changed[key] = value;
        }
    if (!ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
        json next = params;
        for (const auto& [key, value] : path_view_.changed.items())
            next[key] = value;
        path_view_.handle.clear();
        path_view_.changed = json::object();
        if (next != params)
            edit("clip.set", {{"id", chosen_.clip}, {"values", {{"params", next}}}});
    }
}

} // namespace starspeed::studio
