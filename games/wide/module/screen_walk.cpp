// The walk: every screen of a game asked for with no window, and the packs' 3D scenes and rooms
// played to their ends.
#include "games/wide/module/screen_walk.h"

#include "core/words.h"
#include "games/common/campaign/campaign.h"
#include "games/common/hooks/room_scripts.h"
#include "games/common/hooks/scene3d_scripts.h"
#include "games/common/screens/screens.h"
#include "games/common/world/components.h"
#include "games/common/world/species_ids.h"
#include "games/wide/pack/withheld_screens.h"
#include "games/wide/room/room_screen.h"
#include "games/wide/room/room_script.h"
#include "games/wide/room/room_set.h"
#include "games/wide/scene3d/scene3d_screen.h"
#include "games/wide/scene3d/scene3d_script.h"
#include "games/wide/scene3d/scene3d_set.h"

#include <algorithm>
#include <deque>
#include <nlohmann/json.hpp>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>

namespace starspeed::games::common {

namespace {

/// Asks for one screen and writes down what came of it.
class walker {
public:
    walker(campaign& engine, const screen_probe& probe, const screen_judged& told)
        : engine_(engine), probe_(probe), told_(told) {}

    /// `label` is what the line calls the screen; `name` and `args` ask for it.
    void ask(const std::string& label, const std::string& name, const hooks::screen_args& args) {
        if (!engine_.screen_left_out_by(name).empty()) {
            line(label, core::tr("screen_walk.left_out_subsystems_game_toml"));
            return;
        }
        if (auto screen = engine_.make_named(name, args)) {
            judge(label, std::move(screen));
            return;
        }
        if (!pack::content_makes(engine_.content_of_game(), name)) {
            not_made(label, core::tr("screen_walk.withheld_starspeed_pack_check_names"));
            return;
        }
        if (name == "cockpit")
            not_made(label, core::tr("screen_walk.not_made_game_gave_no"));
        else
            not_made(label, core::tr("screen_walk.not_made_game_gave_no_screen"));
    }

    /// Asks for the page of flying, which belongs to the subsystem of the cockpit.
    void ask_flight(const std::string& label, entt::entity system) {
        if (!engine_.screen_left_out_by("cockpit").empty()) {
            line(label, core::tr("screen_walk.left_out_subsystems_game_toml"));
            return;
        }
        if (!engine_.system_page_offers_flying()) {
            line(label, core::tr("screen_walk.left_out_games_system_page"));
            return;
        }
        hooks::screen_args args;
        args.system = system;
        if (auto screen = engine_.make_named("flat_flight", args))
            judge(label, std::move(screen));
        else
            not_made(label, core::tr("screen_walk.not_made_game_gave_no_page"));
    }

    /// A screen that was made: it is as made unless the probe finds its picture wrong.
    void judge(const std::string& label, std::unique_ptr<ui::screen> screen) {
        const std::string wrong = probe_ ? probe_(std::move(screen)) : std::string();
        if (wrong.empty())
            made(label);
        else
            not_made(label, core::tr("screen_walk.not_made", {wrong}));
    }

    void made(const std::string& label, const std::string& detail = {}) {
        line(label, detail.empty() ? std::string("made") : "made (" + detail + ")");
        ++report.made;
        if (told_)
            told_(label, true);
    }
    void not_made(const std::string& label, const std::string& what) {
        line(label, what);
        ++report.not_made;
        if (told_)
            told_(label, false);
    }

    walk_report report;

private:
    void line(const std::string& label, const std::string& what) {
        report.lines.push_back("walk: " + label + ": " + what);
    }

    campaign& engine_;
    const screen_probe& probe_;
    const screen_judged& told_;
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
        out.wrong = why.empty() ? core::tr("screen_walk.game_gave_no_screen") : why;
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
                        hull = core::tr("screen_walk.camera_inside_hull_tick_comes",
                                        {camera->id, in, std::to_string(d.shown_tick())});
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
        out.wrong = core::tr("screen_walk.script_failed", {failure});
    else if (!hull.empty())
        out.wrong = hull;
    else if (looked > 0 && !seen)
        out.wrong =
            core::tr("screen_walk.picture_all_one_colour_every", {std::to_string(last_look)});
    // (A playing cut short after another was seen not to end is not judged by its length.)
    else if (!left && !skippable && !met_input && most == runner.most_ticks)
        out.wrong = core::tr("screen_walk.still_playing_after_ticks_waits", {std::to_string(most)});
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
                        scene3d::set_path(*options->set), engine.content_of_game().colour_names());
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
            walk.not_made(label,
                          core::tr("screen_walk.not_played_set_system_cluster",
                                   {std::string(trigger ? core::tr("screen_walk.trigger")
                                                        : core::tr("screen_walk.here_bound"))}));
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
                    places.emplace_back(static_cast<std::size_t>(systems[i].first));
            }
            for (const auto& place : places) {
                if (!wrong.empty() || ceiling)
                    break;
                auto args = given.is_object() ? given : nlohmann::json::object();
                std::string where = core::tr("screen_walk.arguments", {args.dump()});
                // (`here` and `bound` are the system played at; with none, the first.)
                engine.set_scene3d_stand_in(place             ? static_cast<int>(*place)
                                            : systems.empty() ? 0
                                                              : systems.front().first);
                if (place && trigger)
                    args["system"] = *place;
                if (place) {
                    where +=
                        core::tr("screen_walk.system",
                                 {std::to_string(*place),
                                  engine.system_name_of(static_cast<int>(*place)).value_or("")});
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
            walk.not_made(label, core::tr("screen_walk.not_made", {wrong}));
            continue;
        }
        std::string detail = std::to_string(playings) + (playings == 1 ? " playing" : " playings");
        if (ceiling)
            detail += core::tr("screen_walk.stopped_walks_technical_ceiling_playings",
                               {std::to_string(walk_scene_playings)});
        if (endless)
            detail += core::tr(
                "screen_walk.one_still_playing_after_ticks",
                {std::to_string(runner.most_ticks),
                 std::to_string(std::min(runner.most_ticks, walk_scene_ticks_after_endless))});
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
        out.wrong = why.empty() ? core::tr("screen_walk.game_gave_no_screen") : why;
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
                out.wrong = core::tr("screen_walk.picture_all_one_colour_first");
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
        out.wrong = core::tr("screen_walk.script_failed", {failure});
    else if (std::ranges::find(short_of, object) != short_of.end() && !object.empty())
        out.wrong = core::tr("screen_walk.players_actor_ends_short_walk", {object});
    else if (!left && !finished)
        out.wrong = core::tr("screen_walk.has_not_returned_after_ticks",
                             {std::string(rested ? core::tr("screen_walk.handler", {object})
                                                 : core::tr("screen_walk.rooms_function")),
                              std::to_string(most)});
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
                        room::set_path(*options->set), engine.content_of_game().colour_names()))
                    for (const auto& e : set->entries)
                        entries.push_back(e.id);
        // The budget: each entry its own playings, and the room as a whole a ceiling over all of
        // them. From each entry every object is acted on once first, its choices at their defaults,
        // so that what the room does from that entry is met for each object before any branch is
        // played; then the branches of the other answers of the choices met, for each object whose
        // branches no earlier entry has walked (a talk that loops is the same answer tree from
        // every entry: it is walked once).
        int total = 0, clicks = 0;
        bool room_ceiling = false;
        std::vector<std::string> cut_short; // (the entries whose playings ran out)
        std::set<std::string> branched;     // (the objects whose branches an earlier entry walked)
        std::string wrong;
        for (const auto& entry : entries) {
            const std::string from =
                entry.empty() ? std::string() : core::tr("screen_walk.from_entry", {entry});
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
                return core::tr("screen_walk.acting_on",
                                {(from.empty() ? std::string() : from + ", "), object,
                                 (said.empty() ? "" : core::tr("screen_walk.answered", {said})),
                                 played.wrong});
            };
            // (The other answers of the choices a playing met past those it was given: a branch for
            // each, kept only while it can be played under the ceilings.)
            const auto branch_out = [&](const std::vector<int>& answers, const room_playing& played,
                                        std::deque<std::vector<int>>& branches) {
                for (std::size_t k = answers.size(); k < played.choices.size(); ++k)
                    for (const int other : played.choices[k].shown) {
                        if (other == played.choices[k].taken)
                            continue;
                        if (branches.size() >= static_cast<std::size_t>(std::max(0, room_left()))) {
                            if (total + static_cast<int>(branches.size()) >=
                                walk_room_total_playings)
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
                cut_short.push_back(entry.empty() ? core::tr("screen_walk.set_file_puts_actors")
                                                  : core::tr("screen_walk.from_entry", {entry}));
            if (!wrong.empty() || room_ceiling)
                break;
        }
        if (!wrong.empty()) {
            walk.not_made(label, core::tr("screen_walk.not_made", {wrong}));
            continue;
        }
        std::string detail = std::to_string(clicks) + (clicks == 1 ? " click" : " clicks");
        for (const auto& cut : cut_short)
            detail += core::tr("screen_walk.stopped_walks_technical_ceiling_playings_2",
                               {cut, std::to_string(walk_room_playings)});
        if (room_ceiling)
            detail += core::tr("screen_walk.stopped_walks_technical_ceiling_playings_room",
                               {std::to_string(walk_room_total_playings)});
        walk.made(label, detail);
    }
}

} // namespace

walk_report walk_screens(campaign& engine, int cluster, const screen_probe& probe,
                         const scene_runner* scenes, const room_runner* rooms,
                         const screen_judged& told) {
    walker walk(engine, probe, told);
    (void)engine.start_new_game(cluster);
    const auto species_label = [&engine](const std::string& screen, int species) {
        const auto* const traits = engine.data().traits(species);
        return screen + " (species " + std::to_string(species) + ", " +
               (traits && !traits->name.empty()
                    ? traits->name
                    : screens::species_name(engine.content_of_game().strings(), species)) +
               ")";
    };
    // (Where the pack says a new game starts, each place as the game opens it.)
    const auto& start = engine.data().new_game.places;
    for (std::size_t i = 0; i < start.size(); ++i) {
        const std::string label = core::tr(
            "screen_walk.new_game",
            {std::string(hooks::key_of(start[i].what)), start[i].name,
             (start[i].entry.empty() ? "" : core::tr("screen_walk.entry", {start[i].entry}))});
        std::string why;
        auto place = engine.make_new_game_place(i, why);
        using kind = hooks::new_game_place::kind;
        if (!place)
            walk.not_made(label, core::tr("screen_walk.not_made", {why}));
        else if (start[i].what == kind::sequence || start[i].what == kind::scene3d)
            walk.made(label); // (its first picture may be dark; a scene is played below)
        else
            walk.judge(label, std::move(place));
    }
    walk.ask("chart", "chart", {});
    // (The systems in the order of the cluster's file.)
    std::vector<std::pair<int, entt::entity>> systems;
    for (const auto e : engine.world().view<star_system_info>())
        systems.emplace_back(engine.world().get<star_system_info>(e).index, e);
    std::ranges::sort(systems);
    for (const auto& [index, system] : systems) {
        hooks::screen_args args;
        args.system = system;
        walk.ask(core::tr("screen_walk.system_view",
                          {engine.world().get<star_system_info>(system).name}),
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
            walk.report.lines.push_back(
                "walk: " + species_label("trade", species) +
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
    for (const auto& name : engine.named_talks()) {
        hooks::screen_args args;
        args.texts["name"] = name;
        walk.ask("talk (" + name + ")", "talk", args);
    }
    // (What a game that flies needs: the cockpit and its page of flying come with `fights`, the
    // engine room with `ship`; a game that leaves them out is told so.)
    walk.ask("cockpit", "cockpit", {});
    walk.ask_flight("flat_flight",
                    systems.empty() ? entt::entity{entt::null} : systems.front().second);
    walk.ask("engine_room", "engine_room", {});
    if (engine.has_subsystem("ending")) {
        if (const auto why = engine.ending_problem(); !why.empty())
            walk.not_made("ending", core::tr("screen_walk.not_made", {why}));
        else if (auto ending = engine.make_named("ending", {}))
            walk.judge("ending", std::move(ending));
        else
            walk.not_made("ending", core::tr("screen_walk.not_made_games_pages_gave"));
    }
    // (Each page of a mod's that a key or a menu's line opens.)
    for (auto& page : engine.mod_pages()) {
        const std::string label = "page (" + std::string(page->name()) + ")";
        walk.judge(label, std::move(page));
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
