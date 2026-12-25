// Going aboard the ark on foot (scripts/boarding.lua): a new game begins docked, as its first scene
// ends; the board key opens the walk over the cockpit, and says so; the walk goes through the tug's
// two rooms and the ark's airlock to her bridge, and back by the bridge's hatch to the cockpit,
// still docked; a key goes straight to the end of either way; a game saved on the way is loaded in
// the room it was saved in.
#include "games/common/campaign/campaign.h"
#include "games/common/screens/screens.h"
#include "games/long_ebb/tests/long_ebb_play.h"
#include "games/wide/combat/wide_world.h"
#include "games/wide/room/room_screen.h"
#include "games/wide/screens/wide_combat_screen.h"

#include <algorithm>
#include <gtest/gtest.h>
#include <memory>
#include <string>
#include <vector>

namespace {

using namespace starspeed;
using namespace long_ebb_tests;

/// Presses a key with the Alt held, as the save and load keys are.
void with_alt(play& game, const char* key_name) {
    game.walk->feed(key("key:left_alt", true));
    game.walk->run_ticks(1);
    press(*game.walk, key_name);
    game.walk->feed(key("key:left_alt", false));
    game.walk->run_ticks(6);
}

/// Gives the file dialog a name (of small letters) and Return.
::testing::AssertionResult name_it(play& game, const std::string& name) {
    if (game.walk->screen_name() != "file_dialog")
        return ::testing::AssertionFailure() << "no dialog; on top: " << game.walk->screen_name();
    for (const char c : name)
        press(*game.walk, ("key:" + std::string(1, c)).c_str());
    press(*game.walk, "key:return");
    return ::testing::AssertionSuccess();
}

/// A new game played by keys from the title to its first cockpit.
struct aboard {
    play game;
    explicit aboard(const char* saves) : game(saves) {}

    ::testing::AssertionResult begin() {
        if (auto ok = game.run.start(); !ok)
            return ok;
        game.run.preferences->change([](settings::settings& s) { s.video.cinematic_auto = false; });
        game.walk = std::make_unique<games::headless_run>(*game.run.session);
        if (!through_the_title(*game.walk) || !new_game(*game.walk) ||
            !leave_the_talk(*game.walk, *game.run.session))
            return ::testing::AssertionFailure() << "no new game: " << shown();
        game.walk->run_ticks(10);
        if (!cockpit())
            return ::testing::AssertionFailure() << "no cockpit: " << shown();
        return ::testing::AssertionSuccess();
    }
    std::string shown() { return game.walk->screen_name(); }
    games::screens::wide_combat_screen* cockpit() {
        return dynamic_cast<games::screens::wide_combat_screen*>(game.run.session->screens().top());
    }
    games::room::screen* room() {
        return dynamic_cast<games::room::screen*>(game.run.session->screens().top());
    }
    bool docked() { return cockpit() && cockpit()->docked_at().has_value(); }
    /// Ticks until the screen `name` is up: the screens seen on the way, one after another.
    std::vector<std::string> until(const std::string& name, int most) {
        std::vector<std::string> seen;
        for (int t = 0; t < most && shown() != name; ++t) {
            if (seen.empty() || seen.back() != shown())
                seen.push_back(shown());
            if (!game.walk->run_ticks(1))
                break;
        }
        return seen;
    }
};

} // namespace

TEST(long_ebb_boarding, a_new_game_begins_docked_and_the_console_names_the_key) {
    SKIP_WITHOUT_LARGE_FILES();
    aboard a("starspeed_long_ebb_boarding_begins");
    ASSERT_TRUE(a.begin());
    ASSERT_TRUE(a.docked());
    EXPECT_EQ(a.cockpit()->docked_at()->port, "dock");
    // (What the Warden sent is said first.)
    for (int t = 0; t < 70 * 20 && !a.cockpit()->banner().starts_with("Docked"); ++t)
        a.game.walk->run_ticks(1);
    EXPECT_EQ(a.cockpit()->banner(), "Docked with the ark. U undocks. B goes aboard.");
    // Let go, the ship is not boarded from.
    press(*a.game.walk, "key:u");
    a.game.walk->run_ticks(10);
    ASSERT_FALSE(a.docked());
    press(*a.game.walk, "key:b");
    EXPECT_EQ(a.shown(), "cockpit");
}

TEST(long_ebb_boarding, the_walk_goes_to_the_bridge_and_back_to_the_docked_cockpit) {
    SKIP_WITHOUT_LARGE_FILES();
    aboard a("starspeed_long_ebb_boarding_walk");
    ASSERT_TRUE(a.begin());
    press(*a.game.walk, "key:b");
    ASSERT_EQ(a.shown(), "room.tug_bridge");
    // The pilot goes under the deck by the hoist, and comes down it in the next room.
    EXPECT_EQ(a.until("room.bridge", 70 * 60),
              (std::vector<std::string>{"room.tug_bridge", "room.tug_lock", "room.ark_lock"}));
    ASSERT_EQ(a.shown(), "room.bridge");
    ASSERT_TRUE(a.room());
    EXPECT_EQ(a.room()->room().entry(), "walked");
    // Back by the hatch: it is walked to, and the way back begins.
    for (int t = 0; t < 4000 && !a.room()->waits_for_player(); ++t)
        a.game.walk->run_ticks(1);
    const auto hatch = a.room()->room().find("hatch");
    ASSERT_GE(hatch, 0);
    const auto b = a.room()->room().bounds(hatch);
    ASSERT_TRUE(b);
    a.room()->queue_click(b->x + b->w / 2, b->y + b->h / 2);
    a.until("room.ark_lock", 70 * 30);
    ASSERT_EQ(a.shown(), "room.ark_lock");
    EXPECT_EQ(a.until("cockpit", 70 * 60),
              (std::vector<std::string>{"room.ark_lock", "room.tug_lock", "room.tug_bridge"}));
    EXPECT_TRUE(a.docked());
}

TEST(long_ebb_boarding, a_key_goes_straight_to_the_end_of_either_way) {
    SKIP_WITHOUT_LARGE_FILES();
    for (const char* key : {"key:escape", "key:return", "key:space", "mouse:left", "pad:south"}) {
        SCOPED_TRACE(key);
        aboard a("starspeed_long_ebb_boarding_skip");
        ASSERT_TRUE(a.begin());
        press(*a.game.walk, key == std::string("pad:south") ? "pad:left_stick" : "key:b");
        ASSERT_EQ(a.shown(), "room.tug_bridge");
        a.game.walk->run_ticks(100);
        press(*a.game.walk, key);
        ASSERT_EQ(a.shown(), "room.bridge");
        ASSERT_TRUE(a.room());
        EXPECT_EQ(a.room()->room().entry(), "walked");
        // On the way back the key leaves for the cockpit.
        std::string why;
        auto back = a.game.run.game->make_room("ark_lock", "{}", why, {"back", 0, nullptr});
        ASSERT_TRUE(back) << why;
        a.game.run.session->screens().pop();
        a.game.run.session->screens().push(std::move(back));
        a.game.walk->run_ticks(30);
        press(*a.game.walk, key);
        EXPECT_EQ(a.shown(), "cockpit");
        EXPECT_TRUE(a.docked());
    }
}

TEST(long_ebb_boarding, a_game_saved_on_the_walk_goes_on_with_it) {
    SKIP_WITHOUT_LARGE_FILES();
    aboard a("starspeed_long_ebb_boarding_saved");
    ASSERT_TRUE(a.begin());
    press(*a.game.walk, "key:b");
    a.until("room.tug_lock", 70 * 30);
    ASSERT_EQ(a.shown(), "room.tug_lock");
    a.game.walk->run_ticks(300);
    with_alt(a.game, "key:g");
    ASSERT_TRUE(name_it(a.game, "walking"));
    a.game.walk->run_ticks(20);
    ASSERT_EQ(a.shown(), "room.tug_lock");
    press(*a.game.walk, "key:escape");
    ASSERT_EQ(a.shown(), "room.bridge");
    with_alt(a.game, "key:l");
    ASSERT_TRUE(name_it(a.game, "walking"));
    a.game.walk->run_ticks(20);
    ASSERT_EQ(a.shown(), "room.tug_lock");
    ASSERT_TRUE(a.room());
    EXPECT_TRUE(a.room()->failure().empty()) << a.room()->failure();
    EXPECT_EQ(a.until("room.ark_lock", 70 * 30), std::vector<std::string>{"room.tug_lock"});
    a.until("room.bridge", 70 * 40);
    ASSERT_EQ(a.shown(), "room.bridge");
    a.game.walk->run_ticks(60);
    press(*a.game.walk, "key:escape");
    a.game.walk->run_ticks(10);
    EXPECT_EQ(a.shown(), "cockpit");
    // (Only a docked ship is boarded from.)
    press(*a.game.walk, "key:b");
    EXPECT_EQ(a.shown(), "room.tug_bridge");
}

TEST(long_ebb_boarding, the_same_keys_draw_the_same_walk) {
    SKIP_WITHOUT_LARGE_FILES();
    std::vector<std::vector<std::uint8_t>> seen;
    for (int run = 0; run < 2; ++run) {
        aboard a("starspeed_long_ebb_boarding_same");
        ASSERT_TRUE(a.begin());
        press(*a.game.walk, "key:b");
        a.until("room.ark_lock", 70 * 60);
        a.game.walk->run_ticks(500);
        ASSERT_EQ(a.shown(), "room.ark_lock");
        seen.push_back(a.game.walk->picture().pixels);
    }
    EXPECT_EQ(seen[0], seen[1]);
}

namespace {

/// Moves the page's cursor down to its added line, if it has one.
bool to_added_line(aboard& a) {
    auto* const page = dynamic_cast<games::screens::system_screen*>(a.game.run.session->screens().top());
    for (int i = 0; page && i < 8; ++i) {
        if (page->chosen_action() >= 6)
            return true;
        press(*a.game.walk, "key:down");
        a.game.walk->run_ticks(2);
    }
    return false;
}

} // namespace

TEST(long_ebb_boarding, the_page_of_harbour_goes_aboard_and_the_hatch_comes_back_to_it) {
    SKIP_WITHOUT_LARGE_FILES();
    aboard a("starspeed_long_ebb_boarding_page");
    ASSERT_TRUE(a.begin());
    // (No docking is needed.)
    press(*a.game.walk, "key:u");
    a.game.walk->run_ticks(10);
    ASSERT_FALSE(a.docked());
    ASSERT_TRUE(a.game.probe());
    a.game.walk->run_ticks(10);
    ASSERT_TRUE(to_added_line(a));
    press(*a.game.walk, "key:return");
    a.game.walk->run_ticks(10);
    ASSERT_EQ(a.shown(), "room.bridge");
    ASSERT_TRUE(a.room());
    EXPECT_EQ(a.room()->room().entry(), "hatch");
    EXPECT_TRUE(a.room()->failure().empty()) << a.room()->failure();
    for (int t = 0; t < 4000 && !a.room()->waits_for_player(); ++t) {
        a.game.walk->run_ticks(1);
        if (a.shown() == "room.bridge" && t % 200 == 199)
            press(*a.game.walk, "key:space"); // (the Warden's first words)
    }
    const auto hatch = a.room()->room().find("hatch");
    ASSERT_GE(hatch, 0);
    const auto b = a.room()->room().bounds(hatch);
    ASSERT_TRUE(b);
    a.room()->queue_click(b->x + b->w / 2, b->y + b->h / 2);
    a.until("system_view", 70 * 30);
    EXPECT_EQ(a.shown(), "system_view");
}

TEST(long_ebb_boarding, a_game_saved_aboard_from_the_page_is_loaded_over_it) {
    SKIP_WITHOUT_LARGE_FILES();
    aboard a("starspeed_long_ebb_boarding_page_saved");
    ASSERT_TRUE(a.begin());
    ASSERT_TRUE(a.game.probe());
    a.game.walk->run_ticks(10);
    ASSERT_TRUE(to_added_line(a));
    press(*a.game.walk, "key:return");
    a.game.walk->run_ticks(10);
    ASSERT_EQ(a.shown(), "room.bridge");
    ASSERT_TRUE(a.room());
    // (The first visit's walk and briefing are let go by with the leave key later; the game is
    // saved once the room is at rest.)
    for (int t = 0; t < 4000 && !a.room()->waits_for_player(); ++t)
        a.game.walk->run_ticks(1);
    with_alt(a.game, "key:g");
    ASSERT_TRUE(name_it(a.game, "onpage"));
    a.game.walk->run_ticks(20);
    ASSERT_EQ(a.shown(), "room.bridge");
    press(*a.game.walk, "key:escape");
    a.game.walk->run_ticks(10);
    ASSERT_EQ(a.shown(), "system_view");
    with_alt(a.game, "key:l");
    ASSERT_TRUE(name_it(a.game, "onpage"));
    a.game.walk->run_ticks(20);
    ASSERT_EQ(a.shown(), "room.bridge");
    press(*a.game.walk, "key:escape");
    a.game.walk->run_ticks(10);
    EXPECT_EQ(a.shown(), "system_view");
}

TEST(long_ebb_boarding, only_harbour_with_the_tug_at_it_offers_going_aboard) {
    SKIP_WITHOUT_LARGE_FILES();
    aboard a("starspeed_long_ebb_boarding_elsewhere");
    ASSERT_TRUE(a.begin());
    const auto offers = [&](int system) {
        games::hooks::screen_args args;
        args.system = a.game.system(system);
        a.game.run.session->screens().push(a.game.run.game->make_named("system_view", args));
        a.game.walk->run_ticks(2);
        const bool found = to_added_line(a);
        a.game.run.session->screens().pop();
        return found;
    };
    EXPECT_TRUE(offers(0));
    EXPECT_FALSE(offers(1)); // (another system's page, read from Harbour)
    for (const auto p : a.game.run.game->world().view<games::player_tag, games::location>())
        a.game.run.game->world().get<games::location>(p).system = a.game.system(1);
    EXPECT_FALSE(offers(1)); // (at another system)
    EXPECT_FALSE(offers(0)); // (Harbour's page, read from away)
}
