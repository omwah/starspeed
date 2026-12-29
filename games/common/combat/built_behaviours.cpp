#include "games/common/combat/built_behaviours.h"

#include "core/words.h"

#include <algorithm>
#include <vector>

namespace starspeed::games::combat {

namespace {

using type = phase_value::type;

// (The titles and what is said of each are the keys of their words here; `said` puts the words in
// their place.)

constexpr phase_value speed_of(int usual) {
    return {"speed",
            "built_behaviours.speed.title",
            "built_behaviours.speed.about",
            type::number,
            "percent",
            usual,
            1,
            100,
            false};
}
constexpr phase_value fires{"fires",
                            "built_behaviours.fires.title",
                            "built_behaviours.fires.about",
                            type::flag,
                            "",
                            1,
                            0,
                            1,
                            false};
constexpr phase_value fire_within{"fire_within",
                                  "built_behaviours.fire_within.title",
                                  "built_behaviours.fire_within.about",
                                  type::number,
                                  "angle",
                                  0x0600,
                                  1,
                                  0x4000,
                                  false};
constexpr phase_value side{
    "side", "built_behaviours.side.title", "built_behaviours.side.about", type::side, "", 0, 0, 2,
    false};

constexpr phase_value approach_values[] = {speed_of(100), fires, fire_within};
constexpr phase_value circle_values[] = {{"gap", "built_behaviours.gap.title",
                                          "built_behaviours.gap.about", type::number, "distance",
                                          2600, 0, 20000, true},
                                         speed_of(50),
                                         side};
constexpr phase_value dart_values[] = {speed_of(75),
                                       {"takes_turns", "built_behaviours.takes_turns.title",
                                        "built_behaviours.takes_turns.about", type::flag, "", 1, 0,
                                        1, false},
                                       fires,
                                       fire_within};
constexpr phase_value break_away_values[] = {speed_of(100), side};
constexpr phase_value keep_formation_values[] = {{"gap", "built_behaviours.gap_2.title",
                                                  "built_behaviours.gap_2.about", type::number,
                                                  "distance", 1400, 0, 20000, false},
                                                 fires,
                                                 fire_within};
constexpr phase_value hold_off_values[] = {{"gap", "built_behaviours.gap_3.title",
                                            "built_behaviours.gap_3.about", type::number,
                                            "distance", 1500, 0, 20000, true},
                                           speed_of(100),
                                           fires,
                                           fire_within};

constexpr phase_kind kinds[] = {
    {"approach", "built_behaviours.approach.title", "built_behaviours.approach.about",
     approach_values},
    {"circle", "built_behaviours.circle.title", "built_behaviours.circle.about", circle_values},
    {"dart", "built_behaviours.dart.title", "built_behaviours.dart.about", dart_values},
    {"break_away", "built_behaviours.break_away.title", "built_behaviours.break_away.about",
     break_away_values},
    {"keep_formation", "built_behaviours.keep_formation.title",
     "built_behaviours.keep_formation.about", keep_formation_values},
    {"hold_off", "built_behaviours.hold_off.title", "built_behaviours.hold_off.about",
     hold_off_values},
    {"run", "built_behaviours.run.title", "built_behaviours.run.about", {}},
};

constexpr phase_end_kind ends[] = {
    {"nearer_than", "built_behaviours.nearer_than.title", "built_behaviours.nearer_than.about",
     "distance", 1400, 1, 40000},
    {"farther_than", "built_behaviours.farther_than.title", "built_behaviours.farther_than.about",
     "distance", 4000, 0, 40000},
    {"after", "built_behaviours.after.title", "built_behaviours.after.about", "frames", 60, 1,
     10000},
    {"has_fired", "built_behaviours.has_fired.title", "built_behaviours.has_fired.about", "shots",
     1, 1, 100},
    {"hull_under", "built_behaviours.hull_under.title", "built_behaviours.hull_under.about",
     "percent", 30, 1, 100},
    {"ships_lost", "built_behaviours.ships_lost.title", "built_behaviours.ships_lost.about",
     "ships", 1, 1, 16},
    {"rammed", "built_behaviours.rammed.title", "built_behaviours.rammed.about", "", 0, 0, 0},
    {"leader_gone", "built_behaviours.leader_gone.title", "built_behaviours.leader_gone.about", "",
     0, 0, 0},
};

/// A copy of a table with its words in the place of their keys.
template <typename Row> std::vector<Row> said(std::span<const Row> table) {
    std::vector<Row> out(table.begin(), table.end());
    for (auto& row : out) {
        row.title = core::tr(row.title);
        row.about = core::tr(row.about);
    }
    return out;
}

const std::vector<phase_kind>& said_kinds() {
    static const auto all = [] {
        static std::vector<std::vector<phase_value>> values;
        auto out = said<phase_kind>(kinds);
        values.reserve(out.size());
        for (auto& kind : out)
            kind.values = values.emplace_back(said<phase_value>(kind.values));
        return out;
    }();
    return all;
}

const std::vector<phase_end_kind>& said_ends() {
    static const auto all = said<phase_end_kind>(ends);
    return all;
}

} // namespace

std::span<const phase_kind> phase_kinds() {
    return said_kinds();
}
std::span<const phase_end_kind> phase_end_kinds() {
    return said_ends();
}

const phase_kind* phase_kind_named(std::string_view name) {
    const auto found = std::ranges::find(said_kinds(), name, &phase_kind::name);
    return found == said_kinds().end() ? nullptr : &*found;
}
const phase_end_kind* phase_end_kind_named(std::string_view name) {
    const auto found = std::ranges::find(said_ends(), name, &phase_end_kind::name);
    return found == said_ends().end() ? nullptr : &*found;
}
const phase_value* phase_value_named(const phase_kind& kind, std::string_view name) {
    const auto found = std::ranges::find(kind.values, name, &phase_value::name);
    return found == kind.values.end() ? nullptr : &*found;
}

phase_setting usual_setting(const phase_value& value) {
    switch (value.kind) {
    case type::flag:
        return value.usual != 0;
    case type::side:
        return std::string(phase_sides[static_cast<std::size_t>(value.usual)]);
    case type::number:
        break;
    }
    return std::int32_t{value.usual};
}

bool built_behaviour::fires() const {
    return std::ranges::any_of(phases, [](const built_phase& one) {
        const auto found = one.values.find("fires");
        return found != one.values.end() && std::get<bool>(found->second);
    });
}

bool built_behaviour::follows() const {
    return std::ranges::any_of(phases,
                               [](const built_phase& one) { return one.does == "keep_formation"; });
}

} // namespace starspeed::games::combat
