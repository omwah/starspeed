#include "studio/window/view_controls.h"

#include "studio/window/theme.h"

#include <algorithm>
#include <array>
#include <numbers>

namespace starspeed::studio {

namespace {

using layout::vec3;

struct tip {
    vec3 way;
    ImU32 ink;
    bool plus;
};

/// The ends of the ball, the farthest first.
std::array<tip, 6> tips_of(const vec3& forward) {
    std::array<tip, 6> all{{{{1, 0, 0}, colour::ship, true},
                            {{-1, 0, 0}, colour::ship, false},
                            {{0, 1, 0}, colour::sound, true},
                            {{0, -1, 0}, colour::sound, false},
                            {{0, 0, 1}, colour::camera, true},
                            {{0, 0, -1}, colour::camera, false}}};
    std::ranges::stable_sort(all, [&](const tip& a, const tip& b) {
        return layout::dot(a.way, forward) > layout::dot(b.way, forward);
    });
    return all;
}

float arm() {
    return px(28);
}

ImVec2 place_of(ImVec2 middle, const vec3& way, const vec3& right, const vec3& up) {
    return {middle.x + static_cast<float>(layout::dot(way, right)) * arm(),
            middle.y - static_cast<float>(layout::dot(way, up)) * arm()};
}

} // namespace

float ball_radius() {
    return arm() + px(9);
}

void draw_ball(ImDrawList* d, ImVec2 middle, const vec3& right, const vec3& up, const vec3& forward,
               bool lit) {
    d->AddCircleFilled(middle, ball_radius(), faded(lit ? colour::control : colour::raised, .85f));
    d->AddCircle(middle, ball_radius(), lit ? colour::dim : colour::line, 0, px(1.5f));
    for (const auto& one : tips_of(forward)) {
        const ImVec2 end = place_of(middle, one.way, right, up);
        if (one.plus) {
            d->AddLine(middle, end, one.ink, px(2.5f));
            d->AddCircleFilled(end, px(6.5f), one.ink);
        } else {
            d->AddCircleFilled(end, px(4.5f), faded(one.ink, .45f));
        }
    }
}

bool on_ball(ImVec2 middle, ImVec2 mouse) {
    return std::hypot(mouse.x - middle.x, mouse.y - middle.y) <= ball_radius();
}

std::optional<vec3> ball_end(ImVec2 middle, const vec3& right, const vec3& up, const vec3& forward,
                             ImVec2 mouse) {
    std::optional<vec3> found;
    for (const auto& one : tips_of(forward)) { // (the nearest of two that lie over each other)
        const ImVec2 end = place_of(middle, one.way, right, up);
        if (std::hypot(mouse.x - end.x, mouse.y - end.y) <= hit(9))
            found = one.way;
    }
    return found;
}

turned seen_from_end(const vec3& way, double yaw_now) {
    turned out{yaw_now, std::asin(std::clamp(way.z, -1.0, 1.0)) * 180 / std::numbers::pi};
    if (std::hypot(way.x, way.y) > .01)
        out.yaw = std::atan2(-way.x, -way.y) * 180 / std::numbers::pi;
    out.down = std::clamp(out.down, -89.0, 89.0);
    return out;
}

bool look_about(const outside_view& view, bool hovered, ImVec2 at, ImVec2 size, double focal) {
    const ImGuiIO& io = ImGui::GetIO();
    const auto looks = [&] {
        return layout::orbit{
            {view.centre[0], view.centre[1], view.centre[2]}, view.yaw, view.down, view.distance};
    };
    // The middle goes as far as the pointer does, at the distance of what is looked at.
    const auto slide = [&](double x, double y) {
        const auto o = looks();
        const vec3 by = (o.right() * x - o.up() * y) * (view.distance / std::max(focal, 1.0));
        view.centre[0] += by.x;
        view.centre[1] += by.y;
        view.centre[2] += by.z;
    };
    const auto o = looks();
    const ImVec2 ball(at.x + size.x - ball_radius() - 10, at.y + ball_radius() + 10);
    const bool over = hovered && on_ball(ball, io.MousePos);
    draw_ball(ImGui::GetWindowDrawList(), ball, o.right(), o.up(), o.forward(), over);
    const auto turn = [&](double yaw, double down) {
        view.yaw = yaw;
        view.down = std::clamp(down, -85.0, 85.0);
    };
    if (hovered && !view.pulled) {
        if (ImGui::IsMouseClicked(ImGuiMouseButton_Left) && over) {
            if (const auto way = ball_end(ball, o.right(), o.up(), o.forward(), io.MousePos)) {
                const auto seen = seen_from_end(*way, view.yaw);
                turn(seen.yaw, seen.down);
            }
            view.pulled = pull::turn;
        } else if (ImGui::IsMouseClicked(ImGuiMouseButton_Right) ||
                   ImGui::IsMouseClicked(ImGuiMouseButton_Middle)) {
            view.pulled = pull_of_click();
        }
    } else if (view.pulled) {
        if (!ImGui::IsMouseDown(ImGuiMouseButton_Left) &&
            !ImGui::IsMouseDown(ImGuiMouseButton_Right) &&
            !ImGui::IsMouseDown(ImGuiMouseButton_Middle))
            view.pulled.reset();
        else if (*view.pulled == pull::slide)
            slide(-io.MouseDelta.x, -io.MouseDelta.y);
        else
            turn(view.yaw + io.MouseDelta.x * degrees_a_point,
                 view.down + io.MouseDelta.y * degrees_a_point);
    }
    if (hovered && io.MouseWheel != 0) {
        // (What is under the pointer stays under it.)
        const double was = view.distance;
        const double now = std::clamp(was / nearer_by(io.MouseWheel), view.least, view.most);
        slide((io.MousePos.x - at.x - size.x / 2) * (1 - now / was),
              (io.MousePos.y - at.y - size.y / 2) * (1 - now / was));
        view.distance = now;
    }
    return over || view.pulled.has_value();
}

} // namespace starspeed::studio
