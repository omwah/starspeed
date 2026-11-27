#include "games/common/controls/quick_flight_controls.h"

#include "games/common/controls/original_flight_controls.h"

#include <algorithm>
#include <cmath>
#include <utility>

namespace starspeed::games::controls {
namespace {

constexpr int frames_a_second_shared = 4; ///< a frame turns up to this share of the original's turn of a second
constexpr int pixel_turn = 0x40;          ///< a pixel of mouse movement, at mouse speed 1
constexpr int most_carried = 0x2000;      ///< 45 degrees
constexpr int stick_live_range = 111;     ///< how far a joystick goes beyond its dead middle

/// One of yaw, pitch and roll: what the frame turns, leaving in `carry` the part of the mouse's movement left over.
int turn_axis(int mouse, int stick, int keys, int most, int& carry) {
    // (The joystick speaks for a turn the mouse says nothing about; the keys add to either.)
    const int wanted = (mouse != 0 ? mouse : stick) + keys;
    const int turned = std::clamp(wanted, -most, most);
    const int excess = wanted - turned;
    const int of_mouse = excess > 0 ? std::min(excess, std::max(mouse, 0)) : std::max(excess, std::min(mouse, 0));
    carry = std::clamp(of_mouse, -most_carried, most_carried);
    return turned;
}

} // namespace

quick_flight_controls::quick_flight_controls(std::shared_ptr<const flight_tuning> tuning)
    : tuning_(std::move(tuning)) {}

void quick_flight_controls::forget_movement() {
    mouse_dx_ = mouse_dy_ = 0;
    carry_ = {};
}

flight_orders quick_flight_controls::orders(const input::input_state& in, const flight_situation&) {
    const auto o = original_orders(in);
    if (o.go_to_origin)
        forget_movement();
    return o;
}

throttle_orders quick_flight_controls::fly(const input::input_state& in, const flight_situation&) {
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
    // The throttle keys step and repeat as the original's do.
    bool throttle_key_taken = false;
    const auto t = original_throttle(in, throttle_key_taken);
    // (The joystick also moves the pointer, for the menus: that movement does not steer here.)
    mouse_dx_ += in.pointer_dx() - in.stick_pointer_dx();
    mouse_dy_ += in.pointer_dy() - in.stick_pointer_dy();
    mouse_rolls_ = in.down("flight.mouse_roll");
    stick_x_ = in.stick_x();
    stick_y_ = in.stick_y();
    stick_rolls_ = in.down("flight.stick_roll");
    return t;
}

flight::asked_turn quick_flight_controls::take_turn(const flight_situation& now) {
    // What was left over was meant for what was flown then, and a beam's hold ends it too.
    if (now.viewpoint != viewpoint_)
        carry_ = {};
    viewpoint_ = now.viewpoint;
    if (now.held)
        forget_movement();
    const int dx = std::exchange(mouse_dx_, 0), dy = std::exchange(mouse_dy_, 0);
    const auto keys = std::exchange(keys_, {});
    up_ = down_ = left_ = right_ = false;
    if (now.held)
        return {};

    const int most = std::max(now.craft_turn / frames_a_second_shared, 0);
    const double speed = tuning_ ? tuning_->mouse_speed : 1.0;
    const auto moved = [&](int pixels) { return static_cast<int>(std::lround(pixels * speed * pixel_turn)); };
    // A stick pushed all the way turns as fast as can be, and one barely moved no slower than under the original
    // layer's scale divided as the keys' is.
    const int stick_gain = std::max(0x80 / frames_a_second_shared, (most + stick_live_range - 1) / stick_live_range);
    const auto stick = flight::stick_asks(stick_x_, stick_y_, stick_rolls_); // (0x80 a step beyond the middle)
    const auto pushed = [&](int asked) { return asked / 0x80 * stick_gain; };

    flight::asked_turn turned;
    turned.yaw = turn_axis((mouse_rolls_ ? 0 : moved(dx)) + carry_.yaw, pushed(stick.yaw), keys.yaw * most, most,
                           carry_.yaw);
    turned.roll = turn_axis((mouse_rolls_ ? moved(-dx) : 0) + carry_.roll, pushed(stick.roll), keys.roll * most, most,
                            carry_.roll);
    turned.pitch = turn_axis(moved(-dy) + carry_.pitch, pushed(stick.pitch), keys.pitch * most, most, carry_.pitch);
    if (now.airplane)
        turned.pitch = -turned.pitch;
    return turned;
}

} // namespace starspeed::games::controls
