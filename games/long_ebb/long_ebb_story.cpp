#include "games/long_ebb/long_ebb_story.h"

#include "games/common/campaign/campaign_view_adapter.h"
#include "games/common/campaign/talk_events.h"
#include "games/common/combat/ship_model.h"
#include "games/common/hooks/game_data.h"
#include "games/common/hooks/species_layout.h"
#include "games/common/trade/item_table.h"
#include "games/common/world/components.h"
#include "games/long_ebb/long_ebb_rules.h"
#include "games/long_ebb/long_ebb_talk.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>

namespace starspeed::games::long_ebb::story {

namespace {

/// The day on which the Ebb comes.
constexpr std::int64_t last_day = 40;
/// The grievance each deposit mined at the guarded system adds, and the one a broken oath leaves.
constexpr int slag_grievance = 3, broken_oath_grievance = 20;

/// The name the game gives a system that has drowned, when its files do not say.
constexpr const char* fallback_drowned_name = "Drowned";

/// The places of the words of the Ebb's stages in the `rules` list of `content/screen_words.json`.
namespace rule_word {
constexpr std::size_t close = 0, close_one = 1, stranded_warning = 2, stranded = 3, enveloped = 4,
                      too_late = 5, loan_told = 10, late_arrival = 13, buoys_filled = 14,
                      gunner_sent = 15, hull_mended = 16, wingman_won = 17;
// (Places 6 to 9 held the words the chart once wrote by a system; it writes none now, and the
// places stay so that the loans' keep theirs.)
} // namespace rule_word

/// The chart's palette entries for the marks: red for the Ebb close, and for what is under the tide
/// a steady, dim blue for its name (a live system's is entry 205, the same hue at full strength).
constexpr int mark_close_colour = 220, mark_drowned_colour = 26;
/// Half the width, in the chart's units, of the box round a system the Ebb is close to.
constexpr int mark_ring = 26;

/// A loan: an item, and the people who lend it.
struct loan {
    std::string_view item, people;
};
constexpr std::array<loan, 3> loans{
    {{"tide_chart", "vellid"}, {"keel_weld", "orrow"}, {"wake_line", "sesh"}}};

/// The value of a variable (0 if it is not there).
std::int64_t value_of(const hooks::variable_map& vars, const std::string& name) {
    const auto found = vars.find(name);
    return found == vars.end() ? 0 : found->second;
}

/// The player's variables in a world (null in a world with none).
const variables* player_variables(const entt::registry& world) {
    for (const auto e : world.view<player_tag, variables>())
        return &world.get<variables>(e);
    return nullptr;
}

/// A people's grievance changed by `by`, kept in the field's range.
void add_grievance(hooks::campaign_view& view, int species, int by) {
    auto& vars = view.vars();
    const auto name = hooks::species_layout::named(species, "standing");
    vars[name] =
        view.data().layout.clamped("standing", static_cast<int>(value_of(vars, name)) + by);
}

/// The word at `place` of the game's rules words, with its first %d made the number `number`.
std::string rule_text(hooks::campaign_view& view, std::size_t place, int number = 0) {
    std::string text = "The Ebb.";
    if (const auto* const adapter = dynamic_cast<common::campaign_view_adapter*>(&view))
        if (const auto& words = adapter->screen_words().rules; place < words.size())
            text = words[place];
    if (const auto at = text.find("%d"); at != std::string::npos)
        text.replace(at, 2, std::to_string(number));
    return text;
}

/// The day the system drowns on (0: never).
std::int64_t drowns_on_of(const entt::registry& world, entt::entity system) {
    if (system == entt::null || !world.valid(system))
        return 0;
    const auto* const fields = world.try_get<system_fields>(system);
    if (!fields)
        return 0;
    const auto found = fields->values.find("drowns_on");
    return found == fields->values.end() ? 0 : found->second;
}

} // namespace

tide_standing tide_of(std::int64_t day, std::int64_t drowns_on) {
    if (drowns_on <= 0)
        return {};
    if (day >= drowns_on)
        return {tide_stage::drowned, 0};
    const int left = static_cast<int>(drowns_on - day);
    if (left <= tide_grace_days)
        return {tide_stage::stranded, left};
    if (left <= tide_warning_days)
        return {tide_stage::approaching, left};
    return {tide_stage::clear, left};
}

void note_stage_here(hooks::campaign_view& view, entt::entity system) {
    const auto standing = tide_of(day_in(view.world()), drowns_on_of(view.world(), system));
    const bool close = standing.stage == tide_stage::approaching ||
                       standing.stage == tide_stage::stranded ||
                       standing.stage == tide_stage::drowned;
    view.vars()[stage_here_variable] = close ? static_cast<std::int64_t>(standing.stage) : 0;
    view.vars()[days_here_variable] = close ? standing.days_left : 0;
}

std::string refuse_journey(hooks::campaign_view& view, entt::entity from, entt::entity to,
                           int legs) {
    const auto day = day_in(view.world());
    // The drive is stilled where the tug is: it is within the grace of the day, or past it.
    if (const auto here = tide_of(day, drowns_on_of(view.world(), from));
        here.stage == tide_stage::stranded || here.stage == tide_stage::drowned)
        return rule_text(view, rule_word::stranded);
    const auto drowns = drowns_on_of(view.world(), to);
    if (drowns <= 0)
        return {};
    if (tide_of(day, drowns).stage == tide_stage::drowned)
        return rule_text(view, rule_word::enveloped);
    if (day + static_cast<std::int64_t>(legs) * days_a_leg >= drowns)
        return rule_text(view, rule_word::too_late);
    return {};
}

std::string journey_note(hooks::campaign_view& view, entt::entity from, entt::entity to, int legs) {
    (void)from;
    if (to == entt::null)
        return {};
    // (Where the journey ends on the last day or after it, whether the place drowns or not: Harbour
    // never drowns, but the run ends on the day.)
    if (day_in(view.world()) + static_cast<std::int64_t>(legs) * days_a_leg >= last_day)
        return rule_text(view, rule_word::late_arrival);
    return {};
}

std::string warning_at(hooks::campaign_view& view, entt::entity system) {
    const auto standing = tide_of(day_in(view.world()), drowns_on_of(view.world(), system));
    switch (standing.stage) {
    case tide_stage::stranded:
    case tide_stage::drowned:
        return rule_text(view, rule_word::stranded_warning);
    case tide_stage::approaching:
        return rule_text(view, standing.days_left == 1 ? rule_word::close_one : rule_word::close,
                         standing.days_left);
    case tide_stage::clear:
        break;
    }
    return {};
}

screens::chart_overlay chart_marks(hooks::campaign_view& view) {
    screens::chart_overlay out;
    const auto day = day_in(view.world());
    out.tide = static_cast<int>(day * 100 / last_day);
    out.day = static_cast<int>(day);
    for (const auto system : view.systems()) {
        const auto drowns = drowns_on_of(view.world(), system);
        const auto standing = tide_of(day, drowns);
        screens::chart_mark mark;
        mark.system = system;
        switch (standing.stage) {
        case tide_stage::drowned:
            // (The whole system dim: its ball drawn dark and dull, its name in the dim colour
            // even when it is the chosen one.)
            mark.colour = mark_drowned_colour;
            mark.name_colour = mark_drowned_colour;
            mark.dim = true;
            break;
        case tide_stage::approaching:
        case tide_stage::stranded:
            // (A box and no words: the days left are in the Log, the console and the clock.)
            mark.colour = mark_close_colour;
            mark.ring = mark_ring;
            break;
        case tide_stage::clear:
            continue;
        }
        out.marks.push_back(std::move(mark));
    }
    return out;
}

screens::clock_reading cockpit_clock(hooks::campaign_view& view) {
    screens::clock_reading out;
    const auto day = day_in(view.world());
    out.day = static_cast<int>(day);
    for (const auto system : view.systems())
        if (const auto stage = tide_of(day, drowns_on_of(view.world(), system)).stage;
            stage == tide_stage::approaching || stage == tide_stage::stranded) {
            out.warning = true;
            break;
        }
    return out;
}

std::string music_stage(hooks::campaign_view& view) {
    const auto day = day_in(view.world());
    int drowned = 0;
    for (const auto system : view.systems())
        if (tide_of(day, drowns_on_of(view.world(), system)).stage == tide_stage::drowned)
            ++drowned;
    return drowned == 0 ? "early" : drowned == 1 ? "middle" : "late";
}

std::int64_t day_in(const entt::registry& world) {
    const auto* const vars = player_variables(world);
    return vars ? std::clamp<std::int64_t>(vars->get(day_variable), 0, last_day) : 0;
}

bool deadline_reached(const entt::registry& world) {
    return day_in(world) >= last_day;
}

void reconcile(hooks::campaign_view& view) {
    auto& vars = view.vars();
    const int orrow = view.species_of("orrow");
    if (orrow == hooks::no_species)
        return;
    // Each deposit mined at the guarded system, once: what is counted and not yet answered.
    const auto mined = value_of(vars, "mod.long-ebb.slag_mined");
    const auto answered = value_of(vars, "ebb.slag_answered");
    if (mined > answered) {
        add_grievance(view, orrow, static_cast<int>(mined - answered) * slag_grievance);
        vars["ebb.slag_answered"] = mined;
    }
    // A sworn oath that a deal has broken: the treaty ends and the grievance is the one a broken
    // oath leaves.
    if (value_of(vars, "mod.long-ebb.oath_breaches") > 0 && value_of(vars, "ebb.oath") == 1 &&
        value_of(vars, "ebb.oath_broken") == 0) {
        vars["ebb.oath_broken"] = 1;
        vars[hooks::species_layout::named(orrow, "treaty")] = 0;
        vars[hooks::species_layout::named(orrow, "standing")] =
            view.data().layout.clamped("standing", broken_oath_grievance);
    }
}

void apply_tide(hooks::campaign_view& view) {
    const auto day = day_in(view.world());
    common::emptied_system left;
    left.name = fallback_drowned_name;
    if (const auto* const adapter = dynamic_cast<common::campaign_view_adapter*>(&view)) {
        const auto& named = adapter->names().emptied;
        if (!named.name.empty())
            left.name = named.name;
        left.header_byte = named.mark.value_or(0);
    }
    for (const auto e : view.world().view<star_system_info, system_fields>()) {
        auto& fields = view.world().get<system_fields>(e).values;
        const auto drowns = fields.find("drowns_on");
        if (drowns == fields.end() || drowns->second <= 0 || day < drowns->second)
            continue;
        if (const auto drowned = fields.find("drowned");
            drowned == fields.end() || drowned->second != 0)
            continue;
        fields["drowned"] = 1;
        common::abandon_system(view.world().get<star_system_info>(e), left);
    }
}

void finish(hooks::campaign_view& view, ended_by how) {
    auto& vars = view.vars();
    if (value_of(vars, ended_variable) != 0)
        return;
    reconcile(view);
    vars[ended_variable] = 1;
    vars[ended_by_variable] = static_cast<std::int64_t>(how);
    // What the ending names as wronged: the chart the Sesh read, the oath broken, a fight won
    // against a people whose loan is held, and a weld bought from the Sesh.
    const bool wronged = value_of(vars, "ebb.showed_chart") != 0 ||
                         value_of(vars, "ebb.oath_broken") != 0 ||
                         value_of(vars, "mod.long-ebb.fought_orrow") != 0 ||
                         value_of(vars, "mod.long-ebb.fought_sesh") != 0 ||
                         value_of(vars, "mod.long-ebb.stolen_weld") != 0;
    vars[wronged_variable] = wronged ? 1 : 0;
}

bool end_by_talk(hooks::campaign_view& view) {
    auto& vars = view.vars();
    // A people asked to take the ark in: the loans stay aboard.
    if (value_of(vars, "ebb.sheltered_by") != 0) {
        finish(view, ended_by::sheltered);
        return true;
    }
    auto& cargo = view.cargo();
    std::array<int, loans.size()> items{};
    for (std::size_t i = 0; i < loans.size(); ++i) {
        items[i] = view.data().items->find(std::string(loans[i].item));
        if (items[i] < 0 || cargo.count(items[i]) < 1)
            return false;
    }
    for (const int item : items)
        cargo.add(item, -1);
    vars[handed_over_variable] = 1;
    finish(view, ended_by::handed_over);
    return true;
}

int ending_variant(const hooks::variable_map& vars) {
    if (value_of(vars, ended_by_variable) != static_cast<std::int64_t>(ended_by::handed_over))
        return 0;
    return value_of(vars, wronged_variable) != 0 ? 1 : 2;
}

std::string_view loan_of(std::string_view item_id) {
    for (const auto& l : loans)
        if (l.item == item_id)
            return l.people;
    return {};
}

namespace {

/// The variable that keeps, until the cockpit says it, that the buoys were made up.
constexpr const char* buoys_filled_variable = "mod.long-ebb.buoys_filled";
/// The same for the hull mended.
constexpr const char* hull_mended_variable = "mod.long-ebb.hull_mended";

} // namespace

void restock_buoys(hooks::campaign_view& view, entt::entity system, bool departing) {
    const int buoy = view.data().items->find("hail_buoy");
    const int home = view.species_of("warden");
    if (buoy < 0 || home == hooks::no_species)
        return;
    const auto have = view.cargo().count(buoy);
    if (view.world().get<star_system_info>(system).species != home ||
        have >= ship_numbers::harbour_buoys)
        return;
    view.cargo().add(buoy, static_cast<int>(ship_numbers::harbour_buoys - have));
    if (!departing)
        view.vars()[buoys_filled_variable] = 1;
}

std::string buoy_notice(hooks::campaign_view& view) {
    if (view.vars().erase(buoys_filled_variable) != 0)
        return rule_text(view, rule_word::buoys_filled);
    return {};
}

void mend_at_harbour(hooks::campaign_view& view, entt::entity system, bool departing) {
    const int home = view.species_of("warden");
    if (home == hooks::no_species || view.world().get<star_system_info>(system).species != home)
        return;
    auto* const ship = view.player_model().declared();
    if (!ship || !ship->layout || !ship->layout->hull ||
        ship->hull >= combat::ship_shape::full_hull)
        return;
    ship->hull = combat::ship_shape::full_hull;
    if (!departing)
        view.vars()[hull_mended_variable] = 1;
}

std::string hull_notice(hooks::campaign_view& view) {
    if (view.vars().erase(hull_mended_variable) != 0)
        return rule_text(view, rule_word::hull_mended);
    return {};
}

void forget_harbour_notices(hooks::campaign_view& view) {
    view.vars().erase(buoys_filled_variable);
    view.vars().erase(hull_mended_variable);
}

std::string loan_notice(hooks::campaign_view& view) {
    for (std::size_t i = 0; i < loans.size(); ++i) {
        const int item = view.data().items->find(std::string(loans[i].item));
        const std::string told = "mod.long-ebb.loan_told_" + std::string(loans[i].people);
        if (item < 0 || view.cargo().count(item) < 1 || value_of(view.vars(), told) != 0)
            continue;
        view.vars()[told] = 1;
        return rule_text(view, rule_word::loan_told + i);
    }
    return {};
}

void send_gunner(hooks::campaign_view& view) {
    const int item = view.data().items->find(std::string(gunner_item));
    if (item < 0 || view.cargo().count(item) > 0)
        return;
    auto* const ship = view.player_model().declared();
    if (ship)
        for (const auto& bay : ship->bays)
            for (const auto& socket : bay)
                if (socket.part == item && socket.working)
                    return;
    view.cargo().add(item, 1);
    // (The engine room's own count of its loose parts follows the hold's.)
    if (ship && static_cast<std::size_t>(item) < ship->spares.size())
        ship->spares[static_cast<std::size_t>(item)] = 1;
    view.vars()[std::string(gunner_given_variable)] = 1;
    view.vars().erase("mod.long-ebb.gunner_told");
}

std::string gunner_notice(hooks::campaign_view& view) {
    const int item = view.data().items->find(std::string(gunner_item));
    const std::string told = "mod.long-ebb.gunner_told";
    if (item < 0 || value_of(view.vars(), std::string(gunner_given_variable)) == 0 ||
        value_of(view.vars(), told) != 0)
        return {};
    view.vars()[told] = 1;
    std::string text = rule_text(view, rule_word::gunner_sent);
    if (const auto at = text.find("%s"); at != std::string::npos)
        text.replace(at, 2, view.data().items->at(item).name);
    return text;
}

std::string wingman_notice(hooks::campaign_view& view) {
    const int item = view.data().items->find(std::string(wingman_item));
    const std::string told(wingman_told_variable);
    if (item < 0 || value_of(view.vars(), std::string(wingman_won_variable)) == 0 ||
        value_of(view.vars(), told) != 0)
        return {};
    view.vars()[told] = 1;
    std::string text = rule_text(view, rule_word::wingman_won);
    if (const auto at = text.find("%s"); at != std::string::npos)
        text.replace(at, 2, view.data().items->at(item).name);
    return text;
}

void on_loaded(hooks::campaign_view& view) {
    // (Where the tug is, or at none on the way: what the arrival would have noted.)
    entt::entity here = entt::null;
    for (const auto player : view.world().view<player_tag>())
        if (const auto* const at = view.world().try_get<location>(player);
            at && at->system != entt::null && view.world().valid(at->system))
            here = at->system;
    // A save that never noted the stage and stands in the clear is left as it was, so a save
    // read and written again is the same save.
    const bool noted = view.vars().find(stage_here_variable) != view.vars().end();
    note_stage_here(view, here);
    if (!noted && value_of(view.vars(), stage_here_variable) == 0 &&
        value_of(view.vars(), days_here_variable) == 0) {
        view.vars().erase(stage_here_variable);
        view.vars().erase(days_here_variable);
    }
    for (const auto& l : loans) {
        const std::string told = "mod.long-ebb.loan_told_" + std::string(l.people);
        if (view.vars().find(told) == view.vars().end() &&
            value_of(view.vars(), "mod.long-ebb.loan_" + std::string(l.people)) != 0)
            view.vars()[told] = 1;
    }
}

void note_loan(hooks::campaign_view& view, std::string_view item_id) {
    if (const auto people = loan_of(item_id); !people.empty())
        view.vars()["mod.long-ebb.loan_" + std::string(people)] = 1;
}

} // namespace starspeed::games::long_ebb::story
