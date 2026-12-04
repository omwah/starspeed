// What the owner met on playing The Long Ebb, each reproduced with the keys a player presses: a
// highlighted choice in a talk keeps its words, a place the tug has not been to shows only where it
// lies, flying from a page of a system opens the cockpit, the page has no line for looking at the
// ship, and Escape on the chart goes to the cockpit and not to the main menu.
#include "formats/modern/png.h"
#include "games/common/campaign/campaign_view_adapter.h"
#include "games/common/screens/screens.h"
#include "games/long_ebb/tests/long_ebb_play.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <gtest/gtest.h>
#include <string>

namespace {

using namespace starspeed;
using namespace long_ebb_tests;

/// Writes the picture as `name`.png into the folder the environment names (LONG_EBB_SHOTS), if it
/// names one: the tests keep no picture otherwise.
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

/// The colour of a pixel of the picture, as 0xRRGGBB.
std::uint32_t colour_at(const content::image& image, int x, int y) {
    const auto at = static_cast<std::size_t>(y) * static_cast<std::size_t>(image.width) +
                    static_cast<std::size_t>(x);
    if (image.format == content::pixel_format::rgba8) {
        const auto* p = &image.pixels[at * 4];
        return (std::uint32_t(p[0]) << 16) | (std::uint32_t(p[1]) << 8) | p[2];
    }
    const auto c = image.pal->colors[image.pixels[at]];
    return (std::uint32_t(c.r) << 16) | (std::uint32_t(c.g) << 8) | c.b;
}

/// How many pixels of a rectangle of the picture are of one colour.
int pixels_of(const content::image& image, std::uint32_t colour, int left, int top, int right,
              int bottom) {
    int count = 0;
    for (int y = top; y < bottom && y < image.height; ++y)
        for (int x = left; x < right && x < image.width; ++x)
            count += colour_at(image, x, y) == colour;
    return count;
}

/// Moves the pointer to a place of the screen.
void point_at(play& game, int x, int y) {
    game.walk->feed({input::input_event::kind::pointer, {}, false, x, y});
    game.walk->run_ticks(2);
}

} // namespace

/// How many pixels of a rectangle are near white, as the words of the talk's labels are.
int white_pixels(const content::image& image, int left, int top, int right, int bottom) {
    int count = 0;
    for (int y = top; y < bottom && y < image.height; ++y)
        for (int x = left; x < right && x < image.width; ++x) {
            const auto c = colour_at(image, x, y);
            count += ((c >> 16) & 255) > 200 && ((c >> 8) & 255) > 200 && (c & 255) > 200;
        }
    return count;
}

/// Lights the place `place` of the talk's layout with the pointer, and gives how many white pixels
/// its words have then (the rectangle is kept in `where`).
int words_lit(play& game, std::size_t place, const std::string& shot) {
    const auto layout = json_of("layouts/talk.json");
    const auto& area = layout.at("places")[place];
    const int left = area.at("left"), top = area.at("top");
    const int right = area.at("right"), bottom = area.at("bottom");
    point_at(game, 0, 0);
    game.walk->picture();
    point_at(game, (left + right) / 2, (top + bottom) / 2);
    const auto& lit = game.walk->picture();
    keep(lit, shot);
    return white_pixels(lit, left, top, right, bottom);
}

TEST(long_ebb_playtest, a_highlighted_choice_or_button_in_a_talk_keeps_its_words) {
    SKIP_WITHOUT_LARGE_FILES();
    play game("starspeed_long_ebb_playtest_highlight");
    ASSERT_TRUE(game.begin());
    ASSERT_NE(game.talk_with(2), nullptr);
    // (A button at the right: "Go on".)
    EXPECT_GE(words_lit(game, 7, "talk_button_highlighted"), 60) << "the lit button has its words";
    // (Then a line of the left-hand list.)
    for (int step = 0; step < 6 && game.talk()->runner().lines().empty(); ++step)
        ASSERT_TRUE(game.say("Go on"));
    ASSERT_FALSE(game.talk()->runner().lines().empty()) << "the talk offers lines to say";
    EXPECT_GE(words_lit(game, 2, "talk_choice_highlighted"), 60) << "the lit line has its words";
}

namespace {

/// The page of a system on top of the screens, if one is.
games::screens::system_screen* page_of(play& game) {
    return dynamic_cast<games::screens::system_screen*>(game.run.session->screens().top());
}

/// How many pixels of the picture's rectangle are bright enough to read on the dark ground.
int lit_pixels(const content::image& image, int left, int top, int right, int bottom) {
    int lit = 0;
    for (int y = std::max(top, 0); y < std::min(bottom, image.height); ++y)
        for (int x = std::max(left, 0); x < std::min(right, image.width); ++x) {
            const auto c = colour_at(image, x, y);
            lit += std::max({(c >> 16) & 255, (c >> 8) & 255, c & 255}) > 100;
        }
    return lit;
}

/// What the page tells of the system's owner and kind (the two lines under the name) inside its
/// frame, and of its deposits: nothing of either is on the page of a place not yet visited.
int owner_of(const content::image& image) {
    return lit_pixels(image, 100, 150, 880, 240);
}
int deposits_of(const content::image& image) {
    return lit_pixels(image, 100, 300, 880, 580);
}

/// Opens the page of a system by itself, as a game that is loaded may have it.
games::screens::system_screen* open_page(play& game, int index) {
    games::hooks::screen_args args;
    args.system = game.system(index);
    auto page = game.run.game->make_named("system_view", args);
    auto* const shown = dynamic_cast<games::screens::system_screen*>(page.get());
    if (shown) {
        game.run.session->screens().push(std::move(page));
        game.walk->run_ticks(2);
    }
    return shown;
}

} // namespace

TEST(long_ebb_playtest, a_place_not_yet_visited_shows_only_where_it_lies_and_has_no_talk_or_trade) {
    SKIP_WITHOUT_LARGE_FILES();
    play game("starspeed_long_ebb_playtest_unvisited");
    ASSERT_TRUE(game.begin());
    // (Harbour, where the tug starts, is known; Margin is not.)
    EXPECT_NE(game.info(0).trailer[1], 0);
    ASSERT_EQ(game.info(1).trailer[1], 0);
    ASSERT_NE(open_page(game, 1), nullptr);
    const auto& hidden = game.walk->picture();
    EXPECT_EQ(owner_of(hidden), 0) << "no owner or kind is given";
    EXPECT_EQ(deposits_of(hidden), 0) << "no deposits are given";
    EXPECT_GE(lit_pixels(hidden, 100, 560, 880, 640), 200) << "the not-yet-surveyed word is";
    keep(hidden, "system_before_travel");
    // Nothing of what is there can be reached with the keys: the cursor stays on the leaving
    // line, the only one there is, whichever way it is moved.
    for (const char* code : {"key:up", "key:up", "key:down", "key:down", "key:down", "key:up"}) {
        ASSERT_TRUE(press(*game.walk, code));
        ASSERT_NE(page_of(game), nullptr);
        EXPECT_EQ(page_of(game)->chosen_action(), 5) << code;
    }
    // (Return on the line it is on takes no talk, trade or ship page.)
    ASSERT_TRUE(press(*game.walk, "key:return"));
    EXPECT_NE(game.walk->screen_name(), "talk");
    EXPECT_NE(game.walk->screen_name(), "trade");
    EXPECT_NE(game.walk->screen_name(), "ship_view");
    while (page_of(game) || game.walk->screen_name() == "cockpit")
        game.run.session->screens().pop();
    // The tug flies there: the page then shows what is there, and its talk is open.
    game.walk->run_ticks(2);
    ASSERT_TRUE(game.fly_to(1));
    EXPECT_NE(game.info(1).trailer[1], 0) << "arriving marks the place as visited";
    EXPECT_EQ(game.walk->screen_name(), "cockpit") << "the arrival opens no page";
    ASSERT_TRUE(game.probe());
    ASSERT_NE(page_of(game), nullptr);
    game.walk->run_ticks(2);
    const auto& known = game.walk->picture();
    EXPECT_GE(owner_of(known), 200) << "the owner and kind are shown once the tug has been";
    EXPECT_EQ(game.info(1).trailer[2], 0) << "the deposits wait for a scan";
    ASSERT_TRUE(press(*game.walk, "key:escape"));
    game.walk->run_ticks(10);
    ASSERT_TRUE(game.probe());
    EXPECT_NE(game.info(1).trailer[2], 0) << "a second probe scans";
    game.walk->run_ticks(2);
    const auto& scanned = game.walk->picture();
    keep(scanned, "system_after_travel");
    EXPECT_GE(deposits_of(scanned), 200) << "and the deposits after a second probe";
    EXPECT_EQ(page_of(game)->chosen_line(), 0) << "the page opens on the talk line";
    ASSERT_TRUE(press(*game.walk, "key:return"));
    EXPECT_NE(game.talk(), nullptr) << "the talk opens from the page of a place that was visited";
}

TEST(long_ebb_playtest, a_page_of_a_system_has_talk_mine_and_leave_and_leaving_opens_the_cockpit) {
    SKIP_WITHOUT_LARGE_FILES();
    play game("starspeed_long_ebb_playtest_fly");
    ASSERT_TRUE(game.begin());
    ASSERT_TRUE(game.fly_to(1));
    ASSERT_TRUE(game.scan_here());
    ASSERT_NE(page_of(game), nullptr);
    // Three lines: talk, mine and leave (there is no trade, fly or ship line: the ship is flown
    // from the cockpit, and goods change hands in the talk).
    for (int step = 0; step < 2; ++step)
        ASSERT_TRUE(press(*game.walk, "key:down"));
    EXPECT_EQ(page_of(game)->chosen_action(), 5);
    ASSERT_TRUE(press(*game.walk, "key:down"));
    EXPECT_EQ(page_of(game)->chosen_action(), 0) << "the cursor goes round after the third line";
    ASSERT_TRUE(press(*game.walk, "key:up"));
    ASSERT_EQ(page_of(game)->chosen_action(), 5);
    ASSERT_TRUE(press(*game.walk, "key:return"));
    game.walk->run_ticks(10);
    // (It is the cockpit, with the ship in it, and not a flight view with nothing in it.)
    EXPECT_EQ(game.walk->screen_name(), "cockpit");
    const auto& cockpit = game.walk->picture();
    keep(cockpit, "cockpit_after_fly");
    EXPECT_GE(lit_pixels(cockpit, 0, 700, 1920, 1080), 20000) << "the cockpit's panel is drawn";
    // From the cockpit the chart is a key away, and Escape on it comes back.
    ASSERT_TRUE(press(*game.walk, "key:n"));
    EXPECT_EQ(game.walk->screen_name(), "chart");
    ASSERT_TRUE(press(*game.walk, "key:escape"));
    EXPECT_EQ(game.walk->screen_name(), "cockpit");
}

TEST(long_ebb_playtest, escape_on_the_chart_goes_to_the_cockpit_and_the_pause_menu_has_the_rest) {
    SKIP_WITHOUT_LARGE_FILES();
    play game("starspeed_long_ebb_playtest_escape");
    ASSERT_TRUE(game.begin());
    ASSERT_EQ(game.walk->screen_name(), "chart");
    ASSERT_TRUE(press(*game.walk, "key:escape"));
    game.walk->run_ticks(10);
    EXPECT_EQ(game.walk->screen_name(), "cockpit") << "not the main menu";
    // Escape in the cockpit is the pause menu, which has the Log and the program's lines.
    ASSERT_TRUE(press(*game.walk, "key:escape"));
    game.walk->run_ticks(10);
    EXPECT_EQ(game.walk->screen_name(), "pause_menu");
    keep(game.walk->picture(), "pause_from_cockpit");
    auto view = game.view();
    auto lines = game.service<games::hooks::menu_lines>().below(view, "pause_menu");
    std::string seen;
    for (auto& line : lines)
        seen += line.item.label + "|";
    EXPECT_NE(seen.find("Log|"), std::string::npos) << seen;
}

TEST(long_ebb_playtest,
     flying_from_the_page_of_a_place_not_reached_opens_the_cockpit_where_the_tug_is) {
    SKIP_WITHOUT_LARGE_FILES();
    play game("starspeed_long_ebb_playtest_fly_remote");
    ASSERT_TRUE(game.begin());
    // (Harbour, where the tug lies, is system 0; the page of system 1 is open, as a saved page is.)
    ASSERT_EQ(game.run.game->world().get<games::location>(game.player()).system, game.system(0));
    const auto cockpit = game.run.game->raise_flow_event("fly", game.system(1));
    const auto* const flight = dynamic_cast<games::screens::combat_screen*>(cockpit.get());
    ASSERT_NE(flight, nullptr) << "flying opens the cockpit";
    EXPECT_EQ(flight->sim().status().system_number, game.info(0).index)
        << "the cockpit is at the tug's system, not at the page's";
}

namespace {

/// How many separate bands of lit rows the picture has between two heights, inside the columns
/// from `left` to `right` (the words of a prompt, the frame's sides being outside them).
int bands_of_text(const content::image& image, int left, int right, int top, int bottom) {
    int bands = 0;
    bool in_band = false;
    const auto ground = colour_at(image, left, top);
    for (int y = top; y < bottom; ++y) {
        bool lit = false;
        for (int x = left; x < right && !lit; ++x)
            lit = colour_at(image, x, y) != ground;
        bands += lit && !in_band;
        in_band = lit;
    }
    return bands;
}

} // namespace

TEST(long_ebb_playtest, the_two_lines_of_the_main_menu_prompt_do_not_run_into_each_other) {
    SKIP_WITHOUT_LARGE_FILES();
    play game("starspeed_long_ebb_playtest_prompts");
    ASSERT_TRUE(game.begin());
    ASSERT_TRUE(press(*game.walk, "key:escape"));
    game.walk->run_ticks(10);
    ASSERT_TRUE(press(*game.walk, "key:escape"));
    game.walk->run_ticks(10);
    ASSERT_EQ(game.walk->screen_name(), "pause_menu");
    // (Resume, Save game, Load game, Settings, then Main menu.)
    for (int i = 0; i < 4; ++i)
        ASSERT_TRUE(press(*game.walk, "key:down"));
    ASSERT_TRUE(press(*game.walk, "key:return"));
    game.walk->run_ticks(10);
    const auto& asked = game.walk->picture();
    keep(asked, "prompt_main_menu");
    // The words stand in the middle of the screen between the frame's sides: a gap of rows
    // without ink lies between the heading and the line under it.
    const int middle = asked.width / 2, half = asked.height / 2;
    EXPECT_EQ(bands_of_text(asked, middle - 200, middle + 200, half - 55, half + 55), 2)
        << "two lines of words with room between them";
}
