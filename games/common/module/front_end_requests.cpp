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
        auto ending = engine->make_ending({}, false); // (the launcher's own: nothing is told)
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
    walker(campaign& engine, const screen_probe& probe) : engine_(engine), probe_(probe) {}

    /// `label` is what the line calls the screen; `name` and `args` ask for it.
    void ask(const std::string& label, const std::string& name, const hooks::screen_args& args) {
        if (!engine_.screen_left_out_by(name).empty()) {
            line(label, "left out (the subsystems of game.toml do not list it)");
            return;
        }
        if (auto screen = engine_.make_named(name, args)) {
            judge(label, std::move(screen));
            return;
        }
        if (!pack::content_makes(engine_.content_of_game(), name)) {
            not_made(label, "withheld (starspeed-pack check names what it lacks)");
            return;
        }
        if (name == "cockpit")
            not_made(label, "not made: the game gave no cockpit (a game with 'fights' needs the "
                            "species its empty cockpit is made with, `fights.cockpit` in game.json, "
                            "the ship's rules and a table of launched craft, and what the error "
                            "stream says may say which is missing)");
        else
            not_made(label, "not made: the game gave no screen (what it says on the error stream "
                            "may say why)");
    }

    /// Asks for the page of flying, which belongs to the subsystem of the cockpit.
    void ask_flight(const std::string& label, entt::entity system) {
        if (!engine_.screen_left_out_by("cockpit").empty()) {
            line(label, "left out (the subsystems of game.toml do not list it)");
            return;
        }
        if (!engine_.system_page_offers_flying()) {
            line(label, "left out (the game's system page has no Fly line)");
            return;
        }
        hooks::screen_args args;
        args.system = system;
        if (auto screen = engine_.make_named("flat_flight", args))
            judge(label, std::move(screen));
        else
            not_made(label, "not made: the game gave no page of flying (the Fly line of a system "
                            "page opens the cockpit there, which needs 'fights' and a cockpit "
                            "species: `fights.cockpit` in game.json)");
    }

    /// A screen that was made: it is as made unless the probe finds its picture wrong.
    void judge(const std::string& label, std::unique_ptr<ui::screen> screen) {
        const std::string wrong = probe_ ? probe_(std::move(screen)) : std::string();
        if (wrong.empty())
            made(label);
        else
            not_made(label, "not made: " + wrong);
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
    const screen_probe& probe_;
};

} // namespace

walk_report walk_screens(campaign& engine, int cluster, const screen_probe& probe) {
    walker walk(engine, probe);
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
    // (What a game that flies needs: the cockpit and its page of flying come with `fights`, the
    // engine room with `ship`; a game that leaves them out is told so.)
    walk.ask("cockpit", "cockpit", {});
    walk.ask_flight("flat_flight",
                    systems.empty() ? entt::entity{entt::null} : systems.front().second);
    walk.ask("engine_room", "engine_room", {});
    if (engine.has_subsystem("ending")) {
        if (const auto why = engine.ending_problem(); !why.empty())
            walk.not_made("ending", "not made: " + why);
        else if (auto ending = engine.make_named("ending", {}))
            walk.judge("ending", std::move(ending));
        else
            walk.not_made("ending", "not made: the game's pages gave no ending");
    }
    walk.report.lines.push_back("walk: " + std::to_string(walk.report.made) + " made, " +
                                std::to_string(walk.report.not_made) + " not made");
    return std::move(walk.report);
}

} // namespace starspeed::games::common
