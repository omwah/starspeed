// The player's input as a free camera takes it (see the header).
#include "games/wide/screens/free_input.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>

namespace starspeed::games::screens {

namespace {

constexpr int turn = 65536;          ///< a whole turn
constexpr int stick_dead = 16;       ///< a stick this near its middle is at rest
constexpr int stick_full = 127;

} // namespace

free_camera_input read_free_camera(const input::input_state& in, int fov, int ticks_per_second,
                                   double mouse_speed, bool inverted) {
    const int rate = std::max(1, ticks_per_second);
    const auto held = [&](const char* action) { return in.down(action) || in.pressed(action); };
    const auto axis = [&](const char* more, const char* less) {
        return (held(more) ? 1 : 0) - (held(less) ? 1 : 0);
    };
    free_camera_input out;
    // (A thruster's key held with the Ctrl is another action's.)
    if (!in.down("flight.ctrl")) {
        out.right = axis("flight.sway_right", "flight.sway_left");
        out.up = axis("flight.heave_up", "flight.heave_down");
        out.ahead = axis("flight.surge_forward", "flight.surge_back");
        out.roll = axis("flight.roll_right", "flight.roll_left");
    }
    // A sixth of a turn a second at 60 degrees across, slower through a longer lens.
    const int key_turn = std::max(1, turn / 6 * fov / 60 / rate);
    const bool shift = in.down("flight.shift");
    const int sideways = axis("flight.right", "flight.left");
    if (shift)
        out.roll = std::clamp(out.roll + sideways, -1, 1);
    else
        out.yaw = sideways * key_turn;
    out.pitch = axis("flight.pitch_up", "flight.pitch_down") * key_turn;
    out.roll *= std::max(1, turn / 6 / rate);

    // The mouse, in 256ths of a step of steering (320 of which cross the picture): crossing the
    // picture turns the camera one and a half times what the picture shows.
    const long long speed = std::max(1L, std::lround(mouse_speed * 256));
    const auto moved = [&](long long fine) {
        return static_cast<int>(fine * speed * fov * turn / (256LL * 256 * 320 * 240));
    };
    const int up_way = inverted ? -1 : 1;
    out.yaw += moved(in.mouse_steer_fine_dx());
    out.pitch -= moved(in.mouse_steer_fine_dy()) * up_way;

    const auto pushed = [&](int v) {
        const int beyond = std::max(0, std::abs(v) - stick_dead);
        const int most = std::max(1, turn / 4 * fov / 60 / rate);
        const int by = std::min(beyond, stick_full - stick_dead) * most / (stick_full - stick_dead);
        return v < 0 ? -by : by;
    };
    out.yaw += pushed(in.stick_x());
    out.pitch -= pushed(in.stick_y()) * up_way;

    const auto notches = [&](const char* action) {
        int n = 0;
        for (const auto& code : in.bound().codes(action))
            n += code.starts_with("mouse:wheel") ? in.times_pressed(code) : 0;
        return std::max(n, in.pressed(action) ? 1 : 0);
    };
    out.zoom = notches("camera.zoom_in") - notches("camera.zoom_out");
    return out;
}

} // namespace starspeed::games::screens
