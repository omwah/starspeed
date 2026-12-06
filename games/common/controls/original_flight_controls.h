#pragma once

#include "games/common/controls/flight_controls.h"

namespace starspeed::games::controls {

// The original's handling of its keys, for layers that keep it.

/// What a tick's keys ask of the ship.
flight_orders original_orders(const input::input_state& in);
/// Takes the frame's steering key into `keys`: once for a press and once for each automatic repeat, one key a frame
/// (`key_taken` says whether the frame has had its key).
void take_steering_key(const input::input_state& in, flight::asked_turn& keys, bool& key_taken);
/// What the throttle keys ask this tick. One held works again with each automatic repeat, within the same one key a
/// frame.
throttle_orders original_throttle(const input::input_state& in, bool& key_taken);

/// Which thrusters' keys have been down since the last `take`: one that was pressed or held in any
/// tick counts once.
class thruster_latch {
public:
    void note(const input::input_state& in);
    thruster_orders take();

private:
    bool held_[8] = {};
    bool chorded_[8] = {}; ///< the key was pressed with the Ctrl held, for the chorded action
};

/// The controls of the original games: its keys and their Shift and Alt combinations, the mouse's movement summed up
/// between frames, a joystick read at each frame, and one steering or repeating throttle key a frame.
class original_flight_controls final : public flight_controls {
public:
    flight_orders orders(const input::input_state& in, const flight_situation& now) override;
    throttle_orders fly(const input::input_state& in, const flight_situation& now) override;
    flight::asked_turn take_turn(const flight_situation& now) override;
    thruster_orders take_thrusters() override { return thrusters_.take(); }

private:
    thruster_latch thrusters_;
    int mouse_dx_ = 0, mouse_dy_ = 0;
    bool mouse_rolls_ = false;    ///< the mouse's second button is held
    int stick_x_ = 0, stick_y_ = 0; ///< the joystick as last seen
    bool stick_rolls_ = false;
    flight::asked_turn keys_;     ///< by the steering key of this frame
    bool key_taken_ = false;      ///< whether this frame has had its key
};

std::unique_ptr<flight_controls> make_original_flight_controls();

} // namespace starspeed::games::controls
