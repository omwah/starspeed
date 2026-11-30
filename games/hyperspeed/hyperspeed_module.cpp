#include "games/hyperspeed/hyperspeed_module.h"

#include "games/common/campaign/game_data_files.h"
#include "games/hyperspeed/hyperspeed_rules.h"

#include <string_view>

namespace starspeed::games::hyperspeed {

void load_module(hooks::mod_host& host) {
    // (A file that cannot be read stops the loading, which says which.)
    for (const std::string_view file : common::shipped_game_data_files)
        (void)host.add_data(file, common::shipped_game_data_file(host.id(), file));
    const auto handlers = shipped_species_handlers();
    for (const auto& name : handlers.story_event_names())
        host.register_story_event(name, *handlers.find_story_event(name));
    for (const auto& name : handlers.stock_rule_names())
        host.register_stock_rule(name, *handlers.find_stock_rule(name));
    for (const auto& name : handlers.aftermath_names())
        host.register_aftermath(name, *handlers.find_aftermath(name));
    for (const auto& name : handlers.spared_base_names())
        host.register_spared_base(name, *handlers.find_spared_base(name));
    decorate_rules(host.context(), host.species_handler_catalog());
}

} // namespace starspeed::games::hyperspeed
