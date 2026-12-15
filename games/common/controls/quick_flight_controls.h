#pragma once

#include "games/common/controls/flight_controls.h"
#include "games/common/controls/original_flight_controls.h"

#include <memory>

namespace starspeed::games::controls {

/// Faster controls than the originals': the same keys and orders, but what is flown turns up
/// to 3.75 times as fast as it could (the most in a frame is a quarter of what the original allows
/// in a second, at 15 frames a second). Each pixel of the mouse's movement is 0x40 of turn (65536
/// to a full turn) times the mouse speed; movement beyond a frame's most is dropped, so the turning
/// stops when the mouse does. Where the fight says the mouse steers finely
/// (`flight_situation::fine_mouse`), the movement is counted in 256ths of a unit of steering and
/// the turn in 256ths of a step, the parts left over carried to the next frame, so that a frame
/// turns by what the mouse moved in it however little, and a pixel is never lost; elsewhere each
/// frame turns by the whole units of steering in it. A held steering key turns as fast as can be in
/// every frame, as does a joystick pushed all the way. As in the original, steering turns only what
/// is looked from: in the turret the ship holds its course, and the turret keeps its aim while the
/// ship is flown.
class quick_flight_controls final : public flight_controls {
public:
    /// `tuning` is read as the fight goes on (null: the usual values).
    explicit quick_flight_controls(std::shared_ptr<const flight_tuning> tuning = {});

    flight_orders orders(const input::input_state& in, const flight_situation& now) override;
    throttle_orders fly(const input::input_state& in, const flight_situation& now) override;
    flight::asked_turn take_turn(const flight_situation& now) override;
    thruster_orders take_thrusters() override { return thrusters_.take(); }
    turn_basis basis() const override { return turn_basis::whole_frame; }
    bool keeps_aim() const override { return true; }

private:
    std::shared_ptr<const flight_tuning> tuning_;
    thruster_latch thrusters_;
    int mouse_dx_ = 0, mouse_dy_ = 0;
    long long fine_dx_ = 0, fine_dy_ = 0; ///< the same movement in fine steps of steering
    long long carry_x_ = 0,
              carry_y_ = 0; ///< the parts of a step of turn not yet turned (65536ths of a step)
    bool mouse_rolls_ = false;
    int stick_x_ = 0, stick_y_ = 0;
    bool stick_rolls_ = false;
    flight::asked_turn keys_;   ///< which way each steering key held in this frame turns (-1, 0 or 1 for each press)
    bool up_ = false, down_ = false, left_ = false, right_ = false; ///< which have been counted into `keys_`
};

} // namespace starspeed::games::controls
