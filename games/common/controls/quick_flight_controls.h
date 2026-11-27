#pragma once

#include "games/common/controls/flight_controls.h"

#include <memory>

namespace starspeed::games::controls {

/// Faster controls than the originals': the same keys and orders, but what is flown turns up to 3.75 times as fast
/// as it could (the most in a frame is a quarter of what the original allows in a second, at 15 frames a second).
/// Each pixel of the mouse's movement is 0x40 of turn (65536 to a full turn) times the mouse speed; movement beyond
/// a frame's most is carried into the following frames, up to 45 degrees. A held steering key turns as fast as can
/// be in every frame, as does a joystick pushed all the way. As in the original, steering turns only what is looked
/// from: in the turret the ship holds its course.
class quick_flight_controls final : public flight_controls {
public:
    /// `tuning` is read as the fight goes on (null: the usual values).
    explicit quick_flight_controls(std::shared_ptr<const flight_tuning> tuning = {});

    flight_orders orders(const input::input_state& in, const flight_situation& now) override;
    throttle_orders fly(const input::input_state& in, const flight_situation& now) override;
    flight::asked_turn take_turn(const flight_situation& now) override;
    turn_basis basis() const override { return turn_basis::whole_frame; }

private:
    void forget_movement();

    std::shared_ptr<const flight_tuning> tuning_;
    int mouse_dx_ = 0, mouse_dy_ = 0;
    bool mouse_rolls_ = false;
    int stick_x_ = 0, stick_y_ = 0;
    bool stick_rolls_ = false;
    flight::asked_turn keys_;   ///< which way each steering key held in this frame turns (-1, 0 or 1 for each press)
    bool up_ = false, down_ = false, left_ = false, right_ = false; ///< which have been counted into `keys_`
    flight::asked_turn carry_;  ///< the mouse's movement that no frame has had room for yet
    int viewpoint_ = 0;         ///< what was flown at the last frame
};

} // namespace starspeed::games::controls
