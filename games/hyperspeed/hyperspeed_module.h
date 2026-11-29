#pragma once
#include "games/common/module/builtin_module.h"

namespace starspeed::games::hyperspeed {

inline constexpr std::string_view module_id = "starspeed.hyperspeed";

void load_module(hooks::mod_host& host);

} // namespace starspeed::games::hyperspeed
