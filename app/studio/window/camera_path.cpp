// The path of a movement in the inspector: from above and from the side, with the movement's
// points as circles to drag. A circle let go is one change (path_model.h).

#include "studio/window/app.h"
#include "studio/window/strings.h"

#include <algorithm>
#include <cmath>

namespace starspeed::studio {

namespace {

// (In the usual size's points.)
constexpr float above_height = 170, side_height = 100, usual_margin = 18, usual_handle_size = 6;

} // namespace

std::optional<ImVec2> app::path_handle(const std::string& handle, bool side) const {
    const auto found = path_handles_.find({handle, side});
    if (found == path_handles_.end())
        return std::nullopt;
    return found->second;
}

std::optional<path_edit> app::inspector_path(const json& clip, const json& movement) {
    const auto id = clip.value("id", std::int64_t{0});
    if (path_drag_.clip != 0 && path_drag_.clip != id)
        path_drag_ = {};
    const auto model = movement_path(clip, movement);
    ImGui::Dummy(px(0, 6));
    if (!model) {
        ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(colour::faint), "%s",
                           tr("path.none").c_str());
        return std::nullopt;
    }
    const plan_point middle = model->middle;
    const camera_plan plan =
        model->planned(path_drag_.clip == id ? path_drag_.changed : json::object());
    const ImU32 ink = model->ship ? colour::craft : colour::camera;

    std::optional<path_edit> let_go;
    path_handles_.clear();
    const float margin = px(usual_margin), handle_size = px(usual_handle_size);
    for (const bool side : {false, true}) {
        // The two axes seen: across and up the picture.
        const std::size_t across = side ? 1 : 0, upward = side ? 2 : 1;
        ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(colour::dim), "%s",
                           tr(side          ? "path.side"
                              : model->ship ? "path.ship_above"
                                            : "path.above")
                               .c_str());
        const ImVec2 size(std::max(ImGui::GetContentRegionAvail().x, px(60)),
                          px(side ? side_height : above_height));
        const ImVec2 origin = ImGui::GetCursorScreenPos();
        ImGui::InvisibleButton(side ? "##side" : "##above", size);
        const bool hovered = ImGui::IsItemHovered();

        // The picture holds the target and every point, at one scale both ways.
        std::array<double, 2> low{middle[across], middle[upward]}, high = low;
        const auto hold = [&](const plan_point& p) {
            low = {std::min(low[0], p[across]), std::min(low[1], p[upward])};
            high = {std::max(high[0], p[across]), std::max(high[1], p[upward])};
        };
        for (const auto& p : plan.path)
            hold(p);
        for (const auto& p : plan.aims)
            hold(p);
        for (const auto& [handle, p] : plan.handles)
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
        d->AddRectFilled(origin, far, colour::back, px(4));
        d->PushClipRect(origin, far, true);
        const ImVec2 t = at(middle);
        if (model->ship)
            // (Where the ship sets out from.)
            d->AddCircle(t, px(4), colour::craft, 0, px(2));
        // The target, its nose ahead (from above: up; from the side: to the right).
        else if (side)
            d->AddTriangleFilled(ImVec2(t.x + px(9), t.y), ImVec2(t.x - px(7), t.y - px(5)),
                                 ImVec2(t.x - px(7), t.y + px(5)), colour::craft);
        else
            d->AddTriangleFilled(ImVec2(t.x, t.y - px(9)), ImVec2(t.x + px(5), t.y + px(7)),
                                 ImVec2(t.x - px(5), t.y + px(7)), colour::craft);
        for (std::size_t i = 0; i + 1 < plan.path.size(); ++i)
            d->AddLine(at(plan.path[i]), at(plan.path[i + 1]), ink, px(2));
        // What it looks at: a thin line from each end of its way.
        if (!model->ship && !plan.path.empty()) {
            if (plan.aims.empty()) {
                d->AddLine(at(plan.path.front()), t, faded(colour::camera, .35f));
                d->AddLine(at(plan.path.back()), t, faded(colour::camera, .35f));
            } else {
                for (const auto& aim : plan.aims)
                    d->AddLine(at(plan.path.front()), at(aim), faded(colour::camera, .35f));
            }
        }
        for (const auto& [handle, p] : plan.handles) {
            const ImVec2 c = at(p);
            path_handles_[{handle, side}] = c;
            const ImVec2 mouse = ImGui::GetIO().MousePos;
            const bool under =
                hovered && std::hypot(mouse.x - c.x, mouse.y - c.y) <= hit(usual_handle_size + 3);
            const bool held =
                path_drag_.clip == id && path_drag_.side == side && path_drag_.handle == handle;
            d->AddCircleFilled(c, handle_size, held || under ? colour::cream : ink);
            d->AddText(ImVec2(c.x + handle_size + px(2), c.y - px(8)), colour::text,
                       handle.c_str());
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
                path_drag_.changed = model->moved(path_drag_.handle, to, side);
            if (!ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
                let_go = model->done(path_drag_.changed);
                path_drag_ = {};
            }
        }
    }
    ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(colour::faint), "%s",
                       tr("path.drag").c_str());
    return let_go;
}

} // namespace starspeed::studio
