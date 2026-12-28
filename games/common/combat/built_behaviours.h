#pragma once
// A ship's behaviour put together from phases, as the data of a pack has it (`behaviours` in
// `rules/fleet_ships.json`): what the ship does in each phase, with values, and what ends the
// phase. No script is written for one: the program's own `starspeed.phases` flies it. What the
// phases and their ends are is here once, for the file's reader, for the script and for the studio.

#include <array>
#include <cstdint>
#include <map>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

namespace starspeed::games::combat {

/// What the name of a behaviour made of phases starts with where a ship names it: the behaviour
/// `jab` of the file is `built.jab`.
inline constexpr std::string_view built_prefix = "built.";

inline constexpr std::size_t most_built_behaviours = 32, most_phases = 12, most_phase_ends = 6;

/// A value a phase takes. The words are what a person reads of it.
struct phase_value {
    enum class type : std::uint8_t { number, flag, side };
    std::string_view name, title, about;
    type kind = type::number;
    std::string_view unit;              ///< of a number, as a behaviour's parameters have it
    int usual = 0, least = 0, most = 0; ///< (a flag's usual value is 0 or 1)
    bool around = false;                ///< a gap to the player's ship
};

/// The sides a value of the kind `side` may name, the usual one first.
inline constexpr std::array<std::string_view, 3> phase_sides{"either", "left", "right"};

/// What a ship can do for a phase.
struct phase_kind {
    std::string_view name, title, about;
    std::span<const phase_value> values;
};

/// What can end a phase. `unit` is empty where it takes no value.
struct phase_end_kind {
    std::string_view name, title, about, unit;
    int usual = 0, least = 0, most = 0;
};

std::span<const phase_kind> phase_kinds();
std::span<const phase_end_kind> phase_end_kinds();
/// Null: there is none of that name.
const phase_kind* phase_kind_named(std::string_view name);
const phase_end_kind* phase_end_kind_named(std::string_view name);
const phase_value* phase_value_named(const phase_kind& kind, std::string_view name);

using phase_setting = std::variant<bool, std::int32_t, std::string>;

/// The value where the file leaves it out.
phase_setting usual_setting(const phase_value& value);

struct built_end {
    std::string when;
    std::int32_t value = 0;
    std::string go; ///< the phase that comes after it; empty: the next in the list
    friend bool operator==(const built_end&, const built_end&) = default;
};

struct built_phase {
    std::string name, does;
    std::map<std::string, phase_setting, std::less<>> values; ///< every one, those left out too
    std::vector<built_end> ends;
    friend bool operator==(const built_phase&, const built_phase&) = default;
};

struct built_behaviour {
    std::string title, about;
    std::vector<built_phase> phases;
    std::vector<built_end> always; ///< looked at whatever the phase is
    friend bool operator==(const built_behaviour&, const built_behaviour&) = default;

    /// Whether the ship fires in some phase, and so needs a weapon.
    bool fires() const;
    /// Whether it goes with another ship in some phase, and so needs one.
    bool follows() const;
};

using built_behaviours = std::map<std::string, built_behaviour, std::less<>>;

} // namespace starspeed::games::combat
