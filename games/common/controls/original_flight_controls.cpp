#include "games/common/controls/original_flight_controls.h"

#include <algorithm>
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
    // A game may put two actions on one key and tell them apart by the Alt (the fighter on the
    // attitude hold's) or the Ctrl (the jettison on the spindrive's, the recall on the throttle's,
    // the detail on a thruster's key, the match speed on the kamikaze's) held with it; the original
    // games share no key.
    const bool ctrl = in.down("flight.ctrl");
    const auto shares = [&](const char* a, const char* b) { return in.shares_code(a, b); };
    const bool hold_shares = shares("flight.fighter", "flight.attitude_hold");
    const bool match_shares = shares("flight.match_speed", "flight.kamikaze");
    // (A chorded action is the key with the Ctrl held; the plain one it shares the key with is the
    // key without.)
    const auto chorded = [&](const char* action, const char* plain) {
        return in.pressed(action) && !(shares(action, plain) && !ctrl);
    };
    o.save_game = alt && in.pressed("flight.guided_missile");
    o.load_game = alt && in.pressed("flight.load");
    o.status_page = in.pressed("flight.status");
    // (With the Alt held the Tab belongs to the window system; the original's E is taken as it
    // was.)
    o.engine_room = in.pressed("flight.engine_room") && !(alt && in.code_pressed("key:tab"));
    o.probe = in.pressed("flight.probe");
    o.hail = in.pressed("flight.hail");
    o.undock = in.pressed("flight.undock");
    o.board = !alt && in.pressed("flight.board");
    o.hoist = in.pressed("flight.hoist");
    o.navigate = in.pressed("flight.navigate");
    const bool drive_key =
        in.pressed("flight.spindrive") && !(ctrl && shares("flight.spindrive", "flight.jettison"));
    o.spindrive = !alt && drive_key;
    o.emergency_spindrive = alt && drive_key;
    o.next_view = in.pressed("flight.view_next");
    // (Alt with it is the program's sound switch, which takes the key first.)
    o.next_window = !alt && in.pressed("flight.window_next");
    o.next_cinematic = !alt && in.pressed("flight.cinematic_next");
    o.match_speed = chorded("flight.match_speed", "flight.kamikaze");
    o.return_chassis = chorded("flight.missile_return", "flight.throttle_up") &&
                       chorded("flight.missile_return", "flight.surge_forward");
    o.go_to_origin = in.pressed("flight.origin");
    o.lower_detail =
        (shares("flight.detail", "flight.sway_right") ? ctrl : alt) && in.pressed("flight.detail");
    o.toggle_airplane = alt && in.pressed("flight.airplane");
    o.toggle_hold = alt && in.pressed("flight.attitude_hold");
    o.toggle_assist = alt && in.pressed("flight.flight_assist");
    o.fire = in.down("flight.fire");
    o.jettison = chorded("flight.jettison", "flight.spindrive");
    o.next_target = in.pressed("flight.target_next");
    o.radar_out = in.pressed("flight.radar_out");
    o.radar_in = !alt && in.pressed("flight.radar_in");
    o.show_frame_rate = alt && in.pressed("flight.radar_in");
    o.kamikaze = in.pressed("flight.kamikaze") && !(match_shares && ctrl);
    o.guided_missile = !alt && in.pressed("flight.guided_missile");
    o.fighter = in.pressed("flight.fighter") && !(hold_shares && alt);
    return o;
}

void thruster_latch::note(const input::input_state& in) {
    constexpr const char* actions[8] = {
        "flight.sway_right", "flight.sway_left",  "flight.heave_up",      "flight.heave_down",
        "flight.roll_left",  "flight.roll_right", "flight.surge_forward", "flight.surge_back"};
    // (A thruster's key pressed with the Ctrl held is the chorded action's: the detail's, the
    // recall's. A key held before the Ctrl went down goes on thrusting.)
    const bool ctrl = in.down("flight.ctrl");
    for (int i = 0; i < 8; ++i) {
        const bool down = in.pressed(actions[i]) || in.down(actions[i]);
        if (!down) {
            chorded_[i] = false;
            continue;
        }
        if (in.pressed(actions[i]))
            chorded_[i] = ctrl && ((i == 0 && in.shares_code(actions[i], "flight.detail")) ||
                                   (i == 6 && in.shares_code(actions[i], "flight.missile_return")));
        if (!chorded_[i])
            held_[i] = true;
    }
}

thruster_orders thruster_latch::take() {
    thruster_orders out;
    out.sway = (held_[0] ? 1 : 0) - (held_[1] ? 1 : 0);
    out.heave = (held_[2] ? 1 : 0) - (held_[3] ? 1 : 0);
    out.roll = (held_[4] ? 1 : 0) - (held_[5] ? 1 : 0);
    out.surge = (held_[6] ? 1 : 0) - (held_[7] ? 1 : 0);
    for (auto& h : held_)
        h = false;
    return out;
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
    // (The throttle's key held with the Ctrl is the recall's, where the game puts it on that key.)
    const bool recall_key =
        in.down("flight.ctrl") && in.shares_code("flight.throttle_up", "flight.missile_return");
    const bool full = struck("flight.throttle_full"),
               up = !recall_key && struck("flight.throttle_up");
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

throttle_orders original_flight_controls::fly(const input::input_state& in,
                                              const flight_situation& now) {
    thrusters_.note(in);
    take_steering_key(in, keys_, key_taken_);
    const auto t = original_throttle(in, key_taken_);
    // (The joystick also moves the pointer, for the menus: that movement does not steer here.)
    const int dx = in.mouse_steer_dx(), dy = in.mouse_steer_dy();
    if (!now.pointing) {
        mouse_dx_ += dx;
        mouse_dy_ += dy;
    }
    mouse_rolls_ = in.down("flight.mouse_roll");
    stick_x_ = in.stick_x();
    stick_y_ = in.stick_y();
    stick_rolls_ = in.down("flight.stick_roll");
    return t;
}

flight::asked_turn original_flight_controls::take_turn(const flight_situation& now) {
    const int dx = std::exchange(mouse_dx_, 0), dy = std::exchange(mouse_dy_, 0);
    auto keys = std::exchange(keys_, {});
    key_taken_ = false;
    if (now.key_percent > 100) {
        const auto more = [&](int asked) {
            return std::clamp(asked * now.key_percent / 100, -0x7FFF, 0x7FFF);
        };
        keys = {more(keys.yaw), more(keys.pitch), more(keys.roll)};
    }
    return flight::original_asks(dx, dy, mouse_rolls_, now.airplane, keys,
                                 flight::stick_asks(stick_x_, stick_y_, stick_rolls_));
}

std::unique_ptr<flight_controls> make_original_flight_controls() {
    return std::make_unique<original_flight_controls>();
}

} // namespace starspeed::games::controls
