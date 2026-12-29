#pragma once
// The story of The Long Ebb that changes the world, which the game's script cannot write: the
// days and the systems that drown with them, what the people make of what the player has done (the
// ice taken from the guarded system, a broken oath), the loans handed to the Warden and the end of
// the run. The script and the conversations keep their own variables; this code reads them and
// writes what only the program may (the species' fields, the systems' fields and names).
#include "games/common/hooks/campaign_view.h"
#include "games/common/screens/chart_overlay.h"
#include "games/common/screens/instruments.h"

#include <cstdint>
#include <entt/entt.hpp>
#include <string>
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

/// The Ebb's stages (the same numbers as `numbers.lua` gives the script): a system is APPROACHING
/// in the `tide_warning_days` before the day it drowns on (`drowns_on`), a tug in it on or after
/// the day `tide_grace_days` before that day is STRANDED (its drive is stilled), and from that day
/// on the system is DROWNED. A journey of `legs` legs takes `days_a_leg` days each.
inline constexpr int tide_warning_days = 10, tide_grace_days = 1, days_a_leg = 2;

enum class tide_stage { clear, approaching, stranded, drowned };

/// Where a system stands with the Ebb on `day`, and how many days are left to the day it drowns on
/// (0 once it has). A system that does not drown (`drowns_on` 0) is clear.
struct tide_standing {
    tide_stage stage = tide_stage::clear;
    int days_left = 0;
    friend bool operator==(const tide_standing&, const tide_standing&) = default;
};
tide_standing tide_of(std::int64_t day, std::int64_t drowns_on);

/// The tug is at `system`, its cockpit being made or (`departing`) a journey setting out. At
/// Harbour its hail buoys are made up to `ship_numbers::harbour_buoys` (none is taken from a tug
/// with more). What was done is said by the next cockpit (`buoy_notice`), unless it was done on
/// departing.
void restock_buoys(hooks::campaign_view& view, entt::entity system, bool departing);
/// What the cockpit says once of the buoys restocked since the last one (empty: nothing).
std::string buoy_notice(hooks::campaign_view& view);

/// The tug is at `system`, as `restock_buoys` is told: at Harbour its hull is mended to whole.
/// What was done is said by the next cockpit (`hull_notice`), unless it was done on departing.
void mend_at_harbour(hooks::campaign_view& view, entt::entity system, bool departing);
/// What the cockpit says once of the hull mended since the last one (empty: nothing).
std::string hull_notice(hooks::campaign_view& view);

/// The tug sets out from a system: what Harbour did and no cockpit has said yet is left unsaid, so
/// that it is not said somewhere else.
void forget_harbour_notices(hooks::campaign_view& view);

/// The variables that tell the Log how the Ebb stands where the tug is: `ebb.stage_here` (a
/// `tide_stage`, 0 to 3) and `ebb.days_here` (the days left).
inline constexpr const char* stage_here_variable = "ebb.stage_here";
inline constexpr const char* days_here_variable = "ebb.days_here";

/// Notes where the tug stands with the Ebb at `system` (null: it is in open space, and clear).
void note_stage_here(hooks::campaign_view& view, entt::entity system);

/// Why the drive will not take the tug from `from` to `to` (a journey of `legs` legs), in the words
/// of the game: it is stilled where the tug is, the destination is under the Ebb, or the Ebb will
/// have drowned it by the day the journey ends. Empty when the journey may begin.
std::string refuse_journey(hooks::campaign_view& view, entt::entity from, entt::entity to,
                           int legs);

/// A warning for a journey that may begin (the drive does not refuse it): it ends on the last day
/// of the run or after it, so that the Ebb will be there before the tug. Empty otherwise.
std::string journey_note(hooks::campaign_view& view, entt::entity from, entt::entity to, int legs);

/// The console's warning at `system`: the Ebb is close, or the tug is stranded by it (empty where
/// neither is so).
std::string warning_at(hooks::campaign_view& view, entt::entity system);

/// What the chart shows of the Ebb on the day: a mark by each system that drowns (the days left,
/// the day it drowned on, or the day it will once the Vellid have said) and the tide, which rises
/// with the days.
screens::chart_overlay chart_marks(hooks::campaign_view& view);

/// What the cockpit's clock dial reads: the day, and a lamp that is lit while any system is in the
/// days before it drowns (approaching, or the tug there stranded by it).
screens::clock_reading cockpit_clock(hooks::campaign_view& view);

/// The word that chooses the cockpit's tunes: `early` while no system has drowned (days 0 to 15 as
/// `clusters/1.json` has the days), `middle` once one has (16 to 29) and `late` once two have (30
/// to the last).
std::string music_stage(hooks::campaign_view& view);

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

/// The line the console says, once, when a loan has come aboard: the first of the loans the tug
/// holds that has not been told (`mod.long-ebb.loan_told_<people>` becomes 1, which a saved game
/// keeps), by whichever way it came (a gift in a talk, a deal, the gauntlet's prize). Empty when
/// there is none to tell.
std::string loan_notice(hooks::campaign_view& view);

/// The Warden's species number, the item the Warden sends aboard, and the variable that says one
/// has been sent.
inline constexpr int warden = 5;
inline constexpr std::string_view gunner_item = "gun_mind";
inline constexpr std::string_view gunner_given_variable = "mod.long-ebb.gunner_given";

/// The tug is at Harbour: if it has no Gunner aboard (none that works in a socket and none loose:
/// it was knocked out, lost or taken), the Warden sends one, which the console then says.
void send_gunner(hooks::campaign_view& view);

/// The line the console says, once for each, when the Warden has sent a Gunner aboard
/// (`mod.long-ebb.gunner_told` becomes 1, which a saved game keeps). Empty when there is none to
/// tell.
std::string gunner_notice(hooks::campaign_view& view);

/// The item the Sesh's wager for the Wingman puts aboard, the variable that says one has been won
/// and the one that says the console has told of it.
inline constexpr std::string_view wingman_item = "wing_mind";
inline constexpr std::string_view wingman_won_variable = "mod.long-ebb.wingman_won";
inline constexpr std::string_view wingman_told_variable = "mod.long-ebb.wingman_told";

/// The line the console says, once for each, when a won wager has put a Wingman aboard
/// (`wingman_told_variable` becomes 1, which a saved game keeps). Empty when there is none to
/// tell.
std::string wingman_notice(hooks::campaign_view& view);

/// What a loaded game has that a save from before it was kept lacks: the Ebb's stage where the tug
/// is (for the Log), and the loans already held marked as told (their lines were said when they
/// came aboard; a save from before the mark would say each again).
void on_loaded(hooks::campaign_view& view);

} // namespace starspeed::games::long_ebb::story
