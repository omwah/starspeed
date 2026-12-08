#include "games/common/module/campaign_catalog.h"

#include "games/common/campaign/campaign.h"
#include "games/common/host/game_host.h"

namespace starspeed::games::common {

namespace {

class campaign_catalog final : public hooks::screen_catalog {
public:
    explicit campaign_catalog(bool practice_room) : practice_room_(practice_room) {}

    std::unique_ptr<ui::screen> make(hooks::host_view& view, std::string_view name,
                                     const hooks::screen_args& args) override {
        auto* const host = dynamic_cast<host::game_host*>(&view);
        auto* const engine = host ? host->campaign() : nullptr;
        return engine ? engine->make_named(name, args) : nullptr;
    }
    std::vector<std::string> names() const override {
        auto names = campaign::screen_names();
        if (!practice_room_)
            std::erase(names, "practice_engine_room");
        return names;
    }

private:
    bool practice_room_;
};

} // namespace

std::unique_ptr<hooks::screen_catalog> make_campaign_catalog(bool practice_room) {
    return std::make_unique<campaign_catalog>(practice_room);
}

} // namespace starspeed::games::common
