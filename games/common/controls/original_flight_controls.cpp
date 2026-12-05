#include "games/common/controls/original_flight_controls.h"

#include <utility>

namespace starspeed::games::controls {

flight_orders original_orders(const input::input_state& in) {
    const bool shift = in.down("flight.shift"), alt = in.down("flight.alt");
    flight_orders o;
    // A practice fight is left with Escape; the pod's key is Escape with a Shift held.
    o.leave_practice = in.pressed("flight.escape_pod");
    o.escape_pod = in.pressed("flight.escape_pod") && shift;
    // The pause's key (not the original's): with a Shift held, Escape is the pod's.
    o.pause = in.pressed("flight.pause") && !shift;
    o.save_game = alt && in.pressed("flight.guided_missile");
    o.load_game = alt && in.pressed("flight.load");
    o.status_page = in.pressed("flight.status");
    o.engine_room = in.pressed("flight.engine_room");
    o.probe = in.pressed("flight.probe");
    o.navigate = in.pressed("flight.navigate");
    o.spindrive = !alt && in.pressed("flight.spindrive");
    o.emergency_spindrive = alt && in.pressed("flight.spindrive");
    o.next_view = in.pressed("flight.view_next");
    o.match_speed = in.pressed("flight.match_speed");
    o.return_chassis = in.pressed("flight.missile_return");
    o.go_to_origin = in.pressed("flight.origin");
    o.lower_detail = alt && in.pressed("flight.detail");
    o.toggle_airplane = alt && in.pressed("flight.airplane");
    o.toggle_hold = alt && in.pressed("flight.attitude_hold");
    o.toggle_assist = alt && in.pressed("flight.flight_assist");
    o.fire = in.down("flight.fire");
    o.jettison = in.pressed("flight.jettison");
    o.next_target = in.pressed("flight.target_next");
    o.radar_out = in.pressed("flight.radar_out");
    o.radar_in = !alt && in.pressed("flight.radar_in");
    o.show_frame_rate = alt && in.pressed("flight.radar_in");
    o.kamikaze = in.pressed("flight.kamikaze");
    o.guided_missile = !alt && in.pressed("flight.guided_missile");
    o.fighter = in.pressed("flight.fighter");
    return o;
}

void take_steering_key(const input::input_state& in, flight::asked_turn& keys, bool& key_taken) {
    const bool shift = in.down("flight.shift");
    // A steering key turns what is flown at the next game frame, as far as it can turn in one: once for the press and
    // once for each automatic repeat (the original takes one key a frame from the keyboard).
    constexpr std::pair<const char*, flight::steering_key> steering[] = {
        {"flight.pitch_up", flight::steering_key::up},
        {"flight.pitch_down", flight::steering_key::down},
        {"flight.left", flight::steering_key::left},
        {"flight.right", flight::steering_key::right}};
    for (const auto& [action, key] : steering)
        if (!key_taken && (in.pressed(action) || in.repeated(action))) {
            keys = flight::key_asks(key, shift);
            key_taken = true;
        }
}

throttle_orders original_throttle(const input::input_state& in, bool& key_taken) {
    const bool shift = in.down("flight.shift");
    // A throttle key held works again with each automatic repeat, one key a frame like the steering keys.
    const auto struck = [&](const char* action) {
        if (in.pressed(action))
            return true;
        if (key_taken || !in.repeated(action))
            return false;
        key_taken = true;
        return true;
    };
    const bool full = struck("flight.throttle_full"), up = struck("flight.throttle_up");
    const bool down = struck("flight.throttle_down");
    throttle_orders t;
    // (With Shift, the keys for a step up and a step down go all the way.)
    if (full || (shift && up))
        t.faster = throttle_move::all_the_way;
    else if (up)
        t.faster = throttle_move::step;
    if (down)
        t.slower = shift ? throttle_move::all_the_way : throttle_move::step;
    return t;
}

flight_orders original_flight_controls::orders(const input::input_state& in, const flight_situation&) {
    return original_orders(in);
}

throttle_orders original_flight_controls::fly(const input::input_state& in, const flight_situation&) {
    take_steering_key(in, keys_, key_taken_);
    const auto t = original_throttle(in, key_taken_);
    // (The joystick also moves the pointer, for the menus: that movement does not steer here.)
    mouse_dx_ += in.mouse_steer_dx();
    mouse_dy_ += in.mouse_steer_dy();
    mouse_rolls_ = in.down("flight.mouse_roll");
    stick_x_ = in.stick_x();
    stick_y_ = in.stick_y();
    stick_rolls_ = in.down("flight.stick_roll");
    return t;
}

flight::asked_turn original_flight_controls::take_turn(const flight_situation& now) {
    const int dx = std::exchange(mouse_dx_, 0), dy = std::exchange(mouse_dy_, 0);
    const auto keys = std::exchange(keys_, {});
    key_taken_ = false;
    return flight::original_asks(dx, dy, mouse_rolls_, now.airplane, keys,
                                 flight::stick_asks(stick_x_, stick_y_, stick_rolls_));
}

std::unique_ptr<flight_controls> make_original_flight_controls() {
    return std::make_unique<original_flight_controls>();
}

} // namespace starspeed::games::controls
