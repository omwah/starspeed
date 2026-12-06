// The Ebb's stages as the player meets them: the L key that opens the Log, the systems that are
// close to drowning, stranded or under the tide, the jumps that are refused, the warnings the
// console gives and the marks the star chart carries.
#include "games/common/screens/chart_screen.h"
#include "games/common/screens/mod_page.h"
#include "games/common/screens/screens.h"
#include "games/long_ebb/tests/long_ebb_play.h"

#include <cstdint>
#include <gtest/gtest.h>
#include <string>

namespace {

using namespace starspeed;
using namespace long_ebb_tests;

/// The pictures of the chart, the cockpit and the pause menu at the start of a run, as they were
/// before the Ebb's stages: with no system near its day they must not change by a pixel.
TEST(long_ebb_tide, the_screens_the_stages_leave_alone_keep_their_pictures) {
    SKIP_WITHOUT_LARGE_FILES();
    play game("starspeed_long_ebb_tide_pictures");
    ASSERT_TRUE(game.begin());
    ASSERT_EQ(game.walk->screen_name(), "chart");
    game.walk->run_ticks(30);
    EXPECT_EQ(game.walk->picture_hash(), 931335069693917856ULL) << "the chart";
    ASSERT_TRUE(press(*game.walk, "key:escape"));
    game.walk->run_ticks(30);
    ASSERT_EQ(game.walk->screen_name(), "cockpit");
    EXPECT_EQ(game.walk->picture_hash(), 7026040384775124609ULL) << "the cockpit";
    ASSERT_TRUE(press(*game.walk, "key:escape"));
    game.walk->run_ticks(10);
    ASSERT_EQ(game.walk->screen_name(), "pause_menu");
    EXPECT_EQ(game.walk->picture_hash(), 17567746273930269068ULL) << "the pause menu";
}

// ------------------------------------------------------------------ the Log's key

TEST(long_ebb_tide, l_opens_the_log_over_the_chart_and_the_cockpit_and_l_or_escape_closes_it) {
    SKIP_WITHOUT_LARGE_FILES();
    play game("starspeed_long_ebb_tide_log_key");
    ASSERT_TRUE(game.begin());
    const char* const log = "mod.long-ebb.log";
    // Over the chart.
    ASSERT_EQ(game.walk->screen_name(), "chart");
    ASSERT_TRUE(press(*game.walk, "key:l"));
    EXPECT_EQ(game.walk->screen_name(), log);
    ASSERT_TRUE(press(*game.walk, "key:l"));
    EXPECT_EQ(game.walk->screen_name(), "chart") << "L closes it";
    ASSERT_TRUE(press(*game.walk, "key:l"));
    ASSERT_EQ(game.walk->screen_name(), log);
    ASSERT_TRUE(press(*game.walk, "key:escape"));
    EXPECT_EQ(game.walk->screen_name(), "chart") << "Escape closes it";
    // Over the cockpit, where Alt-L is still the load dialog and not the Log.
    ASSERT_TRUE(press(*game.walk, "key:escape"));
    game.walk->run_ticks(30);
    ASSERT_EQ(game.walk->screen_name(), "cockpit");
    ASSERT_TRUE(press(*game.walk, "key:l"));
    EXPECT_EQ(game.walk->screen_name(), log);
    ASSERT_TRUE(press(*game.walk, "key:l"));
    EXPECT_EQ(game.walk->screen_name(), "cockpit");
    ASSERT_TRUE(press_with(*game.walk, "key:left_alt", "key:l"));
    EXPECT_NE(game.walk->screen_name(), log) << "Alt-L is the load dialog";
    EXPECT_NE(game.walk->screen_name(), "cockpit");
}

} // namespace
