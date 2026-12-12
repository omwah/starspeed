#pragma once
// The Long Ebb as a player has it, for the tests that play it through: started to a new game and
// past the Warden's first talk, so that it is on its chart; it flies to a system through the chart,
// talks by the lines the words offer, trades on the trade page, reads the Log, and keeps what a
// player spends time on.
#include "games/common/campaign/campaign.h"
#include "games/common/campaign/campaign_view_adapter.h"
#include "games/common/campaign/game_internal.h"
#include "games/common/hooks/game_data.h"
#include "games/common/hooks/menu_lines.h"
#include "games/common/replay.h"
#include "games/common/screens/chart_screen.h"
#include "games/common/screens/mod_page.h"
#include "games/common/screens/screens.h"
#include "games/common/screens/trade_page.h"
#include "games/common/session.h"
#include "games/common/trade/trade.h"
#include "games/common/trade/trade_components.h"
#include "games/common/world/components.h"
#include "games/long_ebb/tests/long_ebb_run.h"

#include <cstddef>
#include <cstdint>
#include <fstream>
#include <gtest/gtest.h>
#include <map>
#include <memory>
#include <nlohmann/json.hpp>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

namespace long_ebb_tests {

using namespace starspeed;
using nlohmann::json;

/// A file of the game, as text.
inline std::string text_of(const std::string& path) {
    std::ifstream in(game_dir + "/" + path, std::ios::binary);
    std::ostringstream out;
    out << in.rdbuf();
    return out.str();
}

inline json json_of(const std::string& path) {
    return json::parse(text_of(path));
}

/// The game as a player has it: started to a new game and past the Warden's first talk, so that it
/// is on its chart. It keeps the words of the four conversations, to choose a line by what it says.
struct play {
    explicit play(const char* saves) : run(fresh_dir(saves)) {}

    ::testing::AssertionResult begin() {
        if (auto ok = run.start(); !ok)
            return ok;
        // (These tests look at the cockpit; the shots that come by themselves, on arriving and on
        // letting a craft go, have tests of their own in long_ebb_cinematic_test.cpp.)
        run.preferences->change([](settings::settings& s) { s.video.cinematic_auto = false; });
        walk = std::make_unique<games::headless_run>(*run.session);
        if (!through_the_title(*walk))
            return ::testing::AssertionFailure() << "the title does not end";
        if (!press(*walk, "key:return") || walk->screen_name() != "talk")
            return ::testing::AssertionFailure() << "a new game does not open the Warden's talk";
        speaker = 5;
        // (The briefing is read through: the needs, the pay, and the lines between.)
        ++spent.talks;
        spent.talk_chars += node_chars();
        for (const std::size_t at : {0, 0, 1, 0, 0}) {
            auto* const t = talk();
            const auto* const state = t ? t->runner().current() : nullptr;
            if (!state)
                break;
            t->pick(at);
            ++spent.choices;
            walk->run_ticks(6);
            spent.talk_chars += node_chars();
        }
        if (!leave_the_first_talk(*walk, *run.session, *run.game))
            return ::testing::AssertionFailure()
                   << "the first talk does not end at the cockpit, with the chart a key from it";
        return ::testing::AssertionSuccess();
    }

    games::common::campaign_view_adapter view() {
        return games::common::campaign_view_adapter(*run.game);
    }
    template <class Service> Service& service() const {
        return *ext::service_ref<Service>(run.host->services());
    }
    auto& vars() { return run.game->world().get<games::variables>(player()).values; }
    std::int64_t var(const std::string& name) {
        const auto found = vars().find(name);
        return found == vars().end() ? 0 : found->second;
    }
    int item(const char* id) const { return run.host->data().items->find(id); }
    long long held(const char* id) const { return run.game->hold_count_of(id).value_or(-1); }

    /// What the player has spent time on so far, which the timing test adds up.
    struct time_spent {
        long journey_ticks = 0; ///< ticks the chart and the drive were waited through
        long talk_chars = 0;    ///< letters of talk shown (a player reads them at a set pace)
        int choices = 0;        ///< lines said and buttons pressed in talks
        int talks = 0;          ///< talks opened
        int deals = 0;          ///< trade pages used
        int days = 0;           ///< days the journeys took
        int journeys = 0;       ///< journeys set out on
    } spent;

    /// The letters of the node the talk on top shows now (none if there is no talk).
    long node_chars() {
        const auto* const t = talk();
        if (!t || !t->runner().current())
            return 0;
        long chars = 0;
        for (const auto& line : words()
                                    .at("nodes")
                                    .at(static_cast<std::size_t>(t->runner().current()->node))
                                    .at("prose"))
            chars += static_cast<long>(line.get<std::string>().size());
        return chars;
    }

    entt::entity player() const {
        for (const auto e : run.game->world().view<games::player_tag, games::location>())
            return e;
        return entt::null;
    }
    entt::entity system(int index) const {
        for (const auto e : run.game->world().view<games::star_system_info>())
            if (run.game->world().get<games::star_system_info>(e).index == index)
                return e;
        return entt::null;
    }
    const games::star_system_info& info(int index) const {
        return run.game->world().get<games::star_system_info>(system(index));
    }
    bool drowned(int index) const {
        const auto& fields = run.game->world().get<games::system_fields>(system(index)).values;
        const auto found = fields.find("drowned");
        return found != fields.end() && found->second != 0;
    }
    int fuel() const { return run.game->world().get<games::trade::ship_cargo>(player()).fuel; }

    // ------------------------------------------------------------------ travel

    /// Flies from where the tug is to the system at `index` through the chart: the cursor is put on
    /// it and the drive pressed; whatever a leg meets is let go by, and the page of the system it
    /// reaches is waited for. False, with the screens it saw, if it never comes.
    ::testing::AssertionResult fly_to(int index) {
        // (Nobody attacks on the way: the Orrow's and the Sesh's grievances are put out of reach of
        // their attack rules for the flight, and given back as it ends. A fleet that is met is let
        // go by; the hail and the fights have tests of their own.)
        struct calm {
            play& game;
            std::int64_t orrow, sesh;
            explicit calm(play& g)
                : game(g), orrow(g.var("species.3.standing")), sesh(g.var("species.4.standing")) {
                g.vars()["species.3.standing"] = 0;
                g.vars()["species.4.standing"] = 0;
            }
            ~calm() {
                // (What the flight changed, such as the answer to ice taken at Slag, is kept.)
                game.vars()["species.3.standing"] += orrow;
                game.vars()["species.4.standing"] += sesh;
            }
        } keep_calm(*this);
        auto chart = run.game->make_named("chart", {});
        auto* const map = dynamic_cast<games::screens::starmap_screen*>(chart.get());
        if (!map)
            return ::testing::AssertionFailure() << "there is no chart";
        run.session->screens().push(std::move(chart));
        walk->run_ticks(2);
        if (!map->select(system(index)))
            return ::testing::AssertionFailure() << "the chart does not have system " << index;
        const auto day_before = var("mod.long-ebb.day");
        ++spent.journeys;
        if (!press(*walk, "key:return"))
            return ::testing::AssertionFailure() << "the drive does not start";
        std::string seen;
        spent.journey_ticks += 2;
        for (int tick = 0; tick < 20000; tick += 10) {
            spent.journey_ticks += 10;
            if (!walk->run_ticks(10))
                return ::testing::AssertionFailure() << "the run stopped";
            const auto name = walk->screen_name();
            const auto here = run.game->world().get<games::location>(player()).system;
            if (here == system(index) &&
                (name == "system_view" || name == "chart" || name == "ending" || at_rest()))
                break;
            // (A fleet met on the way is let go by: its cockpit times out, and the journey goes
            // on.)
            if (seen.find(name) == std::string::npos)
                seen += name + " ";
        }
        const auto here = run.game->world().get<games::location>(player()).system;
        spent.days += static_cast<int>(var("mod.long-ebb.day") - day_before);
        if (here != system(index))
            return ::testing::AssertionFailure()
                   << "the tug is not at system " << index << "; screens seen: " << seen;
        return ::testing::AssertionSuccess();
    }

    /// Whether the top screen is a cockpit that is neither in the drive nor coming out of it.
    bool at_rest() {
        const auto* const cockpit =
            dynamic_cast<games::screens::combat_screen*>(run.session->screens().top());
        return cockpit && !cockpit->driving() && !cockpit->coming_in();
    }

    /// Launches the probe from the cockpit the tug has come to (the probe key), and waits for the
    /// page it brings up. False, with what was on top, if none comes.
    ::testing::AssertionResult probe() {
        for (int wait = 0; wait < 400 && !at_rest(); ++wait)
            if (!walk->run_ticks(5) || walk->screen_name() != "cockpit")
                break;
        if (!at_rest())
            return ::testing::AssertionFailure()
                   << "no cockpit at rest to launch from, on top: " << walk->screen_name();
        if (!press(*walk, "key:p"))
            return ::testing::AssertionFailure() << "the probe does not launch";
        for (int tick = 0; tick < 4000 && walk->screen_name() != "system_view"; tick += 10)
            if (!walk->run_ticks(10))
                return ::testing::AssertionFailure() << "the run stopped";
        return walk->screen_name() == "system_view" ? ::testing::AssertionSuccess()
                                                    : ::testing::AssertionFailure()
                                                          << "the probe brings no page, on top: "
                                                          << walk->screen_name();
    }

    /// Scans the system the tug is at as a player does: a probe brings the page, leaving it goes
    /// back to the cockpit, and a second probe brings the page again (left
    /// on top).
    ::testing::AssertionResult scan_here() {
        // (As in a flight, no one is in a mood to refuse: the feud's refusal has a test of its
        // own.)
        const auto orrow = var("species.3.standing"), sesh = var("species.4.standing");
        vars()["species.3.standing"] = 0;
        vars()["species.4.standing"] = 0;
        auto done = probe();
        if (done) {
            if (!press(*walk, "key:escape") || !walk->run_ticks(10))
                done = ::testing::AssertionFailure() << "the page does not close";
            else
                done = probe();
        }
        vars()["species.3.standing"] = orrow;
        vars()["species.4.standing"] = sesh;
        return done;
    }

    // ------------------------------------------------------------------ talks

    /// Opens a talk with a people as the page of a system does (null: it does not open).
    games::screens::conversation_screen* talk_with(int species) {
        games::hooks::screen_args args;
        args.numbers["species"] = species;
        auto screen = run.game->make_named("talk", args);
        auto* const talk = dynamic_cast<games::screens::conversation_screen*>(screen.get());
        if (talk) {
            speaker = species;
            run.session->screens().push(std::move(screen));
            walk->run_ticks(30);
            ++spent.talks;
            spent.talk_chars += node_chars();
        }
        return talk;
    }
    games::screens::conversation_screen* talk() {
        auto* top = run.session->screens().top();
        // (A hail wraps its talk in a screen that goes on to the journey.)
        if (auto* const wrapped = dynamic_cast<games::common::then_screen*>(top))
            top = wrapped->inner();
        return dynamic_cast<games::screens::conversation_screen*>(top);
    }
    /// The state the talk is in.
    std::string state() {
        const auto* const t = talk();
        return t && t->runner().current() ? t->runner().current()->id : std::string();
    }
    /// The words of the speaker now.
    json words() const {
        static const std::map<int, const char*> names{
            {2, "vellid"}, {3, "orrow"}, {4, "sesh"}, {5, "warden"}};
        return json_of(std::string("words/") + names.at(speaker) + ".json");
    }
    /// The place among the options shown of the line or button called `label` (-1: not offered).
    int option_for(const std::string& label) {
        const auto* const t = talk();
        if (!t || !t->runner().current())
            return -1;
        const auto text = words();
        const auto& state = *t->runner().current();
        if (!state.continue_to.empty())
            return label == "Go on" ? 0 : -1;
        const auto& lines = t->runner().lines();
        for (std::size_t k = 0; k < lines.size(); ++k)
            if (text.at("labels").at(static_cast<std::size_t>(state.list.at(lines[k]).text)) ==
                label)
                return static_cast<int>(k);
        const auto& right = text.at("nodes").at(static_cast<std::size_t>(state.node)).at("right");
        for (std::size_t b = 0; b < right.size(); ++b)
            if (right[b] == label)
                return static_cast<int>(lines.size() + b);
        return -1;
    }
    /// Says the line (or presses the button) called `label`; false if the talk does not offer it.
    bool say(const std::string& label) {
        const int at = option_for(label);
        if (at < 0)
            return false;
        talk()->pick(static_cast<std::size_t>(at));
        ++spent.choices;
        const bool ran = walk->run_ticks(30);
        spent.talk_chars += node_chars();
        return ran;
    }
    /// Reads on and says what is asked in turn; each must be on offer when its turn comes.
    ::testing::AssertionResult say_all(const std::vector<std::string>& labels) {
        for (const auto& label : labels)
            if (!say(label))
                return ::testing::AssertionFailure()
                       << "'" << label << "' is not offered at " << state();
        return ::testing::AssertionSuccess();
    }

    // ------------------------------------------------------------------ trade

    /// Takes parts off the board into the spares, as the engine room does, until the hold holds
    /// `count` of the part (a part already loose counts).
    void take_off(const char* id, int count) {
        auto view_ = view();
        auto* const ship = view_.player_model().declared();
        const int part = item(id);
        for (int bay = 0; ship && bay < ship->bay_count() && held(id) < count; ++bay)
            for (std::size_t socket = 0;
                 socket < ship->bays[static_cast<std::size_t>(bay)].size() && held(id) < count;
                 ++socket)
                if (ship->bays[static_cast<std::size_t>(bay)][socket].part == part) {
                    view_.player_model().take(bay, static_cast<int>(socket));
                    view_.cargo().add(part, 1);
                }
    }

    /// Opens the trade page of a people (at an offer's table, if one is named), gives the items,
    /// asks for the items and presses the page's accept; the page is closed after. False if the
    /// page does not open or the deal is not made.
    ::testing::AssertionResult deal(int species, const std::string& table,
                                    const std::vector<const char*>& give,
                                    const std::vector<const char*>& ask, bool goods = false) {
        ++spent.deals;
        // (What is given is taken off the board first, as a player takes it in the engine room.)
        std::map<std::string, int> needed;
        for (const char* id : give)
            ++needed[id];
        for (const auto& [id, count] : needed)
            take_off(id.c_str(), count);
        games::hooks::screen_args args;
        args.numbers["species"] = species;
        if (!table.empty())
            args.texts["table"] = table;
        auto screen = run.game->make_named("trade", args);
        auto* const page = dynamic_cast<games::screens::original_trade_screen*>(screen.get());
        if (!page)
            return ::testing::AssertionFailure() << "the trade page does not open";
        run.session->screens().push(std::move(screen));
        auto& session = const_cast<games::trade::session&>(page->session());
        for (const char* id : give)
            if (session.offer(item(id)) != games::trade::status::ok)
                return ::testing::AssertionFailure() << "cannot offer " << id;
        for (const char* id : ask)
            if (session.request(item(id)) != games::trade::status::ok)
                return ::testing::AssertionFailure() << "cannot ask for " << id;
        walk->run_ticks(2);
        const auto layout = json_of("layouts/trade.json");
        // (A button of the page is clicked; a deal in goods first goes to the page of goods, whose
        // third button the components page has, and then accepts there.)
        const auto click_button = [&](std::size_t number) {
            const auto& area = layout.at("page").at("buttons")[number].at("area");
            const auto click_at = std::pair{(area[0].get<int>() + area[2].get<int>()) / 2,
                                            (area[1].get<int>() + area[3].get<int>()) / 2};
            walk->feed(
                {input::input_event::kind::pointer, {}, false, click_at.first, click_at.second});
            walk->run_ticks(1);
            walk->feed(key("mouse:left", true));
            walk->run_ticks(1);
            walk->feed(key("mouse:left", false));
            walk->run_ticks(2);
        };
        if (goods)
            click_button(2);
        click_button(0);
        using games::trade::category;
        const bool made = session.offered(category::components).empty() &&
                          session.offered(category::resources).empty() &&
                          session.requested(category::components).empty() &&
                          session.requested(category::resources).empty();
        run.session->screens().pop();
        walk->run_ticks(2);
        return made ? ::testing::AssertionSuccess()
                    : ::testing::AssertionFailure() << "the deal was not made";
    }

    // ------------------------------------------------------------------ pages

    /// The Log: the words of the page the pause menu opens, a line each.
    std::vector<std::string> log_lines() {
        auto view_ = view();
        auto lines = service<games::hooks::menu_lines>().below(view_, "pause_menu");
        for (auto& line : lines) {
            if (line.item.label != "Log")
                continue;
            auto action = line.choose();
            auto* const page = dynamic_cast<games::screens::mod_page_screen*>(action.next.get());
            if (!page)
                return {};
            run.session->screens().push(std::move(action.next));
            walk->run_ticks(3);
            walk->picture();
            std::vector<std::string> out;
            for (const auto& row : page->laid_out()) {
                std::string text;
                for (const auto& piece : row.pieces)
                    text += piece.words.text;
                out.push_back(text);
            }
            run.session->screens().pop();
            walk->run_ticks(2);
            return out;
        }
        return {};
    }

    long_ebb_run run;
    std::unique_ptr<games::headless_run> walk;
    int speaker = 5;
};

} // namespace long_ebb_tests
