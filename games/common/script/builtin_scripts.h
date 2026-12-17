#pragma once

#include <string_view>

namespace starspeed::games::script {

/// The scripts the program carries for every game's scripts to `require` (`starspeed.<name>`), by
/// their path (`starspeed/<name>.lua`); empty for a path it has none of.
std::string_view builtin_script(std::string_view path);

} // namespace starspeed::games::script
