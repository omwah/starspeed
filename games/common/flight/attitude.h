#pragma once

#include "games/common/flight/flight_math.h"

#include <array>
#include <cstdint>

namespace starspeed::games::flight {

/// A 3x3 rotation matrix in Q15, row by row.
using matrix = std::array<std::int16_t, 9>;

/// Where a ship points: three angles plus the matrix the turns are accumulated in. The angles are
/// derived from the matrix after every turn, and the matrix is rebuilt from the angles, which keeps
/// rounding errors from piling up.
struct attitude {
    matrix orientation{};
    std::uint16_t heading = 0, pitch = 0, roll = 0;
};

/// How far the pilot is turning during one tick, as angles: left/right (`yaw`), up/down (`pitch`)
/// and about the line of flight (`roll`). All zero when no control is held.
struct turn_rates {
    std::uint16_t yaw = 0, pitch = 0, roll = 0;
};

/// What a press of a steering key asks for, to be added to what the mouse asks in the same frame.
struct asked_turn {
    int yaw = 0, pitch = 0, roll = 0;
};
enum class steering_key { up, down, left, right };
/// A press (or automatic repeat) of a steering key asks for 0x2000 of turn, far more than anything can turn: up and
/// down pitch, left and right yaw, or roll with `shift`.
asked_turn key_asks(steering_key key, bool shift);

/// What a joystick pushed to (x, y), each a signed byte (right and down positive), asks of the ship in a frame: nothing
/// within 16 of the middle, then in proportion. With `roll` its sideways motion rolls instead of turning.
asked_turn stick_asks(int x, int y, bool roll);

/// What the original's controls ask in a frame: the mouse's movement (each pixel a 1/256 of a turn; with `roll`,
/// sideways movement rolls), a joystick where the mouse says nothing, the keys added to either, and with `airplane`
/// the up and down turn the other way round. (The sums are the original's 16-bit ones.)
asked_turn original_asks(int dx, int dy, bool roll, bool airplane, const asked_turn& keys = {},
                         const asked_turn& stick = {});

/// What a frame turns when `asked` of something that may turn `most` in a second, at `per_second` frames a second:
/// no more than the frame's share. `most` is the control layer's to say (the original's: what the thing flown can turn).
turn_rates limit_turn(const asked_turn& asked, std::uint16_t most, int per_second);

/// What a frame turns when `asked` is the frame's own turn: each of the three held to `most` either way.
turn_rates frame_turn(const asked_turn& asked, std::uint16_t most);

/// A frame's turns for a mouse that has moved `dx`, `dy` since the last: each step (to 127 either way) asks
/// for 0x100 of turn, held to `most` (what the thing flown can turn in a second); the frame gets one of the
/// `per_second` shares of that. Sideways motion yaws, or rolls with `roll`; `airplane` turns up and down round. What `keys`
/// ask is added before the limit (in the original's 16 bits, so that a sum too large comes round).
turn_rates mouse_turns(int dx, int dy, std::uint16_t most, int per_second, bool roll, bool airplane,
                       const asked_turn& keys = {}, const asked_turn& stick = {});

/// Reads heading, pitch and roll back from the ship's matrix.
void read_angles(attitude& ship, const flight_math& math);

/// The matrix for the given angles.
matrix matrix_from_angles(const flight_math& math, std::uint16_t heading, std::uint16_t pitch,
                          std::uint16_t roll);

/// `a * b` in Q15, summing the three rounded products of each element in 16 bits.
matrix multiply(const matrix& a, const matrix& b);

/// The identity (32767 on the diagonal).
matrix identity();

/// Turns the ship by `rates`: rolls, pitches and yaws its matrix in that order (each only when its
/// rate is not zero), reads the three angles back from the result and rebuilds the matrix from
/// them.
void turn(attitude& ship, const flight_math& math, const turn_rates& rates);

} // namespace starspeed::games::flight
