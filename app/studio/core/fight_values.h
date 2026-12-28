#pragma once
// What the commands of ships share: the numbers of a fight as they are flown, and a change of
// several values that are called by plain names.

#include "games/common/combat/fight_numbers.h"
#include "games/common/combat/fight_shape.h"
#include "games/common/combat/fight_world.h"
#include "studio/core/data_edit.h"
#include "studio/core/data_fields.h"

#include <optional>
#include <string>
#include <vector>

namespace starspeed::studio {

/// The numbers a fight of the game is made with: the files' own at the pace of the fights.
struct flown_numbers {
    games::combat::fight_numbers numbers;
    games::combat::fight_world world;
    games::combat::fight_shape shape;
};
flown_numbers flown(const held_game& game);

/// The pace, for an answer: `pace_percent`, `ship_speed_percent` and what they mean.
nlohmann::ordered_json pace_shown(const held_game& game);

/// A value by a plain name: the file it lies in and its place there.
struct named_value {
    std::string name, file, at;
};

/// The value with what it means and may be, and what the game has for it where the file does not
/// give it; none where the file can have no such value.
std::optional<data_field> field_of(const held_game& game, const named_value& value);

/// The number a value has in a fight, at the pace of the fights, where it is another than in the
/// file (none: it is the same, or no number of a fight).
std::optional<int> number_as_flown(const held_game& game, const named_value& value);

/// The value as an answer shows it: what it is, what it means, what it may be, its file and place.
nlohmann::ordered_json value_shown(const held_game& game, const named_value& value);

/// Sets what is called by `value` to `now`, where it may be that. A null takes a value that may be
/// left out of its file.
core::result<void> set_named(data_edit& edit, const held_game& game, const named_value& value,
                             const nlohmann::ordered_json& now);

/// The names of the values.
std::vector<std::string> value_names(const std::vector<named_value>& values);

/// "A hammer", "An engine".
std::string with_article(const std::string& name, bool capital = false);

} // namespace starspeed::studio
