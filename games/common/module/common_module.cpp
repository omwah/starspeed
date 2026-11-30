#include "games/common/module/builtin_module.h"

#include "games/common/campaign/default_rules.h"

#include <string>

namespace starspeed::games::common {

void load_module(hooks::mod_host& host) {
    const auto& makers = combat::species_makers::shipped();
    for (const auto& name : makers.names())
        host.register_species_maker(name, makers.find(name));
    hooks::species_handlers named;
    add_common_handlers(named);
    for (const auto& name : named.story_event_names())
        host.register_story_event(name, *named.find_story_event(name));
    for (const auto& name : named.stock_rule_names())
        host.register_stock_rule(name, *named.find_stock_rule(name));
    provide_default_rules(host.context(), host.species_maker_catalog(),
                          host.species_handler_catalog());
    for (const auto& layer : controls::flight_layers())
        host.register_flight_layer({std::string(layer.name), std::string(layer.summary), layer.make});
}

} // namespace starspeed::games::common
