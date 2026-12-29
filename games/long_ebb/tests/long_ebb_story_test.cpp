// The story of The Long Ebb: the days and the systems that drown with them, what the people make of
// the ice and the oath, the loans, the Log page and the end of a run. (Whole runs, from the title
// to each ending, are played in long_ebb_timing_test.cpp.)
#include "formats/modern/png.h"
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
#include "games/long_ebb/tests/long_ebb_play.h"
#include "games/long_ebb/tests/long_ebb_run.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdlib>
#include <fstream>
#include <gtest/gtest.h>
#include <map>
#include <memory>
#include <nlohmann/json.hpp>
#include <optional>
#include <sstream>
#include <string>
#include <utility>

namespace {

using namespace starspeed;
using namespace long_ebb_tests;
using nlohmann::json;
namespace story = games::long_ebb::story;

} // namespace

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
    // Harbour to Margin is 51 units, one leg and two days; from ten units off the home base it
    // would be 64 units and two legs.
    ASSERT_TRUE(game.fly_to(1));
    EXPECT_EQ(game.var("score.total"), 51);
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

TEST(long_ebb_story, the_bounty_does_not_lend_the_keel_weld_again_to_a_tug_that_was_lent_it) {
    SKIP_WITHOUT_LARGE_FILES();
    play game("starspeed_long_ebb_story_bounty_once");
    ASSERT_TRUE(game.begin());
    ASSERT_TRUE(game.fly_to(3));
    ASSERT_TRUE(game.talk_with(3));
    ASSERT_TRUE(game.say_all(
        {"My ark is dying.", "We need a keel weld.", "I will swear.", "I swear.", "Go on"}));
    EXPECT_EQ(game.held("keel_weld"), 1);
    EXPECT_EQ(game.var("mod.long-ebb.loan_orrow"), 1);
    // The skiffs are broken, and the tug (the weld held, or spent since) comes for the bounty.
    game.vars()["ebb.skiffs_beaten"] = 1;
    ASSERT_TRUE(game.say_all({"We need a keel weld.", "The bounty is done."}));
    EXPECT_EQ(game.state(), "bounty_held") << "the weld is not poured again";
    EXPECT_EQ(game.held("keel_weld"), 1);
    EXPECT_EQ(game.var("ebb.bounty_paid"), 1);
    ASSERT_TRUE(game.say("Go on"));
    ASSERT_TRUE(game.say("We need a keel weld."));
    EXPECT_EQ(game.option_for("The bounty is done."), -1) << "paid once";
}

TEST(long_ebb_story, the_gauntlets_wage_is_not_a_second_wake_line_to_a_tug_that_holds_one) {
    SKIP_WITHOUT_LARGE_FILES();
    play game("starspeed_long_ebb_story_wage_once");
    ASSERT_TRUE(game.begin());
    {
        auto view = game.view();
        view.cargo().add(game.item("wake_line"), 1);
    }
    game.vars()["ebb.gauntlet"] = 1;
    auto view = game.view();
    game.service<games::hooks::species_rules>().after_fight(view, view.vars(), 4, 2);
    EXPECT_EQ(game.var("ebb.skiffs_beaten"), 1) << "the skiffs are beaten all the same";
    EXPECT_EQ(game.held("wake_line"), 1) << "the line is lent once";
}

TEST(long_ebb_story, a_fight_won_against_a_people_whose_loan_is_held_is_a_wrong_to_that_people) {
    SKIP_WITHOUT_LARGE_FILES();
    play game("starspeed_long_ebb_story_fights");
    ASSERT_TRUE(game.begin());
    game.run.host->events().publish(games::hooks::fight_ended{3, 2, true, "won"});
    EXPECT_EQ(game.var("mod.long-ebb.fought_orrow"), 0) << "no weld aboard: no wrong";
    {
        auto view = game.view();
        view.cargo().add(game.item("keel_weld"), 1);
    }
    game.run.host->events().publish(games::hooks::fight_ended{3, 2, false, "lost"});
    EXPECT_EQ(game.var("mod.long-ebb.fought_orrow"), 0) << "a fight lost wrongs nobody";
    game.run.host->events().publish(games::hooks::fight_ended{3, 2, true, "won"});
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

namespace {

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

/// What the ending showed while it ran: the lines of its page, the words set over its scene, the
/// colour its glow ended in, and how many of the picture's units were drawn in the glow's colours
/// when it was held.
struct ending_seen {
    std::string page, narration;
    std::array<int, 3> glow{};
    int glow_units = 0;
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
            game.walk->run_ticks(2);
            save_preview(game, which, "page");
        }
        if (ending->current() == phase::hold || ending->current() == phase::closing_wait) {
            seen.held = true;
            save_preview(game, which, "sail");
            seen.glow = ending->colour(95);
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

TEST(long_ebb_story, each_ending_shows_its_page_its_scene_and_the_fade_of_its_outcome) {
    SKIP_WITHOUT_LARGE_FILES();
    struct outcome {
        const char* which;
        int variant;
    };
    const std::array<outcome, 3> outcomes{{{"fair", 2}, {"cast", 1}, {"winter", 0}}};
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
        // (The ark leaving the Shoal, which the end of the run asked for, goes over it first.)
        ASSERT_GE(watch_scenes(*game.walk), 0);
        ASSERT_EQ(game.walk->screen_name(), "ending");
        const auto seen = watch_ending(game, o.which);
        ASSERT_TRUE(seen.held) << o.which << " stopped in phase " << seen.last_phase;
        EXPECT_FALSE(seen.page.empty()) << o.which;
        EXPECT_FALSE(seen.narration.empty()) << o.which;
    }
}
