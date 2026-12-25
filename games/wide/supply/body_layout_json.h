#pragma once
// Reads where a pack puts the bodies of a system (`bodies/<name>.json`): see body_layout.h.

#include "core/error.h"
#include "games/common/sequence/front_json.h"
#include "games/common/supply/body_layout.h"

#include <array>
#include <nlohmann/json_fwd.hpp>
#include <string>
#include <string_view>

namespace starspeed::games::supply {

/// A body's `place`, at `where` in `in`'s file.
bool read_body_place(sequence::json_reader& in, const nlohmann::json& value,
                     const std::string& where, std::array<int, 3>& out);

/// The file at `path`, which holds `text`.
core::result<system_body_layout> read_body_layout(std::string_view text, const std::string& path);

} // namespace starspeed::games::supply
