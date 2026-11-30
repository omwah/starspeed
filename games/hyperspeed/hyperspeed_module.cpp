#include "games/hyperspeed/hyperspeed_module.h"

#include "games/common/campaign/game_data_files.h"
#include "games/hyperspeed/hyperspeed_rules.h"

#include <string_view>

namespace starspeed::games::hyperspeed {

void load_module(hooks::mod_host& host) {
    // (A file that cannot be read stops the loading, which says which.)
    for (const std::string_view file : common::shipped_game_data_files)
        (void)host.add_data(file, common::shipped_game_data_file(host.id(), file));
    decorate_rules(host.context());
}

} // namespace starspeed::games::hyperspeed
