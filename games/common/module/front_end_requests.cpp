#include "games/common/module/front_end_requests.h"

#include "games/common/campaign/campaign.h"
#include "games/common/host/game_host.h"
#include "games/common/ui/quit_prompt.h"

namespace starspeed::games::common {

std::unique_ptr<ui::screen> port_front_end::quit_prompt(hooks::host_view& host, bool holds_mouse) {
    // (Where the game's content says where the question goes.)
    const auto* const run = dynamic_cast<host::game_host*>(&host);
    const auto* const game = run ? run->campaign() : nullptr;
    return std::make_unique<ui::quit_prompt>(
        holds_mouse, game ? game->content_of_game().window_pages().prompt : ui::prompt_layout{});
}

core::result<void> add_requested_screens(campaign* engine, const hooks::launch_request& request,
                                         std::vector<std::unique_ptr<ui::screen>>& screens) {
    if (request.plays())
        return {};
    if (!engine)
        return core::fail(core::errc::invalid, "this copy of the game lacks what that needs");
    if (!request.import_file.empty()) {
        auto chart = engine->import_original_save(request.import_file);
        if (!chart)
            return core::fail(chart.error().code, "cannot read " + request.import_file.string() +
                                                      ": " + chart.error().message);
        screens.push_back(std::move(*chart));
    }
    if (request.ending) {
        (void)engine->start_new_game(1);
        auto ending = engine->make_ending();
        if (!ending)
            return core::fail(core::errc::invalid,
                              "this copy of the game lacks what the ending needs");
        screens.push_back(std::move(ending));
    }
    if (request.species != hooks::no_species) {
        auto fight = engine->make_combat(request.species, request.level, request.approach);
        if (!fight)
            return core::fail(core::errc::invalid, "no practice fight against species " +
                                                       std::to_string(request.species) + " here");
        screens.push_back(std::move(fight));
    }
    return {};
}

} // namespace starspeed::games::common
