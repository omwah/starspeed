#pragma once
// The numbers of a fight in units a person knows, by the clock of the game's fights.

namespace starspeed::studio {

inline constexpr double units_to_a_metre = 24;
/// A fight's frame is four of the seventy ticks the game's clock has in a second.
inline constexpr double fight_frames_a_second = 17.5;
/// A speed of 1 is an eighth of a unit a frame, and 32 of the fine units of a thrust.
inline constexpr double speeds_to_a_unit = 8, fine_units_to_a_speed = 32;

constexpr double metres(double units) {
    return units / units_to_a_metre;
}
constexpr double metres_a_second(double speed) {
    return speed / speeds_to_a_unit * fight_frames_a_second / units_to_a_metre;
}
constexpr double seconds_of_frames(double frames) {
    return frames / fight_frames_a_second;
}
/// What a turn rate comes to in degrees a second: a frame turns a fifteenth of it at most.
constexpr double degrees_a_second(double turn_rate) {
    return turn_rate / 15 * 360 / 65536 * fight_frames_a_second;
}

} // namespace starspeed::studio
