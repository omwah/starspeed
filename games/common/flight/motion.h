#pragma once

#include "games/common/flight/flight_math.h"

#include <cstdint>

namespace starspeed::games::flight {

/// What flight needs to know about one thing in space (a ship, a missile, a station).
/// Positions are in the game's space units; the axes are x east, y ahead at heading 0, z up.
struct space_object {
    std::int16_t x = 0, y = 0, z = 0;
    std::int16_t previous_x = 0, previous_y = 0, previous_z = 0;
    std::uint16_t heading = 0, pitch = 0, roll = 0;
    std::int16_t speed = 0;     ///< the current speed
    std::int16_t top_speed = 0; ///< the most the engines give (also how fast they change speed)
    std::uint16_t step = 0;     ///< the distance covered by the last move, set by `advance`
};

/// How long a frame lasted, as the game reckons it. The game times each frame against its 60 Hz
/// clock: a frame is never counted shorter than 4 ticks (it waits to make up the difference) nor
/// longer than 20. Movement, acceleration and what builds up each frame go by `ticks`; the AI's
/// timers (a number of seconds in frames), the turn each frame allows and the stars go by `rate`,
/// the frames in a second: 15 for the fastest frames (4 ticks), 3 for the slowest.
struct frame_timing {
    std::int16_t ticks = 4;
    std::int16_t rate = 15;
};
/// The timing of a frame that took `elapsed` ticks of the game's clock.
frame_timing measure_frame(int elapsed);

/// Moves a free-flying object along its heading for `ticks` frames: the distance is
/// `speed * ticks / 32`, split by the pitch into a climb and a level run, and the level run split
/// by the heading into x and y. The old position is kept as `previous_*`.
void advance(space_object& object, const flight_math& math, std::int16_t ticks);

/// The throttle setting the ship's speed is heading for, and how to change it.
struct throttle {
    std::int16_t target = 0;
    /// `+`: full speed.
    void full(const space_object& ship) { target = ship.top_speed; }
    /// `-`: ten less, not below zero.
    void slower();
    /// `=`: ten more, not above the ship's top speed.
    void faster(const space_object& ship);
};

/// What happened to the engines during an `accelerate` call.
enum class engine_event { none, started, stopped };

/// Moves the ship's speed toward the throttle: at most `top_speed * ticks / 128` (rounded up a
/// little) per call and never past the target.
engine_event accelerate(space_object& ship, std::int16_t target, std::int16_t ticks);

/// The sound effect of the engines starting up (heard from the ship or its turret, or from a craft) or
/// falling quiet as the speed goes from `before` to `after`; 0 if neither.
inline int engine_cue(int before, int after, int viewpoint) {
    if (before == 0 && after > 0)
        return viewpoint < 2 ? 7 : 0xe;
    return before != 0 && after == 0 ? 0x1c : 0;
}

/// What a change of view sounds like: silence (0x1c), then the engines' note if what is now viewed moves
/// (0: none).
struct view_cues {
    int quiet = 0x1c, hum = 0;
};
inline view_cues cues_of_view(int speed, int viewpoint, int ship_hum, int craft_hum) {
    return {0x1c, speed == 0 ? 0 : viewpoint < 2 ? ship_hum : craft_hum};
}

} // namespace starspeed::games::flight
