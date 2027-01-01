#include "core/words.h"
#include "games/common/campaign/game_internal.h"
#include "games/common/screens/chart_screen.h"
#include "games/common/screens/credits_screen.h"

#include <algorithm>
#include <cstdio>
#include <functional>
#include <memory>
#include <string>
#include <utility>

/// The campaign's screens by the names they report.
namespace starspeed::games::common {

namespace {

/// Does what is asked in its first tick, over what is on display: leaves the game for its main
/// menu, or for where a script puts the ship.
class going_elsewhere final : public ui::screen {
public:
    explicit going_elsewhere(std::function<ui::screen_action()> leave) : leave_(std::move(leave)) {}
    std::string_view name() const override { return "going_elsewhere"; }
    ui::screen_action update(ui::screen_context&) override { return leave_(); }
    void draw(ui::screen_context&) override {}
    bool keeps_layout() const override { return true; }

private:
    std::function<ui::screen_action()> leave_;
};

} // namespace

std::vector<std::string> campaign::screen_names() {
    return {"intro",          "opening",          "credits",
            "main_menu",      "alien_menu",       "practice_clusters",
            "view_clusters",  "ship_view",        "cockpit",
            "practice_fight", "docking",          "chart",
            "system_page",    "system_view",      "talk",
            "trade",          "engine_room",      "ending",
            "status_page",    "development_title"};
}

/// The owner of the screen, if the game leaves it out.
std::string_view campaign::screen_left_out_by(std::string_view name) const {
    const auto owner = owner_of_screen(name);
    return subsystems_.is_left_out(owner) ? owner : std::string_view();
}

/// The screens of the subsystems the game has.
std::vector<std::string> campaign::available_screen_names() const {
    auto names = screen_names();
    std::erase_if(names,
                  [this](const std::string& name) { return !screen_left_out_by(name).empty(); });
    return names;
}

std::unique_ptr<ui::screen> campaign::make_named(std::string_view name,
                                                 const hooks::screen_args& args) {
    if (!screen_left_out_by(name).empty())
        return nullptr; // (the game has no such part)
    const int species = args.number("species", first_alien_species);
    if (args.system != entt::null &&
        (!world_.valid(args.system) || !world_.all_of<star_system_info>(args.system)))
        return nullptr; // (not a system of the world as it is now)
    if (name == "intro")
        return make_intro();
    if (name == "opening")
        return make_opening();
    if (name == "credits")
        return make_credits();
    if (name == "main_menu")
        return make_options_menu();
    if (name == "alien_menu")
        return make_alien_menu();
    if (name == "practice_clusters")
        return make_practice_clusters();
    if (name == "view_clusters")
        return make_view_clusters();
    if (name == "ship_view") // (a cluster's ships, or the player's own)
        return args.numbers.contains("cluster") ? make_cluster_ship_view(args.number("cluster", 1))
                                                : make_ship_view();
    if (name == "cockpit") {
        // (By a system, or in open space; with `approach` as an arrival finds it. A saved game may
        // also say the fleet that was near, or the meeting on a journey it was made in.)
        saved_call_.reset();
        if (args.numbers.contains("call"))
            saved_call_ = args;
        if (args.numbers.contains("meeting"))
            return resume_meeting(args);
        if (args.numbers.contains("warning"))
            return resume_warning(args);
        if (args.numbers.contains("approach") && args.numbers.contains("species") &&
            args.system != entt::null) {
            const int near_species = args.number("species", hooks::no_species);
            if (is_alien(near_species))
                if (auto near =
                        make_combat(near_species, args.number("level", 3), true, args.system))
                    return stays_after_win(std::move(near));
        }
        return args.numbers.contains("approach") ? make_system_cockpit(args.system)
                                                 : make_cockpit(args.system);
    }
    if (name ==
        "flat_flight") // (what a system page's Fly line opens: not a screen of the catalogue)
        return has_subsystem(subsystem_names::fights) ? make_flying_page(args.system) : nullptr;
    if (name == "practice_fight")
        return make_practice(species, args.number("level", 3));
    if (name ==
        "docking") // (with a system, the arrival there: the docking, then the cockpit by it)
        return args.system == entt::null ? make_docking() : make_arrival(args.system);
    if (name == "chart") {
        auto page = make_chart();
        // (A game's flow may say where leaving the chart goes, as the `chart_left` event: the
        // original games' say nothing, and the chart is left to what was under it.)
        if (auto* const chart = dynamic_cast<screens::starmap_screen*>(page.get())) {
            chart->set_leave([this] {
                entt::entity here = entt::null;
                for (const auto p : world_.view<player_tag, location>())
                    here = world_.get<location>(p).system;
                return raise_flow_event("chart_left", here);
            });
            chart->set_file_dialog(page_file_keys(), page_refusal());
        }
        return page;
    }
    if (name == "system_page") { // (the chart with what it says of the system up)
        auto page = make_chart();
        auto* const chart = dynamic_cast<screens::starmap_screen*>(page.get());
        if (!chart || args.system == entt::null)
            return nullptr;
        chart->show_information(args.system);
        chart->set_file_dialog(page_file_keys(), page_refusal());
        return chart->informing() ? std::move(page) : nullptr;
    }
    if (name == "system_view") // (the page of a system by itself: talk, trade, mine, fly, leave)
        return args.system == entt::null ? nullptr : make_system_screen(args.system);
    if (name == "talk") {
        // (A conversation that belongs to a name of its own is asked for by it.)
        const auto own = args.texts.find("name");
        const int whose = own == args.texts.end() ? species : named_talk(own->second);
        if (own != args.texts.end() && whose == 0)
            return nullptr;
        const auto state = args.texts.find("state");
        if (state == args.texts.end())
            return meet(whose, args.number("kind", 1));
        // A talk a saved game resumes is made as it opens, and put at the state it was at: the
        // variables are those of the save, and what the opening changed in them is not done again.
        // (All of them: the numbers and the texts, which the opening's effects may change too.)
        auto& vars = world_.get<variables>(ensure_player(world_));
        const auto saved = vars;
        auto talk = [&] {
            const untold_scope opening_done(talk_resumed_);
            return meet(whose, args.number("kind", 1));
        }();
        vars.values = saved.values;
        vars.texts = saved.texts;
        if (auto* const shown = dynamic_cast<screens::conversation_screen*>(talk.get())) {
            const auto previous = args.texts.find("previous");
            shown->restore(state->second,
                           previous == args.texts.end() ? std::string() : previous->second);
            // (Nor is a 3D scene its opening asked for played again.)
            talks_part().scenes_over.clear();
            talks_part().scene_after.clear();
            if (untold_)
                shown->words_told();
        }
        return talk;
    }
    if (name == "trade") {
        const auto table = args.texts.find("table"); // (one of the special tables a talk may open)
        if (table == args.texts.end())
            return make_trade(species);
        const auto prices = trading().special_tables().find("special." + table->second);
        return prices == trading().special_tables().end()
                   ? nullptr
                   : make_trade(species, prices->second,
                                data().one_table_offers.contains(table->second), table->second);
    }
    if (name == "engine_room") {
        if (cockpit_in_hand())
            return nullptr; // (a cockpit has the ship in hand, and opens its own engine room)
        auto room = make_engine_room(*ships().player_model(), [this] {
            spares_into_hold();
            tell_compared("fitted");
        });
        if (room) // (as the trade page does before it opens the room; nothing moves without one)
            hold_into_spares();
        return room;
    }
    if (name == "ending") {
        const auto named = args.texts.find("outcome");
        return make_ending(named == args.texts.end() ? std::string() : named->second);
    }
    if (name == "status_page")
        return make_status_page();
    if (name == "development_title")
        return make_plain_title_screen();
    return nullptr;
}

std::unique_ptr<ui::screen> campaign::screen_of_step(const hooks::flow_step& step,
                                                     std::string& why) {
    const auto names = screen_names();
    if (std::ranges::find(names, step.screen) == names.end()) {
        why = core::tr("named_screens.there_no_screen_named", {step.screen});
        return nullptr;
    }
    if (const auto owner = screen_left_out_by(step.screen); !owner.empty()) {
        why = core::tr("named_screens.game_has_no_which_screen", {std::string(owner), step.screen});
        return nullptr;
    }
    auto screen = make_named(step.screen, step.args);
    if (!screen)
        why = core::tr("named_screens.screen_cannot_made_asked", {step.screen});
    return screen;
}

std::unique_ptr<ui::screen> campaign::follow_flow(const hooks::flow_event& event) {
    auto seen = view();
    const auto step = flow_service().next(seen, event);
    if (!step)
        return nullptr;
    std::string why;
    if (auto screen = screen_of_step(*step, why))
        return screen;
    if (refused_screens_.insert(step->screen).second)
        std::fputs(core::tr("named_screens.games_flow_names_screen_cannot", {why}).c_str(), stderr);
    return nullptr;
}

std::unique_ptr<ui::screen> campaign::raise_flow_event(const std::string& name,
                                                       entt::entity system) {
    hooks::flow_event event;
    event.what = hooks::flow_event::kind::named;
    event.name = name;
    event.cluster = current_cluster_;
    event.system = system;
    return follow_flow(event);
}

std::unique_ptr<ui::screen> campaign::make_requested(const hooks::script_request& request,
                                                     std::string& why) {
    using kind = hooks::script_request::kind;
    if (!mod_variables()) {
        why = core::tr("named_screens.no_game_being_played");
        return nullptr;
    }
    switch (request.what) {
    case kind::screen: {
        hooks::flow_step step;
        step.screen = request.name;
        step.args.numbers = request.numbers;
        step.args.texts = request.texts;
        if (request.system >= 0) {
            for (const auto [entity, info] : world_.view<star_system_info>().each())
                if (info.index == request.system)
                    step.args.system = entity;
            if (step.args.system == entt::null) {
                why = core::tr("named_screens.there_no_system", {std::to_string(request.system)});
                return nullptr;
            }
        }
        // (A cockpit has the ship in hand: the room is that ship's, as the cockpit's own key opens
        // it, and the player comes back to the screen it was asked over.)
        if (auto* const cockpit = cockpit_in_hand();
            cockpit && step.screen == "engine_room" && screen_left_out_by(step.screen).empty()) {
            auto room = cockpit->engine_room();
            if (!room)
                why = core::tr("named_screens.engine_room_not_now");
            return room;
        }
        return screen_of_step(step, why);
    }
    case kind::talk: {
        const entt::entity here = ship_system();
        // (One who has a name of their own is talked to wherever the ship is.)
        if (!request.name.empty()) {
            const int whose = named_talk(request.name);
            if (whose == 0) {
                why = core::tr("named_screens.game_has_no_talk_named", {request.name});
                return nullptr;
            }
            return make_conversation(
                whose, here != entt::null && world_.get<star_system_info>(here).kind == 2 ? 2 : 1);
        }
        if (here == entt::null) {
            why = core::tr("named_screens.ship_no_system");
            return nullptr;
        }
        if (!has_talk_with(request.species)) {
            why = core::tr("named_screens.game_has_no_talk_species",
                           {std::to_string(request.species)});
            return nullptr;
        }
        // (Its scene is the system's: a home world's, or else a colony's.)
        auto talk = make_conversation(request.species,
                                      world_.get<star_system_info>(here).kind == 2 ? 2 : 1);
        if (!talk)
            why = core::tr("named_screens.no_one_answers");
        return talk;
    }
    case kind::flow:
        return raise_flow_event(request.name, ship_system());
    case kind::scene3d: {
        // (Once a game: one the game has seen begin is not played again; nothing is wrong.)
        if (const auto once = request.numbers.find("once");
            once != request.numbers.end() && once->second != 0)
            if (const auto seen = mod_variables()->find("scene3d." + request.name + ".seen");
                seen != mod_variables()->end() && seen->second != 0)
                return nullptr;
        const auto arguments = request.texts.find("arguments");
        return make_scene3d(request.name,
                            arguments == request.texts.end() ? std::string() : arguments->second,
                            why);
    }
    case kind::room: {
        const auto arguments = request.texts.find("arguments");
        const auto entry = request.texts.find("entry");
        return make_room(
            request.name, arguments == request.texts.end() ? std::string() : arguments->second, why,
            {entry == request.texts.end() ? std::string() : entry->second, 0, nullptr});
    }
    case kind::page: {
        auto seen = view();
        return request.page ? request.page(seen) : nullptr;
    }
    case kind::move: {
        for (const auto [entity, info] : world_.view<star_system_info>().each())
            if (info.index == request.system)
                return std::make_unique<going_elsewhere>([this, to = entity] {
                    auto there = put_ship_at(to);
                    return there ? ui::screen_action::restart(std::move(there))
                                 : ui::screen_action::pop();
                });
        why = core::tr("named_screens.there_no_system", {std::to_string(request.system)});
        return nullptr;
    }
    case kind::menu: {
        const auto ask = request.numbers.find("ask");
        if (ask != request.numbers.end() && ask->second == 0)
            return std::make_unique<going_elsewhere>([this] { return leave_for_title(); });
        return ask_for_title();
    }
    case kind::save:
        if (request.over && !autosave_over(*request.over, why) && request.not_here)
            *request.not_here = true;
        return nullptr;
    case kind::sound:
    case kind::music:
        break;
    }
    why = core::tr("named_screens.opens_nothing");
    return nullptr;
}

} // namespace starspeed::games::common
