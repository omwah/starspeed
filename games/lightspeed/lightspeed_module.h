#pragma once
#include "games/common/module/builtin_module.h"

namespace starspeed::games::lightspeed {

inline constexpr std::string_view module_id = "starspeed.lightspeed";

void load_module(hooks::mod_host& host);

} // namespace starspeed::games::lightspeed
