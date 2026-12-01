#include "games/common/pack/pack_module.h"

#include "games/common/campaign/campaign.h"
#include "games/common/hooks/front_end.h"
#include "games/common/host/game_host.h"
#include "games/common/module/front_end_requests.h"

#include <memory>
#include <string>
#include <vector>

namespace starspeed::games::pack {

namespace {

common::campaign* campaign_of(hooks::host_view& view) {
    auto* const host = dynamic_cast<host::game_host*>(&view);
    return host ? host->campaign() : nullptr;
}

/// Starts a pack's game at its first cluster's chart.
class pack_front_end final : public common::port_front_end {
public:
    bool ready(hooks::host_view& view, std::string& why) override {
        if (campaign_of(view))
            return true;
        const auto* const host = dynamic_cast<host::game_host*>(&view);
        why = host && !host->why_no_campaign().empty() ? host->why_no_campaign()
                                                       : "the pack's game did not load";
        return false;
    }
    const content::font& font(hooks::host_view& view) override { return campaign_of(view)->font(); }
    const content::font& cockpit_font(hooks::host_view& view) override {
        return campaign_of(view)->cockpit_font();
    }
    core::result<std::vector<std::unique_ptr<ui::screen>>>
    start(hooks::host_view& view, const hooks::launch_request& request) override {
        auto* const engine = campaign_of(view);
        if (!engine)
            return core::fail(core::errc::invalid, "the pack's game did not load");
        std::vector<std::unique_ptr<ui::screen>> screens;
        if (request.plays()) {
            auto chart = engine->begin_new_game(1);
            if (!chart)
                return core::fail(core::errc::invalid,
                                  "the pack has no first cluster (clusters/1.json)");
            screens.push_back(std::move(chart));
        }
        if (auto asked = common::add_requested_screens(engine, request, screens); !asked)
            return std::unexpected(asked.error());
        return screens;
    }
};

} // namespace

void load_module(hooks::mod_host& host) {
    host.context().decorate<hooks::front_end>(
        [](std::unique_ptr<hooks::front_end>) -> std::unique_ptr<hooks::front_end> {
            return std::make_unique<pack_front_end>();
        });
}

} // namespace starspeed::games::pack
