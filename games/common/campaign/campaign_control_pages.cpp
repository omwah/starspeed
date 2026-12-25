// The campaign's pages of controls: the screen of a page a script registered (`ss.controls`), read
// from the game's files and pictures.
#include "games/common/campaign/game_internal.h"
#include "games/common/hooks/control_pages.h"

#include <cstdint>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace starspeed::games::common {

const hooks::control_pages* campaign::control_pages() const {
    return services_ && services_->has<hooks::control_pages>()
               ? &*ext::service_ref<hooks::control_pages>(*services_)
               : nullptr;
}

hooks::control_page_sources campaign::control_page_sources() const {
    return {[this](const std::string& path) -> std::optional<std::vector<std::uint8_t>> {
                auto bytes = files().read(path);
                if (!bytes)
                    return std::nullopt;
                return std::move(*bytes);
            },
            [this](std::string_view name) {
                // (Another picture may stand in for it: content/stand_ins.json.)
                return content_->picture(stood_in(content_->stood_in().pictures, std::string(name)));
            }};
}

std::unique_ptr<ui::screen> campaign::make_control_page(std::string_view name,
                                                        const hooks::screen_args& args,
                                                        std::string& why) {
    if (!services_ || !services_->has<hooks::control_pages>()) {
        why = "this program runs no scripts, and so has no pages of controls";
        return nullptr;
    }
    auto numbers = args.numbers;
    if (args.system != entt::null && world_.valid(args.system))
        if (const auto* const system = world_.try_get<star_system_info>(args.system))
            numbers["system"] = system->index;
    return ext::service_ref<hooks::control_pages>(*services_)
        ->open(name, numbers, args.texts, control_page_sources(), why);
}

} // namespace starspeed::games::common
