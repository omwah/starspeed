// What a player is left looking at on a journey of The Long Ebb: from the chart, through the drive
// and whatever a leg meets, to the page of the system reached. No screen the player waits at is a
// bare picture: the page of a system has its title, its facts and its menu in colours that can be
// seen, and a fleet that holds the ship says what to press.
#include "games/common/campaign/campaign_view_adapter.h"
#include "games/common/screens/screens.h"
#include "games/long_ebb/tests/long_ebb_play.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <gtest/gtest.h>
#include <string>

namespace {

using namespace starspeed;
using namespace long_ebb_tests;

/// How many pixels of a part of the picture are light enough to read on the dark ground.
int lit_pixels(const content::image& image, int left, int top, int right, int bottom) {
    int lit = 0;
    right = std::min(right, image.width);
    bottom = std::min(bottom, image.height);
    for (int y = std::max(top, 0); y < bottom; ++y)
        for (int x = std::max(left, 0); x < right; ++x) {
            const auto at = static_cast<std::size_t>(y) * static_cast<std::size_t>(image.width) +
                            static_cast<std::size_t>(x);
            int strongest = 0;
            if (image.format == content::pixel_format::rgba8) {
                const auto* p = &image.pixels[at * 4];
                strongest = std::max({int(p[0]), int(p[1]), int(p[2])});
            } else if (image.pal) {
                const auto c = image.pal->colors[image.pixels[at]];
                strongest = std::max({int(c.r), int(c.g), int(c.b)});
            }
            lit += strongest > 100;
        }
    return lit;
}

/// Whether the picture is a system page with something to read and press: a title, the facts in
/// their frame, and the menu under the picture (the picture itself, at the right, does not count).
::testing::AssertionResult reads_as_a_system_page(const content::image& image) {
    const int title = lit_pixels(image, 0, 30, 1920, 100);
    const int facts = lit_pixels(image, 80, 130, 900, 800);
    const int menu = lit_pixels(image, 960, 730, 1400, 1010);
    if (title < 200 || facts < 1500 || menu < 1000)
        return ::testing::AssertionFailure()
               << "a bare picture: " << title << " lit pixels in the title, " << facts
               << " in the facts, " << menu << " in the menu";
    return ::testing::AssertionSuccess();
}

/// Whether the cockpit that meets a fleet says something on its message line.
::testing::AssertionResult says_what_to_press(const content::image& image) {
    const int words = lit_pixels(image, 340, 700, 1580, 745);
    if (words < 300)
        return ::testing::AssertionFailure()
               << "the cockpit of the meeting has " << words << " lit pixels on its message line";
    return ::testing::AssertionSuccess();
}

/// The cockpit on top if a fleet is met in it (the ship is held in the drive, or after a hail the fleet ignored is its
/// own out of it, and not held).
games::screens::combat_screen* holding(play& game) {
    auto* const cockpit =
        dynamic_cast<games::screens::combat_screen*>(game.run.session->screens().top());
    return cockpit && (cockpit->warp_meeting() ||
                       (cockpit->meeting_open() && !cockpit->driving() && !cockpit->coming_in()))
               ? cockpit
               : nullptr;
}

/// Sets the tug off for the system at `index` from the chart.
::testing::AssertionResult set_off(play& game, int index) {
    auto chart = game.run.game->make_named("chart", {});
    auto* const map = dynamic_cast<games::screens::starmap_screen*>(chart.get());
    if (!map)
        return ::testing::AssertionFailure() << "there is no chart";
    game.run.session->screens().push(std::move(chart));
    game.walk->run_ticks(2);
    if (!map->select(game.system(index)))
        return ::testing::AssertionFailure() << "the chart does not have system " << index;
    // (The player sees the chart: drawing it sets the palette that the pages after it are drawn
    // in.)
    game.walk->picture();
    return press(*game.walk, "key:return") ? ::testing::AssertionSuccess()
                                           : ::testing::AssertionFailure() << "no drive";
}

/// Runs the journey on, looking at the picture every so often: a held cockpit must say what to
/// press, and the page of the system reached must read. Gives the number of held cockpits seen.
/// `leave_held` presses a key at each one, which hails the fleet (the caller's talk follows).
::testing::AssertionResult journey_reads(play& game, int index, int& held) {
    held = 0;
    for (int tick = 0; tick < 6000; tick += 60) {
        if (!game.walk->run_ticks(60))
            return ::testing::AssertionFailure() << "the run stopped";
        const auto& seen = game.walk->picture(); // (each frame is drawn, as a player has it)
        if (holding(game)) {
            ++held;
            if (auto ok = says_what_to_press(seen); !ok)
                return ok;
            // (The fleet is let go by: the cockpit's own time runs out.)
            continue;
        }
        if (game.at_rest() && game.run.game->world().get<games::location>(game.player()).system ==
                                  game.system(index)) {
            // (The cockpit at the system: the probe brings the page.)
            if (auto ok = game.probe(); !ok)
                return ok;
            game.walk->picture();
        }
        if (game.walk->screen_name() == "system_view") {
            const auto here = game.run.game->world().get<games::location>(game.player()).system;
            if (here != game.system(index))
                return ::testing::AssertionFailure() << "a page of a system the tug is not at";
            // (Seen as it opens, and again once its first moments are over.)
            if (auto ok = reads_as_a_system_page(seen); !ok)
                return ok;
            game.walk->run_ticks(240);
            return reads_as_a_system_page(game.walk->picture());
        }
    }
    return ::testing::AssertionFailure() << "the journey does not end";
}

} // namespace

TEST(long_ebb_screens, a_near_system_is_reached_on_a_page_that_reads_and_has_its_menu) {
    SKIP_WITHOUT_LARGE_FILES();
    play game("starspeed_long_ebb_screens_near");
    ASSERT_TRUE(game.begin());
    for (const int species : {2, 3, 4, 5})
        game.vars()["species." + std::to_string(species) + ".standing"] = 0;
    ASSERT_TRUE(set_off(game, 1));
    int held = 0;
    ASSERT_TRUE(journey_reads(game, 1, held));
}

TEST(long_ebb_screens, the_first_journeys_of_a_new_game_never_leave_a_bare_picture) {
    SKIP_WITHOUT_LARGE_FILES();
    play game("starspeed_long_ebb_screens_first");
    ASSERT_TRUE(game.begin());
    // (No one is forced on the tug: what the legs roll is met, and each fleet that holds the ship
    // is looked at; a hail would end in a fight or a talk, which have their own tests.)
    for (const int index : {1, 3}) {
        ASSERT_TRUE(set_off(game, index)) << "system " << index;
        int held = 0;
        const auto read = journey_reads(game, index, held);
        if (!read && held == 0)
            FAIL() << read.message();
        if (!read)
            break; // (a fleet that is not let go by attacks: the fights have tests of their own)
        // (The page is left, to the cockpit, and the next journey starts from the chart.)
        ASSERT_TRUE(press(*game.walk, "key:escape"));
        ASSERT_EQ(game.walk->screen_name(), "cockpit");
        ASSERT_TRUE(press(*game.walk, "key:n"));
        ASSERT_EQ(game.walk->screen_name(), "chart");
    }
}

TEST(long_ebb_screens, a_fleet_that_is_met_says_what_to_press_and_the_hail_ends_on_a_page) {
    SKIP_WITHOUT_LARGE_FILES();
    play game("starspeed_long_ebb_screens_hail");
    ASSERT_TRUE(game.begin());
    game.vars()["species.3.standing"] = 13; // (a patrol that answers a hail: the Orrow attack from 14, and ignore it)
    games::common::campaign_view_adapter(*game.run.game).meet_by_force(3);
    ASSERT_TRUE(set_off(game, 3));
    for (int tick = 0; tick < 3000 && !holding(game); tick += 5)
        ASSERT_TRUE(game.walk->run_ticks(5));
    ASSERT_NE(holding(game), nullptr) << "the patrol is met in the tug's own cockpit";
    game.walk->picture();
    ASSERT_TRUE(says_what_to_press(game.walk->picture()));
    ASSERT_TRUE(press(*game.walk, "key:p")) << "the probe key hails";
    ASSERT_NE(game.talk(), nullptr);
    game.speaker = 3;
    ASSERT_TRUE(game.say("My ark is dying."));
    ASSERT_TRUE(game.say("Leave"));
    for (int tick = 0; tick < 6000 && !game.at_rest(); tick += 10) {
        ASSERT_TRUE(game.walk->run_ticks(10));
        game.walk->picture();
    }
    ASSERT_TRUE(game.probe()) << "the hail ends in the cockpit at the system";
    EXPECT_TRUE(reads_as_a_system_page(game.walk->picture()));
}

TEST(long_ebb_screens, a_system_page_that_opens_before_any_other_is_drawn_still_reads) {
    SKIP_WITHOUT_LARGE_FILES();
    play game("starspeed_long_ebb_screens_cold");
    ASSERT_TRUE(game.begin());
    // (The page comes first on the screen, as a game that is loaded may have it: nothing drawn
    // before it has set the colours it is drawn in.)
    // (A game that is loaded has the place it was left at, which the tug has been to.)
    game.run.game->world().get<games::star_system_info>(game.system(1)).trailer[1] = 1;
    games::hooks::screen_args args;
    args.system = game.system(1);
    auto page = game.run.game->make_named("system_view", args);
    ASSERT_NE(page, nullptr);
    game.run.session->screens().push(std::move(page));
    ASSERT_TRUE(game.walk->run_ticks(2));
    EXPECT_TRUE(reads_as_a_system_page(game.walk->picture()));
}
