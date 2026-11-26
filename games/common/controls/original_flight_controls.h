#pragma once

#include "games/common/controls/flight_controls.h"

namespace starspeed::games::controls {

/// The controls of the original games: its keys and their Shift and Alt combinations, the mouse's movement summed up
/// between frames, a joystick read at each frame, and one steering or repeating throttle key a frame.
class original_flight_controls final : public flight_controls {
public:
    flight_orders orders(const input::input_state& in, const flight_situation& now) override;
    throttle_orders fly(const input::input_state& in, const flight_situation& now) override;
    flight::asked_turn take_turn(const flight_situation& now) override;

private:
    int mouse_dx_ = 0, mouse_dy_ = 0;
    bool mouse_rolls_ = false;    ///< the mouse's second button is held
    int stick_x_ = 0, stick_y_ = 0; ///< the joystick as last seen
    bool stick_rolls_ = false;
    flight::asked_turn keys_;     ///< by the steering key of this frame
    bool key_taken_ = false;      ///< whether this frame has had its key
};

std::unique_ptr<flight_controls> make_original_flight_controls();

} // namespace starspeed::games::controls
