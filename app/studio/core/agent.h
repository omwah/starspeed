#pragma once
// The studio as a tool for an AI agent: the Model Context Protocol over standard input and output,
// one JSON message a line. Each of the studio's commands is a tool; a change is saved at once, as
// on the command line.

#include "studio/core/commands.h"

#include <optional>
#include <string>
#include <string_view>

namespace starspeed::studio {

/// The answer to one line from the agent's program, without its newline; none where the line asks
/// for none (a notification, an answer or a blank line).
std::optional<std::string> agent_reply(studio_session& on, std::string_view line);

} // namespace starspeed::studio
