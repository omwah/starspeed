#include "games/common/module/front_end_requests.h"

#include "core/words.h"
#include "games/common/campaign/campaign.h"
#include "games/common/host/game_host.h"
#include "games/common/sequence/menus.h"
#include "games/common/ui/quit_prompt.h"
#include "vfs/vfs.h"

#include <string>
#include <utility>
#include <vector>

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
        return core::fail(core::errc::invalid,
                          core::tr("front_end_requests.copy_game_lacks_what_needs"));
    if (!request.import_file.empty()) {
        auto chart = engine->import_original_save(request.import_file);
        if (!chart)
            return core::fail(chart.error().code,
                              core::tr("front_end_requests.cannot_read",
                                       {request.import_file.string(), chart.error().message}));
        screens.push_back(std::move(*chart));
    }
    if (request.ending) {
        (void)engine->start_new_game(1);
        auto ending = engine->make_ending({}, false); // (the launcher's own: nothing is told)
        if (!ending) {
            const auto why = engine->ending_problem();
            return core::fail(core::errc::invalid,
                              core::tr("front_end_requests.copy_game_lacks_what_ending",
                                       {(why.empty() ? std::string() : ": " + why)}));
        }
        screens.push_back(std::move(ending));
    }
    if (request.species != hooks::no_species) {
        auto fight = engine->make_combat(request.species, request.level, request.approach);
        if (!fight)
            return core::fail(core::errc::invalid,
                              core::tr("front_end_requests.no_practice_fight_against_species",
                                       {std::to_string(request.species)}));
        screens.push_back(std::move(fight));
    }
    return {};
}

int walk_cluster_of(const vfs::vfs& files) {
    constexpr const char* path = "menus.json";
    if (!files.exists(path))
        return 1;
    const auto bytes = files.read(path);
    if (!bytes)
        return 1;
    const auto menus = sequence::read_menus(std::string(bytes->begin(), bytes->end()), path);
    const auto* const first = menus ? menus->page(menus->first) : nullptr;
    if (first)
        for (const auto& choice : first->choices)
            if (choice.what == sequence::menu_choice::action::new_game)
                return choice.cluster;
    return 1;
}

} // namespace starspeed::games::common
