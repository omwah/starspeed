#pragma once
// What the models of a set do in flight (`moves` of a mesh of `models/<set>.json`): reading it, and
// holding it to what the model has.

#include "core/error.h"
#include "games/common/supply/model_moves.h"

#include <nlohmann/json_fwd.hpp>
#include <string>
#include <vector>

namespace starspeed::games::supply {

/// Reads `in`, a mesh's `moves`, into `out`. `here` names the mesh in the message of an error.
core::result<void> read_flight_moves(const nlohmann::json& in, std::vector<flight_move>& out,
                                     const std::string& here);

/// Gives `out` those of `moves` that its model, called `model`, can make. The others are left out,
/// and `out.left_out` is told why.
void give_flight_moves(const std::vector<flight_move>& moves, const std::string& model,
                       model_moves& out);

} // namespace starspeed::games::supply
