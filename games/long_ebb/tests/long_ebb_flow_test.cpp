// The play flow of The Long Ebb around the cockpit, each stage with the keys and the pointer a
// player uses: the chart's free pointer, the journey in the cockpit, the arrival, the probe and
// the page it brings, the scan, talking as the only trading, and leaving a talk for the cockpit.
#include "formats/modern/png.h"
#include "games/common/campaign/campaign_view_adapter.h"
#include "games/common/screens/chart_screen.h"
#include "games/common/screens/screens.h"
#include "games/long_ebb/tests/long_ebb_play.h"

#include <algorithm>
#include <cstddef>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <gtest/gtest.h>
#include <string>

namespace {

using namespace starspeed;
using namespace long_ebb_tests;

/// Writes the picture as `name`.png into the folder LONG_EBB_SHOTS names, if the environment names
/// one: the tests keep no picture otherwise.
void keep(const content::image& image, const std::string& name) {
    const char* const folder = std::getenv("LONG_EBB_SHOTS");
    if (!folder)
        return;
    const auto png = formats::encode_png(image);
    if (!png)
        return;
    std::ofstream out(std::filesystem::path(folder) / (name + ".png"), std::ios::binary);
    out.write(reinterpret_cast<const char*>(png->data()),
              static_cast<std::streamsize>(png->size()));
}

/// Moves the pointer to a place of the screen and lets the screen see it.
void point_at(play& game, int x, int y) {
    game.walk->feed({input::input_event::kind::pointer, {}, false, x, y});
    game.walk->run_ticks(2);
}

/// Presses and lets go of the left button of the mouse where the pointer is.
void click(play& game) {
    game.walk->feed(key("mouse:left", true));
    game.walk->run_ticks(1);
    game.walk->feed(key("mouse:left", false));
    game.walk->run_ticks(2);
}

/// The chart on top of the screens, if it is.
games::screens::starmap_screen* chart_of(play& game) {
    return dynamic_cast<games::screens::starmap_screen*>(game.run.session->screens().top());
}

/// Moves the pointer onto the system at `index` (a little off its middle).
void over_system(play& game, int index) {
    const auto* const map = chart_of(game);
    ASSERT_NE(map, nullptr);
    const auto at = map->shown_at(game.system(index));
    ASSERT_TRUE(at);
    point_at(game, map->places().view.x + at->x + 9, map->places().view.y + at->y + 7);
}

} // namespace

TEST(long_ebb_flow, the_chart_has_a_free_pointer_that_marks_and_describes_the_system_under_it) {
    SKIP_WITHOUT_LARGE_FILES();
    play game("starspeed_long_ebb_flow_pointer");
    ASSERT_TRUE(game.begin());
    auto* const map = chart_of(game);
    ASSERT_NE(map, nullptr);
    EXPECT_TRUE(map->roams()) << "the pointer roams the whole of the map";
    EXPECT_FALSE(map->captures_mouse()) << "the pointer is free, not steering the view";
    // Nowhere near a system, nothing is marked and there is no tip.
    point_at(game, 1700, 1000);
    EXPECT_FALSE(map->hovered());
    EXPECT_TRUE(map->tip().empty());
    // Over each system in turn it is marked, and the tip gives its name, how far it is and what the
    // journey takes in fuel.
    for (int index = 1; index < 7; ++index) {
        over_system(game, index);
        ASSERT_TRUE(map->hovered()) << index;
        EXPECT_EQ(map->hovered().value(), static_cast<std::size_t>(index));
        const auto tip = map->tip();
        EXPECT_NE(tip.find(game.info(index).name), std::string::npos) << tip;
        EXPECT_NE(tip.find("Distance: "), std::string::npos) << tip;
        EXPECT_NE(tip.find("Fuel to cross: "), std::string::npos) << tip;
    }
    over_system(game, 3);
    keep(game.walk->picture(), "chart_pointer_hover");
}

TEST(long_ebb_flow, a_click_chooses_the_system_under_the_pointer_and_a_second_click_goes) {
    SKIP_WITHOUT_LARGE_FILES();
    play game("starspeed_long_ebb_flow_click");
    ASSERT_TRUE(game.begin());
    auto* const map = chart_of(game);
    ASSERT_NE(map, nullptr);
    over_system(game, 2);
    const auto before = map->selected();
    ASSERT_NE(before, game.system(2));
    // (The pointer alone chooses nothing.)
    EXPECT_EQ(map->selected(), before);
    click(game);
    EXPECT_EQ(map->selected(), game.system(2)) << "a click chooses it";
    EXPECT_EQ(game.walk->screen_name(), "chart") << "and does not go";
    keep(game.walk->picture(), "chart_pointer_chosen");
    // A click away from every system changes nothing.
    point_at(game, 1700, 1000);
    EXPECT_FALSE(map->hovered());
    click(game);
    EXPECT_EQ(map->selected(), game.system(2));
    EXPECT_EQ(game.walk->screen_name(), "chart");
    // A second click on the chosen system sets out.
    over_system(game, 2);
    click(game);
    EXPECT_NE(game.walk->screen_name(), "chart") << "a second click goes";
    EXPECT_EQ(game.walk->screen_name(), "cockpit") << "the journey is shown from the cockpit";
}

TEST(long_ebb_flow, the_keys_choose_and_go_as_before_the_pointer_was_free) {
    SKIP_WITHOUT_LARGE_FILES();
    play game("starspeed_long_ebb_flow_keys");
    ASSERT_TRUE(game.begin());
    auto* const map = chart_of(game);
    ASSERT_NE(map, nullptr);
    const auto first = map->selected();
    ASSERT_TRUE(press(*game.walk, "key:right"));
    EXPECT_NE(map->selected(), first) << "an arrow chooses the next system";
    ASSERT_TRUE(press(*game.walk, "key:left"));
    EXPECT_EQ(map->selected(), first);
    ASSERT_TRUE(press(*game.walk, "key:right"));
    ASSERT_TRUE(press(*game.walk, "key:return"));
    EXPECT_NE(game.walk->screen_name(), "chart") << "Enter goes";
}

namespace {

/// The cockpit on top of the screens, if it is.
games::screens::combat_screen* cockpit_of(play& game) {
    return dynamic_cast<games::screens::combat_screen*>(game.run.session->screens().top());
}

/// Chooses a system on the chart with the pointer and sets out with two clicks.
void set_out_by_clicks(play& game, int index) {
    over_system(game, index);
    click(game);
    click(game);
}

} // namespace

TEST(long_ebb_flow, the_stars_streak_only_at_light_speed_between_the_systems) {
    SKIP_WITHOUT_LARGE_FILES();
    play game("starspeed_long_ebb_flow_streaks");
    ASSERT_TRUE(game.begin());
    // In a system, at the ship's own speed, the stars are all but points.
    auto still = game.run.game->make_named("cockpit", {});
    auto* const idle = dynamic_cast<games::screens::combat_screen*>(still.get());
    ASSERT_NE(idle, nullptr);
    EXPECT_LE(idle->streak_percent(), 10);
    // Between the systems the drive spins up: the streaks lengthen with the ship's speed to the
    // whole push.
    set_out_by_clicks(game, 2);
    auto* const drive = cockpit_of(game);
    ASSERT_NE(drive, nullptr);
    ASSERT_TRUE(drive->driving());
    const int first = drive->streak_percent();
    EXPECT_LE(first, 40) << "the drive begins slowly";
    int most = first, last = first;
    for (int tick = 0; tick < 400 && cockpit_of(game) == drive && drive->driving(); tick += 2) {
        game.walk->run_ticks(2);
        if (cockpit_of(game) != drive || !drive->driving())
            break;
        EXPECT_GE(drive->streak_percent(), last)
            << "the streaks only lengthen as the drive spins up";
        last = drive->streak_percent();
        most = std::max(most, last);
        if (tick == 56)
            keep(game.walk->picture(), "cockpit_drive_spinning_up");
    }
    EXPECT_EQ(most, 100) << "at light speed the whole push is drawn";
}
