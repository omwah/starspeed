#include "games/lightspeed/lightspeed_front_end.h"

#include "core/words.h"
#include "games/common/campaign/campaign.h"
#include "games/common/host/game_host.h"
#include "games/common/module/front_end_requests.h"

namespace starspeed::games::lightspeed {

namespace {

common::campaign* campaign_of(hooks::host_view& view) {
    auto* const host = dynamic_cast<host::game_host*>(&view);
    return host ? host->campaign() : nullptr;
}

class original_front_end final : public common::port_front_end {
public:
    bool ready(hooks::host_view& view, std::string& why) override {
        auto* const engine = campaign_of(view);
        if (engine && engine->has_cockpit())
            return true;
        // (Nothing of this game is shown without its campaign: why it did not load comes first.)
        const auto* const host = dynamic_cast<host::game_host*>(&view);
        why = !engine && host && !host->why_no_campaign().empty()
                  ? host->why_no_campaign()
                  : core::tr("lightspeed_front_end.copy_game_lacks_files_cockpit");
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
            return core::fail(core::errc::invalid,
                              core::tr("lightspeed_front_end.copy_game_lacks_what_needs"));
        std::vector<std::unique_ptr<ui::screen>> screens;
        screens.push_back(engine->make_title_screen());
        if (request.plays() && request.intro) {
            // (The screens stack: the logos play first, then the movie, then the title.)
            if (auto opening = engine->make_opening())
                screens.push_back(std::move(opening));
            if (auto intro = engine->make_intro())
                screens.push_back(std::move(intro));
        }
        if (auto asked = common::add_requested_screens(engine, request, screens); !asked)
            return std::unexpected(asked.error());
        return screens;
    }
};

} // namespace

std::unique_ptr<hooks::front_end> make_front_end() {
    return std::make_unique<original_front_end>();
}

} // namespace starspeed::games::lightspeed
