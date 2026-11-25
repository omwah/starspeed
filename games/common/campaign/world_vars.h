#pragma once
// The names of the world variables the game's own code reads or writes by name (the conversation graphs name
// the rest by their position in the original's world, which is what a save keeps). One place, so a variable
// has a meaning where it is used.
namespace starspeed::games::lightspeed::world_var {

/// The race the Athdalde's conversation names (a race number less two).
inline constexpr const char* named_race = "named_race";
/// Non-zero when the status page lists the ship as carrying the item of its seventeenth word.
inline constexpr const char* carries_item = "carries_item";
/// A total that the escape by spindrive from a fight adds six to each time it is used.
inline constexpr const char* escape_cost = "escape_cost";

} // namespace starspeed::games::lightspeed::world_var
