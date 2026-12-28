#pragma once
// How the fights of a pack feel: every number of rules/fight.json and rules/fight_world.json in
// groups, what the player notices of them, and what would make the fights broken or strange.

#include "studio/core/ship_facts.h"
#include "studio/core/value_units.h"

#include <optional>
#include <string>
#include <vector>

namespace starspeed::studio {

/// The two files the numbers lie in.
inline constexpr const char* fight_numbers_file = "rules/fight.json";
inline constexpr const char* fight_world_file = "rules/fight_world.json";

/// Whether the pack flies fights of its own that the studio can tell of (those of the wide world).
bool flies_fights(const held_game& game);
/// Why there are none to tell of, in a sentence.
extern const char* const no_fights_words;

/// Every number of the two files, group by group in the order they are shown. (Both files have a
/// `bump_rest_frames`; the one of rules/fight.json is called `narrow.bump_rest_frames`.)
const std::vector<grouped_value>& feel_values();
/// The group of the numbers that no fight of a pack reads.
inline constexpr const char* idle_group = "not read";

/// Why changing `value` does nothing in this pack's fights, in a sentence (empty: it does
/// something).
std::string why_idle(const held_game& game, const named_value& value);

/// What the numbers come to for the player: `name`, `amount` and `unit` (as `known_amount` has
/// it), each once.
struct felt {
    std::string name;
    known_amount is;
};
std::vector<felt> feel_comes_to(const held_game& game);
/// "The reach of the main gun"
std::string felt_words(const std::string& name);

/// Something of the fights a player could not play with, or would find strange.
struct fight_trouble {
    std::string what;    ///< which it is, whatever its numbers are
    std::string words;   ///< a sentence that begins in small letters
    bool broken = false; ///< no fight can be played so
};
std::vector<fight_trouble> fight_troubles(const held_game& game);
/// Those of `after` that `before` has not.
std::vector<fight_trouble> new_fight_troubles(const held_game& before, const held_game& after);

} // namespace starspeed::studio
