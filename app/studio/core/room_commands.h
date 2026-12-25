#pragma once
// The studio's commands for rooms (`room.info`, `room.click` and on), which
// studio/core/commands.h runs and lists with its own.

#include "studio/core/commands.h"

#include <optional>

namespace starspeed::studio {

/// The rooms' commands as `command_list` tells them.
nlohmann::ordered_json room_command_list();

/// Runs the command `name` if it is one of the rooms'; none if it is not.
std::optional<core::result<nlohmann::ordered_json>>
run_room_command(studio_session& on, const std::string& name, const nlohmann::ordered_json& args);

} // namespace starspeed::studio
