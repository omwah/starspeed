#include "games/builtin_modules.h"

#include "games/common/pack/pack_module.h"
#include "games/hyperspeed/hyperspeed_module.h"
#include "games/lightspeed/lightspeed_module.h"

namespace starspeed::games {

std::span<const builtin_module> builtin_modules() {
    static constexpr builtin_module modules[] = {
        {common_module_id, common::load_module},
        {pack::pack_module_id, pack::load_module},
        {lightspeed::module_id, lightspeed::load_module},
        {hyperspeed::module_id, hyperspeed::load_module},
    };
    return modules;
}

} // namespace starspeed::games
