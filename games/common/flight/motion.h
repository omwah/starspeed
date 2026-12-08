#pragma once

#include "games/common/audio/cue_names.h"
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
    /// What a press of `-` or `=` changes the setting by, in the original games.
    static constexpr int key_step = 10;
    /// `-`: a step less, not below zero.
    void slower(int step = key_step);
    /// `=`: a step more, not above the ship's top speed.
    void faster(const space_object& ship, int step = key_step);
};

/// What happened to the engines during an `accelerate` call.
enum class engine_event { none, started, stopped };

/// Moves the ship's speed toward the throttle: at most `top_speed * ticks / 128` (rounded up a
/// little) per call and never past the target.
engine_event accelerate(space_object& ship, std::int16_t target, std::int16_t ticks);

/// The sound of the engines starting up (heard from the ship or its turret, or from a craft) or
/// stopping as the speed of what is viewed goes from `before` to `after`; empty for none.
inline cues::name engine_cue(int before, int after, int viewpoint) {
    if (before == 0 && after > 0)
        return viewpoint < 2 ? cues::ship_engines_start : cues::craft_engines_start;
    return before != 0 && after == 0 ? cues::engines_quiet : cues::name{};
}

/// What a change of view sounds like: silence, then the engines' note if what is now viewed moves
/// (empty: none).
struct view_cues {
    cues::name quiet = cues::engines_quiet, hum{};
};
inline view_cues cues_of_view(int speed, int viewpoint) {
    return {cues::engines_quiet, speed == 0      ? cues::name{}
                                 : viewpoint < 2 ? cues::ship_hum
                                                 : cues::craft_hum};
}

} // namespace starspeed::games::flight
