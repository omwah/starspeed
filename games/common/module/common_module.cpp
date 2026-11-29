#include "games/common/module/builtin_module.h"

#include "games/common/campaign/default_rules.h"

#include <string>

namespace starspeed::games::common {

void load_module(hooks::mod_host& host) {
    provide_default_rules(host.context());
    for (const auto& layer : controls::flight_layers())
        host.register_flight_layer({std::string(layer.name), std::string(layer.summary), layer.make});
}

} // namespace starspeed::games::common
