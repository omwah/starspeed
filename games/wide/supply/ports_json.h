#pragma once
// Reads what a pack's `rules/ports.json` says of the docking ports of its bodies.

#include "core/error.h"
#include "games/common/screens/cinematic_layout.h"
#include "games/common/supply/cockpit_content.h"
#include "games/common/supply/ports.h"

#include <string>
#include <string_view>

namespace starspeed::games::supply {

/// The path of the record in a pack. A pack without the file docks as its bodies' records say.
inline constexpr std::string_view ports_path = "rules/ports.json";

/// Reads the ports' rules from `text` (the JSON of `file`, which errors name with the place in
/// it). Refused: text that is not JSON (told with its line and column), keys the file does not
/// know, values of the wrong kind and numbers out of range. The names are as the file gives them,
/// and are not yet matched against any body (see `fit_ports`).
core::result<port_rules> read_ports_json(std::string_view text, const std::string& file);

/// `rules` matched against the bodies of `cockpit` and the views of `layout`, under the names the
/// bodies go by (the system's name in lower case). Refused: a name no body has, two names of one
/// port, an `approach` under the `tolerance` once the two records are joined, and a `camera` that
/// names no view.
core::result<port_rules> fit_ports(const port_rules& rules, const cockpit_content& cockpit,
                                   const screens::cinematic_layout* layout,
                                   const std::string& file);

/// The port `body` of the system `system` (in lower case) as the game has it: what `rules` gives
/// (null: no file) over the body's record. (What neither gives has the engine's default.)
cockpit_content::scenery_look::second_look::place::port_look
joined_port(const cockpit_content::scenery_look::second_look::place::port_look& body,
            std::string_view system, const port_rules* rules);

} // namespace starspeed::games::supply
