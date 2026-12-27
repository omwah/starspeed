// Going aboard the ark on foot (scripts/boarding.lua): a new game begins docked, as its first scene
// ends; the board key opens the walk over the cockpit, and says so; the walk goes through the tug's
// two rooms and the ark's airlock to her bridge, and back by the bridge's hatch to the cockpit,
// still docked; a key goes straight to the end of either way; a game saved on the way is loaded in
// the room it was saved in. And getting up from the helm, docked or not, by the key, the pointer
// and a pad: about the tug's bridge, down by its hoist to the airlock room and up again, and back
// to the controls; the suit locker below, where the pilot's looks are changed and the name is not;
// and where the pilot may not get up.
#include "formats/modern/png.h"
#include "games/common/campaign/campaign.h"
#include "games/common/screens/cockpit_menu.h"
#include "games/common/screens/pilot_screen.h"
#include "games/common/screens/screens.h"
#include "games/long_ebb/tests/long_ebb_play.h"
#include "games/wide/combat/wide_world.h"
#include "games/wide/room/room_screen.h"
#include "games/wide/room/room_set.h"
#include "games/wide/screens/wide_combat_screen.h"

#include <algorithm>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <gtest/gtest.h>
#include <iterator>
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

TEST(long_ebb_boarding, a_new_game_is_on_the_bridge_saves_there_and_walks_back_to_the_tug) {
    SKIP_WITHOUT_LARGE_FILES();
    // (Twice over: the same keys draw the same pictures at the same ticks, saved and loaded on the
    // way.)
    std::vector<std::vector<std::uint64_t>> drawn;
    for (const auto* const folder :
         {"starspeed_long_ebb_boarding_new_a", "starspeed_long_ebb_boarding_new_b"}) {
        aboard a(folder);
        ASSERT_TRUE(a.game.run.start());
        a.game.walk = std::make_unique<games::headless_run>(*a.game.run.session);
        ASSERT_TRUE(through_the_title(*a.game.walk));
        ASSERT_TRUE(new_game(*a.game.walk));
        ASSERT_EQ(a.shown(), "room.bridge");
        EXPECT_EQ(a.room()->room().entry(), "walked");
        auto& pictures = drawn.emplace_back();
        const auto look = [&](int ticks) {
            for (int t = 0; t < ticks; ++t) {
                a.game.walk->run_ticks(1);
                if (t % 35 == 0)
                    pictures.push_back(a.game.walk->picture_hash());
            }
        };
        look(140);
        ASSERT_TRUE(to_the_brief(*a.game.walk, *a.game.run.session));
        ASSERT_EQ(a.shown(), "room.bridge") << "the Warden is heard in the room";
        look(140);
        for (int step = 0; step < 20 && talk_in_progress(*a.game.run.session); ++step) {
            auto* const talk = talk_in_progress(*a.game.run.session);
            const auto& state = *talk->runner().current();
            talk->pick(state.continue_to.empty()
                           ? talk->runner().lines().size() + state.choices.size() - 1
                           : 0);
            a.game.walk->run_ticks(6);
        }
        ASSERT_FALSE(talk_in_progress(*a.game.run.session));
        ASSERT_EQ(a.shown(), "room.bridge") << "the talk over, the pilot is still aboard";
        for (int t = 0; t < 700 && !a.room()->waits_for_player(); ++t)
            a.game.walk->run_ticks(1);
        // Saved on the bridge and loaded, it is the bridge again, the docked cockpit under it.
        with_alt(a.game, "key:g");
        ASSERT_TRUE(name_it(a.game, "onbridge"));
        a.game.walk->run_ticks(10);
        ASSERT_EQ(a.shown(), "room.bridge");
        with_alt(a.game, "key:l");
        ASSERT_TRUE(name_it(a.game, "onbridge"));
        a.game.walk->run_ticks(20);
        ASSERT_EQ(a.shown(), "room.bridge") << "the saved game resumes on the bridge";
        EXPECT_FALSE(talk_in_progress(*a.game.run.session)) << "the briefing is not had twice";
        look(70);
        // The hatch is walked to, and the way goes back on foot to the tug, still docked.
        const auto hatch = a.room()->room().find("hatch");
        ASSERT_GE(hatch, 0);
        ASSERT_TRUE(a.room()->act_on(hatch));
        EXPECT_EQ(a.until("room.ark_lock", 70 * 30), std::vector<std::string>{"room.bridge"});
        ASSERT_EQ(a.shown(), "room.ark_lock");
        EXPECT_EQ(a.until("cockpit", 70 * 60),
                  (std::vector<std::string>{"room.ark_lock", "room.tug_lock", "room.tug_bridge"}));
        a.game.walk->run_ticks(10);
        // (Only a docked ship is boarded from: the loaded cockpit is wrapped, so it is asked by
        // the key.)
        press(*a.game.walk, "key:b");
        EXPECT_EQ(a.shown(), "room.tug_bridge");
    }
    EXPECT_EQ(drawn[0], drawn[1]);
}

namespace {

/// A new game as far as the ark's bridge, its scene skipped by Escape as a player does.
::testing::AssertionResult to_the_bridge(aboard& a, bool talks_as_menus) {
    if (auto ok = a.game.run.start(); !ok)
        return ok;
    a.game.run.preferences->change([talks_as_menus](settings::settings& s) {
        s.video.cinematic_auto = false;
        s.video.talks_as_menus = talks_as_menus;
    });
    a.game.walk = std::make_unique<games::headless_run>(*a.game.run.session);
    if (!through_the_title(*a.game.walk) || !new_game(*a.game.walk) || a.shown() != "room.bridge")
        return ::testing::AssertionFailure() << "no bridge: " << a.shown();
    return ::testing::AssertionSuccess();
}

/// Whether the Warden has been met, as the game's variables have it.
bool briefed(aboard& a) {
    auto& world = a.game.run.game->world();
    for (const auto e : world.view<games::player_tag, games::variables>())
        return world.get<games::variables>(e).values["species.5.met"] != 0;
    return false;
}

/// The last answer of each state the Warden's talk comes to (Leave), until it is over.
void end_the_brief(aboard& a) {
    for (int step = 0; step < 20; ++step) {
        auto* const talk = talk_in_progress(*a.game.run.session);
        if (!talk)
            break;
        const auto& state = *talk->runner().current();
        talk->pick(state.continue_to.empty()
                       ? talk->runner().lines().size() + state.choices.size() - 1
                       : 0);
        a.game.walk->run_ticks(6);
    }
    a.game.walk->run_ticks(10);
}

/// The words of the Pause menu's line `label`, chosen by the keys.
::testing::AssertionResult take_line(aboard& a, const std::string& label) {
    const auto* const menu = dynamic_cast<games::screens::cockpit_menu_screen*>(
        a.game.run.session->screens().top());
    if (!menu)
        return ::testing::AssertionFailure() << "no menu; on top: " << a.shown();
    for (std::size_t i = 0; i < menu->items().size(); ++i)
        if (menu->items()[i].label == label) {
            while (menu->selected() != i)
                press(*a.game.walk, menu->selected() < i ? "key:down" : "key:up");
            press(*a.game.walk, "key:return");
            return ::testing::AssertionSuccess();
        }
    return ::testing::AssertionFailure() << "no line " << label;
}

} // namespace

TEST(long_ebb_boarding, a_new_game_keeps_the_pilot_on_the_bridge_until_the_briefing_is_over) {
    SKIP_WITHOUT_LARGE_FILES();
    // (In the room, and on the talk's own page.)
    for (const bool menus : {false, true}) {
        SCOPED_TRACE(menus ? "talks as menus" : "talks in rooms");
        aboard a(menus ? "starspeed_long_ebb_held_menus" : "starspeed_long_ebb_held_room");
        ASSERT_TRUE(to_the_bridge(a, menus));
        a.game.walk->run_ticks(20);
        // Nothing is acted on while the pilot walks: the hatch leads nowhere.
        EXPECT_FALSE(a.room()->act_on(a.room()->room().find("hatch")));
        EXPECT_TRUE(a.room()->room().may_skip());
        // Escape skips the walk, and the briefing begins on the bridge.
        press(*a.game.walk, "key:escape");
        for (int t = 0; t < 10 && !talk_in_progress(*a.game.run.session); ++t)
            a.game.walk->run_ticks(1);
        ASSERT_NE(talk_in_progress(*a.game.run.session), nullptr) << a.shown();
        ASSERT_EQ(a.shown(), menus ? "talk" : "room.bridge");
        a.game.walk->run_ticks(30);
        // Then it opens the Pause menu, and closes it, as often as it is pressed.
        for (int again = 0; again < 3; ++again) {
            press(*a.game.walk, "key:escape");
            ASSERT_EQ(a.shown(), "pause_menu");
            a.game.walk->run_ticks(5);
            press(*a.game.walk, "key:escape");
            a.game.walk->run_ticks(3);
            ASSERT_EQ(a.shown(), menus ? "talk" : "room.bridge");
            ASSERT_NE(talk_in_progress(*a.game.run.session), nullptr);
        }
        // The settings are reached from it; saving is refused there, as in any talk in a room.
        press(*a.game.walk, "key:escape");
        ASSERT_TRUE(take_line(a, "Save game"));
        EXPECT_EQ(a.shown(), "pause_menu") << "no save in the middle of the briefing";
        ASSERT_TRUE(take_line(a, "Settings"));
        a.game.walk->run_ticks(2);
        EXPECT_NE(a.shown(), "pause_menu");
        press(*a.game.walk, "key:escape");
        a.game.walk->run_ticks(2);
        ASSERT_EQ(a.shown(), "pause_menu");
        press(*a.game.walk, "key:escape");
        a.game.walk->run_ticks(3);
        EXPECT_FALSE(briefed(a));
        // Leaving the talk early leaves the pilot on the bridge; the bridge is then left as ever.
        end_the_brief(a);
        ASSERT_EQ(a.shown(), "room.bridge");
        EXPECT_TRUE(briefed(a));
        EXPECT_FALSE(a.room()->room().held());
        press(*a.game.walk, "key:escape");
        a.game.walk->run_ticks(3);
        EXPECT_EQ(a.shown(), "cockpit");
    }
}

TEST(long_ebb_boarding, a_game_is_loaded_from_the_pause_menu_in_the_briefing) {
    SKIP_WITHOUT_LARGE_FILES();
    for (const bool menus : {false, true}) {
        SCOPED_TRACE(menus ? "talks as menus" : "talks in rooms");
        aboard a(menus ? "starspeed_long_ebb_held_load_menus" : "starspeed_long_ebb_held_load");
        ASSERT_TRUE(to_the_bridge(a, menus));
        // (A save asked for in the walk is made as the briefing ends.)
        a.game.walk->run_ticks(20);
        with_alt(a.game, "key:g");
        ASSERT_EQ(a.shown(), "room.bridge");
        ASSERT_TRUE(to_the_brief(*a.game.walk, *a.game.run.session));
        end_the_brief(a);
        ASSERT_TRUE(name_it(a.game, "briefed"));
        a.game.walk->run_ticks(10);
        // Another new game, and the first loaded in the middle of its briefing.
        auto& session = *a.game.run.session;
        while (!session.screens().empty())
            session.screens().pop();
        session.screens().push(a.game.run.game->begin_new_game(1));
        a.game.walk->run_ticks(2);
        ASSERT_TRUE(skip_scenes(*a.game.walk));
        ASSERT_TRUE(to_the_brief(*a.game.walk, session));
        a.game.walk->run_ticks(10);
        ASSERT_FALSE(briefed(a));
        press(*a.game.walk, "key:escape");
        ASSERT_TRUE(take_line(a, "Load game"));
        ASSERT_TRUE(name_it(a.game, "briefed"));
        a.game.walk->run_ticks(20);
        ASSERT_EQ(a.shown(), "room.bridge");
        EXPECT_TRUE(briefed(a));
        EXPECT_FALSE(a.room()->room().held());
        EXPECT_EQ(talk_in_progress(session), nullptr);
        // (Nothing of the game that was left is under it.)
        press(*a.game.walk, "key:escape");
        a.game.walk->run_ticks(3);
        ASSERT_EQ(a.shown(), "cockpit");
        EXPECT_EQ(session.screens().size(), 1u);
    }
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

namespace {

using games::screens::pilot_screen;

/// A new game at its cockpit, to take the hoist from.
struct by_the_hoist : aboard {
    using aboard::aboard;

    /// The pointer goes to a place of the cockpit (its units), and clicks it if `click`.
    void cockpit_pointer(int x, int y, bool click) {
        const int fine = game.walk->picture().width / 960;
        game.walk->feed({input::input_event::kind::pointer, {}, false, x * fine, y * fine});
        game.walk->run_ticks(2);
        if (click)
            press(*game.walk, "mouse:left");
    }
    void click_hoist() { cockpit_pointer(28, 260, true); }
    /// Undocks and comes to rest.
    void cast_off() {
        press(*game.walk, "key:u");
        game.walk->run_ticks(10);
    }
    /// Ticks until the room `name` is on top and waits for the player.
    ::testing::AssertionResult rests_in(const std::string& name, int most = 1500) {
        for (int t = 0; t < most; ++t) {
            if (shown() == name && room()->waits_for_player())
                return ::testing::AssertionSuccess();
            game.walk->run_ticks(1);
        }
        return ::testing::AssertionFailure() << "at " << shown() << ", not at rest in " << name;
    }
    ::testing::AssertionResult up() { return rests_in("room.tug_cockpit"); }
    ::testing::AssertionResult below() { return rests_in("room.tug_below"); }
    /// Up from the helm by the key, and down by the hoist with the keys.
    ::testing::AssertionResult go_below() {
        press(*game.walk, "key:y");
        if (auto ok = up(); !ok)
            return ok;
        if (!point_by("key:right", "hoist"))
            return ::testing::AssertionFailure() << "the keys do not reach the hoist";
        press(*game.walk, "key:return");
        return below();
    }
    const games::room::director::object& thing(const char* id) {
        return room()->room().at(room()->room().find(id));
    }
    bool point_by(const char* next, const char* id) {
        for (int k = 0; k < 8 && room()->pointed() != room()->room().find(id); ++k)
            press(*game.walk, next);
        return room()->pointed() == room()->room().find(id);
    }
    void click_thing(const char* id) {
        const auto b = room()->room().bounds(room()->room().find(id));
        ASSERT_TRUE(b);
        game.walk->feed(
            {input::input_event::kind::pointer, {}, false, b->x + b->w / 2, b->y + b->h / 2});
        game.walk->run_ticks(2);
        press(*game.walk, "mouse:left");
    }
    pilot_screen* page() { return dynamic_cast<pilot_screen*>(game.run.session->screens().top()); }
    bool page_opens() {
        for (int t = 0; t < 1500 && !page(); ++t)
            game.walk->run_ticks(1);
        game.walk->run_ticks(2);
        return page() != nullptr;
    }
    auto& texts() { return game.run.game->world().get<games::variables>(game.player()).texts; }
    /// Writes the picture into the folder LOCKER_SHOTS names, if it names one.
    /// The panes of the room, ahead, left and right, once it has been drawn.
    const std::vector<games::room::pane>& panes() {
        game.run.session->draw();
        return *room()->panes();
    }
    /// How much of the glass of a pane shows something bright, in percent: a hull near by, a
    /// world. (The stars come to much less than one.)
    int lit(std::size_t which) {
        const auto& p = panes().at(which).picture;
        int glass = 0, bright = 0;
        for (std::size_t i = 0; i < p.pixels.size(); i += 4)
            if (p.pixels[i + 3] == 255) {
                ++glass;
                bright += p.pixels[i] + p.pixels[i + 1] + p.pixels[i + 2] > 60;
            }
        return glass ? bright * 100 / glass : -1;
    }
    void keep(const std::string& name) {
        if (const char* const folder = std::getenv("LOCKER_SHOTS")) {
            const auto png = formats::encode_png(game.run.session->draw());
            ASSERT_TRUE(png.has_value());
            std::ofstream out(std::filesystem::path(folder) / (name + ".png"), std::ios::binary);
            out.write(reinterpret_cast<const char*>(png->data()),
                      static_cast<std::streamsize>(png->size()));
        }
    }
};

const char* const fleet_line = "You cannot leave the helm while a fleet is near.";
const char* const drive_line = "You cannot leave the helm in the drive.";
const char* const craft_line = "You cannot leave the helm while a craft or a probe is out.";

} // namespace

TEST(long_ebb_hoist, the_rooms_dust_and_steam_change_nothing_of_the_game) {
    SKIP_WITHOUT_LARGE_FILES();
    // The same keys at each choice of lights and particles: a new game on the bridge, the Warden's
    // talk, and below deck by the hoist. The game's state and the rooms' are the same at every
    // look, and only the pictures are not.
    using choice = settings::lights_choice;
    struct told {
        std::vector<std::uint64_t> states;
        std::vector<std::string> rooms;
        content::image bridge, below;
    };
    std::vector<told> runs;
    for (const auto level : {choice::off, choice::medium, choice::high}) {
        by_the_hoist a("starspeed_long_ebb_hoist_particles");
        auto& t = runs.emplace_back();
        ASSERT_TRUE(a.game.run.start());
        a.game.run.preferences->change([&](settings::settings& s) {
            s.video.cinematic_auto = false;
            s.video.lights = level;
        });
        a.game.walk = std::make_unique<games::headless_run>(*a.game.run.session);
        const auto look = [&](int ticks) {
            for (int n = 0; n < ticks; n += 35) {
                a.game.walk->run_ticks(35);
                static_cast<void>(a.game.run.session->draw());
                t.states.push_back(a.game.run.game->state_hash());
                ASSERT_NE(a.room(), nullptr);
                t.rooms.push_back(a.room()->kept().dump());
                EXPECT_EQ(a.room()->particles_drawn() > 0, level != choice::off);
            }
        };
        ASSERT_TRUE(through_the_title(*a.game.walk));
        ASSERT_TRUE(new_game(*a.game.walk));
        ASSERT_EQ(a.shown(), "room.bridge");
        look(280);
        t.bridge = a.game.run.session->draw();
        ASSERT_TRUE(leave_the_talk(*a.game.walk, *a.game.run.session));
        a.game.walk->run_ticks(10);
        ASSERT_TRUE(a.go_below());
        look(280);
        t.below = a.game.run.session->draw();
    }
    for (std::size_t i = 1; i < runs.size(); ++i) {
        EXPECT_EQ(runs[i].states, runs[0].states);
        EXPECT_EQ(runs[i].rooms, runs[0].rooms);
        EXPECT_NE(runs[i].bridge.pixels, runs[0].bridge.pixels);
        EXPECT_NE(runs[i].below.pixels, runs[0].below.pixels);
    }
}

TEST(long_ebb_hoist, the_free_pointer_of_a_docked_cockpit_gets_up_goes_below_and_comes_back) {
    SKIP_WITHOUT_LARGE_FILES();
    by_the_hoist a("starspeed_long_ebb_hoist_docked");
    ASSERT_TRUE(a.begin());
    ASSERT_TRUE(a.docked());
    a.game.walk->run_ticks(5);
    EXPECT_FALSE(a.game.run.session->captures_mouse());
    // Beside the plate a click does nothing, and fires nothing.
    a.cockpit_pointer(300, 200, true);
    a.game.walk->run_ticks(10);
    EXPECT_EQ(a.shown(), "cockpit");
    const auto plain = a.game.walk->picture().pixels;
    a.cockpit_pointer(28, 260, false);
    EXPECT_NE(a.game.walk->picture().pixels, plain);
    a.keep("1_the_plate_pointed_at");
    a.click_hoist();
    ASSERT_EQ(a.shown(), "room.tug_cockpit");
    ASSERT_TRUE(a.up());
    EXPECT_FALSE(a.game.run.session->captures_mouse());
    ASSERT_EQ(a.panes().size(), 3u);
    EXPECT_GT(a.lit(1), 50) << "the ark lies off the left side";
    EXPECT_LT(a.lit(2), 5) << "and nothing off the right";
    EXPECT_EQ(a.room()->room().key_order().size(), 2u); // (the hoist and the controls)
    EXPECT_EQ(a.room()->options().leave_hint, "%s to return to the helm.");
    a.keep("2_up_from_the_helm_docked");
    // About the deck: a click on it walks there.
    const auto from = a.thing("pilot").fx;
    a.game.walk->feed({input::input_event::kind::pointer, {}, false, 700, 715});
    a.game.walk->run_ticks(2);
    press(*a.game.walk, "mouse:left");
    a.game.walk->run_ticks(280);
    EXPECT_NE(a.thing("pilot").fx, from);
    EXPECT_EQ(a.shown(), "room.tug_cockpit");
    a.keep("3_about_the_bridge");
    a.click_thing("hoist");
    ASSERT_TRUE(a.below());
    EXPECT_EQ(a.room()->room().key_order().size(), 2u); // (the hoist and the locker)
    EXPECT_EQ(a.room()->options().leave_hint, "%s to return to the helm.");
    a.keep("4_below");
    a.click_thing("hoist");
    ASSERT_TRUE(a.up());
    EXPECT_EQ(a.room()->room().entry(), "hoist");
    // The console is the controls as well as the seat.
    a.game.walk->feed({input::input_event::kind::pointer, {}, false, 780, 490});
    a.game.walk->run_ticks(2);
    EXPECT_EQ(a.room()->pointed(), a.room()->room().find("controls"));
    EXPECT_EQ(a.thing("controls").record.name, "The helm");
    a.keep("5_the_helm_pointed_at");
    press(*a.game.walk, "mouse:left");
    a.until("cockpit", 1500);
    ASSERT_EQ(a.shown(), "cockpit");
    EXPECT_TRUE(a.docked());
}

TEST(long_ebb_hoist, a_ship_in_flight_is_left_by_the_key_a_pad_and_the_pointer_held_free) {
    SKIP_WITHOUT_LARGE_FILES();
    by_the_hoist a("starspeed_long_ebb_hoist_flight");
    ASSERT_TRUE(a.begin());
    a.cast_off();
    ASSERT_FALSE(a.docked());
    // The mouse steers there, and a click on the place is a shot like any other.
    EXPECT_TRUE(a.game.run.session->captures_mouse());
    a.click_hoist();
    EXPECT_EQ(a.shown(), "cockpit");
    // (Held, the middle button frees it.)
    a.game.walk->feed(key("mouse:middle", true));
    a.game.walk->run_ticks(3);
    EXPECT_FALSE(a.game.run.session->captures_mouse());
    a.click_hoist();
    a.game.walk->feed(key("mouse:middle", false));
    ASSERT_TRUE(a.up());
    ASSERT_EQ(a.panes().size(), 3u);
    a.keep("6_up_from_the_helm_adrift");
    ASSERT_TRUE(a.point_by("key:right", "controls"));
    press(*a.game.walk, "key:return");
    a.until("cockpit", 1500);
    ASSERT_EQ(a.shown(), "cockpit");
    EXPECT_FALSE(a.docked());
    a.game.walk->run_ticks(5);
    EXPECT_TRUE(a.game.run.session->captures_mouse());
    for (const char* const code : {"key:y", "pad:left_stick"}) {
        SCOPED_TRACE(code);
        press(*a.game.walk, code);
        ASSERT_TRUE(a.up());
        // (The leave key goes straight back.)
        press(*a.game.walk, "key:escape");
        a.game.walk->run_ticks(10);
        ASSERT_EQ(a.shown(), "cockpit");
    }
    // From below as well.
    ASSERT_TRUE(a.go_below());
    press(*a.game.walk, "key:escape");
    a.game.walk->run_ticks(10);
    EXPECT_EQ(a.shown(), "cockpit");
}

TEST(long_ebb_hoist, a_pad_of_a_docked_ship_goes_aboard_and_with_the_shoulder_held_gets_up) {
    SKIP_WITHOUT_LARGE_FILES();
    by_the_hoist a("starspeed_long_ebb_hoist_pad");
    ASSERT_TRUE(a.begin());
    a.game.walk->feed(key("pad:left_shoulder", true));
    a.game.walk->run_ticks(2);
    press(*a.game.walk, "pad:left_stick");
    a.game.walk->feed(key("pad:left_shoulder", false));
    ASSERT_TRUE(a.up());
    ASSERT_TRUE(a.point_by("pad:right_shoulder", "hoist"));
    press(*a.game.walk, "pad:south");
    ASSERT_TRUE(a.below());
    ASSERT_TRUE(a.point_by("pad:right_shoulder", "hoist"));
    press(*a.game.walk, "pad:south");
    ASSERT_TRUE(a.up());
    ASSERT_TRUE(a.point_by("pad:right_shoulder", "controls"));
    press(*a.game.walk, "pad:south");
    a.until("cockpit", 1500);
    ASSERT_EQ(a.shown(), "cockpit");
    press(*a.game.walk, "pad:left_stick");
    EXPECT_EQ(a.shown(), "room.tug_bridge");
}

TEST(long_ebb_hoist, a_game_saved_about_the_bridge_is_loaded_there_with_what_is_outside_then) {
    SKIP_WITHOUT_LARGE_FILES();
    for (const bool docked : {true, false}) {
        SCOPED_TRACE(docked);
        by_the_hoist a(docked ? "starspeed_long_ebb_hoist_up_docked"
                              : "starspeed_long_ebb_hoist_up_adrift");
        ASSERT_TRUE(a.begin());
        if (!docked)
            a.cast_off();
        press(*a.game.walk, "key:y");
        ASSERT_TRUE(a.up());
        with_alt(a.game, "key:g");
        ASSERT_TRUE(name_it(a.game, "about"));
        a.game.walk->run_ticks(20);
        EXPECT_GT(a.lit(1), 50) << "the ark is alongside, held or let go a moment ago";
        with_alt(a.game, "key:l");
        ASSERT_TRUE(name_it(a.game, "about"));
        a.game.walk->run_ticks(20);
        ASSERT_TRUE(a.up());
        // (Adrift, a loaded ship is where one arrives, far off the ark, as its cockpit then is.)
        EXPECT_EQ(a.lit(1) > 50, docked);
        press(*a.game.walk, "key:escape");
        a.game.walk->run_ticks(10);
        ASSERT_EQ(a.shown(), "cockpit");
        press(*a.game.walk, "key:b");
        EXPECT_EQ(a.shown(), docked ? "room.tug_bridge" : "cockpit");
    }
}

TEST(long_ebb_hoist, the_windows_show_the_flight_as_it_stands_and_change_nothing_of_it) {
    SKIP_WITHOUT_LARGE_FILES();
    by_the_hoist a("starspeed_long_ebb_hoist_windows");
    ASSERT_TRUE(a.begin());
    a.cast_off();
    auto* const flight = a.cockpit();
    ASSERT_NE(flight, nullptr);
    auto& world = const_cast<games::combat::wide::wide_world&>(
        dynamic_cast<const games::combat::wide_fight&>(flight->sim()).world_ref());
    // Seen from a place in the open: the world ahead of the bow, then astern of it.
    int before = 0;
    for (const bool ahead : {true, false}) {
        SCOPED_TRACE(ahead);
        auto& tug = world.bodies[0];
        tug.at = tug.previous = {0, 0, 0};
        tug.set_angles(ahead ? 0u : 0x80000000u, 0, 0);
        tug.drift = {};
        tug.spin = {};
        tug.speed = 0;
        press(*a.game.walk, "key:y");
        ASSERT_TRUE(a.up());
        const auto hash = flight->sim().hash();
        const auto shown = a.panes();
        a.keep(ahead ? "9_the_world_ahead" : "9_the_world_astern");
        EXPECT_EQ(flight->sim().hash(), hash);
        ASSERT_EQ(shown.size(), 3u);
        if (ahead)
            before = a.lit(0);
        else
            EXPECT_LT(a.lit(0), before / 2 + 1) << "turned about, the world is behind the ship";
        // Nothing in them moves while the room is up.
        a.game.walk->run_ticks(200);
        EXPECT_EQ(a.panes()[0].picture.pixels, shown[0].picture.pixels);
        press(*a.game.walk, "key:escape");
        a.until("cockpit", 200);
        ASSERT_EQ(a.shown(), "cockpit");
    }
    EXPECT_GT(before, 0);
}

TEST(long_ebb_hoist, the_windows_show_the_station_of_the_system_the_tug_is_at) {
    SKIP_WITHOUT_LARGE_FILES();
    by_the_hoist a("starspeed_long_ebb_hoist_station");
    ASSERT_TRUE(a.begin());
    entt::entity lectern = entt::null;
    for (int i = 0; i < 7; ++i)
        if (a.game.run.game->world().get<games::star_system_info>(a.game.system(i)).name ==
            "Lectern")
            lectern = a.game.system(i);
    ASSERT_TRUE(lectern != entt::null);
    auto away = a.game.run.game->make_cockpit(lectern);
    auto* const flight = dynamic_cast<games::screens::wide_combat_screen*>(away.get());
    ASSERT_NE(flight, nullptr);
    a.game.run.session->screens().push(std::move(away));
    a.game.walk->run_ticks(10);
    auto& world = const_cast<games::combat::wide::wide_world&>(
        dynamic_cast<const games::combat::wide_fight&>(flight->sim()).world_ref());
    // From where it arrives, and then with the station ahead of it.
    int far = 0;
    for (const bool near : {false, true}) {
        SCOPED_TRACE(near);
        if (near) {
            int station = -1;
            for (int i = 1; i < world.count; ++i)
                if (world.bodies[static_cast<std::size_t>(i)].category == 8)
                    station = i;
            ASSERT_GE(station, 0);
            const auto& it = world.bodies[static_cast<std::size_t>(station)];
            auto& tug = world.bodies[0];
            // (A little right of dead ahead of it, 60,000 units off.)
            tug.at =
                tug.previous = {it.at.x - 15000 * 256, it.at.y - 60000 * 256, it.at.z - 2000 * 256};
            tug.set_angles(0, 0, 0);
            tug.drift = {}, tug.spin = {}, tug.speed = 0;
        }
        press(*a.game.walk, "key:y");
        ASSERT_TRUE(a.up());
        ASSERT_EQ(a.panes().size(), 3u);
        a.keep(near ? "8_near_the_station" : "7_at_another_system");
        if (near)
            EXPECT_NE(a.lit(0), far);
        else
            far = a.lit(0);
        press(*a.game.walk, "key:escape");
        a.until("cockpit", 200);
        ASSERT_EQ(a.shown(), "cockpit");
    }
}

TEST(long_ebb_hoist, the_suit_locker_changes_the_looks_and_not_the_name_and_the_game_keeps_them) {
    SKIP_WITHOUT_LARGE_FILES();
    by_the_hoist a("starspeed_long_ebb_hoist_locker");
    ASSERT_TRUE(a.begin());
    a.texts()["pilot.suit"] = "work";
    a.texts()["pilot.scheme"] = "red_lead";
    a.texts()["pilot.name"] = "Ada Penn";
    ASSERT_TRUE(a.go_below());
    EXPECT_EQ(a.thing("pilot").record.sprite, "bridge_pilot_2");
    // By the keys: through the things to the locker, and Return.
    ASSERT_TRUE(a.point_by("key:right", "locker"));
    a.keep("7_the_locker_pointed_at");
    press(*a.game.walk, "key:return");
    ASSERT_TRUE(a.page_opens()) << a.shown();
    EXPECT_TRUE(a.page()->looks_only());
    EXPECT_EQ(a.page()->choice().suit, 1u);
    EXPECT_EQ(a.page()->choice().scheme, 1u);
    EXPECT_EQ(a.page()->choice().name, "Ada Penn");
    EXPECT_EQ(a.page()->focus(), pilot_screen::part::suit);
    a.keep("8_the_page");
    // Letters do not reach the name.
    press(*a.game.walk, "key:x");
    EXPECT_EQ(a.page()->choice().name, "Ada Penn");
    press(*a.game.walk, "key:right");
    press(*a.game.walk, "key:down");
    ASSERT_EQ(a.page()->focus(), pilot_screen::part::colours);
    press(*a.game.walk, "key:right");
    press(*a.game.walk, "key:right");
    press(*a.game.walk, "key:return");
    ASSERT_EQ(a.page()->focus(), pilot_screen::part::begin);
    press(*a.game.walk, "key:return");
    ASSERT_TRUE(a.below());
    // The pilot stands there in it, and the game holds it; the name is as it was.
    EXPECT_EQ(a.thing("pilot").record.sprite, "bridge_pilot_3");
    EXPECT_EQ(a.thing("pilot").faces, games::room::facing::s);
    EXPECT_EQ(a.texts()["pilot.suit"], "patched");
    EXPECT_EQ(a.texts()["pilot.scheme"], "tide_green");
    EXPECT_EQ(a.texts()["pilot.name"], "Ada Penn");
    a.game.walk->run_ticks(60);
    a.keep("9_changed");
    // So in every other room the pilot is drawn in.
    const auto dyes = a.room()->room().setup().dyes.at("bridge_pilot_3");
    for (const char* const name : {"bridge", "tug_bridge", "tug_lock", "ark_lock", "tug_cockpit"}) {
        std::string why;
        const auto made = a.game.run.game->make_room(name, "", why);
        const auto* const other = dynamic_cast<games::room::screen*>(made.get());
        ASSERT_NE(other, nullptr) << name << ": " << why;
        const auto& d = other->room();
        EXPECT_EQ(d.at(d.find("pilot")).record.sprite, "bridge_pilot_3") << name;
        EXPECT_EQ(d.setup().dyes.at("bridge_pilot_3"), dyes) << name;
    }
    // The game saved there is loaded there, in the suit chosen, with the docked cockpit over it.
    with_alt(a.game, "key:g");
    ASSERT_TRUE(name_it(a.game, "changed"));
    a.game.walk->run_ticks(20);
    a.texts()["pilot.suit"] = "flight";
    with_alt(a.game, "key:l");
    ASSERT_TRUE(name_it(a.game, "changed"));
    a.game.walk->run_ticks(20);
    ASSERT_TRUE(a.below());
    EXPECT_EQ(a.texts()["pilot.suit"], "patched");
    EXPECT_EQ(a.thing("pilot").record.sprite, "bridge_pilot_3");
    a.click_thing("hoist");
    ASSERT_TRUE(a.up());
    press(*a.game.walk, "key:escape");
    a.until("cockpit", 100);
    ASSERT_EQ(a.shown(), "cockpit");
    // (Still docked: the ark is gone aboard from it.)
    press(*a.game.walk, "key:b");
    EXPECT_EQ(a.shown(), "room.tug_bridge");
}

TEST(long_ebb_hoist,
     the_suit_locker_works_by_the_pointer_and_a_pad_and_backing_out_changes_nothing) {
    SKIP_WITHOUT_LARGE_FILES();
    by_the_hoist a("starspeed_long_ebb_hoist_locker_ways");
    ASSERT_TRUE(a.begin());
    a.texts()["pilot.suit"] = "work";
    a.texts()["pilot.scheme"] = "red_lead";
    ASSERT_TRUE(a.go_below());
    a.click_thing("locker");
    ASSERT_TRUE(a.page_opens());
    const auto b = a.page()->suit_box(0);
    a.game.walk->feed(
        {input::input_event::kind::pointer, {}, false, (b.x + b.w / 2) * 2, (b.y + b.h / 2) * 2});
    a.game.walk->run_ticks(2);
    press(*a.game.walk, "mouse:left");
    EXPECT_EQ(a.page()->choice().suit, 0u);
    press(*a.game.walk, "key:escape");
    ASSERT_TRUE(a.below());
    EXPECT_EQ(a.thing("pilot").record.sprite, "bridge_pilot_2");
    EXPECT_EQ(a.texts()["pilot.suit"], "work");
    // The pad: other colours of the same suit.
    ASSERT_TRUE(a.point_by("pad:dpad_right", "locker"));
    press(*a.game.walk, "pad:south");
    ASSERT_TRUE(a.page_opens());
    for (const char* const code : {"pad:dpad_down", "pad:dpad_right", "pad:dpad_down", "pad:south"})
        press(*a.game.walk, code);
    ASSERT_TRUE(a.below());
    EXPECT_EQ(a.thing("pilot").record.sprite, "bridge_pilot_2");
    EXPECT_EQ(a.texts()["pilot.scheme"], "hull_grey");
}

TEST(long_ebb_hoist, a_ship_worn_since_its_cockpit_opened_is_saved_below_as_it_is) {
    SKIP_WITHOUT_LARGE_FILES();
    by_the_hoist a("starspeed_long_ebb_hoist_saved");
    ASSERT_TRUE(a.begin());
    a.cast_off();
    auto* const ship =
        const_cast<games::combat::declared_ship*>(a.cockpit()->ship_model().declared());
    ASSERT_TRUE(ship);
    ship->hull = 61;
    ASSERT_TRUE(a.go_below());
    with_alt(a.game, "key:g");
    ASSERT_TRUE(name_it(a.game, "worn"));
    a.game.walk->run_ticks(20);
    // (Read before it is loaded: Harbour mends the hull of a ship that comes to it.)
    EXPECT_EQ(a.game.view().player_model().declared()->hull, 61);
    with_alt(a.game, "key:l");
    ASSERT_TRUE(name_it(a.game, "worn"));
    a.game.walk->run_ticks(20);
    ASSERT_TRUE(a.below());
    a.click_thing("hoist");
    ASSERT_TRUE(a.up());
    press(*a.game.walk, "key:escape");
    a.until("cockpit", 100);
    ASSERT_EQ(a.shown(), "cockpit");
    press(*a.game.walk, "key:b");
    EXPECT_EQ(a.shown(), "cockpit"); // (adrift, as it was)
}

TEST(long_ebb_hoist, the_console_says_why_the_pilot_may_not_leave_the_controls) {
    SKIP_WITHOUT_LARGE_FILES();
    by_the_hoist a("starspeed_long_ebb_hoist_refused");
    ASSERT_TRUE(a.begin());
    // A probe out.
    press(*a.game.walk, "key:p");
    press(*a.game.walk, "key:y");
    ASSERT_EQ(a.shown(), "cockpit");
    EXPECT_EQ(a.cockpit()->banner(), craft_line);
    // A fleet near: the mouse is the ship's, and neither the key nor a click goes below.
    a.game.run.session->screens().push(a.game.run.game->make_combat(2, 1, false));
    a.game.walk->run_ticks(10);
    ASSERT_TRUE(a.cockpit());
    a.game.walk->feed(key("mouse:middle", true));
    a.game.walk->run_ticks(3);
    EXPECT_TRUE(a.game.run.session->captures_mouse());
    a.click_hoist();
    a.game.walk->feed(key("mouse:middle", false));
    ASSERT_EQ(a.shown(), "cockpit");
    press(*a.game.walk, "key:y");
    ASSERT_EQ(a.shown(), "cockpit");
    EXPECT_EQ(a.cockpit()->banner(), fleet_line);
    a.keep("10_refused_near_a_fleet");
}

TEST(long_ebb_hoist, the_drive_keeps_the_pilot_at_the_controls) {
    SKIP_WITHOUT_LARGE_FILES();
    by_the_hoist a("starspeed_long_ebb_hoist_drive");
    ASSERT_TRUE(a.begin());
    a.cast_off();
    auto chart = a.game.run.game->make_named("chart", {});
    auto* const map = dynamic_cast<games::screens::starmap_screen*>(chart.get());
    ASSERT_TRUE(map);
    a.game.run.session->screens().push(std::move(chart));
    a.game.walk->run_ticks(2);
    ASSERT_TRUE(map->select(a.game.system(1)));
    press(*a.game.walk, "key:return");
    bool driving = false;
    for (int t = 0; t < 8000 && !driving; t += 5) {
        a.game.walk->run_ticks(5);
        if (a.shown() == "scene" || a.shown() == "scene3d")
            press(*a.game.walk, "key:escape");
        driving = a.cockpit() && a.cockpit()->driving();
    }
    ASSERT_TRUE(driving) << a.shown();
    press(*a.game.walk, "key:y");
    ASSERT_EQ(a.shown(), "cockpit");
    EXPECT_EQ(a.cockpit()->banner(), drive_line);
}

// ---- the hoist among what stands round it, and its rails ----------------------------------------

namespace {

using games::room::walk_point;

/// Where `id` comes in the order the room's things are drawn in (-1: it is not drawn).
int drawn_at(const games::room::director& room, const char* id) {
    const auto list = room.draw_list();
    for (std::size_t i = 0; i < list.size(); ++i)
        if (list[i].object >= 0 && list[i].object == room.find(id))
            return static_cast<int>(i);
    return -1;
}

/// A tug room's farther rail where it stands over the floor, in the room's units: a line across
/// the picture from `left` to `right` at `y`.
struct rail {
    const char* room;
    int left, right, y;
    /// Whether a walk from `a` to `b` goes through it.
    bool crossed(walk_point a, walk_point b) const {
        if ((a.second < y) == (b.second < y))
            return false;
        const int x = a.first + (b.first - a.first) * (y - a.second) / (b.second - a.second);
        return x > left && x < right;
    }
};
constexpr rail bridge_rail{"tug_cockpit", 366, 494, 698};
constexpr rail lock_rail{"tug_below", 1460, 1660, 925};

/// Ticks while the room `name` is on top and does not wait for the player, asking of each tick
/// that its hoist is drawn over the suit locker (where the room has one) and under the pilot who
/// stands on it. HOIST_SHOTS, if set, names a folder that gets a picture every 14 ticks.
void watch_ride(by_the_hoist& a, const std::string& name, const std::string& shots) {
    int tick = 0, watched = 0;
    for (; tick < 2000 && a.shown() == name; ++tick) {
        const auto& room = a.room()->room();
        // (A room of the walk takes nothing from the player, and is watched until it is left.)
        if (name != "room.tug_lock" && tick > 2 && a.room()->waits_for_player())
            break;
        const int hoist = drawn_at(room, "hoist");
        ASSERT_GE(hoist, 0);
        if (room.find("locker") >= 0) {
            ASSERT_LT(drawn_at(room, "locker"), hoist) << name << ", tick " << tick;
            ++watched;
        }
        // (Raised off the deck, the pilot is on the hoist.)
        if (room.at(room.find("pilot")).raised != 0) {
            ASSERT_LT(hoist, drawn_at(room, "pilot")) << name << ", tick " << tick;
        }
        if (const char* const folder = std::getenv("HOIST_SHOTS"); folder && tick % 14 == 1) {
            const auto png = formats::encode_png(a.game.run.session->draw());
            ASSERT_TRUE(png.has_value());
            const std::string number = std::to_string(1000 + tick).substr(1);
            std::ofstream out(std::filesystem::path(folder) / (shots + "_" + number + ".png"),
                              std::ios::binary);
            out.write(reinterpret_cast<const char*>(png->data()),
                      static_cast<std::streamsize>(png->size()));
        }
        ASSERT_TRUE(a.game.walk->run_ticks(1));
    }
    ASSERT_GT(tick, 20) << name;
    if (name == "room.tug_below" || name == "room.tug_lock") {
        ASSERT_GT(watched, 20);
    }
}

} // namespace

TEST(long_ebb_hoist, the_hoist_is_drawn_over_the_suit_locker_all_through_its_rides) {
    SKIP_WITHOUT_LARGE_FILES();
    by_the_hoist a("starspeed_long_ebb_hoist_order");
    ASSERT_TRUE(a.begin());
    press(*a.game.walk, "key:y");
    ASSERT_TRUE(a.up());
    a.click_thing("hoist");
    watch_ride(a, "room.tug_cockpit", "1_bridge_down");
    ASSERT_EQ(a.shown(), "room.tug_below");
    watch_ride(a, "room.tug_below", "2_below_down");
    a.click_thing("hoist");
    watch_ride(a, "room.tug_below", "3_below_up");
    ASSERT_EQ(a.shown(), "room.tug_cockpit");
    watch_ride(a, "room.tug_cockpit", "4_bridge_up");
}

TEST(long_ebb_hoist, the_walk_aboard_draws_its_hoist_over_the_suit_locker_too) {
    SKIP_WITHOUT_LARGE_FILES();
    by_the_hoist a("starspeed_long_ebb_hoist_walk_order");
    ASSERT_TRUE(a.begin());
    press(*a.game.walk, "key:b");
    a.until("room.tug_lock", 70 * 60);
    ASSERT_EQ(a.shown(), "room.tug_lock");
    watch_ride(a, "room.tug_lock", "5_walk_down");
}

TEST(long_ebb_hoist, the_farther_rail_of_the_hoist_is_walked_round_and_leaves_no_floor_cut_off) {
    for (const rail& r : {bridge_rail, lock_rail}) {
        std::ifstream in(std::filesystem::path(STARSPEED_SOURCE_DIR) / "games/long_ebb/rooms" /
                             (std::string(r.room) + ".json"),
                         std::ios::binary);
        const std::string text{std::istreambuf_iterator<char>(in), {}};
        const auto set = games::room::read_set(text, r.room);
        ASSERT_TRUE(set.has_value());
        const auto& floor = *set->walks;
        for (int x = r.left; x < r.right; x += 4)
            EXPECT_EQ(floor.area_of({x, r.y}), -1) << r.room << " at " << x;
        // Every place of the floor is walked to from every entry, never through the rail.
        int places = 0;
        for (const auto& entry : set->entries)
            for (int y = 500; y < 1080; y += 7)
                for (int x = 250; x < 1750; x += 13) {
                    if (floor.area_of({x, y}) != 0)
                        continue;
                    const auto way = floor.find({entry.x, entry.y}, {x, y});
                    ASSERT_TRUE(way.reaches) << r.room << " to " << x << ", " << y;
                    walk_point from{entry.x, entry.y};
                    for (const walk_point& to : way.points) {
                        ASSERT_FALSE(r.crossed(from, to)) << r.room << " to " << x << ", " << y;
                        ASSERT_FALSE(r.crossed(to, from)) << r.room << " to " << x << ", " << y;
                        from = to;
                    }
                    ++places;
                }
        EXPECT_GT(places, 100) << r.room;
    }
}

TEST(long_ebb_hoist, a_pilot_walking_back_to_the_hoist_goes_round_its_rail) {
    SKIP_WITHOUT_LARGE_FILES();
    by_the_hoist a("starspeed_long_ebb_hoist_rail");
    ASSERT_TRUE(a.begin());
    press(*a.game.walk, "key:y");
    ASSERT_TRUE(a.up());
    // In each room: to a place of the floor beyond the rail, then to the hoist by a click.
    const auto there_and_back = [&](const rail& r, walk_point beyond) {
        a.room()->queue_click(beyond.first, beyond.second);
        a.game.walk->run_ticks(600);
        const auto pilot = [&] {
            const auto& room = a.room()->room();
            const auto& at = room.at(room.find("pilot")).record;
            return walk_point{at.x, at.y};
        };
        ASSERT_EQ(pilot(), beyond) << r.room;
        walk_point from = pilot();
        a.click_thing("hoist");
        for (int t = 0; t < 600 && a.shown() == std::string("room.") + r.room; ++t) {
            const walk_point to = pilot();
            ASSERT_FALSE(r.crossed(from, to))
                << r.room << " from " << from.first << ", " << from.second;
            ASSERT_FALSE(r.crossed(to, from)) << r.room;
            from = to;
            a.game.walk->run_ticks(1);
        }
    };
    there_and_back(bridge_rail, {540, 668});
    ASSERT_TRUE(a.below());
    there_and_back(lock_rail, {1300, 760});
    ASSERT_TRUE(a.up());
}
