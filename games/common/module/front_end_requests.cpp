#include "games/common/module/front_end_requests.h"

#include "games/common/campaign/campaign.h"
#include "games/common/host/game_host.h"
#include "games/common/pack/withheld_screens.h"
#include "games/common/screens/screens.h"
#include "games/common/sequence/menus.h"
#include "games/common/ui/quit_prompt.h"
#include "games/common/world/components.h"
#include "games/common/world/species_ids.h"
#include "vfs/vfs.h"

#include <algorithm>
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
        if (!ending) {
            const auto why = engine->ending_problem();
            return core::fail(core::errc::invalid,
                              "this copy of the game lacks what the ending needs" +
                                  (why.empty() ? std::string() : ": " + why));
        }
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

namespace {

/// Asks for one screen and writes down what came of it.
class walker {
public:
    explicit walker(campaign& engine) : engine_(engine) {}

    /// `label` is what the line calls the screen; `name` and `args` ask for it.
    void ask(const std::string& label, const std::string& name, const hooks::screen_args& args) {
        if (!engine_.screen_left_out_by(name).empty()) {
            line(label, "left out (the subsystems of game.toml do not list it)");
            return;
        }
        if (engine_.make_named(name, args)) {
            made(label);
            return;
        }
        if (!pack::content_makes(engine_.content_of_game(), name)) {
            not_made(label, "withheld (starspeed-pack check names what it lacks)");
            return;
        }
        not_made(label, "not made: the game gave no screen (what it says on the error stream may "
                        "say why)");
    }

    void made(const std::string& label) {
        line(label, "made");
        ++report.made;
    }
    void not_made(const std::string& label, const std::string& what) {
        line(label, what);
        ++report.not_made;
    }

    walk_report report;

private:
    void line(const std::string& label, const std::string& what) {
        report.lines.push_back("walk: " + label + ": " + what);
    }

    campaign& engine_;
};

} // namespace

walk_report walk_screens(campaign& engine, int cluster) {
    walker walk(engine);
    (void)engine.start_new_game(cluster);
    const auto species_label = [&engine](const std::string& screen, int species) {
        const auto* const traits = engine.data().traits(species);
        return screen + " (species " + std::to_string(species) + ", " +
               (traits && !traits->name.empty()
                    ? traits->name
                    : screens::species_name(engine.content_of_game().strings(), species)) +
               ")";
    };
    walk.ask("chart", "chart", {});
    // (The systems in the order of the cluster's file.)
    std::vector<std::pair<int, entt::entity>> systems;
    for (const auto e : engine.world().view<star_system_info>())
        systems.emplace_back(engine.world().get<star_system_info>(e).index, e);
    std::ranges::sort(systems);
    for (const auto& [index, system] : systems) {
        hooks::screen_args args;
        args.system = system;
        walk.ask("system_view (" + engine.world().get<star_system_info>(system).name + ")",
                 "system_view", args);
    }
    // (A species' number is its price row's place plus 2; a conversation's is under 100.)
    for (int species = first_alien_species; engine.price_row_of(species); ++species) {
        hooks::screen_args args;
        args.numbers["species"] = species;
        // (A species whose row holds no price trades nothing: it has no page, as the game means.)
        const auto& row = *engine.price_row_of(species);
        const auto zero = [](auto p) { return p == 0; };
        if (std::ranges::all_of(row.sells, zero) && std::ranges::all_of(row.buys, zero)) {
            walk.report.lines.push_back("walk: " + species_label("trade", species) +
                                        ": no page (its row of prices has none: it trades nothing)");
            continue;
        }
        walk.ask(species_label("trade", species), "trade", args);
    }
    for (int species = first_alien_species; species < 100; ++species)
        if (engine.has_conversation(species)) {
            hooks::screen_args args;
            args.numbers["species"] = species;
            walk.ask(species_label("talk", species), "talk", args);
        }
    if (engine.has_subsystem("ending")) {
        if (const auto why = engine.ending_problem(); !why.empty())
            walk.not_made("ending", "not made: " + why);
        else if (engine.make_named("ending", {}))
            walk.made("ending");
        else
            walk.not_made("ending", "not made: the game's pages gave no ending");
    }
    walk.report.lines.push_back("walk: " + std::to_string(walk.report.made) + " made, " +
                                std::to_string(walk.report.not_made) + " not made");
    return std::move(walk.report);
}

} // namespace starspeed::games::common
