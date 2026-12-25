#include "games/common/controls/quick_flight_controls.h"

#include "games/common/controls/original_flight_controls.h"

#include <algorithm>
#include <cmath>
#include <utility>

namespace starspeed::games::controls {
namespace {

constexpr int frames_a_second_shared = 4; ///< a frame turns up to this share of the original's turn of a second
constexpr int pixel_turn = 0x40;          ///< a pixel of mouse movement, at mouse speed 1
constexpr int stick_live_range = 111;     ///< how far a joystick goes beyond its dead middle
constexpr int fine_turn_steps = 256; ///< the mouse speed in these parts, and a step of turn in them

/// One of yaw, pitch and roll: what the frame turns.
int turn_axis(int mouse, int stick, int keys, int most) {
    // (The joystick speaks for a turn the mouse says nothing about; the keys add to either.)
    return std::clamp((mouse != 0 ? mouse : stick) + keys, -most, most);
}

} // namespace

quick_flight_controls::quick_flight_controls(std::shared_ptr<const flight_tuning> tuning)
    : tuning_(std::move(tuning)) {}

flight_orders quick_flight_controls::orders(const input::input_state& in, const flight_situation&) {
    return original_orders(in);
}

throttle_orders quick_flight_controls::fly(const input::input_state& in,
                                           const flight_situation& now) {
    const bool shift = in.down("flight.shift");
    // A steering key counts in every frame in which it is held, however briefly.
    const auto steer = [&](const char* action, bool& counted, int& axis, int way) {
        if (!counted && (in.pressed(action) || in.down(action))) {
            counted = true;
            axis += way;
        }
    };
    steer("flight.pitch_up", up_, keys_.pitch, 1);
    steer("flight.pitch_down", down_, keys_.pitch, -1);
    steer("flight.left", left_, shift ? keys_.roll : keys_.yaw, shift ? 1 : -1);
    steer("flight.right", right_, shift ? keys_.roll : keys_.yaw, shift ? -1 : 1);
    thrusters_.note(in);
    // The throttle keys step and repeat as the original's do.
    bool throttle_key_taken = false;
    const auto t = original_throttle(in, throttle_key_taken);
    // (The joystick also moves the pointer, for the menus: that movement does not steer here.)
    const int dx = in.mouse_steer_dx(), dy = in.mouse_steer_dy();
    const int fine_dx = in.mouse_steer_fine_dx(), fine_dy = in.mouse_steer_fine_dy();
    if (!now.pointing) {
        mouse_dx_ += dx;
        mouse_dy_ += dy;
        fine_dx_ += fine_dx;
        fine_dy_ += fine_dy;
    }
    mouse_rolls_ = in.down("flight.mouse_roll");
    stick_x_ = in.stick_x();
    stick_y_ = in.stick_y();
    stick_rolls_ = in.down("flight.stick_roll");
    return t;
}

flight::asked_turn quick_flight_controls::take_turn(const flight_situation& now) {
    const int dx = std::exchange(mouse_dx_, 0), dy = std::exchange(mouse_dy_, 0);
    const long long fine_dx = std::exchange(fine_dx_, 0), fine_dy = std::exchange(fine_dy_, 0);
    const auto keys = std::exchange(keys_, {});
    up_ = down_ = left_ = right_ = false;
    if (now.held)
        return {};

    const int most = std::max(now.craft_turn / frames_a_second_shared, 0);
    const double speed = tuning_ ? tuning_->mouse_speed : 1.0;
    const auto moved = [&](int pixels) { return static_cast<int>(std::lround(pixels * speed * pixel_turn)); };
    // Finely: the movement in fine steps times the speed in 256ths, its turn in 65536ths of a step,
    // what is left of a step carried (so the turns of all the frames add up to the movement's,
    // whatever frames it fell in).
    const long long speed_steps = std::max(1L, std::lround(speed * fine_turn_steps));
    const auto finely = [&](long long fine, long long& carry) {
        const long long whole =
            static_cast<long long>(input::input_state::fine_steps) * fine_turn_steps;
        const long long value = carry + fine * speed_steps * pixel_turn;
        const long long turn = value / whole - (value % whole != 0 && value < 0 ? 1 : 0);
        carry = value - turn * whole;
        return static_cast<int>(std::clamp<long long>(turn, -0x10000, 0x10000));
    };
    const int mouse_x = now.fine_mouse ? finely(fine_dx, carry_x_) : moved(dx);
    const int mouse_y = now.fine_mouse ? finely(fine_dy, carry_y_) : moved(dy);
    // A stick pushed all the way turns as fast as can be, and one barely moved no slower than under the original
    // layer's scale divided as the keys' is.
    const int stick_gain = std::max(0x80 / frames_a_second_shared, (most + stick_live_range - 1) / stick_live_range);
    const auto stick = flight::stick_asks(stick_x_, stick_y_, stick_rolls_); // (0x80 a step beyond the middle)
    const auto pushed = [&](int asked) { return asked / 0x80 * stick_gain; };

    flight::asked_turn turned;
    turned.yaw = turn_axis(mouse_rolls_ ? 0 : mouse_x, pushed(stick.yaw), keys.yaw * most, most);
    turned.roll =
        turn_axis(mouse_rolls_ ? -mouse_x : 0, pushed(stick.roll), keys.roll * most, most);
    turned.pitch = turn_axis(-mouse_y, pushed(stick.pitch), keys.pitch * most, most);
    if (now.airplane)
        turned.pitch = -turned.pitch;
    return turned;
}

} // namespace starspeed::games::controls
