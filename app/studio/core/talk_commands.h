#pragma once
// The studio's commands for conversations, all named `talk.`: see commands.h.

#include "core/error.h"

#include <nlohmann/json.hpp>
#include <string>

namespace starspeed::studio {
struct studio_session;
} // namespace starspeed::studio

namespace starspeed::studio::talk {

/// The commands, as `command_list` of commands.h gives them.
nlohmann::ordered_json command_list();

/// Runs the command `name` with `args`.
core::result<nlohmann::ordered_json> run_command(studio_session& on, const std::string& name,
                                                 const nlohmann::ordered_json& args);

} // namespace starspeed::studio::talk
