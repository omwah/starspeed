#include "games/common/module/front_end_requests.h"

#include "games/common/campaign/campaign.h"
#include "games/common/hooks/room_scripts.h"
#include "games/common/hooks/scene3d_scripts.h"
#include "games/common/host/game_host.h"
#include "games/common/pack/withheld_screens.h"
#include "games/common/room/room_screen.h"
#include "games/common/room/room_set.h"
#include "games/common/scene3d/scene3d_screen.h"
#include "games/common/scene3d/scene3d_set.h"
#include "games/common/screens/screens.h"
#include "games/common/sequence/menus.h"
#include "games/common/ui/quit_prompt.h"
#include "games/common/world/components.h"
#include "games/common/world/species_ids.h"
#include "vfs/vfs.h"

#include <algorithm>
#include <deque>
#include <nlohmann/json.hpp>
#include <optional>
#include <set>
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

    void made(const std::string& label, const std::string& detail = {}) {
        line(label, detail.empty() ? std::string("made") : "made (" + detail + ")");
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

/// One playing of a 3D scene by the walk, and what came of it.
struct scene_playing {
    std::string wrong;    ///< why it is not made (empty: nothing is wrong)
    bool endless = false; ///< it was still playing when the walk's ticks ran out
    std::vector<scene3d::screen::choice_met> choices;
};

/// Plays the 3D scene `name` once with `arguments`, its choices answered with `answers` (the
/// defaults past them), each key it waits for pressed at once.
scene_playing play_scene(campaign& engine, const scene_runner& runner, const std::string& name,
                         const std::string& arguments, const std::vector<int>& answers,
                         bool skippable, long long most) {
    scene_playing out;
    std::string failure;
    bool met_input = false;
    engine.set_scene3d_answers(answers);
    engine.set_scene3d_done([&](const scene3d::screen& ended) {
        failure = ended.failure();
        out.choices = ended.choices_met();
        met_input = ended.met_input();
    });
    const auto done = [&engine] {
        engine.set_scene3d_done({});
        engine.set_scene3d_answers(std::nullopt);
    };
    std::string why;
    auto made = engine.make_scene3d(name, arguments, why);
    auto* const scene = dynamic_cast<scene3d::screen*>(made.get());
    if (!scene) {
        done();
        out.wrong = why.empty() ? std::string("the game gave no screen") : why;
        return out;
    }
    runner.start(std::move(made));
    // (The picture is looked at after the ticks 1, 2, 4, 8 ... of the playing; a camera that is
    // not kept out of hulls is looked at as it comes to be shown.)
    bool left = false, seen = false;
    long long looked = 0, next_look = 1, last_look = 0;
    std::string hull;
    for (long long tick = 0; tick < most; ++tick) {
        if (!runner.tick()) {
            left = true;
            break;
        }
        const auto& d = scene->scene();
        if (hull.empty())
            if (const int come = d.camera_come(); come >= 0)
                if (const auto* camera = d.camera(come); camera && !camera->view.avoid_hulls)
                    if (const auto in = d.hull_holding_eye(); !in.empty())
                        hull = "the camera '" + camera->id + "' is inside the hull of '" + in +
                               "' at the tick " + std::to_string(d.shown_tick()) +
                               ", as it comes to be shown (move it out, or give it "
                               "'avoid_hulls' true)";
        if (tick + 1 == next_look) {
            next_look *= 2;
            ++looked;
            last_look = tick + 1;
            if (!runner.one_colour())
                seen = true;
        }
    }
    if (!left) {
        out.choices = scene->choices_met();
        met_input = scene->met_input();
    }
    runner.stop();
    done();
    if (!failure.empty())
        out.wrong = "its script failed: " + failure;
    else if (!hull.empty())
        out.wrong = hull;
    else if (looked > 0 && !seen)
        out.wrong = "its picture is all one colour at every tick looked at (1, 2, 4 and so on to " +
                    std::to_string(last_look) + ")";
    // (A playing cut short after another was seen not to end is not judged by its length.)
    else if (!left && !skippable && !met_input && most == runner.most_ticks)
        out.wrong = "it is still playing after " + std::to_string(most) +
                    " ticks, waits for nothing the player does, and cannot be skipped ('skip' "
                    "\"none\")";
    out.endless = !left;
    return out;
}

/// Plays each 3D scene the scripts registered, every branch of it, and writes down what came of it.
void walk_scenes(walker& walk, campaign& engine, const scene_runner& runner,
                 const std::vector<std::pair<int, entt::entity>>& systems) {
    const auto* const scripts = engine.scene3d_scripts();
    if (!scripts)
        return;
    for (const auto& name : scripts->names()) {
        const auto options = scripts->options(name);
        if (!options)
            continue;
        const std::string label = "scene3d (" + name + ")";
        // (A set in the system the scene is played for, the ship's or its journey's is played at
        // each system of the cluster: the walk's game has no journey, and its ship is at one.)
        bool each_system = false, trigger = false;
        if (options->set)
            if (const auto bytes = engine.files().read(scene3d::set_path(*options->set)))
                if (const auto set = scene3d::read_set(
                        std::string_view(reinterpret_cast<const char*>(bytes->data()),
                                         bytes->size()),
                        scene3d::set_path(*options->set));
                    set && set->system) {
                    using at_kind = scene3d::system_record::at_kind;
                    trigger = set->system->at == at_kind::trigger;
                    each_system = trigger || set->system->at == at_kind::here ||
                                  set->system->at == at_kind::bound;
                }
        const auto arguments =
            options->walk_args.empty() ? std::vector<std::string>{"{}"} : options->walk_args;
        const bool skippable = options->skip != scene3d::scene_options::skip_by::none;
        if (each_system && systems.empty()) {
            walk.not_made(label, "not played: its set is in a system of the cluster (\"" +
                                     std::string(trigger ? "trigger" : "here or bound") +
                                     "\"), and the walk's cluster has none");
            continue;
        }
        int playings = 0;
        bool ceiling = false, endless = false;
        std::string wrong;
        for (std::size_t a = 0; a < arguments.size() && wrong.empty() && !ceiling; ++a) {
            const auto given = nlohmann::json::parse(arguments[a], nullptr, false);
            std::vector<std::optional<std::size_t>> places{std::nullopt};
            if (each_system && given.is_object() && (!trigger || !given.contains("system"))) {
                places.clear();
                for (std::size_t i = 0; i < systems.size(); ++i)
                    places.emplace_back(i);
            }
            for (const auto& place : places) {
                if (!wrong.empty() || ceiling)
                    break;
                auto args = given.is_object() ? given : nlohmann::json::object();
                std::string where = "with the arguments " + args.dump();
                // (`here` and `bound` are the system played at; with none, the first.)
                engine.set_scene3d_stand_in(static_cast<int>(place.value_or(0)));
                if (place && trigger)
                    args["system"] = *place;
                if (place) {
                    const auto& info = engine.world().get<star_system_info>(systems[*place].second);
                    where += " at the system " + std::to_string(*place) + " (" + info.name + ")";
                }
                // (The default path first, then each other answer shown at each choice it meets,
                // the defaults after it, and so on down each branch.)
                std::deque<std::vector<int>> branches{{}};
                while (!branches.empty()) {
                    if (playings == walk_scene_playings) {
                        ceiling = true;
                        break;
                    }
                    const auto answers = std::move(branches.front());
                    branches.pop_front();
                    ++playings;
                    // (Once a playing has been seen not to end, the others are played for a
                    // while only: each would run the whole of the walk's ticks otherwise.)
                    const long long most =
                        endless ? std::min(runner.most_ticks, walk_scene_ticks_after_endless)
                                : runner.most_ticks;
                    auto played =
                        play_scene(engine, runner, name, args.dump(), answers, skippable, most);
                    if (!played.wrong.empty()) {
                        std::string said;
                        for (const auto& met : played.choices)
                            said += (said.empty() ? "" : ",") + std::to_string(met.taken);
                        wrong = where + (said.empty() ? "" : ", answered " + said) + ": " +
                                played.wrong;
                        break;
                    }
                    endless = endless || played.endless;
                    // (A playing that does not end goes down only its first choice of its own:
                    // a choice it meets again and again in a loop is not a branch each time.)
                    const std::size_t last =
                        played.endless ? std::min(played.choices.size(), answers.size() + 1)
                                       : played.choices.size();
                    for (std::size_t k = answers.size(); k < last; ++k)
                        for (const int other : played.choices[k].shown) {
                            if (other == played.choices[k].taken)
                                continue;
                            std::vector<int> branch;
                            for (std::size_t i = 0; i < k; ++i)
                                branch.push_back(played.choices[i].taken);
                            branch.push_back(other);
                            branches.push_back(std::move(branch));
                        }
                }
            }
        }
        engine.set_scene3d_stand_in(std::nullopt);
        if (!wrong.empty()) {
            walk.not_made(label, "not made: " + wrong);
            continue;
        }
        std::string detail = std::to_string(playings) + (playings == 1 ? " playing" : " playings");
        if (ceiling)
            detail += "; stopped at the walk's technical ceiling of " +
                      std::to_string(walk_scene_playings) + " playings";
        if (endless)
            detail += "; one is still playing after " + std::to_string(runner.most_ticks) +
                      " ticks: it plays until the player skips it or answers otherwise (the "
                      "playings after it were played for " +
                      std::to_string(std::min(runner.most_ticks, walk_scene_ticks_after_endless)) +
                      " ticks at the most)";
        walk.made(label, detail);
    }
}

/// One playing of a room by the walk, and what came of it.
struct room_playing {
    std::string wrong; ///< why it is not made (empty: nothing is wrong)
    std::vector<room::screen::choice_met> choices;
    std::vector<std::string> objects; ///< those pointed at as it first waited for the player
    bool acted = false;               ///< the object asked for was acted on
};

/// Enters the room `name` by `entry` once, with no player, its choices answered with `answers`
/// (the defaults past them); waits for it to come to rest, and acts on the object `object` (none:
/// nothing) and waits for the room to come to rest again, or to be left.
room_playing play_room(campaign& engine, const room_runner& runner, const std::string& name,
                       const std::string& entry, const std::string& object,
                       const std::vector<int>& answers, long long most) {
    room_playing out;
    std::string failure;
    bool left = false;
    std::vector<std::string> short_of;
    engine.set_room_answers(answers);
    engine.set_room_done([&](const room::screen& ended) {
        left = true;
        failure = ended.failure();
        out.choices = ended.choices_met();
        short_of = ended.short_of();
    });
    const auto done = [&engine] {
        engine.set_room_done({});
        engine.set_room_answers(std::nullopt);
    };
    std::string why;
    auto made = engine.make_room(name, "{}", why, {entry, 0, nullptr});
    auto* const room = dynamic_cast<room::screen*>(made.get());
    if (!room) {
        done();
        out.wrong = why.empty() ? std::string("the game gave no screen") : why;
        return out;
    }
    runner.start(std::move(made));
    bool rested = false, finished = false;
    long long tick = 0;
    for (; tick < most && !left; ++tick) {
        if (!runner.tick())
            break;
        if (left)
            break;
        // (A page opened over the room is closed at once: the room goes on as it comes back.)
        if (runner.top() != room) {
            runner.close_top();
            continue;
        }
        if (!room->waits_for_player())
            continue;
        if (!rested) {
            rested = true;
            if (runner.one_colour()) {
                out.wrong = "its picture is all one colour as it first waits for the player";
                break;
            }
            for (const int index : room->room().key_order())
                out.objects.push_back(room->room().at(index).record.id);
            const int index = object.empty() ? -1 : room->room().find(object);
            if (index < 0 || !room->act_on(index)) {
                finished = true;
                break;
            }
            out.acted = true;
            continue;
        }
        finished = true;
        break;
    }
    if (!left) {
        out.choices = room->choices_met();
        short_of = room->short_of();
        failure = room->failure();
    }
    runner.stop();
    done();
    if (!out.wrong.empty())
        return out;
    if (!failure.empty())
        out.wrong = "its script failed: " + failure;
    else if (std::ranges::find(short_of, object) != short_of.end() && !object.empty())
        out.wrong =
            "the player's actor ends short of the walk_to of '" + object + "' (it cannot reach it)";
    else if (!left && !finished)
        out.wrong = std::string(rested ? "the handler of '" + object + "'"
                                       : std::string("the room's function")) +
                    " has not returned after " + std::to_string(most) +
                    " ticks, waiting for nothing the player does";
    return out;
}

/// Enters each room the scripts registered from each of its entries, acts on each of its objects
/// from each, every branch of the choices met, and writes down what came of it.
void walk_rooms(walker& walk, campaign& engine, const room_runner& runner) {
    const auto* const scripts = engine.room_scripts();
    if (!scripts)
        return;
    for (const auto& name : scripts->names()) {
        const auto options = scripts->options(name);
        if (!options)
            continue;
        const std::string label = "room (" + name + ")";
        // (As the set file puts its actors, then by each of its entries.)
        std::vector<std::string> entries{std::string()};
        if (options->set)
            if (const auto bytes = engine.files().read(room::set_path(*options->set)))
                if (const auto set = room::read_set(
                        std::string_view(reinterpret_cast<const char*>(bytes->data()),
                                         bytes->size()),
                        room::set_path(*options->set)))
                    for (const auto& e : set->entries)
                        entries.push_back(e.id);
        // The budget: each entry its own playings, and the room as a whole a ceiling over all of them. From each
        // entry every object is acted on once first, its choices at their defaults, so that what the room does from
        // that entry is met for each object before any branch is played; then the branches of the other answers of
        // the choices met, for each object whose branches no earlier entry has walked (a talk that loops is the
        // same answer tree from every entry: it is walked once).
        int total = 0, clicks = 0;
        bool room_ceiling = false;
        std::vector<std::string> cut_short; // (the entries whose playings ran out)
        std::set<std::string> branched;     // (the objects whose branches an earlier entry walked)
        std::string wrong;
        for (const auto& entry : entries) {
            const std::string from =
                entry.empty() ? std::string() : "from the entry '" + entry + "'";
            int here = 0;
            bool entry_ceiling = false;
            const auto room_left = [&] {
                return std::min(walk_room_playings - here, walk_room_total_playings - total);
            };
            const auto spend = [&] {
                if (room_left() > 0) {
                    ++here, ++total;
                    return true;
                }
                if (total == walk_room_total_playings)
                    room_ceiling = true;
                else
                    entry_ceiling = true;
                return false;
            };
            const auto told = [&](const std::string& object, const room_playing& played) {
                std::string said;
                for (const auto& met : played.choices)
                    said += (said.empty() ? "" : ",") + std::to_string(met.taken);
                return (from.empty() ? std::string() : from + ", ") + "acting on '" + object + "'" +
                       (said.empty() ? "" : ", answered " + said) + ": " + played.wrong;
            };
            // (The other answers of the choices a playing met past those it was given: a branch for each, kept
            // only while it can be played under the ceilings.)
            const auto branch_out = [&](const std::vector<int>& answers, const room_playing& played,
                                        std::deque<std::vector<int>>& branches) {
                for (std::size_t k = answers.size(); k < played.choices.size(); ++k)
                    for (const int other : played.choices[k].shown) {
                        if (other == played.choices[k].taken)
                            continue;
                        if (branches.size() >= static_cast<std::size_t>(std::max(0, room_left()))) {
                            if (total + static_cast<int>(branches.size()) >= walk_room_total_playings)
                                room_ceiling = true;
                            else
                                entry_ceiling = true;
                            return;
                        }
                        std::vector<int> branch;
                        for (std::size_t i = 0; i < k; ++i)
                            branch.push_back(played.choices[i].taken);
                        branch.push_back(other);
                        branches.push_back(std::move(branch));
                    }
            };
            if (!spend())
                break;
            auto entered = play_room(engine, runner, name, entry, {}, {}, runner.most_ticks);
            if (!entered.wrong.empty()) {
                wrong = (from.empty() ? std::string("entered") : from) + ": " + entered.wrong;
                break;
            }
            // Each object once, at its defaults.
            std::vector<std::pair<std::string, room_playing>> firsts;
            for (const auto& object : entered.objects) {
                if (!spend())
                    break;
                auto played = play_room(engine, runner, name, entry, object, {}, runner.most_ticks);
                if (played.acted)
                    ++clicks;
                if (!played.wrong.empty()) {
                    wrong = told(object, played);
                    break;
                }
                firsts.emplace_back(object, std::move(played));
            }
            // Then the branches, of the objects no earlier entry has branched.
            for (const auto& [object, first] : firsts) {
                if (!wrong.empty() || entry_ceiling || room_ceiling)
                    break;
                if (!branched.insert(object).second)
                    continue;
                std::deque<std::vector<int>> branches;
                branch_out({}, first, branches);
                while (!branches.empty() && wrong.empty()) {
                    if (!spend())
                        break;
                    const auto answers = std::move(branches.front());
                    branches.pop_front();
                    auto played =
                        play_room(engine, runner, name, entry, object, answers, runner.most_ticks);
                    if (played.acted)
                        ++clicks;
                    if (!played.wrong.empty()) {
                        wrong = told(object, played);
                        break;
                    }
                    branch_out(answers, played, branches);
                }
            }
            if (entry_ceiling)
                cut_short.push_back(entry.empty() ? std::string("as its set file puts its actors")
                                                  : "from the entry '" + entry + "'");
            if (!wrong.empty() || room_ceiling)
                break;
        }
        if (!wrong.empty()) {
            walk.not_made(label, "not made: " + wrong);
            continue;
        }
        std::string detail = std::to_string(clicks) + (clicks == 1 ? " click" : " clicks");
        for (const auto& cut : cut_short)
            detail += "; " + cut + ", stopped at the walk's technical ceiling of " +
                      std::to_string(walk_room_playings) + " playings";
        if (room_ceiling)
            detail += "; stopped at the walk's technical ceiling of " +
                      std::to_string(walk_room_total_playings) + " playings of a room";
        walk.made(label, detail);
    }
}

} // namespace

walk_report walk_screens(campaign& engine, int cluster, const screen_probe& probe,
                         const scene_runner* scenes, const room_runner* rooms) {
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
    if (scenes)
        walk_scenes(walk, engine, *scenes, systems);
    if (rooms)
        walk_rooms(walk, engine, *rooms);
    walk.report.lines.push_back("walk: " + std::to_string(walk.report.made) + " made, " +
                                std::to_string(walk.report.not_made) + " not made");
    return std::move(walk.report);
}

} // namespace starspeed::games::common
