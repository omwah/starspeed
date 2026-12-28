#pragma once
// Whether a pack's script is one the game could load.

#include <optional>
#include <string>
#include <string_view>

namespace starspeed::studio {

/// What is wrong with how the script `text` of the file `path` is written, as the game would say it
/// (`log_words.lua:7: invalid escape sequence`); nothing where it can be loaded. Nothing of it is
/// run.
std::optional<std::string> script_fault(const std::string& path, std::string_view text);

} // namespace starspeed::studio
