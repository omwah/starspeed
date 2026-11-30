#include "games/common/module/front_end_requests.h"

#include "games/common/campaign/campaign.h"
#include "games/common/ui/quit_prompt.h"

namespace starspeed::games::common {

std::unique_ptr<ui::screen> port_front_end::quit_prompt(hooks::host_view&, bool holds_mouse) {
    return std::make_unique<ui::quit_prompt>(holds_mouse);
}

core::result<void> add_requested_screens(campaign* engine, const hooks::launch_request& request,
                                         std::vector<std::unique_ptr<ui::screen>>& screens) {
    using kind = hooks::launch_request::kind;
    if (request.what == kind::play)
        return {};
    if (!engine)
        return core::fail(core::errc::invalid, "this copy of the game lacks what that needs");
    if (request.what == kind::import_save) {
        auto chart = engine->import_original_save(request.file);
        if (!chart)
            return core::fail(chart.error().code, "cannot read " + request.file.string() + ": " +
                                                      chart.error().message);
        screens.push_back(std::move(*chart));
    } else if (request.what == kind::ending) {
        (void)engine->start_new_game(1);
        auto ending = engine->make_ending();
        if (!ending)
            return core::fail(core::errc::invalid,
                              "this copy of the game lacks what the ending needs");
        screens.push_back(std::move(ending));
    } else {
        auto fight = engine->make_combat(request.species, request.level, request.approach);
        if (!fight)
            return core::fail(core::errc::invalid, "no practice fight against species " +
                                                       std::to_string(request.species) + " here");
        screens.push_back(std::move(fight));
    }
    return {};
}

} // namespace starspeed::games::common
