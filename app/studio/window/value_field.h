#pragma once
// One value of a pack's data in a form: its field, the unit it is in, what it may be, what it
// comes to in a fight and what it means. The Ships and Parts workspaces share it.

#include "studio/core/data_fields.h"
#include "studio/core/fight_values.h"

#include <imgui.h>
#include <map>
#include <nlohmann/json.hpp>
#include <optional>
#include <string>

namespace starspeed::studio {

std::string with_a_capital(std::string words);

/// The name of a value as a form has it: its own words, else its name in the file.
std::string words_of_value(const std::string& name);

/// The heading of a group of values.
std::string words_of_group(const std::string& group);

/// Draws the value. What it is to be, where the person has changed it (null: what it is where the
/// file leaves it out). `reading` names what the values were read by, so that nothing goes on
/// being typed in after another reading; `why` is why it cannot be changed (empty: it can); `flies`
/// is the number a fight has for it, where that is another; `places` is told where its field is.
std::optional<nlohmann::ordered_json> value_field(const std::string& reading,
                                                  const named_value& value, const data_field& field,
                                                  const std::string& why, std::optional<int> flies,
                                                  std::map<std::string, ImVec2>& places);

} // namespace starspeed::studio
