// The path of a camera movement in the inspector: from above and from the side, the target in it,
// and the movement's points as circles to drag. A circle let go is one change of the clip's values.

#include "studio/core/camera_plan.h"
#include "studio/window/app.h"
#include "studio/window/strings.h"

#include <algorithm>
#include <cmath>

namespace starspeed::studio {

namespace {

constexpr float above_height = 170, side_height = 100, margin = 18, handle_size = 6;

} // namespace

std::optional<ImVec2> app::path_handle(const std::string& handle, bool side) const {
    const auto found = path_handles_.find({handle, side});
    if (found == path_handles_.end())
        return std::nullopt;
    return found->second;
}

bool app::camera_path(const json& clip, const json& movement, json& params) {
    const std::string name = movement.value("name", std::string());
    const auto id = clip.value("id", std::int64_t{0});
    if (path_drag_.clip != 0 && path_drag_.clip != id)
        path_drag_ = {};
    json values = camera_values(movement, params);
    if (path_drag_.clip == id)
        for (const auto& [key, value] : path_drag_.changed.items())
            values[key] = value;

    // Where the points are the world's, the target stands where the set puts it.
    plan_point middle{};
    const json bodies = set_.value("bodies", json::array());
    if (!values.value("with_target", true))
        for (const auto& body : bodies)
            if (body.value("id", std::string()) == values.value("target", std::string()) &&
                body.contains("at") && body["at"].is_array() && body["at"].size() == 3)
                for (std::size_t k = 0; k < 3; ++k)
                    middle[k] = body["at"][k].get<double>();
    const auto plan = plan_camera(name, values, middle);
    ImGui::Dummy(ImVec2(0, 6));
    if (!plan) {
        ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(colour::faint), "%s",
                           tr("path.none").c_str());
        return false;
    }

    bool let_go = false;
    path_handles_.clear();
    for (const bool side : {false, true}) {
        // The two axes seen: across and up the picture.
        const std::size_t across = side ? 1 : 0, upward = side ? 2 : 1;
        ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(colour::dim), "%s",
                           tr(side ? "path.side" : "path.above").c_str());
        const ImVec2 size(std::max(ImGui::GetContentRegionAvail().x, 60.0f),
                          side ? side_height : above_height);
        const ImVec2 origin = ImGui::GetCursorScreenPos();
        ImGui::InvisibleButton(side ? "##side" : "##above", size);
        const bool hovered = ImGui::IsItemHovered();

        // The picture holds the target and every point, at one scale both ways.
        std::array<double, 2> low{middle[across], middle[upward]}, high = low;
        const auto hold = [&](const plan_point& p) {
            low = {std::min(low[0], p[across]), std::min(low[1], p[upward])};
            high = {std::max(high[0], p[across]), std::max(high[1], p[upward])};
        };
        for (const auto& p : plan->path)
            hold(p);
        for (const auto& p : plan->aims)
            hold(p);
        for (const auto& [handle, p] : plan->handles)
            hold(p);
        float scale =
            static_cast<float>(std::min((size.x - 2 * margin) / std::max(high[0] - low[0], 200.0),
                                        (size.y - 2 * margin) / std::max(high[1] - low[1], 200.0)));
        std::array<double, 2> centre{(low[0] + high[0]) / 2, (low[1] + high[1]) / 2};
        // (Still while a circle is held, so that it stays under the pointer.)
        if (path_drag_.clip == id && path_drag_.side == side) {
            scale = path_drag_.scale;
            centre = path_drag_.middle;
        }
        const auto at = [&](const plan_point& p) {
            return ImVec2(origin.x + size.x / 2 + static_cast<float>(p[across] - centre[0]) * scale,
                          origin.y + size.y / 2 -
                              static_cast<float>(p[upward] - centre[1]) * scale);
        };

        ImDrawList* const d = ImGui::GetWindowDrawList();
        const ImVec2 far(origin.x + size.x, origin.y + size.y);
        d->AddRectFilled(origin, far, colour::back, 4);
        d->PushClipRect(origin, far, true);
        // The target, its nose ahead (from above: up; from the side: to the right).
        const ImVec2 t = at(middle);
        if (side)
            d->AddTriangleFilled(ImVec2(t.x + 9, t.y), ImVec2(t.x - 7, t.y - 5),
                                 ImVec2(t.x - 7, t.y + 5), colour::craft);
        else
            d->AddTriangleFilled(ImVec2(t.x, t.y - 9), ImVec2(t.x + 5, t.y + 7),
                                 ImVec2(t.x - 5, t.y + 7), colour::craft);
        for (std::size_t i = 0; i + 1 < plan->path.size(); ++i)
            d->AddLine(at(plan->path[i]), at(plan->path[i + 1]), colour::camera, 2);
        // What it looks at: a thin line from each end of its way.
        if (!plan->path.empty()) {
            if (plan->aims.empty()) {
                d->AddLine(at(plan->path.front()), t, faded(colour::camera, .35f));
                d->AddLine(at(plan->path.back()), t, faded(colour::camera, .35f));
            } else {
                for (const auto& aim : plan->aims)
                    d->AddLine(at(plan->path.front()), at(aim), faded(colour::camera, .35f));
            }
        }
        for (const auto& [handle, p] : plan->handles) {
            const ImVec2 c = at(p);
            path_handles_[{handle, side}] = c;
            const ImVec2 mouse = ImGui::GetIO().MousePos;
            const bool under =
                hovered && std::hypot(mouse.x - c.x, mouse.y - c.y) <= handle_size + 3;
            const bool held =
                path_drag_.clip == id && path_drag_.side == side && path_drag_.handle == handle;
            d->AddCircleFilled(c, handle_size, held || under ? colour::cream : colour::camera);
            d->AddText(ImVec2(c.x + handle_size + 2, c.y - 8), colour::text, handle.c_str());
            if (under && path_drag_.clip == 0 && ImGui::IsMouseClicked(ImGuiMouseButton_Left))
                path_drag_ = {id, handle, side, scale, centre, json::object()};
        }
        d->PopClipRect();

        if (path_drag_.clip == id && path_drag_.side == side) {
            const ImVec2 mouse = ImGui::GetIO().MousePos;
            plan_point to = middle;
            to[across] = centre[0] + (mouse.x - origin.x - size.x / 2) / scale;
            to[upward] = centre[1] - (mouse.y - origin.y - size.y / 2) / scale;
            if (ImGui::IsMouseDragging(ImGuiMouseButton_Left, 2))
                path_drag_.changed = move_camera_point(name, camera_values(movement, params),
                                                       middle, path_drag_.handle, to, side);
            if (!ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
                for (const auto& [key, value] : path_drag_.changed.items()) {
                    params[key] = value;
                    let_go = true;
                }
                path_drag_ = {};
            }
        }
    }
    ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(colour::faint), "%s",
                       tr("path.drag").c_str());
    return let_go;
}

} // namespace starspeed::studio
