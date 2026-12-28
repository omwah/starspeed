#include "games/common/combat/built_behaviours.h"

#include <algorithm>

namespace starspeed::games::combat {

namespace {

using type = phase_value::type;

constexpr phase_value speed_of(int usual) {
    return {"speed", "Speed", "In percent of its top speed.", type::number, "percent", usual, 1,
            100,     false};
}
constexpr phase_value fires{"fires",
                            "Fires",
                            "Whether it fires at the player's ship when that is within the reach "
                            "of its weapon and ahead of it.",
                            type::flag,
                            "",
                            1,
                            0,
                            1,
                            false};
constexpr phase_value fire_within{
    "fire_within",
    "Fires with its aim within",
    "How far off its nose the place it aims at may be when it fires. A larger number fires sooner "
    "and misses more.",
    type::number,
    "angle",
    0x0600,
    1,
    0x4000,
    false};
constexpr phase_value side{"side",
                           "Side",
                           "Which way it turns from the player's ship, as its own pilot sees it. "
                           "With either, every other ship goes the other way.",
                           type::side,
                           "",
                           0,
                           0,
                           2,
                           false};

constexpr phase_value approach_values[] = {speed_of(100), fires, fire_within};
constexpr phase_value circle_values[] = {{"gap", "Circles at",
                                          "The gap to the player's ship that it circles at.",
                                          type::number, "distance", 2600, 0, 20000, true},
                                         speed_of(50),
                                         side};
constexpr phase_value dart_values[] = {
    speed_of(75),
    {"takes_turns", "One ship at a time",
     "Whether only one ship of its people darts at a time. The others stay in the phase they are "
     "in until it is their turn.",
     type::flag, "", 1, 0, 1, false},
    fires,
    fire_within};
constexpr phase_value break_away_values[] = {speed_of(100), side};
constexpr phase_value keep_formation_values[] = {
    {"gap", "Keeps up within", "The gap to the ship it goes with beyond which it closes up.",
     type::number, "distance", 1400, 0, 20000, false},
    fires,
    fire_within};
constexpr phase_value hold_off_values[] = {{"gap", "Holds off at",
                                            "The gap to the player's ship at which it stops.",
                                            type::number, "distance", 1500, 0, 20000, true},
                                           speed_of(100),
                                           fires,
                                           fire_within};

constexpr phase_kind kinds[] = {
    {"approach", "Approach", "Flies straight at the player's ship.", approach_values},
    {"circle", "Circle", "Flies round the player's ship at a set gap. It does not fire.",
     circle_values},
    {"dart", "Dart in",
     "Turns to the player's ship at half speed and flies at it once it is lined up. Darts begin "
     "only once the fighting has.",
     dart_values},
    {"break_away", "Break away",
     "Turns away to one side and flies off, with the player's ship behind it. It does not fire.",
     break_away_values},
    {"keep_formation", "Keep formation",
     "Goes with a ship of another kind of its people. With nobody left to go with, it goes on to "
     "the next phase.",
     keep_formation_values},
    {"hold_off", "Hold off",
     "Keeps its nose on the player's ship, comes no nearer than a set gap and stops there.",
     hold_off_values},
    {"run",
     "Run",
     "Leaves the fight for good. The game takes that as the retreat of its people, so every ship "
     "of theirs with a behaviour made of phases runs with it.",
     {}},
};

constexpr phase_end_kind ends[] = {
    {"nearer_than", "Nearer than", "The gap to the player's ship is under this.", "distance", 1400,
     1, 40000},
    {"farther_than", "Farther than", "The gap to the player's ship is over this.", "distance", 4000,
     0, 40000},
    {"after", "After",
     "So much time has gone by since the phase began. Under \"whatever it is doing\" it is since "
     "the ship began to fight.",
     "frames", 60, 1, 10000},
    {"has_fired", "Has fired", "It has fired so many shots since the phase began.", "shots", 1, 1,
     100},
    {"hull_under", "Hull under", "Less than this of its hull is left, in percent.", "percent", 30,
     1, 100},
    {"ships_lost", "Ships lost", "So many ships of its people are gone from the fight.", "ships", 1,
     1, 16},
    {"rammed", "Has been rammed", "It has run into another ship, or another into it.", "", 0, 0, 0},
    {"leader_gone", "Nobody left to go with",
     "The ship it keeps formation with is gone, or the fight has none.", "", 0, 0, 0},
};

} // namespace

std::span<const phase_kind> phase_kinds() {
    return kinds;
}
std::span<const phase_end_kind> phase_end_kinds() {
    return ends;
}

const phase_kind* phase_kind_named(std::string_view name) {
    const auto found = std::ranges::find(kinds, name, &phase_kind::name);
    return found == std::end(kinds) ? nullptr : &*found;
}
const phase_end_kind* phase_end_kind_named(std::string_view name) {
    const auto found = std::ranges::find(ends, name, &phase_end_kind::name);
    return found == std::end(ends) ? nullptr : &*found;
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
