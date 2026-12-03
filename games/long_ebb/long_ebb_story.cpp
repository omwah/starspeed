#include "games/long_ebb/long_ebb_story.h"

#include "games/common/campaign/campaign_view_adapter.h"
#include "games/common/campaign/talk_events.h"
#include "games/common/hooks/game_data.h"
#include "games/common/hooks/species_layout.h"
#include "games/common/trade/item_table.h"
#include "games/common/world/components.h"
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

} // namespace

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

void note_loan(hooks::campaign_view& view, std::string_view item_id) {
    if (const auto people = loan_of(item_id); !people.empty())
        view.vars()["mod.long-ebb.loan_" + std::string(people)] = 1;
}

} // namespace starspeed::games::long_ebb::story
