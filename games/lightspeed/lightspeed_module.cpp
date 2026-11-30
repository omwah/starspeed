#include "games/lightspeed/lightspeed_module.h"

#include "games/common/campaign/default_rules.h"
#include "games/common/campaign/game_data_files.h"
#include "games/common/hooks/screen_catalog.h"
#include "games/common/hooks/species_handlers.h"
#include "games/common/module/campaign_catalog.h"
#include "games/lightspeed/lightspeed_front_end.h"

#include <string_view>

namespace starspeed::games::lightspeed {

void load_module(hooks::mod_host& host) {
    hooks::species_handlers named;
    common::add_first_game_stock_rules(named);
    for (const auto& name : named.stock_rule_names())
        host.register_stock_rule(name, *named.find_stock_rule(name));
    // (A file that cannot be read stops the loading, which says which.)
    for (const std::string_view file : common::shipped_game_data_files)
        (void)host.add_data(file, common::shipped_game_data_file(host.id(), file));
    // (This game's start replaces the common one, and calls nothing of it.)
    host.context().decorate<hooks::front_end>(
        [](std::unique_ptr<hooks::front_end>) -> std::unique_ptr<hooks::front_end> {
            return make_front_end();
        });
    host.context().decorate<hooks::screen_catalog>(
        [](std::unique_ptr<hooks::screen_catalog>) -> std::unique_ptr<hooks::screen_catalog> {
            return common::make_campaign_catalog();
        });
}

} // namespace starspeed::games::lightspeed
