#include "games/common/module/campaign_catalog.h"

#include "games/common/campaign/campaign.h"
#include "games/common/host/game_host.h"

namespace starspeed::games::common {

namespace {

class campaign_catalog final : public hooks::screen_catalog {
public:
    std::unique_ptr<ui::screen> make(hooks::host_view& view, std::string_view name,
                                     const hooks::screen_args& args) override {
        auto* const host = dynamic_cast<host::game_host*>(&view);
        auto* const engine = host ? host->campaign() : nullptr;
        return engine ? engine->make_named(name, args) : nullptr;
    }
    std::vector<std::string> names() const override { return campaign::screen_names(); }
};

} // namespace

std::unique_ptr<hooks::screen_catalog> make_campaign_catalog() {
    return std::make_unique<campaign_catalog>();
}

} // namespace starspeed::games::common
