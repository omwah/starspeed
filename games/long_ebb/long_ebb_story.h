#pragma once
// The story of The Long Ebb that changes the world, which the game's script cannot write: the
// days and the systems that drown with them, what the people make of what the player has done (the
// ice taken from the guarded system, a broken oath), the loans handed to the Warden and the end of
// the run. The script and the conversations keep their own variables; this code reads them and
// writes what only the program may (the species' fields, the systems' fields and names).
#include "games/common/hooks/campaign_view.h"

#include <cstdint>
#include <entt/entt.hpp>
#include <string_view>

namespace starspeed::games::long_ebb::story {

/// How a run ended (`ebb.ended_by`; 0 while it has not).
enum class ended_by : std::int64_t {
    not_ended = 0,
    handed_over = 1, ///< the three loans were handed to the Warden
    deadline = 2,    ///< the day of the Ebb came first
    sheltered = 3,   ///< a people was asked to take the ark in
    lost = 4,        ///< the tug was lost and the pod came home
};

/// 1 once the run has ended, and how (an `ended_by`).
inline constexpr const char* ended_variable = "ebb.ended";
inline constexpr const char* ended_by_variable = "ebb.ended_by";
/// 1 once the three loans were handed over.
inline constexpr const char* handed_over_variable = "ebb.handed_over";
/// 1 when the run ended with a wrong against a people (see `finish`).
inline constexpr const char* wronged_variable = "ebb.wronged";

/// The day, as the game's script keeps it, up to the Ebb's (0 in a world with none).
std::int64_t day_in(const entt::registry& world);

/// Brings the species' fields in line with what the script has counted: each deposit mined at the
/// guarded system adds three to the Orrow's grievance, once, and an oath that was sworn and then
/// broken by a deal ends its treaty and sets the grievance to 20. Safe to run at any time, as often
/// as likes.
void reconcile(hooks::campaign_view& view);

/// Marks every system whose day has come as drowned: its `drowned` field is set, it is taken and
/// emptied, and it takes the name the game gives such a system (`content/world_names.json`).
void apply_tide(hooks::campaign_view& view);

/// Whether the day of the Ebb has come.
bool deadline_reached(const entt::registry& world);

/// Ends the run the way `how` says, once: sets `ebb.ended` and `ebb.ended_by`, and sets
/// `ebb.wronged` to 1 when the end carries a wrong against a people (a chart shown to the Sesh, a
/// broken oath, a fight won against a people whose loan is held, a weld bought from the Sesh). A
/// run that has ended keeps its first end. The loans are not touched; `end_by_talk` takes them.
void finish(hooks::campaign_view& view, ended_by how);

/// What a talk's `ending` action does: when a people was asked to take the ark in, ends the run so;
/// else hands the three loans to the Warden and ends the run so. False, with nothing changed, when
/// the tug does not hold all three.
bool end_by_talk(hooks::campaign_view& view);

/// The ending's variant for how the run went: 2 when the loans were handed over with nothing
/// wronged, 1 when they were with something wronged, 0 otherwise.
int ending_variant(const hooks::variable_map& vars);

/// The people whose loan the item is (`vellid` for the tide chart, `orrow` for the keel weld,
/// `sesh` for the wake line); empty for any other item.
std::string_view loan_of(std::string_view item_id);

/// Notes that the tug has been lent the loan of `item_id` (`mod.long-ebb.loan_<people>` becomes 1).
void note_loan(hooks::campaign_view& view, std::string_view item_id);

} // namespace starspeed::games::long_ebb::story
