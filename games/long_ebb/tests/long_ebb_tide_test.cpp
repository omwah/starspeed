// The Ebb's stages as the player meets them: the L key that opens the Log, the systems that are
// close to drowning, stranded or under the tide, the jumps that are refused, the warnings the
// console gives and the marks the star chart carries.
#include "formats/modern/png.h"
#include "games/common/hooks/world_events.h"
#include "games/common/screens/chart_screen.h"
#include "games/common/screens/mod_page.h"
#include "games/common/screens/screens.h"
#include "games/long_ebb/long_ebb_story.h"
#include "games/long_ebb/tests/long_ebb_play.h"
#include "wide/formats/png_read.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <gtest/gtest.h>
#include <map>
#include <regex>
#include <sstream>
#include <string>
#include <vector>

namespace {

using namespace starspeed;
using namespace long_ebb_tests;
namespace story = games::long_ebb::story;

/// The words of the game's rules: the places the story reads (`content/screen_words.json`).
const std::vector<std::string>& rule_words() {
    static const auto words = [] {
        std::vector<std::string> out;
        for (const auto& word : json_of("content/screen_words.json").at("rules"))
            out.push_back(word.get<std::string>());
        return out;
    }();
    return words;
}
// (Place 1, the warning with one day left, is not read here.)
constexpr std::size_t close_at = 0, stranded_warning_at = 2, stranded_at = 3, enveloped_at = 4,
                      too_late_at = 5;

/// A word of the rules with its number put in.
std::string said(std::size_t place, int number = 0) {
    std::string text = rule_words().at(place);
    if (const auto at = text.find("%d"); at != std::string::npos)
        text.replace(at, 2, std::to_string(number));
    return text;
}

/// The harbour is system 0, Margin 1 and Lowwater 6; Lowwater drowns on day 16, Margin on day 30.
constexpr int harbour = 0, margin = 1, lowwater = 6;

/// The day of the game, set as a saved game would hold it.
void set_day(play& game, int day) {
    game.vars()["mod.long-ebb.day"] = day;
}

/// Puts the tug at a system (the tide is told, as an arrival tells it).
void put_tug_at(play& game, int index) {
    game.run.game->world().get<games::location>(game.player()).system = game.system(index);
    auto view = game.view();
    game.service<games::hooks::world_events>().arrived(view, game.system(index));
}

/// The chart opened over what is on top, its cursor put on system `index`, and the drive pressed:
/// the line it gives in its bar when it refuses, or empty when the journey began (and what the
/// screen on top is called then).
std::string drive_from_the_chart(play& game, int index, std::string* screen = nullptr) {
    auto chart = game.run.game->make_named("chart", {});
    auto* const map = dynamic_cast<games::screens::starmap_screen*>(chart.get());
    if (!map)
        return "no chart";
    game.run.session->screens().push(std::move(chart));
    game.walk->run_ticks(2);
    if (!map->select(game.system(index)))
        return "not on the chart";
    press(*game.walk, "key:return");
    game.walk->run_ticks(2);
    if (screen)
        *screen = std::string(game.walk->screen_name());
    if (game.walk->screen_name() != "chart")
        return {};
    auto* const top =
        dynamic_cast<games::screens::starmap_screen*>(game.run.session->screens().top());
    const std::string status = top ? top->status() : std::string("no chart on top");
    game.run.session->screens().pop();
    game.walk->run_ticks(2);
    return status;
}

/// Writes the picture as `name`.png into the folder LONG_EBB_SHOTS names, if it names one.
void keep(const content::image& image, const std::string& name) {
    const char* const folder = std::getenv("LONG_EBB_SHOTS");
    if (!folder)
        return;
    if (const auto png = formats::encode_png(image)) {
        std::ofstream out(std::filesystem::path(folder) / (name + ".png"), std::ios::binary);
        out.write(reinterpret_cast<const char*>(png->data()),
                  static_cast<std::streamsize>(png->size()));
    }
}

/// The colour (0xRRGGBB) of a pixel of the picture.
std::uint32_t colour_at(const content::image& image, int x, int y) {
    const auto at = static_cast<std::size_t>(y) * static_cast<std::size_t>(image.width) +
                    static_cast<std::size_t>(x);
    if (image.format == content::pixel_format::rgba8) {
        const auto* p = &image.pixels[at * 4];
        return (std::uint32_t(p[0]) << 16) | (std::uint32_t(p[1]) << 8) | p[2];
    }
    const auto& e = image.pal->colors[image.pixels[at]];
    return (std::uint32_t(e.r) << 16) | (std::uint32_t(e.g) << 8) | e.b;
}

/// The number of pixels of a colour (0xRRGGBB) in a rectangle of the picture.
int pixels_of(const content::image& image, std::uint32_t colour, int left, int top, int right,
              int bottom) {
    int count = 0;
    for (int y = top; y < bottom && y < image.height; ++y)
        for (int x = left; x < right && x < image.width; ++x)
            count += colour_at(image, x, y) == colour;
    return count;
}

// ------------------------------------------------------------------ the stages

TEST(long_ebb_tide, a_system_is_clear_then_approaching_then_stranded_then_drowned_by_the_day) {
    using stage = story::tide_stage;
    // Lowwater drowns on day 16: ten days to warn, one day of grace.
    EXPECT_EQ(story::tide_of(5, 16).stage, stage::clear);
    EXPECT_EQ(story::tide_of(6, 16), (story::tide_standing{stage::approaching, 10}));
    EXPECT_EQ(story::tide_of(14, 16), (story::tide_standing{stage::approaching, 2}));
    EXPECT_EQ(story::tide_of(15, 16), (story::tide_standing{stage::stranded, 1}));
    EXPECT_EQ(story::tide_of(16, 16).stage, stage::drowned);
    EXPECT_EQ(story::tide_of(39, 16).stage, stage::drowned);
    // A system that does not drown is clear on any day.
    EXPECT_EQ(story::tide_of(0, 0).stage, stage::clear);
    EXPECT_EQ(story::tide_of(40, 0).stage, stage::clear);
}

TEST(long_ebb_tide, the_numbers_of_the_stages_are_the_scripts) {
    std::map<std::string, int> numbers;
    static const std::regex line(R"(^\s*([a-z_]+)\s*=\s*(-?[0-9]+),?\s*$)");
    std::istringstream in(text_of("numbers.lua"));
    for (std::string l; std::getline(in, l);)
        if (std::smatch found; std::regex_match(l, found, line))
            numbers[found[1]] = std::stoi(found[2]);
    EXPECT_EQ(numbers.at("tide_warning_days"), story::tide_warning_days);
    EXPECT_EQ(numbers.at("tide_grace_days"), story::tide_grace_days);
    EXPECT_EQ(numbers.at("days_a_leg"), story::days_a_leg);
}

TEST(long_ebb_tide, the_words_of_the_stages_are_there_in_ascii_and_fit_a_console_line) {
    // (The ten of the Ebb's stages, the three of the loans that come aboard, the late arrival's,
    // then the hail buoys', the Warden's Gunner's, the hull mended and the Wingman won.)
    ASSERT_EQ(rule_words().size(), 18u);
    for (const auto& word : rule_words()) {
        EXPECT_LE(word.size(), 50u) << word;
        EXPECT_TRUE(std::all_of(word.begin(), word.end(), [](unsigned char c) {
            return c >= 32 && c < 127;
        })) << word;
    }
    EXPECT_NE(rule_words().at(close_at).find("%d"), std::string::npos);
}

// ------------------------------------------------------------------ the jump is refused

TEST(long_ebb_tide, a_jump_into_a_system_that_has_drowned_is_refused_and_nothing_is_spent) {
    SKIP_WITHOUT_LARGE_FILES();
    play game("starspeed_long_ebb_tide_enveloped");
    ASSERT_TRUE(game.begin());
    set_day(game, 16);
    put_tug_at(game, harbour);
    ASSERT_TRUE(game.drowned(lowwater));
    const int fuel = game.fuel();
    std::string screen;
    EXPECT_EQ(drive_from_the_chart(game, lowwater, &screen), said(enveloped_at));
    EXPECT_EQ(screen, "chart") << "the chart stays";
    EXPECT_EQ(game.var("mod.long-ebb.day"), 16);
    EXPECT_EQ(game.fuel(), fuel);
    EXPECT_EQ(game.run.game->world().get<games::location>(game.player()).system,
              game.system(harbour));
    // (A system that has not drowned is flown to as ever.)
    EXPECT_EQ(drive_from_the_chart(game, margin, &screen), "");
    EXPECT_NE(screen, "chart");
}

TEST(long_ebb_tide, a_jump_that_would_end_after_the_day_a_system_drowns_is_refused_too) {
    SKIP_WITHOUT_LARGE_FILES();
    play game("starspeed_long_ebb_tide_too_late");
    ASSERT_TRUE(game.begin());
    // Harbour to Lowwater is two legs, four days: from day 12 it would arrive on day 16.
    set_day(game, 12);
    EXPECT_EQ(drive_from_the_chart(game, lowwater), said(too_late_at));
    set_day(game, 10);
    std::string screen;
    EXPECT_EQ(drive_from_the_chart(game, lowwater, &screen), "") << "day 14 is in time";
    EXPECT_NE(screen, "chart");
}

TEST(long_ebb_tide, the_refusal_comes_from_the_cockpit_drive_too) {
    SKIP_WITHOUT_LARGE_FILES();
    play game("starspeed_long_ebb_tide_cockpit_drive");
    ASSERT_TRUE(game.begin());
    set_day(game, 16);
    put_tug_at(game, harbour);
    game.vars()["chart.selected"] = lowwater + 1; // (the cursor the drive key goes by)
    ASSERT_TRUE(press(*game.walk, "key:escape"));
    game.walk->run_ticks(30);
    ASSERT_EQ(game.walk->screen_name(), "cockpit");
    ASSERT_TRUE(press(*game.walk, "key:j"));
    const auto* const cockpit =
        dynamic_cast<games::screens::combat_screen*>(game.run.session->screens().top());
    ASSERT_NE(cockpit, nullptr);
    EXPECT_EQ(cockpit->banner(), said(enveloped_at));
    EXPECT_EQ(game.walk->screen_name(), "cockpit") << "no journey began";
}

// ------------------------------------------------------------------ approaching

TEST(long_ebb_tide,
     a_tug_arriving_while_the_ebb_is_close_is_warned_and_is_warned_again_as_it_stays) {
    SKIP_WITHOUT_LARGE_FILES();
    play game("starspeed_long_ebb_tide_warning");
    ASSERT_TRUE(game.begin());
    set_day(game, 2);
    ASSERT_TRUE(game.fly_to(lowwater));
    ASSERT_EQ(game.var("mod.long-ebb.day"), 6) << "two legs";
    const auto* const cockpit =
        dynamic_cast<games::screens::combat_screen*>(game.run.session->screens().top());
    ASSERT_NE(cockpit, nullptr);
    EXPECT_EQ(cockpit->banner(), said(close_at, 10));
    EXPECT_EQ(game.var(story::stage_here_variable), 1);
    EXPECT_EQ(game.var(story::days_here_variable), 10);
    // Something else is said, and the warning comes again within half a minute.
    ASSERT_TRUE(press_with(*game.walk, "key:left_alt", "key:h"));
    EXPECT_NE(cockpit->banner(), said(close_at, 10)) << "the console said something else";
    game.walk->run_ticks(70 * 25);
    EXPECT_EQ(cockpit->banner(), said(close_at, 10));
    // The Log says so too.
    const auto lines = game.log_lines();
    EXPECT_NE(std::find(lines.begin(), lines.end(), "The Ebb is near: 10 days left here."),
              lines.end());
}

TEST(long_ebb_tide, a_cockpit_that_opens_a_fight_keeps_its_opening_line_and_is_not_warned) {
    SKIP_WITHOUT_LARGE_FILES();
    play game("starspeed_long_ebb_tide_warning_fleet");
    ASSERT_TRUE(game.begin());
    set_day(game, 22);
    ASSERT_TRUE(game.fly_to(margin)); // (the people's ships meet the tug there)
    ASSERT_GT(game.var(story::days_here_variable), 0) << "the Ebb is close at Margin";
    const auto* const cockpit =
        dynamic_cast<games::screens::combat_screen*>(game.run.session->screens().top());
    ASSERT_NE(cockpit, nullptr);
    EXPECT_NE(cockpit->banner(), said(close_at, static_cast<int>(game.var(story::days_here_variable))))
        << "the warning does not take the place of the fight's line";
    EXPECT_EQ(game.var(story::stage_here_variable), 1) << "the Log still has it";
}

TEST(long_ebb_tide, a_system_far_from_its_day_gives_no_warning_and_the_log_says_nothing) {
    SKIP_WITHOUT_LARGE_FILES();
    play game("starspeed_long_ebb_tide_no_warning");
    ASSERT_TRUE(game.begin());
    ASSERT_TRUE(game.fly_to(margin));
    EXPECT_EQ(game.var(story::stage_here_variable), 0);
    auto view = game.view();
    EXPECT_EQ(story::warning_at(view, game.system(margin)), "");
    for (const auto& line : game.log_lines())
        EXPECT_EQ(line.find("The Ebb is close"), std::string::npos) << line;
}

// ------------------------------------------------------------------ stranded

TEST(long_ebb_tide, a_tug_in_a_system_on_the_day_of_grace_is_stranded_and_the_drive_is_refused) {
    SKIP_WITHOUT_LARGE_FILES();
    play game("starspeed_long_ebb_tide_stranded");
    ASSERT_TRUE(game.begin());
    set_day(game, 15);
    put_tug_at(game, lowwater);
    EXPECT_EQ(game.var(story::stage_here_variable), 2);
    // The chart refuses, the cockpit's drive refuses, and the console warns as the cockpit opens.
    EXPECT_EQ(drive_from_the_chart(game, margin), said(stranded_at));
    {
        auto view = game.view();
        EXPECT_EQ(story::warning_at(view, game.system(lowwater)), said(stranded_warning_at));
    }
    game.vars()["chart.selected"] = margin + 1;
    ASSERT_TRUE(press(*game.walk, "key:escape"));
    game.walk->run_ticks(30);
    ASSERT_TRUE(press(*game.walk, "key:j"));
    const auto* const cockpit =
        dynamic_cast<games::screens::combat_screen*>(game.run.session->screens().top());
    ASSERT_NE(cockpit, nullptr);
    EXPECT_EQ(cockpit->banner(), said(stranded_at));
    // The Log says it too.
    const auto lines = game.log_lines();
    EXPECT_NE(std::find(lines.begin(), lines.end(), "The Ebb has stilled your drive."),
              lines.end());
    // The end is the game's own: the pod brings the tug home on the last day.
    auto view = game.view();
    game.service<games::hooks::world_events>().ship_lost(view);
    EXPECT_EQ(game.var(story::ended_by_variable), static_cast<int>(story::ended_by::lost));
}

TEST(long_ebb_tide, a_tug_at_a_system_the_day_has_drowned_is_stranded_too) {
    SKIP_WITHOUT_LARGE_FILES();
    play game("starspeed_long_ebb_tide_drowned_here");
    ASSERT_TRUE(game.begin());
    set_day(game, 17);
    put_tug_at(game, lowwater);
    EXPECT_EQ(drive_from_the_chart(game, margin), said(stranded_at));
}

// ------------------------------------------------------------------ the days of a saved game

TEST(long_ebb_tide, the_stages_go_by_the_day_a_saved_game_holds) {
    SKIP_WITHOUT_LARGE_FILES();
    play game("starspeed_long_ebb_tide_saved");
    ASSERT_TRUE(game.begin());
    set_day(game, 12);
    const auto file = game.run.game->save_file_named("tide_day_twelve");
    ASSERT_TRUE(game.run.game->save_to(file));
    set_day(game, 0);
    EXPECT_EQ(drive_from_the_chart(game, lowwater, nullptr).empty(), true) << "day 0: in time";
    // (That journey was flown: back to the chart's start by loading the day-twelve game.)
    auto loaded = game.run.game->load_from(file);
    ASSERT_TRUE(loaded);
    ASSERT_EQ(game.var("mod.long-ebb.day"), 12);
    EXPECT_EQ(drive_from_the_chart(game, lowwater), said(too_late_at)) << "day 12 is too late";
    auto view = game.view();
    const auto marks = story::chart_marks(view);
    bool found = false;
    for (const auto& mark : marks.marks)
        if (mark.system == game.system(lowwater)) {
            found = true;
            EXPECT_EQ(mark.text, "") << "the chart does not write the days: the Log does";
            EXPECT_GT(mark.ring, 0);
        }
    EXPECT_TRUE(found);
    std::filesystem::remove(file);
}

// ------------------------------------------------------------------ the chart

TEST(long_ebb_tide, the_chart_marks_the_systems_the_ebb_is_close_to_and_those_it_has_drowned) {
    SKIP_WITHOUT_LARGE_FILES();
    play game("starspeed_long_ebb_tide_marks");
    ASSERT_TRUE(game.begin());
    auto view = game.view();
    const auto mark_of = [&](const games::screens::chart_overlay& marks, int index) {
        for (const auto& mark : marks.marks)
            if (mark.system == game.system(index))
                return mark;
        return games::screens::chart_mark{};
    };
    // Day 0: nothing is close and nobody has said which suns drown: no mark, no tide.
    EXPECT_EQ(story::chart_marks(view), games::screens::chart_overlay{});
    // Day 6: Lowwater has ten days; Margin is far off.
    set_day(game, 6);
    auto marks = story::chart_marks(view);
    EXPECT_EQ(mark_of(marks, lowwater).text, "");
    EXPECT_GT(mark_of(marks, lowwater).ring, 0);
    EXPECT_EQ(mark_of(marks, margin).text, "");
    EXPECT_EQ(marks.tide, 15) << "six days of forty";
    // The Vellid have told the days: the chart still writes none of them.
    game.vars()["ebb.knows_days"] = 1;
    marks = story::chart_marks(view);
    EXPECT_EQ(mark_of(marks, margin).system, entt::entity{entt::null}) << "no mark at all";
    for (const int day : {8, 16, 20, 30, 38}) {
        set_day(game, day);
        for (const auto& mark : story::chart_marks(view).marks)
            EXPECT_EQ(mark.text, "") << "day " << day;
    }
    set_day(game, 6);
    // Day 15: one day left.
    set_day(game, 15);
    EXPECT_EQ(mark_of(story::chart_marks(view), lowwater).text, "");
    EXPECT_FALSE(mark_of(story::chart_marks(view), lowwater).dim);
    // Day 16: Lowwater is under the tide, the whole system dim (its name too, chosen or not).
    set_day(game, 16);
    marks = story::chart_marks(view);
    EXPECT_EQ(mark_of(marks, lowwater).text, "");
    EXPECT_GE(mark_of(marks, lowwater).name_colour, 0);
    EXPECT_TRUE(mark_of(marks, lowwater).dim);
    EXPECT_FALSE(mark_of(marks, margin).dim);
    EXPECT_EQ(mark_of(marks, lowwater).ring, 0);
    EXPECT_EQ(marks.tide, 40);
    // The tide rises with the days and stops at the whole view.
    int last = -1;
    for (const int day : {0, 4, 10, 20, 30, 40}) {
        set_day(game, day);
        const int tide = story::chart_marks(view).tide;
        EXPECT_GT(tide, last) << day;
        last = tide;
    }
    EXPECT_EQ(last, 100);
}

TEST(long_ebb_tide, the_chart_draws_the_marks_and_the_tide_and_draws_nothing_extra_on_day_zero) {
    SKIP_WITHOUT_LARGE_FILES();
    play game("starspeed_long_ebb_tide_picture");
    ASSERT_TRUE(game.begin());
    ASSERT_EQ(game.walk->screen_name(), "chart");
    ASSERT_TRUE(press(*game.walk, "key:space")); // (the map stands, to be compared)
    game.walk->run_ticks(10);
    const auto before = game.walk->picture_hash();
    set_day(game, 12);
    game.walk->run_ticks(3);
    EXPECT_NE(game.walk->picture_hash(), before);
    set_day(game, 0);
    game.walk->run_ticks(3);
    EXPECT_EQ(game.walk->picture_hash(), before) << "day zero is as it was";
}

TEST(long_ebb_tide,
     the_charts_dial_shows_the_day_as_its_needle_frame_and_changes_nothing_round_it) {
    SKIP_WITHOUT_LARGE_FILES();
    const auto layout = json_of("layouts/chart.json");
    const auto& dial = layout.at("map").at("dial");
    const int left = dial.at("x").get<int>(), top = dial.at("y").get<int>();
    const int width = dial.at("frame").at(0).get<int>(), height = dial.at("frame").at(1).get<int>();
    const int columns = dial.at("columns").get<int>();
    ASSERT_EQ(dial.at("source"), "ebb_days");
    ASSERT_EQ(dial.at("full").get<int>(), 40);
    ASSERT_EQ(dial.at("frames").get<int>(), 41);
    const auto& view = layout.at("view");
    const int view_left = view.at("x").get<int>(), view_top = view.at("y").get<int>();
    const int view_right = view_left + view.at("width").get<int>();
    const int view_bottom = view_top + view.at("height").get<int>();
    const auto bytes = text_of("pictures/" + dial.at("sheet").get<std::string>() + ".png");
    const auto sheet =
        formats::decode_png({reinterpret_cast<const std::uint8_t*>(bytes.data()), bytes.size()});
    ASSERT_TRUE(sheet);
    ASSERT_EQ(sheet->format, content::pixel_format::indexed8);
    ASSERT_TRUE(sheet->pal);
    play game("starspeed_long_ebb_tide_dial");
    ASSERT_TRUE(game.begin());
    ASSERT_EQ(game.walk->screen_name(), "chart");
    std::map<int, content::image> shots;
    for (const int day : {0, 20, 40}) {
        set_day(game, day);
        game.walk->run_ticks(3);
        shots[day] = game.walk->picture();
        keep(shots[day], "tide_chart_dial_day_" + std::to_string(day));
    }
    for (const int day : {10, 30}) { // (only for looking at)
        set_day(game, day);
        game.walk->run_ticks(3);
        keep(game.walk->picture(), "tide_chart_dial_day_" + std::to_string(day));
    }
    const auto inside = [&](int x, int y) {
        return x >= left && x < left + width && y >= top && y < top + height;
    };
    const auto in_view = [&](int x, int y) {
        return x >= view_left && x < view_right && y >= view_top && y < view_bottom;
    };
    const auto differing = [&](int a, int b, bool within) {
        int count = 0;
        for (int y = 0; y < shots[a].height; ++y)
            for (int x = 0; x < shots[a].width; ++x)
                if (inside(x, y) == within && (within || !in_view(x, y)) &&
                    colour_at(shots[a], x, y) != colour_at(shots[b], x, y))
                    ++count;
        return count;
    };
    // The needle moves with the day: every pair of days differs in the dial's box, and nothing
    // differs outside it (but in the view, where the tide and the marks are).
    for (const auto& [a, b] : {std::pair{0, 20}, std::pair{20, 40}, std::pair{0, 40}}) {
        EXPECT_GT(differing(a, b, true), 0) << "days " << a << " and " << b;
        EXPECT_EQ(differing(a, b, false), 0) << "days " << a << " and " << b;
    }
    // Each shot has the sheet's frame for its day wherever that frame is not clear.
    for (const auto& [day, shot] : shots) {
        const int column = day % columns, row = day / columns;
        int wrong = 0;
        for (int j = 0; j < height; ++j)
            for (int i = 0; i < width; ++i) {
                const auto entry = sheet->pixels[static_cast<std::size_t>(row * height + j) *
                                                     static_cast<std::size_t>(sheet->width) +
                                                 static_cast<std::size_t>(column * width + i)];
                if (entry == 0)
                    continue;
                const auto& e = sheet->pal->colors[entry];
                wrong += colour_at(shot, left + i, top + j) !=
                         ((std::uint32_t(e.r) << 16) | (std::uint32_t(e.g) << 8) | e.b);
            }
        EXPECT_EQ(wrong, 0) << "day " << day;
    }
}

TEST(long_ebb_tide, the_tide_over_the_chart_is_its_picture_from_the_lower_edge_and_no_higher) {
    SKIP_WITHOUT_LARGE_FILES();
    const auto layout = json_of("layouts/chart.json");
    const auto& view = layout.at("view");
    const int left = view.at("x").get<int>(), top = view.at("y").get<int>();
    const int width = view.at("width").get<int>(), height = view.at("height").get<int>();
    const auto& look = layout.at("map").at("tide");
    const auto bytes = text_of("pictures/" + look.at("picture").get<std::string>() + ".png");
    const auto tide =
        formats::decode_png({reinterpret_cast<const std::uint8_t*>(bytes.data()), bytes.size()});
    ASSERT_TRUE(tide);
    ASSERT_EQ(tide->format, content::pixel_format::indexed8);
    // It is as large as the view, so its rows are the view's.
    ASSERT_EQ(tide->width, width);
    ASSERT_EQ(tide->height, height);

    play game("starspeed_long_ebb_tide_overlay");
    ASSERT_TRUE(game.begin());
    ASSERT_EQ(game.walk->screen_name(), "chart");
    ASSERT_TRUE(press(*game.walk, "key:space")); // (the map stands, to be compared)
    game.walk->run_ticks(10);
    const content::image before = game.walk->picture();
    const std::uint32_t line = 0x6A9DC2; // (entry 200, the colour the lines would be drawn in)
    // Days 4, 20 and 40 of forty: 10, 50 and 100 percent.
    for (const int day : {4, 20, 40}) {
        set_day(game, day);
        game.walk->run_ticks(3);
        ASSERT_EQ(game.walk->screen_name(), "chart") << day;
        const auto& now = game.walk->picture();
        keep(now, "tide_overlay_day_" + std::to_string(day));
        const int rows = height * (day * 100 / 40) / 100;
        const int cut = top + height - rows;
        long long solid = 0, drawn = 0, open = 0, kept = 0, changed_above = 0;
        for (int y = cut; y < top + height; ++y)
            for (int x = left; x < left + width; ++x) {
                const auto entry = tide->pixels[static_cast<std::size_t>(y - top) * width +
                                                static_cast<std::size_t>(x - left)];
                if (entry != 0) {
                    const auto& e = tide->pal->colors[entry];
                    const auto colour =
                        (std::uint32_t(e.r) << 16) | (std::uint32_t(e.g) << 8) | e.b;
                    ++solid;
                    drawn += colour_at(now, x, y) == colour;
                } else {
                    ++open;
                    kept += colour_at(now, x, y) == colour_at(before, x, y);
                }
            }
        for (int y = top; y < cut; ++y)
            for (int x = left; x < left + width; ++x)
                changed_above += colour_at(now, x, y) != colour_at(before, x, y);
        // (The names and the marks are written over the tide, so not every pixel is the picture's.)
        EXPECT_GT(solid, static_cast<long long>(rows) * width / 2) << day;
        EXPECT_GT(drawn * 100, solid * 97) << day << ": the picture's own pixels, row for row";
        EXPECT_GT(kept * 100, open * 90) << day << ": the map shows where the picture is clear";
        EXPECT_LE(pixels_of(now, line, left, cut, left + width, top + height),
                  pixels_of(before, line, left, cut, left + width, top + height) + 200)
            << day << ": no lines are ruled";
        // Above the cut only the marks by the systems differ from the chart of day zero.
        EXPECT_LT(changed_above * 100, static_cast<long long>(cut - top) * width + 100)
            << day << ": nothing of the tide stands above its height";
    }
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
