#pragma once
// The names of the world variables the game's own code reads or writes by name (the conversation graphs name
// the rest by their position in the original's world, which is what a save keeps). One place, so a variable
// has a meaning where it is used.
namespace starspeed::games::common::world_var {

/// The species the Athdalde's conversation names (a species number less two).
inline constexpr const char* named_species = "named_species";
/// Non-zero when the status page lists the ship as carrying the item of its seventeenth word.
inline constexpr const char* carries_item = "carries_item";
/// Set once the page that tells of a cluster's goals met has been read: the colony ship follows it.
inline constexpr const char* congratulated = "status.congratulated";
/// The system the chart's cursor was last put on (its place in the cluster's file plus one; none yet
/// when zero). The chart opens on it, and the original's saved games keep it.
inline constexpr const char* chart_selected = "chart.selected";
/// A total that the escape by spindrive from a fight adds six to each time it is used.
inline constexpr const char* escape_cost = "escape_cost";
/// A talk has tampered with the ship's drive: the next time it is asked for, it fails and does harm.
inline constexpr const char* drive_trapped = "drive.trapped";
/// How many of the eight places of the engine room are broken.
inline constexpr const char* panels_broken = "panels_broken";
/// Set when the places have been mended by a conversation.
inline constexpr const char* panels_mended = "panels_mended";
/// A counter a conversation's event raises.
inline constexpr const char* event_counter = "event_counter";
/// How often the goal of Hyperspeed's second cluster has been raised.
inline constexpr const char* goal_raise = "goal.raise";

} // namespace starspeed::games::common::world_var
