#include "games/common/pack/pack_module.h"

#include "games/common/hooks/front_end.h"
#include "games/common/module/campaign_catalog.h"
#include "games/common/pack/pack_front_end.h"

#include <memory>
#include <utility>

namespace starspeed::games::pack {

void load_module(hooks::mod_host& host) {
    auto parts = make_front_parts();
    host.context().decorate<hooks::front_end>(
        [front = std::make_shared<std::unique_ptr<hooks::front_end>>(std::move(parts.front))](
            std::unique_ptr<hooks::front_end>) { return std::move(*front); });
    host.context().decorate<hooks::port_pages>(std::move(parts.pages));
    // (The campaign's screens, without those the pack's content cannot make.)
    host.context().decorate<hooks::screen_catalog>(
        [](std::unique_ptr<hooks::screen_catalog>) { return common::make_campaign_catalog(true); });
    host.context().decorate<hooks::screen_catalog>(std::move(parts.catalog));
    host.context().decorate<hooks::menu_lines>(std::move(parts.lines));
}

} // namespace starspeed::games::pack
