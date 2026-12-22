#include "games/builtin_modules.h"

#include "games/common/pack/pack_module.h"
#include "games/common/present/original_presentation.h"
#include "games/hyperspeed/hyperspeed_module.h"
#include "games/lightspeed/lightspeed_module.h"
#include "games/long_ebb/long_ebb_module.h"

namespace starspeed::games {

void load_common_module(hooks::mod_host& host) {
    common::load_module(host, present::make_original_presentation());
}

std::span<const builtin_module> builtin_modules() {
    static constexpr builtin_module modules[] = {
        {common_module_id, load_common_module},
        {pack::pack_module_id, pack::load_module},
        {lightspeed::module_id, lightspeed::load_module},
        {hyperspeed::module_id, hyperspeed::load_module},
        {long_ebb::module_id, long_ebb::load_module, true},
    };
    return modules;
}

std::vector<std::string_view> pack_module_names(std::span<const builtin_module> table) {
    std::vector<std::string_view> names;
    for (const auto& entry : table)
        if (entry.for_packs)
            names.push_back(entry.id);
    return names;
}

} // namespace starspeed::games
