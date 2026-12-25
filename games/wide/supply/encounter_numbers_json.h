#pragma once
#include "games/common/sequence/front_json.h"
#include "games/common/supply/encounter_numbers.h"

#include <nlohmann/json_fwd.hpp>

namespace starspeed::games::supply {

/// Reads `player` and `bodies` of an encounter's file; false, with `in` told why, where one is
/// wrong.
bool read_encounter_numbers(sequence::json_reader& in, const nlohmann::json& doc,
                            encounter_numbers& out);

} // namespace starspeed::games::supply
