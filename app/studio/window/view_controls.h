#pragma once
// What the pointer does in a view, the same in every one: which button slides and which turns, how
// far a notch of the wheel goes, and the small ball in a corner that turns a view.

#include "studio/window/layout_math.h"

#include <array>
#include <cmath>
#include <imgui.h>
#include <optional>

namespace starspeed::studio {

/// What the button that went down is for: the left one takes hold of things, the right one slides,
/// and the middle one, or the right one with Shift, turns.
enum class pull { hold, slide, turn };

inline pull pull_of_click() {
    if (ImGui::IsMouseClicked(ImGuiMouseButton_Left))
        return pull::hold;
    return ImGui::IsMouseClicked(ImGuiMouseButton_Middle) || ImGui::GetIO().KeyShift ? pull::turn
                                                                                     : pull::slide;
}

/// The buttons a view takes, for `ImGui::InvisibleButton`.
inline constexpr ImGuiButtonFlags view_buttons = ImGuiButtonFlags_MouseButtonLeft |
                                                 ImGuiButtonFlags_MouseButtonRight |
                                                 ImGuiButtonFlags_MouseButtonMiddle;

/// How much nearer `notches` of the wheel come: a fifth for each.
inline double nearer_by(float notches) {
    return std::pow(1.2, static_cast<double>(notches));
}

/// How many degrees a view turns for a point the pointer moves.
inline constexpr double degrees_a_point = .35;

/// How far the pointer goes before a press is a drag and no click.
inline constexpr float drag_begins = 3;

/// The ball's radius, with its rim.
float ball_radius();
/// Draws the ball about `middle` as a view that looks `forward` has the three ways: across, ahead
/// and up, with the near ends brighter. `lit` where the pointer is on it.
void draw_ball(ImDrawList* d, ImVec2 middle, const layout::vec3& right, const layout::vec3& up,
               const layout::vec3& forward, bool lit);
bool on_ball(ImVec2 middle, ImVec2 mouse);
/// The way of the end under the pointer (none: it is on none).
std::optional<layout::vec3> ball_end(ImVec2 middle, const layout::vec3& right,
                                     const layout::vec3& up, const layout::vec3& forward,
                                     ImVec2 mouse);

/// How a view that looks from the end `way` of the ball to its middle is turned, in degrees.
struct turned {
    double yaw = 0, down = 0;
};
turned seen_from_end(const layout::vec3& way, double yaw_now);

/// A view from outside of something that is not the encounter's: a path, or a ship's hull. It looks
/// at `centre` from `distance` away, and takes the same buttons, wheel and ball as the others.
struct outside_view {
    double &yaw, &down, &distance;
    std::array<double, 3>& centre;
    std::optional<pull>& pulled;        ///< what the pointer does now (none: nothing of the view's)
    double least = 300, most = 4000000; ///< how near and how far it goes
};
/// Turns, slides and nears `view`, drawn at `at` in `size` with `focal` points for a unit a unit
/// away, and draws its ball. Whether the pointer is on the ball, which then has the click.
bool look_about(const outside_view& view, bool hovered, ImVec2 at, ImVec2 size, double focal);

} // namespace starspeed::studio
