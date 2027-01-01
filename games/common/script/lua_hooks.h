#pragma once
/// `ss.override`: a mod's function laid over one of the game's rules (hooks/hook_points.h).
///
/// The function is given `base` and a table of what the rule is given, and answers with a table of
/// what the rule answers. `base(args)` runs the layer below for real, at most once in a call, and
/// what it does stands. If the function fails, or its answer will not do, the layer below's answer
/// is used (it is asked once, if `base` did not), and the mod is switched off; its overrides then
/// pass every question on.
#include "games/common/hooks/game_data.h"
#include "games/common/hooks/mod_host.h"
#include "script/lua_runtime.h"

#include <memory>
#include <string_view>
#include <vector>

namespace starspeed::games::script {

/// The names of the rules a mod can override.
std::vector<std::string_view> override_names();

/// Lays the function at `function` of the mod's stack over the rule named `hook`. `there` is gone
/// when the mods' states are: the rules may outlive them. False: there is no such rule. Throws what
/// the registry throws when the game has no such rules.
bool lay_override(hooks::mod_host& host, starspeed::script::lua_mod& mod,
                  std::weak_ptr<const void> there, const hooks::game_data* data,
                  std::string_view hook, int function);

/// `ss.action`: lays the function at `function` on the mod's stack over the conversations' actions,
/// for those named `name`.
void lay_action(hooks::mod_host& host, starspeed::script::lua_mod& mod,
                std::weak_ptr<const void> there, std::string name, int function);
/// `ss.answers`: the same for the lines of conversations whose `from` is `name`.
void lay_answers(hooks::mod_host& host, starspeed::script::lua_mod& mod,
                 std::weak_ptr<const void> there, std::string name, int function);

} // namespace starspeed::games::script
