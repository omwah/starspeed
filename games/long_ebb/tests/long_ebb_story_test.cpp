// The story of The Long Ebb: the days and the systems that drown with them, what the people make of
// the ice and the oath, the loans, the Log page, the end of a run, and three short play-throughs
// without fights (a fair wind, a cast off and a wintering), each driven through the real campaign
// by the chart, the conversations and the trade page.
#include "formats/modern/png.h"
#include "games/common/campaign/campaign.h"
#include "games/common/campaign/campaign_view_adapter.h"
#include "games/common/campaign/ending_screen.h"
#include "games/common/hooks/ending_rules.h"
#include "games/common/hooks/events.h"
#include "games/common/hooks/game_data.h"
#include "games/common/hooks/menu_lines.h"
#include "games/common/hooks/talk_actions.h"
#include "games/common/hooks/world_events.h"
#include "games/common/replay.h"
#include "games/common/screens/chart_screen.h"
#include "games/common/screens/mod_page.h"
#include "games/common/screens/screens.h"
#include "games/common/screens/trade_page.h"
#include "games/common/session.h"
#include "games/common/trade/trade.h"
#include "games/common/trade/trade_components.h"
#include "games/common/world/components.h"
#include "games/long_ebb/long_ebb_ending.h"
#include "games/long_ebb/long_ebb_story.h"
#include "games/long_ebb/long_ebb_talk.h"
#include "games/long_ebb/tests/long_ebb_run.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <fstream>
#include <gtest/gtest.h>
#include <map>
#include <memory>
#include <nlohmann/json.hpp>
#include <optional>
#include <regex>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

namespace {

using namespace starspeed;
using namespace long_ebb_tests;
using nlohmann::json;
namespace story = games::long_ebb::story;

/// A file of the game, as text.
std::string text_of(const std::string& path) {
    std::ifstream in(game_dir + "/" + path, std::ios::binary);
    std::ostringstream out;
    out << in.rdbuf();
    return out.str();
}

json json_of(const std::string& path) {
    return json::parse(text_of(path));
}

/// The game as a player has it: started to a new game and past the Warden's first talk, so that it
/// is on its chart. It keeps the words of the four conversations, to choose a line by what it says.
struct play {
    explicit play(const char* saves) : run(fresh_dir(saves)) {}

    ::testing::AssertionResult begin() {
        if (auto ok = run.start(); !ok)
            return ok;
        walk = std::make_unique<games::headless_run>(*run.session);
        if (!through_the_title(*walk))
            return ::testing::AssertionFailure() << "the title does not end";
        if (!press(*walk, "key:return") || walk->screen_name() != "talk")
            return ::testing::AssertionFailure() << "a new game does not open the Warden's talk";
        speaker = 5;
        if (!leave_the_talk(*walk, *run.session) || walk->screen_name() != "chart")
            return ::testing::AssertionFailure() << "the first talk does not end at the chart";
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
        if (!press(*walk, "key:return"))
            return ::testing::AssertionFailure() << "the drive does not start";
        std::string seen;
        for (int tick = 0; tick < 20000; tick += 10) {
            if (!walk->run_ticks(10))
                return ::testing::AssertionFailure() << "the run stopped";
            const auto name = walk->screen_name();
            const auto here = run.game->world().get<games::location>(player()).system;
            if (here == system(index) &&
                (name == "system_view" || name == "chart" || name == "ending"))
                break;
            // (A fleet met on the way is let go by: its cockpit times out, and the journey goes
            // on.)
            if (seen.find(name) == std::string::npos)
                seen += name + " ";
        }
        const auto here = run.game->world().get<games::location>(player()).system;
        if (here != system(index))
            return ::testing::AssertionFailure()
                   << "the tug is not at system " << index << "; screens seen: " << seen;
        return ::testing::AssertionSuccess();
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
        }
        return talk;
    }
    games::screens::conversation_screen* talk() {
        return dynamic_cast<games::screens::conversation_screen*>(run.session->screens().top());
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
        return walk->run_ticks(30);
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
                                    const std::vector<const char*>& ask) {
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
        const auto& area = layout.at("page").at("buttons")[0].at("area");
        const auto click_at = std::pair{(area[0].get<int>() + area[2].get<int>()) / 2,
                                        (area[1].get<int>() + area[3].get<int>()) / 2};
        walk->feed({input::input_event::kind::pointer, {}, false, click_at.first, click_at.second});
        walk->run_ticks(1);
        walk->feed(key("mouse:left", true));
        walk->run_ticks(1);
        walk->feed(key("mouse:left", false));
        walk->run_ticks(2);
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

/// Whether a page, read as one run of words (a line that wrapped is read on), holds `text`.
bool says(const std::vector<std::string>& lines, const std::string& text) {
    std::string all;
    for (const auto& line : lines)
        for (const char c : line + " ")
            if (c != ' ' || (!all.empty() && all.back() != ' '))
                all += c;
    return all.find(text) != std::string::npos;
}

} // namespace

// ------------------------------------------------------------------ the game's files

TEST(long_ebb_story, the_scripts_list_of_items_is_the_games_in_order) {
    const auto items = json_of("rules/items.json").at("items");
    std::vector<std::string> listed;
    static const std::regex line(R"re(^\s*"([a-z_]+)",\s*$)re");
    std::istringstream in(text_of("items.lua"));
    for (std::string l; std::getline(in, l);)
        if (std::smatch found; std::regex_match(l, found, line))
            listed.push_back(found[1]);
    ASSERT_EQ(listed.size(), items.size());
    for (std::size_t i = 0; i < items.size(); ++i)
        EXPECT_EQ(listed[i], items[i].at("id").get<std::string>()) << "item " << i;
}

TEST(long_ebb_story, two_systems_drown_on_the_days_the_words_say_and_a_drowned_one_has_a_name) {
    const auto cluster = json_of("clusters/1.json").at("systems");
    std::map<std::string, int> drowns;
    for (const auto& system : cluster)
        if (const int day = system.at("fields").at("drowns_on").get<int>(); day > 0)
            drowns[system.at("name").get<std::string>()] = day;
    EXPECT_EQ(drowns, (std::map<std::string, int>{{"Margin", 30}, {"Lowwater", 16}}));
    // The words that tell of them say the same days.
    const auto screens = json_of("words/screens.json").at("systems");
    EXPECT_NE(screens[1].get<std::string>().find("day 30"), std::string::npos);
    EXPECT_NE(screens[6].get<std::string>().find("day 16"), std::string::npos);
    // What a drowned system is called is the words' own name for it.
    EXPECT_EQ(json_of("content/world_names.json").at("emptied").at("name"),
              json_of("words/screens.json").at("names").at("drowned"));
}

// ------------------------------------------------------------------ the days and the tide

TEST(long_ebb_story, a_system_drowns_when_its_day_comes_is_renamed_and_the_others_are_left) {
    SKIP_WITHOUT_LARGE_FILES();
    play game("starspeed_long_ebb_story_tide");
    ASSERT_TRUE(game.begin());
    auto view = game.view();
    auto& events = game.service<games::hooks::world_events>();
    game.vars()["mod.long-ebb.day"] = 15;
    events.arrived(view, game.system(0));
    EXPECT_FALSE(game.drowned(6));
    EXPECT_NE(game.info(6).name, "Under the Ebb");
    game.vars()["mod.long-ebb.day"] = 16;
    events.arrived(view, game.system(0));
    EXPECT_TRUE(game.drowned(6)) << "Lowwater drowns on day 16";
    EXPECT_EQ(game.info(6).name, "Under the Ebb");
    EXPECT_NE(game.info(6).trailer[3], 0) << "it is taken";
    EXPECT_FALSE(game.drowned(1));
    EXPECT_EQ(game.info(1).name, "Margin");
    EXPECT_EQ(game.info(1).species, 2) << "Margin is the Vellid's until its day";
    game.vars()["mod.long-ebb.day"] = 31;
    events.arrived(view, game.system(0));
    EXPECT_TRUE(game.drowned(1));
    EXPECT_EQ(game.info(1).name, "Under the Ebb");
    EXPECT_EQ(game.info(1).species, 0) << "nobody holds it now";
    for (const int index : {0, 2, 3, 4, 5}) {
        EXPECT_FALSE(game.drowned(index)) << index;
        EXPECT_EQ(game.info(index).trailer[3], 0) << index;
    }
}

TEST(long_ebb_story, the_first_journey_starts_from_harbour_not_from_beside_it) {
    SKIP_WITHOUT_LARGE_FILES();
    play game("starspeed_long_ebb_story_first_leg");
    ASSERT_TRUE(game.begin());
    // Harbour to Margin is 48 units, one leg and two days; from ten units off the home base it
    // would be 62 units and two legs.
    ASSERT_TRUE(game.fly_to(1));
    EXPECT_EQ(game.var("score.total"), 48);
    EXPECT_EQ(game.var("mod.long-ebb.day"), 2);
}

TEST(long_ebb_story, the_pod_brings_the_tug_home_on_the_last_day_with_the_tide_in) {
    SKIP_WITHOUT_LARGE_FILES();
    play game("starspeed_long_ebb_story_pod");
    ASSERT_TRUE(game.begin());
    auto view = game.view();
    game.vars()["mod.long-ebb.day"] = 12;
    game.service<games::hooks::world_events>().ship_lost(view);
    EXPECT_EQ(game.var("mod.long-ebb.day"), 40);
    EXPECT_TRUE(game.drowned(6));
    EXPECT_TRUE(game.drowned(1));
    EXPECT_EQ(game.var(story::ended_variable), 1);
    EXPECT_EQ(game.var(story::ended_by_variable), static_cast<int>(story::ended_by::lost));
}

// ------------------------------------------------------------------ what the people make of it

TEST(long_ebb_story, each_deposit_mined_at_slag_adds_three_to_the_orrows_grievance_once) {
    SKIP_WITHOUT_LARGE_FILES();
    play game("starspeed_long_ebb_story_slag");
    ASSERT_TRUE(game.begin());
    auto view = game.view();
    EXPECT_EQ(game.var("species.3.standing"), 16);
    game.vars()["mod.long-ebb.slag_mined"] = 2;
    story::reconcile(view);
    EXPECT_EQ(game.var("species.3.standing"), 22);
    story::reconcile(view);
    EXPECT_EQ(game.var("species.3.standing"), 22) << "each deposit is answered once";
    game.vars()["mod.long-ebb.slag_mined"] = 4;
    story::reconcile(view);
    EXPECT_EQ(game.var("species.3.standing"), 24) << "and the grievance stops at its top";
    EXPECT_EQ(game.var("species.2.standing"), 4);
    EXPECT_EQ(game.var("species.4.standing"), 10);
}

TEST(long_ebb_story, the_next_arrival_and_the_next_talk_answer_the_ice_taken_at_slag) {
    SKIP_WITHOUT_LARGE_FILES();
    play game("starspeed_long_ebb_story_slag_arrival");
    ASSERT_TRUE(game.begin());
    game.vars()["mod.long-ebb.slag_mined"] = 1;
    {
        auto view = game.view();
        game.service<games::hooks::world_events>().arrived(view, game.system(0));
    }
    EXPECT_EQ(game.var("species.3.standing"), 19);
    game.vars()["mod.long-ebb.slag_mined"] = 2;
    games::hooks::talk_call call;
    call.species = 3;
    call.name = "ebb";
    call.arg = "where";
    auto view = game.view();
    call.vars = &view.vars();
    game.service<games::hooks::talk_actions>().run(view, call);
    EXPECT_EQ(game.var("species.3.standing"), 22);
}

TEST(long_ebb_story, a_deal_that_gives_the_sesh_a_lance_part_breaks_a_sworn_oath) {
    SKIP_WITHOUT_LARGE_FILES();
    const int emitter_at = 2, lens_at = 3, coil_at = 0, ice_at = 20;
    {
        play game("starspeed_long_ebb_story_oath");
        ASSERT_TRUE(game.begin());
        auto view = game.view();
        game.vars()["ebb.oath"] = 1;
        game.vars()["species.3.treaty"] = 1;
        game.vars()["species.3.standing"] = 9;
        // Ice, or a drive part, to the Sesh breaks nothing; a gun to the Orrow neither.
        game.run.host->events().publish(games::hooks::trade_completed{4, {ice_at, coil_at}, {}});
        game.run.host->events().publish(games::hooks::trade_completed{3, {emitter_at}, {}});
        story::reconcile(view);
        EXPECT_EQ(game.var("ebb.oath_broken"), 0);
        EXPECT_EQ(game.var("species.3.treaty"), 1);
        // A lens to the Sesh does.
        game.run.host->events().publish(games::hooks::trade_completed{4, {coil_at, lens_at}, {}});
        EXPECT_EQ(game.var("mod.long-ebb.oath_breaches"), 1);
        story::reconcile(view);
        EXPECT_EQ(game.var("ebb.oath_broken"), 1);
        EXPECT_EQ(game.var("species.3.treaty"), 0) << "the treaty ends";
        EXPECT_EQ(game.var("species.3.standing"), 20);
    }
    {
        // An oath never sworn is not broken.
        play game("starspeed_long_ebb_story_no_oath");
        ASSERT_TRUE(game.begin());
        auto view = game.view();
        game.run.host->events().publish(games::hooks::trade_completed{4, {emitter_at}, {}});
        story::reconcile(view);
        EXPECT_EQ(game.var("ebb.oath_broken"), 0);
        EXPECT_EQ(game.var("species.3.standing"), 16);
        EXPECT_EQ(game.var("mod.long-ebb.oath_breaches"), 0);
    }
}

TEST(long_ebb_story,
     a_loan_is_noted_when_it_comes_aboard_and_a_weld_from_the_sesh_is_a_stolen_one) {
    SKIP_WITHOUT_LARGE_FILES();
    play game("starspeed_long_ebb_story_loans");
    ASSERT_TRUE(game.begin());
    const int chart = game.item("tide_chart"), weld = game.item("keel_weld"),
              line = game.item("wake_line");
    ASSERT_EQ(chart, 17);
    game.run.host->events().publish(games::hooks::trade_completed{2, {}, {chart}});
    EXPECT_EQ(game.var("mod.long-ebb.loan_vellid"), 1);
    EXPECT_EQ(game.var("mod.long-ebb.loan_orrow"), 0);
    game.run.host->events().publish(games::hooks::trade_completed{3, {}, {weld}});
    EXPECT_EQ(game.var("mod.long-ebb.loan_orrow"), 1);
    EXPECT_EQ(game.var("mod.long-ebb.stolen_weld"), 0) << "the Orrow's own weld is no stolen one";
    game.run.host->events().publish(games::hooks::trade_completed{4, {}, {line, weld}});
    EXPECT_EQ(game.var("mod.long-ebb.loan_sesh"), 1);
    EXPECT_EQ(game.var("mod.long-ebb.stolen_weld"), 1);
    // A loan lent by a conversation is noted too.
    auto view = game.view();
    games::hooks::talk_call call;
    call.species = 4;
    call.name = "ebb";
    call.arg = "gift:wake_line:1";
    call.vars = &view.vars();
    game.vars()["mod.long-ebb.loan_sesh"] = 0;
    EXPECT_TRUE(game.service<games::hooks::talk_actions>().run(view, call).handled);
    EXPECT_EQ(game.var("mod.long-ebb.loan_sesh"), 1);
}

TEST(long_ebb_story, a_fight_won_against_a_people_whose_loan_is_held_is_a_wrong_to_that_people) {
    SKIP_WITHOUT_LARGE_FILES();
    play game("starspeed_long_ebb_story_fights");
    ASSERT_TRUE(game.begin());
    game.run.host->events().publish(games::hooks::fight_ended{3, 2, true});
    EXPECT_EQ(game.var("mod.long-ebb.fought_orrow"), 0) << "no weld aboard: no wrong";
    {
        auto view = game.view();
        view.cargo().add(game.item("keel_weld"), 1);
    }
    game.run.host->events().publish(games::hooks::fight_ended{3, 2, false});
    EXPECT_EQ(game.var("mod.long-ebb.fought_orrow"), 0) << "a fight lost wrongs nobody";
    game.run.host->events().publish(games::hooks::fight_ended{3, 2, true});
    EXPECT_EQ(game.var("mod.long-ebb.fought_orrow"), 1);
    EXPECT_EQ(game.var("mod.long-ebb.fought_sesh"), 0);
}

TEST(long_ebb_story, a_standing_of_nought_is_kept_by_a_talk_as_the_games_own_range_allows) {
    SKIP_WITHOUT_LARGE_FILES();
    play game("starspeed_long_ebb_story_nought");
    ASSERT_TRUE(game.begin());
    game.vars()["species.2.standing"] = 0;
    game.vars()["species.3.standing"] = 40;
    ASSERT_NE(game.talk_with(2), nullptr);
    EXPECT_EQ(game.var("species.2.standing"), 0)
        << "the program holds it to 1 only in the originals";
    EXPECT_EQ(game.var("species.3.standing"), 24) << "and to the field's top, as before";
    ASSERT_TRUE(game.say_all({"Go on", "Leave"}));
    EXPECT_EQ(game.var("species.2.standing"), 0);
}

// ------------------------------------------------------------------ the end

TEST(long_ebb_story, the_ending_asks_for_the_loans_and_sets_the_flags_for_how_the_run_went) {
    SKIP_WITHOUT_LARGE_FILES();
    play game("starspeed_long_ebb_story_end");
    ASSERT_TRUE(game.begin());
    auto view = game.view();
    auto& rules = game.service<games::hooks::ending_rules>();
    EXPECT_FALSE(rules.ends_at(game.run.game->world(), game.system(0)));
    // With a loan missing, nothing is handed over and the run goes on.
    view.cargo().add(game.item("tide_chart"), 1);
    view.cargo().add(game.item("keel_weld"), 1);
    EXPECT_FALSE(story::end_by_talk(view));
    EXPECT_EQ(game.held("tide_chart"), 1);
    EXPECT_EQ(game.var(story::ended_variable), 0);
    // With all three, they go to the Warden, and the run ends, with nothing wronged.
    view.cargo().add(game.item("wake_line"), 1);
    EXPECT_TRUE(story::end_by_talk(view));
    EXPECT_EQ(game.held("tide_chart") + game.held("keel_weld") + game.held("wake_line"), 0);
    EXPECT_EQ(game.var(story::handed_over_variable), 1);
    EXPECT_EQ(game.var(story::ended_variable), 1);
    EXPECT_EQ(game.var(story::ended_by_variable), static_cast<int>(story::ended_by::handed_over));
    EXPECT_EQ(game.var(story::wronged_variable), 0);
    EXPECT_EQ(rules.outcome(view).variant, 2) << "all three, nothing wronged";
    // A run that has ended keeps its end: the days coming after change nothing.
    game.vars()["mod.long-ebb.day"] = 40;
    EXPECT_EQ(rules.outcome(view).variant, 2);
    EXPECT_EQ(game.var(story::ended_by_variable), static_cast<int>(story::ended_by::handed_over));
}

TEST(long_ebb_story, each_wrong_turns_a_fair_wind_into_a_cast_off) {
    SKIP_WITHOUT_LARGE_FILES();
    int count = 0;
    for (const char* wrong : {"ebb.showed_chart", "ebb.oath_broken", "mod.long-ebb.fought_orrow",
                              "mod.long-ebb.fought_sesh", "mod.long-ebb.stolen_weld"}) {
        play game(("starspeed_long_ebb_story_wrong_" + std::to_string(count++)).c_str());
        ASSERT_TRUE(game.begin());
        auto view = game.view();
        for (const char* loan : {"tide_chart", "keel_weld", "wake_line"})
            view.cargo().add(game.item(loan), 1);
        game.vars()[wrong] = 1;
        ASSERT_TRUE(story::end_by_talk(view)) << wrong;
        EXPECT_EQ(game.var(story::wronged_variable), 1) << wrong;
        EXPECT_EQ(game.service<games::hooks::ending_rules>().outcome(view).variant, 1) << wrong;
    }
}

TEST(long_ebb_story, day_forty_ends_the_run_at_the_next_arrival_in_wintering) {
    SKIP_WITHOUT_LARGE_FILES();
    play game("starspeed_long_ebb_story_deadline");
    ASSERT_TRUE(game.begin());
    auto view = game.view();
    auto& rules = game.service<games::hooks::ending_rules>();
    game.vars()["mod.long-ebb.day"] = 38;
    EXPECT_FALSE(rules.ends_at(game.run.game->world(), game.system(0)));
    game.vars()["mod.long-ebb.day"] = 40;
    EXPECT_TRUE(rules.ends_at(game.run.game->world(), game.system(0)));
    const auto outcome = rules.outcome(view);
    EXPECT_EQ(outcome.variant, 0);
    EXPECT_EQ(game.var(story::ended_variable), 1);
    EXPECT_EQ(game.var(story::ended_by_variable), static_cast<int>(story::ended_by::deadline));
    EXPECT_EQ(game.var(story::handed_over_variable), 0);
}

TEST(long_ebb_story, asking_a_people_to_take_the_ark_in_ends_the_run_with_the_loans_aboard) {
    SKIP_WITHOUT_LARGE_FILES();
    play game("starspeed_long_ebb_story_shelter");
    ASSERT_TRUE(game.begin());
    auto view = game.view();
    view.cargo().add(game.item("tide_chart"), 1);
    game.vars()["ebb.sheltered_by"] = 2;
    games::hooks::talk_call call;
    call.species = 2;
    call.name = "ending";
    call.vars = &view.vars();
    const auto result = game.service<games::hooks::talk_actions>().run(view, call);
    EXPECT_TRUE(result.handled);
    EXPECT_EQ(result.follow_up, "ending");
    EXPECT_EQ(game.var(story::ended_by_variable), static_cast<int>(story::ended_by::sheltered));
    EXPECT_EQ(game.held("tide_chart"), 1) << "nothing is handed over";
    EXPECT_EQ(game.service<games::hooks::ending_rules>().outcome(view).variant, 0);
}

TEST(long_ebb_story, the_endings_page_is_written_from_who_took_the_ark_in_and_how_the_run_ended) {
    SKIP_WITHOUT_LARGE_FILES();
    play game("starspeed_long_ebb_story_pages");
    ASSERT_TRUE(game.begin());
    auto view = game.view();
    auto& rules = game.service<games::hooks::ending_rules>();
    const auto page_of = [](const games::hooks::ending_outcome& outcome) {
        std::string page;
        for (const auto& p : outcome.paragraphs)
            page += p + "\n";
        return page;
    };
    // The Orrow took the ark in: their page, with its own closing words.
    game.vars()["ebb.sheltered_by"] = 3;
    game.vars()["mod.long-ebb.day"] = 31;
    story::finish(view, story::ended_by::sheltered);
    auto outcome = rules.outcome(view);
    EXPECT_EQ(outcome.name, "wintering");
    EXPECT_NE(page_of(outcome).find("The Orrow towed her into a hollow moon"), std::string::npos);
    EXPECT_EQ(page_of(outcome).find("Marrow was lost"), std::string::npos);
    EXPECT_EQ(outcome.closing_title, "Wintering");
    EXPECT_EQ(outcome.prompt, "Press a key.");
    // The pod brought home: the pod's line comes first, and no one sheltered the ark.
    game.vars()["ebb.sheltered_by"] = 0;
    game.vars()[story::ended_by_variable] = static_cast<int>(story::ended_by::lost);
    outcome = rules.outcome(view);
    ASSERT_EQ(outcome.paragraphs.size(), 4u);
    EXPECT_NE(outcome.paragraphs[0].find("The Marrow was lost."), std::string::npos);
    EXPECT_NE(outcome.paragraphs[1].find("Day forty came"), std::string::npos);
    // Every wrong done and every people it was done to are on a cast off's page.
    game.vars()[story::ended_by_variable] = static_cast<int>(story::ended_by::handed_over);
    for (const char* wrong : {"ebb.showed_chart", "ebb.oath_broken", "mod.long-ebb.fought_orrow",
                              "mod.long-ebb.fought_sesh", "mod.long-ebb.stolen_weld"})
        game.vars()[wrong] = 1;
    game.vars()[story::wronged_variable] = 1;
    game.vars()["mod.long-ebb.day"] = 22;
    outcome = rules.outcome(view);
    EXPECT_EQ(outcome.name, "cast_off");
    ASSERT_EQ(outcome.paragraphs.size(), 4u);
    EXPECT_NE(outcome.paragraphs[0].find("On day 22"), std::string::npos);
    for (const char* said : {"read by the Sesh", "broken.", "after the Orrow weld",
                             "after the Sesh line", "stole it from the Orrow"})
        EXPECT_NE(outcome.paragraphs[2].find(said), std::string::npos) << said;
    for (const char* said : {"twelfth Ebb", "cut it into the wall", "joke"})
        EXPECT_NE(outcome.paragraphs[3].find(said), std::string::npos) << said;
}

TEST(long_ebb_story,
     the_endings_list_of_words_is_the_games_endings_in_the_order_the_page_reads_them) {
    const auto list = json_of("content/screen_words.json").at("ending");
    const auto screens = json_of("words/screens.json").at("endings");
    namespace place = games::long_ebb::ending::place;
    ASSERT_EQ(list.size(), place::count);
    EXPECT_EQ(list[place::prompt], screens.at("prompt"));
    EXPECT_EQ(list[place::fair_title], screens.at("fair_wind").at("title"));
    EXPECT_EQ(list[place::fair_page + 1], screens.at("fair_wind").at("page")[1]);
    EXPECT_EQ(list[place::fair_peoples + 3],
              screens.at("fair_wind").at("peoples").at("orrow").at("plain"));
    EXPECT_EQ(list[place::fair_closing], screens.at("fair_wind").at("closing"));
    EXPECT_EQ(list[place::cast_title], screens.at("cast_off").at("title"));
    EXPECT_EQ(list[place::cast_wrongs + 4], screens.at("cast_off").at("wronged").at("stolen_weld"));
    EXPECT_EQ(list[place::cast_remembers + 2], screens.at("cast_off").at("remembers").at("sesh"));
    EXPECT_EQ(list[place::cast_closing], screens.at("cast_off").at("closing"));
    EXPECT_EQ(list[place::winter_pages + 3 * 3 + 1],
              screens.at("wintering").at("pages").at("alone")[1]);
    EXPECT_EQ(list[place::winter_pages + 3 * 1 + 2],
              screens.at("wintering").at("pages").at("orrow")[2]);
    EXPECT_EQ(list[place::winter_pod], screens.at("wintering").at("pod"));
    EXPECT_EQ(list[place::winter_closing], screens.at("wintering").at("closing"));
}

// ------------------------------------------------------------------ the Log

TEST(long_ebb_story, the_log_tells_the_day_what_drowns_the_loans_and_each_peoples_grievance) {
    SKIP_WITHOUT_LARGE_FILES();
    play game("starspeed_long_ebb_story_log");
    ASSERT_TRUE(game.begin());
    auto lines = game.log_lines();
    ASSERT_FALSE(lines.empty()) << "the pause menu has no Log";
    EXPECT_TRUE(says(lines, "Day 0 of 40"));
    EXPECT_TRUE(says(lines, "40 days until the Ebb"));
    EXPECT_TRUE(says(lines, "Nobody has told you which suns drown first."));
    EXPECT_TRUE(says(lines, "Tide chart: not yet"));
    EXPECT_TRUE(says(lines, "The Vellid have not met you."));
    EXPECT_TRUE(says(lines, "The Orrow have not met you."));
    // The Vellid told of the Ebb, a chart is aboard, the Orrow have been spoken to, and the ice at
    // Slag was taken.
    game.vars()["mod.long-ebb.day"] = 18;
    game.vars()["ebb.knows_days"] = 1;
    game.vars()["species.2.met"] = 1;
    game.vars()["species.3.met"] = 1;
    game.vars()["species.4.met"] = 1;
    game.vars()["species.4.treaty"] = 1;
    game.vars()["mod.long-ebb.slag_mined"] = 1;
    {
        auto view = game.view();
        view.cargo().add(game.item("tide_chart"), 1);
    }
    lines = game.log_lines();
    EXPECT_TRUE(says(lines, "Day 18 of 40"));
    EXPECT_TRUE(says(lines, "22 days until the Ebb"));
    EXPECT_TRUE(says(lines, "Lowwater is under the Ebb"));
    EXPECT_TRUE(says(lines, "Margin drowns on day 30"));
    EXPECT_TRUE(says(lines, "Tide chart: aboard"));
    EXPECT_TRUE(says(lines, "Keel weld: not yet"));
    EXPECT_TRUE(says(lines, "The Vellid are at ease with you.")) << "four is under six";
    EXPECT_TRUE(says(lines, "The Orrow are set against you.")) << "sixteen and the ice's three";
    EXPECT_TRUE(says(lines, "The Sesh are bound to you by treaty."));
    game.vars()["mod.long-ebb.day"] = 39;
    EXPECT_TRUE(says(game.log_lines(), "One day until the Ebb"));
    game.vars()["mod.long-ebb.day"] = 40;
    EXPECT_TRUE(says(game.log_lines(), "The Ebb is here"));
}

// ------------------------------------------------------------------ the three short play-throughs

namespace {

/// A talk with the Warden at Harbour that fills the tank, then leaves.
::testing::AssertionResult refuel(play& game) {
    if (!game.talk_with(5))
        return ::testing::AssertionFailure() << "the Warden's talk does not open";
    if (auto said = game.say_all({"Fuel", "Go on", "Leave"}); !said)
        return said;
    return game.fuel() == 360 ? ::testing::AssertionSuccess()
                              : ::testing::AssertionFailure() << "the tank holds " << game.fuel();
}

/// What the Vellid have to say at Margin, which the player listens to all of.
::testing::AssertionResult listen_to_the_vellid(play& game) {
    if (!game.talk_with(2))
        return ::testing::AssertionFailure() << "the Vellid's talk does not open";
    return game.say_all({"Go on", "Tell me of the Ebb.", "Go on", "Tell me of the others.",
                         "The Orrow?", "Go on", "The Sesh?", "Go on", "Enough.", "Leave"});
}

/// A picture of the screen to look at, written only where a person asks for it (a directory in
/// `EBB_ENDING_PREVIEW`): `ending_<which>_<what>.png`.
void save_preview(play& game, const char* which, const char* what) {
    const char* const dir = std::getenv("EBB_ENDING_PREVIEW");
    if (!dir || !which)
        return;
    if (const auto png = formats::encode_png(game.walk->picture()))
        std::ofstream(std::string(dir) + "/ending_" + which + "_" + what + ".png", std::ios::binary)
            .write(reinterpret_cast<const char*>(png->data()),
                   static_cast<std::streamsize>(png->size()));
}

/// Whether a colour of the glow has come to a fade's end (the last step of a fade is not quite
/// the colour: it is within four of each of its parts).
bool glow_near(const std::array<int, 3>& got, const std::array<int, 3>& want) {
    for (std::size_t i = 0; i < 3; ++i)
        if (got[i] > want[i] || got[i] < want[i] - 4)
            return false;
    return true;
}

/// What the ending showed while it ran: the lines of its page, the words set over its scene, the
/// colour its glow ended in, how many of the picture's units were drawn in the glow's colours when
/// it was held, the planet's place then, and how many units its scene filled under the page.
struct ending_seen {
    std::string page, narration;
    std::array<int, 3> glow{};
    int glow_units = 0, planet_y = 0, scene_units = 0;
    bool held = false;
    int last_phase = -1; ///< the ending's phase when the watch stopped (-1: it was gone)
};

/// Runs the ending on top of the session to the end of its colour fades, pressing a key where the
/// ending takes one (over its scene's words and at its page).
ending_seen watch_ending(play& game, const char* which = nullptr) {
    using phase = games::common::ending_screen::phase;
    ending_seen seen;
    bool scene_saved = false;
    for (int tick = 0; tick < 30000 && !seen.held; ++tick) {
        auto* const ending =
            dynamic_cast<games::common::ending_screen*>(game.run.session->screens().top());
        if (!ending)
            break;
        seen.last_phase = static_cast<int>(ending->current());
        if (ending->current() == phase::scene && seen.narration.empty())
            for (const auto& line : ending->narration())
                seen.narration += line + " ";
        if (ending->current() == phase::page_wait && seen.page.empty()) {
            for (const auto& line : ending->lines())
                seen.page += line + " ";
            for (const auto unit : ending->picture())
                seen.scene_units += unit != 0;
            game.walk->run_ticks(2);
            save_preview(game, which, "page");
        }
        if (ending->current() == phase::hold || ending->current() == phase::closing_wait) {
            seen.held = true;
            save_preview(game, which, "sail");
            seen.glow = ending->colour(95);
            seen.planet_y = ending->planet_y();
            for (const auto unit : ending->picture())
                seen.glow_units += unit >= 64 && unit <= 95;
            break;
        }
        const bool takes_a_key =
            ending->current() == phase::page_wait ||
            (ending->current() == phase::scene && !ending->narration().empty() &&
             ending->scene_steps() > 0x33 + 2 && !seen.narration.empty());
        if (takes_a_key && ending->current() == phase::scene && !scene_saved) {
            save_preview(game, which, "scene");
            scene_saved = true;
        }
        if (takes_a_key && tick % 8 == 0)
            press(*game.walk, "key:space");
        else
            game.walk->run_ticks(1);
    }
    return seen;
}

} // namespace

TEST(long_ebb_story, a_fair_wind_the_archive_the_oath_and_drive_parts_pay_for_the_three_loans) {
    SKIP_WITHOUT_LARGE_FILES();
    play game("starspeed_long_ebb_story_fair_wind");
    ASSERT_TRUE(game.begin());
    // Margin, one leg: the Vellid tell of the Ebb and of the others.
    ASSERT_TRUE(game.fly_to(1));
    EXPECT_EQ(game.var("mod.long-ebb.day"), 2);
    ASSERT_TRUE(listen_to_the_vellid(game));
    EXPECT_EQ(game.var("ebb.knows_days"), 1);
    EXPECT_EQ(game.var("ebb.knows_debt"), 1);
    EXPECT_EQ(game.var("ebb.knows_name"), 1);
    EXPECT_TRUE(says(game.log_lines(), "Lowwater drowns on day 16"));
    // Lectern, one leg: two berths for the archive, and the tide chart with a treaty.
    ASSERT_TRUE(game.fly_to(2));
    EXPECT_EQ(game.var("mod.long-ebb.day"), 4);
    ASSERT_TRUE(game.talk_with(2));
    ASSERT_TRUE(
        game.say_all({"We need a tide chart.", "Carry your archive out.", "Go on", "Leave"}));
    EXPECT_EQ(game.held("tide_chart"), 1);
    EXPECT_EQ(game.held("berth_chit"), 4);
    EXPECT_EQ(game.var("mod.long-ebb.loan_vellid"), 1);
    EXPECT_EQ(game.var("species.2.treaty"), 1);
    EXPECT_EQ(game.var("species.2.standing"), 0) << "four, less the four the archive is worth";
    // Harbour, two legs: the tank is filled.
    ASSERT_TRUE(game.fly_to(0));
    EXPECT_EQ(game.var("mod.long-ebb.day"), 8);
    ASSERT_TRUE(refuel(game));
    // Anvil, two legs: the Orrow are told that a debt is wanted, and the oath is sworn.
    ASSERT_TRUE(game.fly_to(3));
    EXPECT_EQ(game.var("mod.long-ebb.day"), 12);
    ASSERT_TRUE(game.talk_with(3));
    ASSERT_TRUE(game.say_all({"I come to incur one.", "We need a keel weld.", "I will swear.",
                              "I swear.", "Go on", "Leave"}));
    EXPECT_EQ(game.held("keel_weld"), 1);
    EXPECT_EQ(game.var("ebb.oath"), 1);
    EXPECT_EQ(game.var("species.3.treaty"), 1);
    EXPECT_EQ(game.var("species.3.standing"), 10);
    // Shepherd, two legs: three drive parts for the wake line, on the offer the Sesh make.
    ASSERT_TRUE(game.fly_to(5));
    EXPECT_EQ(game.var("mod.long-ebb.day"), 16);
    EXPECT_TRUE(game.drowned(6)) << "Lowwater drowned as the sixteenth day came";
    ASSERT_TRUE(game.talk_with(4));
    ASSERT_TRUE(game.say_all({"We need a wake line.", "Pay in drive parts."}));
    ASSERT_EQ(game.walk->screen_name(), "trade") << "the offer's page opens";
    game.run.session->screens().pop();
    ASSERT_TRUE(
        game.deal(4, "sesh_wake", {"spin_coil", "spin_coil", "thrust_bell"}, {"wake_line"}));
    EXPECT_EQ(game.held("wake_line"), 1);
    EXPECT_EQ(game.var("mod.long-ebb.loan_sesh"), 1);
    EXPECT_EQ(game.var("mod.long-ebb.stolen_weld"), 0);
    while (game.talk() != nullptr && game.state() != "tent" && game.say("Another matter.")) {
    }
    ASSERT_TRUE(game.say("Leave"));
    // Harbour, two legs, on one pair of coil and bell: the loans are handed over.
    ASSERT_TRUE(game.fly_to(0));
    EXPECT_EQ(game.var("mod.long-ebb.day"), 20);
    EXPECT_TRUE(says(game.log_lines(), "Tide chart: aboard"));
    EXPECT_TRUE(says(game.log_lines(), "The Vellid are bound to you by treaty."));
    ASSERT_TRUE(game.talk_with(5));
    EXPECT_EQ(game.state(), "hand_over");
    ASSERT_TRUE(game.say("Cast off."));
    EXPECT_EQ(game.var(story::ended_variable), 1);
    EXPECT_EQ(game.var(story::ended_by_variable), static_cast<int>(story::ended_by::handed_over));
    EXPECT_EQ(game.var(story::handed_over_variable), 1);
    EXPECT_EQ(game.var(story::wronged_variable), 0);
    EXPECT_EQ(game.held("tide_chart") + game.held("keel_weld") + game.held("wake_line"), 0);
    EXPECT_EQ(game.var("ebb.oath_broken"), 0);
    auto view = game.view();
    EXPECT_EQ(game.service<games::hooks::ending_rules>().outcome(view).variant, 2) << "a fair wind";
    // The ending shows the fair wind: the three treaties' lines, the day, the gold glow of the
    // sail.
    ASSERT_EQ(game.walk->screen_name(), "ending");
    const auto seen = watch_ending(game);
    ASSERT_TRUE(seen.held);
    EXPECT_NE(seen.page.find("On day 20 the Patient Hand lit"), std::string::npos) << seen.page;
    EXPECT_NE(
        seen.page.find("The Vellid entered her going in their record, under the word friend."),
        std::string::npos)
        << seen.page;
    EXPECT_NE(seen.page.find("The Orrow rang the forge bells for kin"), std::string::npos);
    EXPECT_NE(seen.page.find("The Sesh watched her go, and laid odds"), std::string::npos)
        << "no treaty with the Sesh: the plain line";
    EXPECT_NE(seen.narration.find("The Marrow went with her"), std::string::npos) << seen.narration;
    EXPECT_TRUE(glow_near(seen.glow, {63, 50, 20}))
        << "the fade to gold: " << seen.glow[0] << " " << seen.glow[1] << " " << seen.glow[2];
    EXPECT_GT(seen.glow_units, 1000) << "the sail is drawn in the glow's colours";
    // The planet has risen to its stopping row (the screen moves on when one step is left).
    EXPECT_LE(seen.planet_y, 121);
}

TEST(long_ebb_story, a_cast_off_instruments_guns_and_a_chart_read_to_the_sesh_pay_for_them) {
    SKIP_WITHOUT_LARGE_FILES();
    play game("starspeed_long_ebb_story_cast_off");
    ASSERT_TRUE(game.begin());
    ASSERT_TRUE(game.fly_to(1));
    ASSERT_TRUE(game.fly_to(2));
    EXPECT_EQ(game.var("mod.long-ebb.day"), 4);
    // The Vellid sell the chart for instruments (two compasses and the offer's table).
    ASSERT_TRUE(game.talk_with(2));
    ASSERT_TRUE(game.say_all({"Go on", "We need a tide chart.", "Pay in instruments."}));
    game.run.session->screens().pop();
    ASSERT_TRUE(game.deal(2, "vellid_chart", {"star_compass", "star_compass"}, {"tide_chart"}));
    EXPECT_EQ(game.held("tide_chart"), 1);
    EXPECT_EQ(game.var("mod.long-ebb.loan_vellid"), 1);
    while (game.talk() != nullptr && game.state() != "hub" && game.say("Another matter.")) {
    }
    ASSERT_TRUE(game.say("Leave"));
    ASSERT_TRUE(game.fly_to(0));
    ASSERT_TRUE(refuel(game));
    // Anvil: the Orrow are not told of the debt, and the weld is bought with guns.
    ASSERT_TRUE(game.fly_to(3));
    EXPECT_EQ(game.var("mod.long-ebb.day"), 12);
    ASSERT_TRUE(game.talk_with(3));
    ASSERT_TRUE(game.say_all({"My ark is dying.", "We need a keel weld.", "Pay in guns."}));
    game.run.session->screens().pop();
    ASSERT_TRUE(game.deal(3, "orrow_weld", {"lance_emitter", "lance_emitter", "lance_lens"},
                          {"keel_weld"}));
    EXPECT_EQ(game.held("keel_weld"), 1);
    EXPECT_EQ(game.var("mod.long-ebb.stolen_weld"), 0);
    ASSERT_TRUE(game.say("Leave"));
    // Slag, one leg: one deposit mined, which the Orrow will not forget.
    ASSERT_TRUE(game.fly_to(4));
    EXPECT_EQ(game.var("mod.long-ebb.day"), 14);
    {
        auto& world = game.run.game->world();
        auto& hold = world.get_or_emplace<games::survey::mining_hold>(game.player());
        hold.pods = 1;
    }
    auto* const page =
        dynamic_cast<games::screens::system_screen*>(game.run.session->screens().top());
    ASSERT_NE(page, nullptr);
    for (int i = 0; i < 6 && page->chosen_line() != 2; ++i)
        press(*game.walk, "key:down");
    ASSERT_EQ(page->chosen_line(), 2);
    ASSERT_TRUE(press(*game.walk, "key:return"));
    EXPECT_EQ(game.held("ballast_ice"), 1);
    EXPECT_EQ(game.var("mod.long-ebb.slag_mined"), 1);
    // Shepherd, two legs: the Sesh read the chart, and give the wake line for it.
    ASSERT_TRUE(game.fly_to(5));
    EXPECT_EQ(game.var("mod.long-ebb.day"), 18);
    EXPECT_EQ(game.var("species.3.standing"), 16 + 3 - 1) << "the ice, and the Orrow's talk";
    ASSERT_TRUE(game.talk_with(4));
    ASSERT_TRUE(game.say_all({"We need a wake line.", "Read this chart.", "Go on", "Leave"}));
    EXPECT_EQ(game.held("wake_line"), 1);
    EXPECT_EQ(game.held("tide_chart"), 1) << "the chart is kept";
    EXPECT_EQ(game.var("ebb.showed_chart"), 1);
    ASSERT_TRUE(game.fly_to(0));
    EXPECT_EQ(game.var("mod.long-ebb.day"), 22);
    ASSERT_TRUE(game.talk_with(5));
    ASSERT_TRUE(game.say("Cast off."));
    EXPECT_EQ(game.var(story::ended_by_variable), static_cast<int>(story::ended_by::handed_over));
    EXPECT_EQ(game.var(story::wronged_variable), 1) << "the Vellid chart was read by the Sesh";
    auto view = game.view();
    EXPECT_EQ(game.service<games::hooks::ending_rules>().outcome(view).variant, 1) << "a cast off";
    // The ending shows the cast off: what was wrong, and who remembers; the grey-blue glow.
    ASSERT_EQ(game.walk->screen_name(), "ending");
    const auto seen = watch_ending(game);
    ASSERT_TRUE(seen.held);
    EXPECT_NE(seen.page.find("She did not have the Shoal's blessing."), std::string::npos)
        << seen.page;
    EXPECT_NE(seen.page.find("The Vellid chart had been read by the Sesh"), std::string::npos);
    EXPECT_NE(seen.page.find("They will read it out at the twelfth Ebb."), std::string::npos);
    EXPECT_EQ(seen.page.find("The Oath of Cold Barrels"), std::string::npos) << "no oath was sworn";
    EXPECT_EQ(seen.page.find("The Sesh will tell it"), std::string::npos)
        << "the Sesh were not wronged";
    EXPECT_NE(seen.narration.find("Nobody came out to see her go."), std::string::npos);
    EXPECT_TRUE(glow_near(seen.glow, {30, 36, 50}))
        << "the fade to grey-blue: " << seen.glow[0] << " " << seen.glow[1] << " " << seen.glow[2];
    EXPECT_GT(seen.glow_units, 1000);
}

TEST(long_ebb_story, a_wintering_the_days_run_out_and_the_ebb_takes_the_systems_on_the_way) {
    SKIP_WITHOUT_LARGE_FILES();
    play game("starspeed_long_ebb_story_wintering");
    ASSERT_TRUE(game.begin());
    // Legs that fly the days away: each system on the way is reached on the day it should be.
    const std::vector<std::pair<int, int>> route{{1, 2},  {6, 6},  {0, 10}, {3, 14}, {4, 16},
                                                 {3, 18}, {0, 22}, {5, 26}, {0, 30}};
    for (const auto& [index, day] : route) {
        ASSERT_TRUE(game.fly_to(index)) << "day " << day;
        EXPECT_EQ(game.var("mod.long-ebb.day"), day);
        if (index == 0)
            ASSERT_TRUE(refuel(game)) << "day " << day;
        if (day == 6)
            EXPECT_FALSE(game.drowned(6)) << "Lowwater has ten days left";
        if (day == 16) {
            EXPECT_TRUE(game.drowned(6)) << "Lowwater drowns on day 16";
            EXPECT_EQ(game.info(6).name, "Under the Ebb");
            EXPECT_FALSE(game.drowned(1));
        }
        if (day == 30) {
            EXPECT_TRUE(game.drowned(1)) << "Margin drowns on day 30";
            EXPECT_EQ(game.var(story::ended_variable), 0) << "ten days left";
        }
    }
    ASSERT_TRUE(game.fly_to(2));
    EXPECT_EQ(game.var("mod.long-ebb.day"), 34);
    ASSERT_TRUE(game.fly_to(0));
    EXPECT_EQ(game.var("mod.long-ebb.day"), 38);
    EXPECT_EQ(game.var(story::ended_variable), 0);
    ASSERT_TRUE(refuel(game));
    // The last leg reaches day forty: the run ends there, in wintering, and shows the ending.
    EXPECT_TRUE(game.fly_to(1));
    EXPECT_EQ(game.var("mod.long-ebb.day"), 40);
    EXPECT_EQ(game.var(story::ended_variable), 1);
    EXPECT_EQ(game.var(story::ended_by_variable), static_cast<int>(story::ended_by::deadline));
    EXPECT_EQ(game.var(story::handed_over_variable), 0);
    EXPECT_TRUE(says(game.log_lines(), "The Ebb is here"));
    // The ending shows the wintering with no one to take the ark in: the alone lines, the dark
    // glow.
    ASSERT_EQ(game.walk->screen_name(), "ending");
    const auto seen = watch_ending(game);
    ASSERT_TRUE(seen.held);
    EXPECT_NE(seen.page.find("Day forty came, and the Ebb with it."), std::string::npos)
        << seen.page;
    EXPECT_NE(seen.page.find("No one had taken the ark in."), std::string::npos);
    EXPECT_EQ(seen.page.find("The Marrow was lost"), std::string::npos) << "the tug was not lost";
    EXPECT_NE(seen.narration.find("The sail stayed furled."), std::string::npos);
    EXPECT_TRUE(glow_near(seen.glow, {6, 8, 14}))
        << "the fade to near black: " << seen.glow[0] << " " << seen.glow[1] << " " << seen.glow[2];
    EXPECT_GT(seen.glow_units, 1000);
}

TEST(long_ebb_story, each_ending_shows_its_page_its_scene_and_the_fade_of_its_outcome) {
    SKIP_WITHOUT_LARGE_FILES();
    struct outcome {
        const char* which;
        int variant;
        std::array<int, 3> glow;
        const char* said;
        const char* narration;
    };
    const std::array<outcome, 3> outcomes{{
        {"fair",
         2,
         {63, 50, 20},
         "The Vellid entered her going in their record, under the word friend.",
         "The Marrow went with her"},
        {"cast", 1, {30, 36, 50}, "The Vellid chart had been read by the Sesh", "Nobody came out"},
        {"winter", 0, {6, 8, 14}, "No one had taken the ark in.", "The sail stayed furled."},
    }};
    std::array<ending_seen, 3> all;
    for (const auto& o : outcomes) {
        play game((std::string("starspeed_long_ebb_story_ending_") + o.which).c_str());
        ASSERT_TRUE(game.begin());
        auto view = game.view();
        game.vars()["mod.long-ebb.day"] = o.variant == 0 ? 40 : 24;
        if (o.variant > 0) {
            game.vars()["species.2.treaty"] = 1;
            game.vars()[story::handed_over_variable] = 1;
            if (o.variant == 1)
                game.vars()["ebb.showed_chart"] = 1;
            story::finish(view, story::ended_by::handed_over);
        } else {
            story::finish(view, story::ended_by::deadline);
        }
        EXPECT_EQ(game.service<games::hooks::ending_rules>().outcome(view).variant, o.variant);
        auto ending = game.run.game->make_named("ending", {});
        ASSERT_NE(ending, nullptr) << o.which;
        game.run.session->screens().push(std::move(ending));
        game.walk->run_ticks(2);
        ASSERT_EQ(game.walk->screen_name(), "ending");
        const auto seen = watch_ending(game, o.which);
        ASSERT_TRUE(seen.held) << o.which << " stopped in phase " << seen.last_phase;
        EXPECT_NE(seen.page.find(o.said), std::string::npos) << o.which << ": " << seen.page;
        EXPECT_NE(seen.narration.find(o.narration), std::string::npos) << o.which;
        EXPECT_TRUE(glow_near(seen.glow, o.glow))
            << o.which << ": " << seen.glow[0] << " " << seen.glow[1] << " " << seen.glow[2];
        EXPECT_GT(seen.glow_units, 1000) << o.which << ": the sail is drawn in the glow's colours";
        if (o.variant > 0)
            EXPECT_NE(seen.page.find("On day 24"), std::string::npos) << seen.page;
        if (o.variant == 2)
            EXPECT_NE(seen.page.find("The Orrow marked the debt paid"), std::string::npos)
                << "no treaty with the Orrow: the plain line";
        all[static_cast<std::size_t>(o.variant)] = seen;
    }
    // Each outcome has its own scene and its own ark to rise: the wintering's ark is small and far
    // in an all but empty sky, the cast off's is going away, and the fair wind's is near, its sail
    // spread.
    EXPECT_LT(all[0].glow_units * 2, all[1].glow_units) << "the wintering's ark is the smallest";
    EXPECT_LT(all[1].glow_units, all[2].glow_units) << "the fair wind's is the largest";
    EXPECT_LT(all[0].scene_units, all[1].scene_units) << "the wintering's scene is the emptiest";
    EXPECT_NE(all[1].scene_units, all[2].scene_units);
}
