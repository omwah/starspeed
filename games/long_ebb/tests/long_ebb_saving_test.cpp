// Saving and loading a run of The Long Ebb with the keys a player uses: the pause menu over the
// cockpit, the save and load keys on the chart and on a system's page, and Load game on the title.
// Each test plays a few steps (a flight, a probe, a small trade), saves, goes back to the title,
// loads the game by its name and holds what it finds against what was saved.
#include "formats/modern/png.h"
#include "games/common/screens/chart_screen.h"
#include "games/common/screens/cockpit_menu.h"
#include "games/common/screens/file_keys.h"
#include "games/common/screens/screens.h"
#include "games/common/screens/trade_page.h"
#include "games/long_ebb/tests/long_ebb_pilot.h"
#include "games/long_ebb/tests/long_ebb_play.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <gtest/gtest.h>
#include <nlohmann/json.hpp>
#include <ostream>
#include <sstream>
#include <string>
#include <vector>

namespace {

using namespace starspeed;
using namespace long_ebb_tests;

/// What a saved game keeps of a run, read from the game as it is: the quantities the other save
/// tests of the game compare, and a hash of everything a save holds.
struct snapshot {
    std::string
        document; ///< what a save holds, but for the tick it was made at and where it resumes
    std::int64_t day = 0;
    std::int64_t selected = 0; ///< the system the chart's cursor is on
    int fuel = 0;
    long long pods = 0;
    int where = -1;                        ///< the system the tug is at
    std::vector<std::array<int, 6>> marks; ///< the record of each system (visited, scanned, ...)
    std::vector<std::string> log;
    bool operator==(const snapshot&) const = default;
};

/// Tells gtest how to show a snapshot.
void PrintTo(const snapshot& s, std::ostream* out) {
    *out << "document of " << s.document.size() << " letters, day " << s.day << " selected "
         << s.selected << " fuel " << s.fuel << " pods " << s.pods << " where " << s.where
         << " marks";
    for (const auto& m : s.marks) {
        *out << " [";
        for (const int v : m)
            *out << v << ' ';
        *out << ']';
    }
    for (const auto& line : s.log)
        *out << "\n  | " << line;
}

snapshot take(play& game) {
    snapshot s;
    // (A save of the game as it is, read back as text.)
    const auto file = game.run.game->save_file_named("snapshot_of_the_game");
    if (game.run.game->save_to(file)) {
        std::ifstream in(file);
        auto doc = nlohmann::json::parse(in, nullptr, false);
        if (doc.is_object()) {
            doc.erase("tick");
            doc.erase("resume");
            s.document = doc.dump();
        }
        in.close();
        std::filesystem::remove(file);
    }
    s.day = game.var("mod.long-ebb.day");
    s.selected = game.var("chart.selected");
    s.fuel = game.fuel();
    s.pods = game.held("scoop_pod");
    const auto here = game.run.game->world().get<games::location>(game.player()).system;
    s.where = game.run.game->world().get<games::star_system_info>(here).index;
    for (int i = 0; i < 7; ++i) {
        const auto& t = game.info(i).trailer;
        s.marks.push_back({t[0], t[1], t[2], t[3], t[4], t[5]});
    }
    s.log = game.log_lines();
    return s;
}

/// The menu on top, if one is.
games::screens::cockpit_menu_screen* menu_of(play& game) {
    return dynamic_cast<games::screens::cockpit_menu_screen*>(game.run.session->screens().top());
}

/// The index of the line called `label` in the menu on top (-1: none).
int line_of(play& game, const std::string& label) {
    const auto* const menu = menu_of(game);
    if (!menu)
        return -1;
    for (std::size_t i = 0; i < menu->items().size(); ++i)
        if (menu->items()[i].label == label)
            return static_cast<int>(i);
    return -1;
}

/// Chooses the line called `label` of the menu on top with the arrow keys and Return.
::testing::AssertionResult choose(play& game, const std::string& label) {
    const int want = line_of(game, label);
    if (want < 0)
        return ::testing::AssertionFailure()
               << "no line '" << label << "' on " << game.walk->screen_name();
    const auto lines = menu_of(game)->items().size();
    for (std::size_t step = 0; step < lines && static_cast<int>(menu_of(game)->selected()) != want;
         ++step)
        press(*game.walk, "key:down");
    if (static_cast<int>(menu_of(game)->selected()) != want)
        return ::testing::AssertionFailure() << "the arrows do not reach '" << label << "'";
    press(*game.walk, "key:return");
    game.walk->run_ticks(6);
    return ::testing::AssertionSuccess();
}

/// Writes the picture as `name`.png into the folder EBB_SHOTS names, if it names one.
void keep(const content::image& image, const std::string& name) {
    const char* const folder = std::getenv("EBB_SHOTS");
    if (!folder)
        return;
    if (const auto png = formats::encode_png(image)) {
        std::ofstream out(std::filesystem::path(folder) / (name + ".png"), std::ios::binary);
        out.write(reinterpret_cast<const char*>(png->data()),
                  static_cast<std::streamsize>(png->size()));
    }
}

/// Types `name` into the dialog on top and takes it.
::testing::AssertionResult name_it(play& game, const std::string& name) {
    if (game.walk->screen_name() != "file_dialog")
        return ::testing::AssertionFailure() << "no dialog; on top: " << game.walk->screen_name();
    for (const char c : name) {
        const bool capital = c >= 'A' && c <= 'Z';
        const auto code = "key:" + std::string(1, capital ? static_cast<char>(c - 'A' + 'a') : c);
        if (capital) {
            game.walk->feed(key("key:left_shift", true));
            game.walk->run_ticks(1);
        }
        press(*game.walk, code.c_str());
        if (capital)
            game.walk->feed(key("key:left_shift", false));
    }
    press(*game.walk, "key:return");
    game.walk->run_ticks(8);
    return ::testing::AssertionSuccess();
}

/// Presses `key_name` with an Alt held.
void with_alt(play& game, const char* key_name) {
    game.walk->feed(key("key:left_alt", true));
    game.walk->run_ticks(1);
    press(*game.walk, key_name);
    game.walk->feed(key("key:left_alt", false));
    game.walk->run_ticks(6);
}

/// Plays a few steps from the chart: flies to Margin, probes it, and buys a pod with a cell stack
/// on the trade page, so that the day, the fuel, the hold, the marks of the systems and the log
/// have all moved. Leaves the page of Margin on top.
::testing::AssertionResult play_a_few_steps(play& game) {
    if (auto flown = game.fly_to(1); !flown)
        return flown;
    if (auto probed = game.probe(); !probed)
        return probed;
    if (auto dealt = game.deal(2, "", {"cell_stack"}, {"scoop_pod"}); !dealt)
        return dealt;
    if (game.held("scoop_pod") != 3)
        return ::testing::AssertionFailure() << "the pod was not bought";
    return ::testing::AssertionSuccess();
}

/// Leaves the page on top for the cockpit and waits until the ship is at rest in it.
::testing::AssertionResult back_to_the_cockpit(play& game) {
    if (game.walk->screen_name() != "cockpit") {
        press(*game.walk, "key:escape");
        game.walk->run_ticks(10);
    }
    for (int i = 0; i < 400 && !game.at_rest(); ++i)
        game.walk->run_ticks(5);
    return game.at_rest() ? ::testing::AssertionSuccess()
                          : ::testing::AssertionFailure()
                                << "no cockpit at rest; on top: " << game.walk->screen_name();
}

/// Goes back to the title with the cockpit's pause menu (Main menu, then Y), and on to its first
/// menu.
::testing::AssertionResult to_the_title(play& game) {
    press(*game.walk, "key:escape");
    game.walk->run_ticks(6);
    if (game.walk->screen_name() != "pause_menu")
        return ::testing::AssertionFailure()
               << "no pause menu; on top: " << game.walk->screen_name();
    if (auto chosen = choose(game, "Main menu"); !chosen)
        return chosen;
    press(*game.walk, "key:y");
    game.walk->run_ticks(10);
    if (!through_the_title(*game.walk))
        return ::testing::AssertionFailure()
               << "no first menu; on top: " << game.walk->screen_name();
    return ::testing::AssertionSuccess();
}

/// Loads a game from the first menu: Load game (its second line), then the name typed.
::testing::AssertionResult load_from_the_title(play& game, const std::string& name) {
    press(*game.walk, "key:down");
    press(*game.walk, "key:return");
    game.walk->run_ticks(6);
    if (auto named = name_it(game, name); !named)
        return named;
    game.walk->run_ticks(30);
    return ::testing::AssertionSuccess();
}

} // namespace

TEST(long_ebb_saving, the_pause_menu_over_the_cockpit_saves_and_the_title_loads_it_again) {
    SKIP_WITHOUT_LARGE_FILES();
    play game("starspeed_long_ebb_saving_cockpit");
    ASSERT_TRUE(game.begin());
    ASSERT_TRUE(play_a_few_steps(game));
    ASSERT_TRUE(back_to_the_cockpit(game));
    // The cockpit's pause menu offers both, neither dimmed.
    press(*game.walk, "key:escape");
    game.walk->run_ticks(6);
    ASSERT_EQ(game.walk->screen_name(), "pause_menu");
    ASSERT_GE(line_of(game, "Save game"), 0);
    EXPECT_FALSE(menu_of(game)->items()[static_cast<std::size_t>(line_of(game, "Save game"))].dim);
    EXPECT_FALSE(menu_of(game)->items()[static_cast<std::size_t>(line_of(game, "Load game"))].dim);
    ASSERT_TRUE(choose(game, "Save game"));
    ASSERT_TRUE(name_it(game, "harbourtwo"));
    EXPECT_EQ(game.walk->screen_name(), "cockpit") << "the dialog closes on the cockpit";
    ASSERT_TRUE(std::filesystem::exists(game.run.game->save_file_named("harbourtwo")));
    const auto saved = take(game);
    EXPECT_EQ(saved.where, 1);
    EXPECT_EQ(saved.pods, 3);
    // Back to the title, and the game is loaded from there.
    ASSERT_TRUE(to_the_title(game));
    ASSERT_TRUE(load_from_the_title(game, "harbourtwo"));
    EXPECT_EQ(game.walk->screen_name(), "cockpit") << "the saved game resumes at its cockpit";
    EXPECT_EQ(take(game), saved);
}

TEST(long_ebb_saving, the_pause_menu_loads_a_game_over_the_cockpit_too) {
    SKIP_WITHOUT_LARGE_FILES();
    play game("starspeed_long_ebb_saving_pause_load");
    ASSERT_TRUE(game.begin());
    ASSERT_TRUE(play_a_few_steps(game));
    ASSERT_TRUE(back_to_the_cockpit(game));
    press(*game.walk, "key:escape");
    game.walk->run_ticks(6);
    ASSERT_TRUE(choose(game, "Save game"));
    ASSERT_TRUE(name_it(game, "margin"));
    const auto saved = take(game);
    // Time moves on: three days and some fuel go.
    game.vars()["mod.long-ebb.day"] += 3;
    game.run.game->world().get<games::trade::ship_cargo>(game.player()).fuel -= 2;
    ASSERT_NE(take(game), saved);
    press(*game.walk, "key:escape");
    game.walk->run_ticks(6);
    ASSERT_TRUE(choose(game, "Load game"));
    ASSERT_TRUE(name_it(game, "margin"));
    game.walk->run_ticks(30);
    EXPECT_EQ(game.walk->screen_name(), "cockpit");
    EXPECT_EQ(take(game), saved);
}

TEST(long_ebb_saving, the_chart_saves_with_the_alt_keys_and_resumes_on_the_chart) {
    SKIP_WITHOUT_LARGE_FILES();
    play game("starspeed_long_ebb_saving_chart");
    ASSERT_TRUE(game.begin());
    ASSERT_TRUE(play_a_few_steps(game));
    ASSERT_TRUE(back_to_the_cockpit(game));
    // The chart is one key (N) from the cockpit.
    ASSERT_TRUE(press(*game.walk, "key:n"));
    game.walk->run_ticks(10);
    ASSERT_EQ(game.walk->screen_name(), "chart");
    with_alt(game, "key:g");
    ASSERT_TRUE(name_it(game, "onchart"));
    EXPECT_EQ(game.walk->screen_name(), "chart");
    const auto saved = take(game);
    // Back to the cockpit and the title, and load it.
    ASSERT_TRUE(press(*game.walk, "key:escape"));
    game.walk->run_ticks(10);
    ASSERT_TRUE(to_the_title(game));
    ASSERT_TRUE(load_from_the_title(game, "onchart"));
    EXPECT_EQ(game.walk->screen_name(), "chart") << "the saved game resumes on the chart";
    EXPECT_EQ(take(game), saved);
}

TEST(long_ebb_saving, a_systems_page_saves_with_the_alt_keys_and_resumes_on_the_page) {
    SKIP_WITHOUT_LARGE_FILES();
    play game("starspeed_long_ebb_saving_page");
    ASSERT_TRUE(game.begin());
    ASSERT_TRUE(game.fly_to(1));
    ASSERT_TRUE(game.probe());
    ASSERT_EQ(game.walk->screen_name(), "system_view");
    with_alt(game, "key:g");
    ASSERT_TRUE(name_it(game, "page"));
    EXPECT_EQ(game.walk->screen_name(), "system_view");
    const auto saved = take(game);
    // On to the cockpit, the title, and the load.
    ASSERT_TRUE(press(*game.walk, "key:escape"));
    game.walk->run_ticks(10);
    ASSERT_TRUE(to_the_title(game));
    ASSERT_TRUE(load_from_the_title(game, "page"));
    EXPECT_EQ(game.walk->screen_name(), "system_view")
        << "the page of the system resumes as it was";
    EXPECT_EQ(take(game), saved);
}

TEST(long_ebb_saving, a_talk_saves_with_the_alt_keys_and_a_load_returns_to_the_same_state) {
    SKIP_WITHOUT_LARGE_FILES();
    play game("starspeed_long_ebb_saving_talk");
    ASSERT_TRUE(game.begin());
    ASSERT_TRUE(game.fly_to(1));
    ASSERT_TRUE(game.probe());
    ASSERT_NE(game.talk_with(2), nullptr);
    ASSERT_EQ(game.walk->screen_name(), "talk");
    // (A few lines in: the first state of a talk is not where it will be left.)
    std::string first = game.state();
    for (int step = 0; step < 6 && game.state() == first; ++step)
        game.talk()->pick(0), game.walk->run_ticks(40);
    const std::string where = game.state();
    ASSERT_FALSE(where.empty());
    with_alt(game, "key:g");
    ASSERT_TRUE(name_it(game, "midtalk"));
    EXPECT_EQ(game.walk->screen_name(), "talk");
    EXPECT_EQ(game.state(), where);
    const auto saved = take(game);
    // The talk goes on, then the saved game is loaded in it.
    game.talk()->pick(0);
    game.walk->run_ticks(40);
    game.vars()["mod.long-ebb.day"] += 2;
    with_alt(game, "key:l");
    ASSERT_TRUE(name_it(game, "midtalk"));
    game.walk->run_ticks(40);
    ASSERT_EQ(game.walk->screen_name(), "talk") << "the saved game resumes in the talk";
    EXPECT_EQ(game.state(), where) << "at the state it was saved at";
    EXPECT_EQ(take(game), saved) << "with the world as it was saved, the talk's opening not redone";
    const auto names = game.run.session->screens().names();
    EXPECT_EQ(std::count(names.begin(), names.end(), "talk"), 1);
    // The talk can be played on from there, and leaving it goes on to the game.
    EXPECT_FALSE(game.talk()->offers().empty());
}

TEST(long_ebb_saving, a_trade_page_saves_with_the_alt_keys_and_a_load_returns_to_the_page) {
    SKIP_WITHOUT_LARGE_FILES();
    play game("starspeed_long_ebb_saving_trade");
    ASSERT_TRUE(game.begin());
    games::hooks::screen_args args;
    args.numbers["species"] = 2;
    args.texts["table"] = "vellid_chart";
    auto page = game.run.game->make_named("trade", args);
    ASSERT_NE(page, nullptr);
    game.run.session->screens().push(std::move(page));
    game.walk->run_ticks(10);
    ASSERT_EQ(game.walk->screen_name(), "trade");
    with_alt(game, "key:g");
    ASSERT_TRUE(name_it(game, "midtrade"));
    EXPECT_EQ(game.walk->screen_name(), "trade");
    const auto saved = take(game);
    game.vars()["mod.long-ebb.day"] += 2;
    with_alt(game, "key:l");
    ASSERT_TRUE(name_it(game, "midtrade"));
    game.walk->run_ticks(30);
    ASSERT_EQ(game.walk->screen_name(), "trade") << "the saved game resumes on the trade page";
    EXPECT_EQ(take(game), saved);
    // (It is the table the page was at: the Vellid's chart, one deal.)
    // (A loaded game's page is wrapped in the screen that goes on to the game when it is left.)
    const auto* const wrapped =
        dynamic_cast<games::common::then_screen*>(game.run.session->screens().top());
    ASSERT_NE(wrapped, nullptr);
    const auto* const shown =
        dynamic_cast<games::screens::original_trade_screen*>(wrapped->inner());
    ASSERT_NE(shown, nullptr);
    EXPECT_EQ(shown->session().species_sells(game.item("tide_chart")), true);
}

TEST(long_ebb_saving, the_engine_room_saves_with_the_alt_keys_and_a_load_returns_to_the_room) {
    SKIP_WITHOUT_LARGE_FILES();
    play game("starspeed_long_ebb_saving_room");
    ASSERT_TRUE(game.begin());
    auto room = game.run.game->make_named("engine_room", {});
    ASSERT_NE(room, nullptr);
    game.run.session->screens().push(std::move(room));
    game.walk->run_ticks(10);
    ASSERT_EQ(game.walk->screen_name(), "engine_room");
    with_alt(game, "key:g");
    ASSERT_TRUE(name_it(game, "midroom"));
    EXPECT_EQ(game.walk->screen_name(), "engine_room");
    const auto saved = take(game);
    game.vars()["mod.long-ebb.day"] += 2;
    with_alt(game, "key:l");
    ASSERT_TRUE(name_it(game, "midroom"));
    game.walk->run_ticks(30);
    ASSERT_EQ(game.walk->screen_name(), "engine_room") << "the saved game resumes in the room";
    EXPECT_EQ(take(game), saved);
    // Leaving the room goes on to the game, the cockpit where the ship is.
    ASSERT_TRUE(press(*game.walk, "key:escape"));
    game.walk->run_ticks(30);
    EXPECT_EQ(game.walk->screen_name(), "cockpit");
}

TEST(long_ebb_saving, the_load_key_works_on_the_chart) {
    SKIP_WITHOUT_LARGE_FILES();
    play game("starspeed_long_ebb_saving_load_keys");
    ASSERT_TRUE(game.begin());
    with_alt(game, "key:g");
    ASSERT_TRUE(name_it(game, "start"));
    const auto saved = take(game);
    game.vars()["mod.long-ebb.day"] += 4;
    with_alt(game, "key:l");
    ASSERT_TRUE(name_it(game, "start"));
    game.walk->run_ticks(30);
    EXPECT_EQ(game.var("mod.long-ebb.day"), saved.day);
    EXPECT_EQ(take(game), saved);
}

TEST(long_ebb_saving, a_load_from_the_chart_over_the_cockpit_leaves_no_old_cockpit_below) {
    SKIP_WITHOUT_LARGE_FILES();
    play game("starspeed_long_ebb_saving_load_over_cockpit");
    ASSERT_TRUE(game.begin());
    ASSERT_TRUE(play_a_few_steps(game));
    ASSERT_TRUE(back_to_the_cockpit(game));
    press(*game.walk, "key:escape");
    game.walk->run_ticks(6);
    ASSERT_TRUE(choose(game, "Save game"));
    ASSERT_TRUE(name_it(game, "overcockpit"));
    const auto saved = take(game);
    // Time moves on, and the chart is opened over the cockpit and asked to load.
    game.vars()["mod.long-ebb.day"] += 3;
    ASSERT_TRUE(press(*game.walk, "key:n"));
    game.walk->run_ticks(10);
    ASSERT_EQ(game.walk->screen_name(), "chart");
    const auto before = game.run.session->screens().names();
    ASSERT_EQ(std::count(before.begin(), before.end(), "cockpit"), 1)
        << "the old game's cockpit is below the chart";
    with_alt(game, "key:l");
    ASSERT_TRUE(name_it(game, "overcockpit"));
    game.walk->run_ticks(30);
    EXPECT_EQ(take(game), saved) << "the loaded game is the one shown";
    // The old game's cockpit does not wait under the loaded game's screen.
    const auto after = game.run.session->screens().names();
    EXPECT_EQ(std::count(after.begin(), after.end(), "cockpit"), after.back() == "cockpit" ? 1 : 0)
        << "a cockpit of the old game is left on the stack";
    EXPECT_EQ(after.size(), 1u);
    // Leaving the loaded game's screen does not bring the old game's cockpit up.
    if (game.run.session->screens().size() > 1) {
        game.run.session->screens().pop();
        EXPECT_NE(game.walk->screen_name(), "cockpit");
    }
}

// (Not about saving: the pause menu's pages are reached here with the helpers above.)
TEST(long_ebb_saving, the_fight_keys_page_offers_the_attitude_hold_where_the_pack_has_one) {
    SKIP_WITHOUT_LARGE_FILES();
    play game("starspeed_long_ebb_saving_keys_page");
    ASSERT_TRUE(game.begin());
    ASSERT_TRUE(game.fly_to(1));
    ASSERT_TRUE(back_to_the_cockpit(game));
    press(*game.walk, "key:escape");
    game.walk->run_ticks(6);
    ASSERT_TRUE(choose(game, "Settings"));
    ASSERT_TRUE(choose(game, "Keys"));
    ASSERT_TRUE(choose(game, "Fight"));
    ASSERT_NE(menu_of(game), nullptr);
    bool found = false, assist = false;
    for (const auto& item : menu_of(game)->items()) {
        found = found || item.label.find("spin hold") != std::string::npos;
        assist = assist || item.label.find("flight assist") != std::string::npos;
    }
    EXPECT_TRUE(found) << "the pack's fights have a hold, and its key is listed";
    EXPECT_TRUE(assist) << "and thrust, and the flight assist's key is listed";
}

TEST(long_ebb_saving, the_display_page_offers_the_view_label_on_and_it_is_kept_as_the_player_sets_it) {
    SKIP_WITHOUT_LARGE_FILES();
    play game("starspeed_long_ebb_saving_view_label");
    ASSERT_TRUE(game.begin());
    ASSERT_TRUE(game.fly_to(1));
    ASSERT_TRUE(back_to_the_cockpit(game));
    EXPECT_TRUE(game.run.preferences->values().video.view_label);
    press(*game.walk, "key:escape");
    game.walk->run_ticks(6);
    ASSERT_TRUE(choose(game, "Settings"));
    ASSERT_TRUE(choose(game, "Display"));
    ASSERT_NE(menu_of(game), nullptr);
    EXPECT_GE(line_of(game, "View label: On"), 0) << "the game has the label, on by default";
    EXPECT_GE(line_of(game, "Hit effects: On"), 0);
    ASSERT_TRUE(choose(game, "View label: On"));
    EXPECT_FALSE(game.run.preferences->values().video.view_label);
    EXPECT_GE(line_of(game, "View label: Off"), 0);
    ASSERT_TRUE(choose(game, "View label: Off"));
    EXPECT_TRUE(game.run.preferences->values().video.view_label);
}

TEST(long_ebb_saving, the_display_page_offers_vsync_only_with_a_window_and_switches_to_low_latency) {
    SKIP_WITHOUT_LARGE_FILES();
    play game("starspeed_long_ebb_saving_vsync");
    ASSERT_TRUE(game.begin());
    ASSERT_TRUE(game.fly_to(1));
    ASSERT_TRUE(back_to_the_cockpit(game));
    EXPECT_TRUE(game.run.preferences->values().video.vsync) << "on by default";
    press(*game.walk, "key:escape");
    game.walk->run_ticks(6);
    ASSERT_TRUE(choose(game, "Settings"));
    ASSERT_TRUE(choose(game, "Display"));
    ASSERT_NE(menu_of(game), nullptr);
    EXPECT_LT(line_of(game, "Vsync: On"), 0) << "a run with no window has no pictures to pace";
    std::vector<std::string> without;
    for (const auto& item : menu_of(game)->items())
        without.push_back(item.label);
    // (The page is made as it is opened: back out, say there is a window, and in again.)
    press(*game.walk, "key:escape");
    game.walk->run_ticks(6);
    game.run.preferences->set_vsync_offered(true);
    ASSERT_TRUE(choose(game, "Display"));
    // Every other line is where it is without a window (a recording made in a window moves through
    // the page the same in a run with none): the line is after them all.
    ASSERT_GE(line_of(game, "Vsync: On"), 0);
    for (std::size_t i = 0; i < without.size(); ++i)
        EXPECT_EQ(line_of(game, without[i]), static_cast<int>(i)) << without[i];
    // (Vsync, and the drawing between the ticks after it.)
    EXPECT_EQ(menu_of(game)->items().size(), without.size() + 2);
    EXPECT_GT(line_of(game, "Vsync: On"), line_of(game, "Full screen: Off"));
    ASSERT_TRUE(choose(game, "Vsync: On"));
    EXPECT_FALSE(game.run.preferences->values().video.vsync);
    EXPECT_GE(line_of(game, "Vsync: Low latency"), 0);
    ASSERT_TRUE(choose(game, "Vsync: Low latency"));
    EXPECT_TRUE(game.run.preferences->values().video.vsync);
    // Smooth motion (the pictures drawn between the ticks) is on, after vsync, and switched off.
    EXPECT_TRUE(game.run.preferences->values().video.interpolation) << "on by default";
    EXPECT_EQ(line_of(game, "Smooth motion: On"), line_of(game, "Vsync: On") + 1);
    ASSERT_TRUE(choose(game, "Smooth motion: On"));
    EXPECT_FALSE(game.run.preferences->values().video.interpolation);
    ASSERT_TRUE(choose(game, "Smooth motion: Off"));
    EXPECT_TRUE(game.run.preferences->values().video.interpolation);
}

TEST(long_ebb_saving, the_display_page_offers_the_renderer_only_where_told_and_for_the_next_start) {
    SKIP_WITHOUT_LARGE_FILES();
    play game("starspeed_long_ebb_saving_renderer");
    ASSERT_TRUE(game.begin());
    ASSERT_TRUE(game.fly_to(1));
    ASSERT_TRUE(back_to_the_cockpit(game));
    EXPECT_EQ(game.run.preferences->values().video.renderer, settings::renderer_choice::automatic);
    press(*game.walk, "key:escape");
    game.walk->run_ticks(6);
    ASSERT_TRUE(choose(game, "Settings"));
    ASSERT_TRUE(choose(game, "Display"));
    ASSERT_NE(menu_of(game), nullptr);
    EXPECT_LT(line_of(game, "Renderer: Auto"), 0) << "a run with no window opens no GPU";
    std::vector<std::string> without;
    for (const auto& item : menu_of(game)->items())
        without.push_back(item.label);
    press(*game.walk, "key:escape");
    game.walk->run_ticks(6);
    game.run.preferences->set_renderer_started(settings::renderer_choice::automatic);
    ASSERT_TRUE(choose(game, "Display"));
    // Every other line is where it is without it: the line is after them all.
    ASSERT_GE(line_of(game, "Renderer: Auto"), 0);
    for (std::size_t i = 0; i < without.size(); ++i)
        EXPECT_EQ(line_of(game, without[i]), static_cast<int>(i)) << without[i];
    // (The renderer, the smoothing of the 3D scenes after it (see the test below), and last the
    // lighting row, the surface detail and the glass.)
    EXPECT_EQ(menu_of(game)->items().size(), without.size() + 5);
    // Chosen, it holds from the next start, and the line says so until it is the one in use.
    ASSERT_TRUE(choose(game, "Renderer: Auto"));
    EXPECT_EQ(game.run.preferences->values().video.renderer, settings::renderer_choice::gpu);
    ASSERT_GE(line_of(game, "Renderer: GPU (next start)"), 0);
    ASSERT_TRUE(choose(game, "Renderer: GPU (next start)"));
    EXPECT_EQ(game.run.preferences->values().video.renderer, settings::renderer_choice::software);
    ASSERT_TRUE(choose(game, "Renderer: Software (next start)"));
    EXPECT_GE(line_of(game, "Renderer: Auto"), 0) << "round to the one in use";
}

TEST(long_ebb_saving, the_display_page_offers_the_scenes_anti_aliasing_in_a_window_and_goes_round) {
    SKIP_WITHOUT_LARGE_FILES();
    play game("starspeed_long_ebb_saving_antialias");
    ASSERT_TRUE(game.begin());
    ASSERT_TRUE(game.fly_to(1));
    ASSERT_TRUE(back_to_the_cockpit(game));
    EXPECT_EQ(game.run.preferences->values().video.antialias, 0) << "off by default";
    press(*game.walk, "key:escape");
    game.walk->run_ticks(6);
    ASSERT_TRUE(choose(game, "Settings"));
    ASSERT_TRUE(choose(game, "Display"));
    ASSERT_NE(menu_of(game), nullptr);
    EXPECT_LT(line_of(game, "Scene anti-aliasing: Off"), 0) << "a run with no window";
    press(*game.walk, "key:escape");
    game.walk->run_ticks(6);
    game.run.preferences->set_renderer_started(settings::renderer_choice::automatic);
    ASSERT_TRUE(choose(game, "Display"));
    // (After every line a run with no window has, so that those stay where they are: only the
    // lighting row, the surface detail and the glass come after it.)
    EXPECT_EQ(line_of(game, "Scene anti-aliasing: Off"),
              static_cast<int>(menu_of(game)->items().size()) - 4);
    const auto& lines = menu_of(game)->items();
    EXPECT_EQ(lines[lines.size() - 3].label.rfind("Lights and particles: ", 0), 0u)
        << lines[lines.size() - 3].label;
    EXPECT_EQ(lines[lines.size() - 2].label.rfind("Surface detail: ", 0), 0u)
        << lines[lines.size() - 2].label;
    EXPECT_EQ(lines.back().label.rfind("See-through glass: ", 0), 0u) << lines.back().label;
    ASSERT_TRUE(choose(game, "Scene anti-aliasing: Off"));
    EXPECT_EQ(game.run.preferences->values().video.antialias, 4);
    ASSERT_TRUE(choose(game, "Scene anti-aliasing: 4x"));
    EXPECT_EQ(game.run.preferences->values().video.antialias, 8);
    ASSERT_TRUE(choose(game, "Scene anti-aliasing: 8x"));
    EXPECT_EQ(game.run.preferences->values().video.antialias, 0);
    EXPECT_GE(line_of(game, "Scene anti-aliasing: Off"), 0);
}

TEST(long_ebb_saving, the_display_page_offers_the_scaling_and_the_aspect_only_where_told) {
    SKIP_WITHOUT_LARGE_FILES();
    play game("starspeed_long_ebb_saving_scaling");
    ASSERT_TRUE(game.begin());
    ASSERT_TRUE(game.fly_to(1));
    ASSERT_TRUE(back_to_the_cockpit(game));
    press(*game.walk, "key:escape");
    game.walk->run_ticks(6);
    ASSERT_TRUE(choose(game, "Settings"));
    ASSERT_TRUE(choose(game, "Display"));
    ASSERT_NE(menu_of(game), nullptr);
    EXPECT_LT(line_of(game, "Scaling: Auto"), 0) << "a run with no window";
    std::vector<std::string> without;
    for (const auto& item : menu_of(game)->items())
        without.push_back(item.label);
    press(*game.walk, "key:escape");
    game.walk->run_ticks(6);
    // A pack's window: the scaling, not the aspect (its picture is not 320x200).
    game.run.preferences->set_picture_offered(true, false);
    ASSERT_TRUE(choose(game, "Display"));
    ASSERT_GE(line_of(game, "Scaling: Auto"), 0);
    for (std::size_t i = 0; i < without.size(); ++i)
        EXPECT_EQ(line_of(game, without[i]), static_cast<int>(i)) << without[i];
    EXPECT_EQ(menu_of(game)->items().size(), without.size() + 1);
    // Round the four, taken at once (no "next start").
    for (const auto& [line, then] :
         {std::pair{"Scaling: Auto", settings::scaling_choice::nearest},
          std::pair{"Scaling: Nearest", settings::scaling_choice::sharp},
          std::pair{"Scaling: Sharp", settings::scaling_choice::linear},
          std::pair{"Scaling: Smooth", settings::scaling_choice::automatic}}) {
        ASSERT_TRUE(choose(game, line)) << line;
        EXPECT_EQ(game.run.preferences->values().video.scaling, then) << line;
    }
    // A 320x200 game's window has the aspect too, after the scaling.
    press(*game.walk, "key:escape");
    game.walk->run_ticks(6);
    game.run.preferences->set_picture_offered(true, true);
    ASSERT_TRUE(choose(game, "Display"));
    EXPECT_EQ(line_of(game, "Aspect: Square pixels"), line_of(game, "Scaling: Auto") + 1);
    ASSERT_TRUE(choose(game, "Aspect: Square pixels"));
    EXPECT_TRUE(game.run.preferences->values().video.correct_aspect);
    ASSERT_TRUE(choose(game, "Aspect: 4:3"));
    EXPECT_FALSE(game.run.preferences->values().video.correct_aspect);
}

TEST(long_ebb_saving, the_attitude_hold_key_says_when_it_is_off_and_on) {
    SKIP_WITHOUT_LARGE_FILES();
    play game("starspeed_long_ebb_saving_hold_words");
    ASSERT_TRUE(game.begin());
    ASSERT_TRUE(game.fly_to(1));
    ASSERT_TRUE(back_to_the_cockpit(game));
    auto* const cockpit =
        dynamic_cast<games::screens::combat_screen*>(game.run.session->screens().top());
    ASSERT_NE(cockpit, nullptr);
    with_alt(game, "key:h");
    const std::string off = cockpit->banner();
    EXPECT_FALSE(off.empty());
    with_alt(game, "key:h");
    EXPECT_FALSE(cockpit->banner().empty());
    EXPECT_NE(cockpit->banner(), off);
}

TEST(long_ebb_saving, no_save_is_made_in_the_drive) {
    SKIP_WITHOUT_LARGE_FILES();
    play game("starspeed_long_ebb_saving_drive");
    ASSERT_TRUE(game.begin());
    // The chart sends the ship off; the save key in the drive is refused.
    auto* const map =
        dynamic_cast<games::screens::starmap_screen*>(game.run.session->screens().top());
    ASSERT_NE(map, nullptr);
    ASSERT_TRUE(map->select(game.system(1)));
    ASSERT_TRUE(press(*game.walk, "key:return"));
    ASSERT_TRUE(skip_scenes(*game.walk)); // (the first departure from Harbour)
    for (int i = 0; i < 60 && game.walk->screen_name() != "cockpit"; ++i)
        game.walk->run_ticks(5);
    ASSERT_EQ(game.walk->screen_name(), "cockpit");
    auto* const cockpit =
        dynamic_cast<games::screens::combat_screen*>(game.run.session->screens().top());
    ASSERT_NE(cockpit, nullptr);
    ASSERT_TRUE(cockpit->driving() || cockpit->coming_in()) << "the ship is in the drive";
    with_alt(game, "key:g");
    EXPECT_EQ(game.walk->screen_name(), "cockpit") << "no dialog in the drive";
    EXPECT_EQ(cockpit->banner(), "NOT HERE") << "the refusal line is shown";
    EXPECT_TRUE(game.run.game->saved_names().empty());
}

TEST(long_ebb_saving, a_scripts_save_waits_out_the_drive_and_replaces_only_itself) {
    SKIP_WITHOUT_LARGE_FILES();
    play game("starspeed_long_ebb_saving_automatic");
    ASSERT_TRUE(game.begin());
    auto* const map =
        dynamic_cast<games::screens::starmap_screen*>(game.run.session->screens().top());
    ASSERT_NE(map, nullptr);
    ASSERT_TRUE(map->select(game.system(1)));
    ASSERT_TRUE(press(*game.walk, "key:return"));
    ASSERT_TRUE(skip_scenes(*game.walk));
    const auto cockpit = [&] {
        return dynamic_cast<games::screens::combat_screen*>(game.run.session->screens().top());
    };
    for (int i = 0; i < 60 && !(cockpit() && cockpit()->driving()); ++i)
        game.walk->run_ticks(5);
    ASSERT_TRUE(cockpit() && cockpit()->driving());
    auto& requests = *game.run.host->requests();
    requests.ask_save("m");
    game.walk->run_ticks(30);
    ASSERT_TRUE(cockpit() && cockpit()->driving());
    EXPECT_TRUE(requests.save_waiting()) << "nothing is saved in the drive";
    EXPECT_TRUE(game.run.game->saved_names().empty());
    for (int wait = 0; wait < 800 && requests.save_waiting(); ++wait)
        game.walk->run_ticks(5);
    ASSERT_EQ(game.run.game->saved_names(), std::vector<std::string>{"autosave"});
    ASSERT_TRUE(cockpit()) << "no dialog came of it";
    requests.ask_save("m");
    for (int wait = 0; wait < 40 && requests.save_waiting(); ++wait)
        game.walk->run_ticks(5);
    EXPECT_FALSE(requests.save_waiting());
    EXPECT_EQ(game.run.game->saved_names().size(), 1u);
    auto loaded = game.run.game->load_from(game.run.game->save_file_named("autosave"));
    ASSERT_TRUE(loaded) << loaded.error().message;
    EXPECT_EQ((*loaded)->name(), "cockpit");
}

TEST(long_ebb_saving, a_scripts_save_is_never_written_over_one_the_player_named_so) {
    SKIP_WITHOUT_LARGE_FILES();
    play game("starspeed_long_ebb_saving_automatic_name");
    ASSERT_TRUE(game.begin());
    ASSERT_TRUE(game.fly_to(1));
    ASSERT_TRUE(back_to_the_cockpit(game));
    // (Whatever the case it was typed in.)
    const auto mine = game.run.game->save_file_named("autosave").parent_path() / "AutoSave.json";
    ASSERT_TRUE(game.run.game->save_to(mine));
    const auto text_of = [](const std::filesystem::path& file) {
        std::ifstream in(file, std::ios::binary);
        return std::string((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    };
    const auto before = text_of(mine);
    ASSERT_FALSE(before.empty());
    auto& requests = *game.run.host->requests();
    for (int save = 0; save < 2; ++save) {
        requests.ask_save("m");
        for (int wait = 0; wait < 400 && requests.save_waiting(); ++wait)
            game.walk->run_ticks(5);
        ASSERT_FALSE(requests.save_waiting());
        EXPECT_EQ(text_of(mine), before);
        auto names = game.run.game->saved_names();
        std::ranges::sort(names);
        EXPECT_EQ(names, (std::vector<std::string>{"AutoSave", "autosave-2"}));
    }
    // One of the automatic ones that the player saves over is the player's from then on.
    ASSERT_TRUE(game.run.game->save_to(game.run.game->save_file_named("autosave-2")));
    requests.ask_save("m");
    for (int wait = 0; wait < 400 && requests.save_waiting(); ++wait)
        game.walk->run_ticks(5);
    EXPECT_EQ(game.run.game->saved_names().size(), 3u);
}

TEST(long_ebb_saving, no_save_is_made_while_a_probe_is_out) {
    SKIP_WITHOUT_LARGE_FILES();
    play game("starspeed_long_ebb_saving_probe_out");
    ASSERT_TRUE(game.begin());
    ASSERT_TRUE(game.fly_to(1));
    for (int wait = 0; wait < 400 && !game.at_rest(); ++wait)
        game.walk->run_ticks(5);
    ASSERT_TRUE(game.at_rest());
    ASSERT_TRUE(press(*game.walk, "key:p"));
    auto* const cockpit =
        dynamic_cast<games::screens::combat_screen*>(game.run.session->screens().top());
    ASSERT_NE(cockpit, nullptr);
    game.walk->feed(key("key:left_alt", true));
    game.walk->run_ticks(1);
    ASSERT_TRUE(press(*game.walk, "key:g"));
    game.walk->feed(key("key:left_alt", false));
    ASSERT_EQ(game.walk->screen_name(), "cockpit") << "the probe is still out, and no dialog opens";
    EXPECT_EQ(cockpit->banner(), "NOT HERE");
    EXPECT_TRUE(game.run.game->saved_names().empty());
}

TEST(long_ebb_saving, a_fleet_closing_refuses_both_and_the_pause_menu_says_why) {
    SKIP_WITHOUT_LARGE_FILES();
    play game("starspeed_long_ebb_saving_battle");
    ASSERT_TRUE(game.begin());
    game.run.session->screens().push(game.run.game->make_combat(3, 1, false));
    game.walk->run_ticks(30);
    ASSERT_EQ(game.walk->screen_name(), "cockpit");
    with_alt(game, "key:g");
    EXPECT_EQ(game.walk->screen_name(), "cockpit");
    with_alt(game, "key:l");
    EXPECT_EQ(game.walk->screen_name(), "cockpit");
    press(*game.walk, "key:escape");
    game.walk->run_ticks(6);
    ASSERT_EQ(game.walk->screen_name(), "pause_menu");
    for (const char* label : {"Save game", "Load game"}) {
        const int at = line_of(game, label);
        ASSERT_GE(at, 0);
        EXPECT_TRUE(menu_of(game)->items()[static_cast<std::size_t>(at)].dim) << label;
        ASSERT_TRUE(choose(game, label));
        EXPECT_EQ(game.walk->screen_name(), "pause_menu");
        EXPECT_EQ(menu_of(game)->note(), "Not while a fleet is closing.") << label;
    }
    EXPECT_TRUE(game.run.game->saved_names().empty());
}

TEST(long_ebb_saving, a_name_keeps_the_case_typed_and_is_found_whatever_the_case) {
    SKIP_WITHOUT_LARGE_FILES();
    play game("starspeed_long_ebb_saving_case");
    ASSERT_TRUE(game.begin());
    ASSERT_TRUE(play_a_few_steps(game));
    ASSERT_TRUE(back_to_the_cockpit(game));
    auto save_as = [&](const std::string& name) {
        press(*game.walk, "key:escape");
        game.walk->run_ticks(6);
        return choose(game, "Save game") && name_it(game, name);
    };
    ASSERT_TRUE(save_as("MyGame"));
    const auto saved = take(game);
    const auto dir = game.run.game->save_file_named("MyGame").parent_path();
    EXPECT_TRUE(std::filesystem::exists(dir / "MyGame.json")) << "the case typed is kept";
    ASSERT_EQ(game.run.game->saved_names().size(), 1u);
    EXPECT_EQ(game.run.game->saved_names()[0], "MyGame") << "the list shows the file's name";
    // The same name in other letters is the same save, not a second file.
    ASSERT_TRUE(save_as("MYGAME"));
    ASSERT_TRUE(save_as("mygame"));
    EXPECT_EQ(game.run.game->saved_names(), std::vector<std::string>{"MyGame"});
    EXPECT_FALSE(std::filesystem::exists(dir / "mygame.json") &&
                 !std::filesystem::equivalent(dir / "mygame.json", dir / "MyGame.json"));
    // The dialog with a mixed-case name half typed, over the list.
    ASSERT_TRUE(save_as("Second_Try-2"));
    press(*game.walk, "key:escape");
    game.walk->run_ticks(6);
    ASSERT_TRUE(choose(game, "Save game"));
    for (const char c : std::string("OnTheWay")) {
        const bool capital = c >= 'A' && c <= 'Z';
        if (capital) {
            game.walk->feed(key("key:left_shift", true));
            game.walk->run_ticks(1);
        }
        press(*game.walk,
              ("key:" + std::string(1, capital ? static_cast<char>(c - 'A' + 'a') : c)).c_str());
        if (capital)
            game.walk->feed(key("key:left_shift", false));
    }
    game.walk->run_ticks(3);
    keep(game.walk->picture(), "save_page_mixed_case");
    press(*game.walk, "key:escape");
    game.walk->run_ticks(6);
    // Loaded by any case.
    ASSERT_TRUE(to_the_title(game));
    ASSERT_TRUE(load_from_the_title(game, "mYgAmE"));
    EXPECT_EQ(game.walk->screen_name(), "cockpit");
    EXPECT_EQ(take(game), saved);
}

TEST(long_ebb_saving, a_game_saved_with_berth_chits_loads_with_as_many_seed_cases) {
    SKIP_WITHOUT_LARGE_FILES();
    play game("starspeed_long_ebb_saving_former_item");
    ASSERT_TRUE(game.begin());
    game.view().cargo().add(game.item("seed_case"), -2);
    ASSERT_EQ(game.held("seed_case"), 4);
    const auto file = game.run.game->save_file_named("chits");
    ASSERT_TRUE(game.run.game->save_to(file));
    // The file as the game wrote it while the item was a berth chit: the same but for the id.
    std::ostringstream text;
    text << std::ifstream(file).rdbuf();
    auto old = text.str();
    int renamed = 0;
    const std::string now = "seed_case", then = "berth_chit";
    for (auto at = old.find(now); at != std::string::npos; at = old.find(now, at + then.size())) {
        old.replace(at, now.size(), then);
        ++renamed;
    }
    ASSERT_GE(renamed, 3) << "the hold, the ship's spares and the prices name it";
    std::ofstream(file) << old;
    game.view().cargo().add(game.item("seed_case"), -4);
    const auto loaded = game.run.game->load_from(file);
    ASSERT_TRUE(loaded) << loaded.error().message;
    EXPECT_EQ(game.held("seed_case"), 4);
    const auto& declared = *game.view().player_model().declared();
    EXPECT_EQ(declared.spares[static_cast<std::size_t>(game.item("seed_case"))], 4);
    std::filesystem::remove(file);
}

TEST(long_ebb_saving, a_game_saved_before_the_orrow_sold_drive_parts_still_loads) {
    SKIP_WITHOUT_LARGE_FILES();
    play game("starspeed_long_ebb_saving_older");
    ASSERT_TRUE(game.begin());
    // (`older_save.json` was written by the game itself, on a system's page, when a new tug had
    // three hail buoys, only the Orrow's lens and stores were for sale and a probe could be free.)
    {
        std::ofstream out(game.run.game->save_file_named("older"), std::ios::binary);
        out << text_of("tests/older_save.json");
    }
    ASSERT_TRUE(game.fly_to(1));
    ASSERT_TRUE(to_the_title(game));
    ASSERT_TRUE(load_from_the_title(game, "older"));
    EXPECT_EQ(game.walk->screen_name(), "system_view");
    EXPECT_EQ(game.var("mod.long-ebb.day"), 2);
    // Away from Harbour it has what it was saved with.
    EXPECT_EQ(game.held("hail_buoy"), 3);
    EXPECT_EQ(game.held("spin_coil"), 0);
    EXPECT_EQ(game.held("hornet"), 1);
    ASSERT_TRUE(press(*game.walk, "key:escape"));
    game.walk->run_ticks(10);
    EXPECT_EQ(game.held("hail_buoy"), 3);
    // The Orrow sell it drive parts as they do any tug.
    ASSERT_TRUE(
        game.deal(3, "", {"hornet"}, {"spin_coil", "spin_coil", "thrust_bell", "thrust_bell"}));
    EXPECT_EQ(game.held("spin_coil"), 2);
    EXPECT_EQ(game.held("thrust_bell"), 2);
}

namespace {

/// What the session tells of the screens and of loads, in order: `opened <name>` (with ` resumed`),
/// `closed <name>`, `game_loaded`.
struct told_of {
    std::vector<std::string> lines;
    explicit told_of(play& game) {
        auto& events = game.run.host->events();
        events.subscribe<games::hooks::screen_opened>([this](games::hooks::screen_opened& e) {
            lines.push_back("opened " + e.name + (e.resumed ? " resumed" : ""));
        });
        events.subscribe<games::hooks::screen_closed>(
            [this](games::hooks::screen_closed& e) { lines.push_back("closed " + e.name); });
        events.subscribe<games::hooks::game_loaded>(
            [this](games::hooks::game_loaded&) { lines.push_back("game_loaded"); });
    }
    std::string all() const {
        std::string out;
        for (const auto& line : lines)
            out += line + "; ";
        return out;
    }
    /// What was told from the load on.
    std::vector<std::string> after_the_load() const {
        const auto at = std::ranges::find(lines, "game_loaded");
        return at == lines.end() ? std::vector<std::string>{}
                                 : std::vector<std::string>(at + 1, lines.end());
    }
    /// Checks a load: told once; after it no screen is told closed, and the one screen told
    /// `resumed` is `resumed_at`, the last opened.
    void expect_a_load_resumed_at(const std::string& resumed_at) const {
        EXPECT_EQ(std::ranges::count(lines, "game_loaded"), 1) << all();
        const auto after = after_the_load();
        for (const auto& line : after)
            EXPECT_FALSE(line.starts_with("closed "))
                << "told after the load: " << line << "; " << all();
        const auto resumed = std::ranges::count_if(
            lines, [](const std::string& l) { return l.ends_with(" resumed"); });
        EXPECT_EQ(resumed, 1) << all();
        ASSERT_FALSE(after.empty()) << all();
        EXPECT_EQ(after.back(), "opened " + resumed_at + " resumed") << all();
    }
};

/// Saves the game at its cockpit, as the pause menu does, under `name`.
::testing::AssertionResult save_at_the_cockpit(play& game, const std::string& name) {
    if (auto played = play_a_few_steps(game); !played)
        return played;
    if (auto back = back_to_the_cockpit(game); !back)
        return back;
    press(*game.walk, "key:escape");
    game.walk->run_ticks(6);
    if (auto chosen = choose(game, "Save game"); !chosen)
        return chosen;
    return name_it(game, name);
}

} // namespace

TEST(long_ebb_saving, a_game_loaded_from_the_title_tells_its_cockpit_as_resumed_when_it_comes) {
    SKIP_WITHOUT_LARGE_FILES();
    play game("starspeed_long_ebb_saving_told_title");
    ASSERT_TRUE(game.begin());
    ASSERT_TRUE(save_at_the_cockpit(game, "told"));
    ASSERT_TRUE(to_the_title(game));
    told_of told(game);
    game.walk->run_ticks(1);
    told.lines.clear();
    ASSERT_TRUE(load_from_the_title(game, "told"));
    ASSERT_EQ(game.walk->screen_name(), "cockpit");
    // The dialog was told opened before the load, and is never told closed: it belonged to the game
    // the load left.
    EXPECT_EQ(told.lines.front(), "opened file_dialog") << told.all();
    told.expect_a_load_resumed_at("cockpit");
}

TEST(long_ebb_saving,
     a_game_loaded_from_the_pause_menu_tells_none_of_the_old_games_screens_closed) {
    SKIP_WITHOUT_LARGE_FILES();
    play game("starspeed_long_ebb_saving_told_pause");
    ASSERT_TRUE(game.begin());
    ASSERT_TRUE(save_at_the_cockpit(game, "told"));
    told_of told(game);
    game.walk->run_ticks(1);
    told.lines.clear();
    press(*game.walk, "key:escape");
    game.walk->run_ticks(6);
    ASSERT_TRUE(choose(game, "Load game"));
    ASSERT_TRUE(name_it(game, "told"));
    game.walk->run_ticks(30);
    ASSERT_EQ(game.walk->screen_name(), "cockpit");
    told.expect_a_load_resumed_at("cockpit");
}

TEST(long_ebb_saving,
     what_a_script_asked_for_in_a_game_left_for_the_title_does_not_open_in_the_next) {
    SKIP_WITHOUT_LARGE_FILES();
    const auto root = starspeed::test_files::temp_root() / "starspeed_long_ebb_saving_left_asked";
    play game("starspeed_long_ebb_saving_left_asked");
    // (Asked as the pause menu opens over the cockpit, which takes no requests then.)
    game.run.more_mods.push_back(script_mod(root, R"(
        local ss = starspeed
        local asked = false
        ss.on("screen_opened", function(e)
            if e.name == "pause_menu" and not asked then
                asked = true
                ss.talk.open(3)
            end
        end)
    )"));
    ASSERT_TRUE(game.begin());
    ASSERT_TRUE(back_to_the_cockpit(game));
    press(*game.walk, "key:escape");
    game.walk->run_ticks(6);
    ASSERT_EQ(game.walk->screen_name(), "pause_menu");
    ASSERT_EQ(game.run.host->requests()->openings().size(), 1u);
    ASSERT_TRUE(choose(game, "Main menu"));
    press(*game.walk, "key:y");
    game.walk->run_ticks(10);
    EXPECT_TRUE(game.run.host->requests()->openings().empty())
        << "back to the title: the game it was asked in is over";
    // A new game opens its own first screen, not the talk asked for in the last one.
    ASSERT_TRUE(through_the_title(*game.walk));
    new_game(*game.walk);
    game.walk->run_ticks(10);
    EXPECT_EQ(game.walk->screen_name(), "room.bridge");
    EXPECT_TRUE(game.run.host->requests()->openings().empty());
    std::filesystem::remove_all(root);
}

namespace {

/// A script that asks for a chart as each game is loaded.
constexpr const char* asks_as_it_loads = R"(
    local ss = starspeed
    ss.on("game_loaded", function() ss.screen.open("chart") end)
)";

/// A script that draws a number as each game is loaded, and keeps it (-1: refused).
constexpr const char* draws_as_it_loads = R"(
    local ss = starspeed
    ss.on("game_loaded", function()
        local ok, n = pcall(ss.random, 30000)
        ss.vars.set("drawn", ok and n or -1)
    end)
)";

} // namespace

TEST(long_ebb_saving, what_a_load_by_the_charts_load_key_asks_for_is_kept_load_after_load) {
    SKIP_WITHOUT_LARGE_FILES();
    const auto root = starspeed::test_files::temp_root() / "starspeed_long_ebb_saving_asked_chart";
    play game("starspeed_long_ebb_saving_asked_chart");
    game.run.more_mods.push_back(script_mod(root, asks_as_it_loads));
    ASSERT_TRUE(game.begin());
    with_alt(game, "key:g");
    ASSERT_TRUE(name_it(game, "start"));
    for (int load = 1; load <= 2; ++load) {
        SCOPED_TRACE(load);
        // (The chart the last load's handler asked for is put away, so that the load is made on
        // the chart the game resumed at.)
        if (load > 1)
            game.run.session->screens().pop();
        ASSERT_EQ(game.walk->screen_name(), "chart");
        with_alt(game, "key:l");
        ASSERT_TRUE(name_it(game, "start"));
        game.walk->run_ticks(30);
        const auto names = game.run.session->screens().names();
        ASSERT_GE(names.size(), 2u);
        EXPECT_EQ(std::vector<std::string>(names.end() - 2, names.end()),
                  (std::vector<std::string>{"chart", "chart"}))
            << "the chart the handler asked for is opened over the one the game resumes at";
    }
    std::filesystem::remove_all(root);
}

TEST(long_ebb_saving, what_a_load_by_a_systems_pages_load_key_asks_for_is_kept) {
    SKIP_WITHOUT_LARGE_FILES();
    const auto root = starspeed::test_files::temp_root() / "starspeed_long_ebb_saving_asked_page";
    play game("starspeed_long_ebb_saving_asked_page");
    game.run.more_mods.push_back(script_mod(root, asks_as_it_loads));
    ASSERT_TRUE(game.begin());
    ASSERT_TRUE(game.fly_to(1));
    ASSERT_TRUE(game.probe());
    ASSERT_EQ(game.walk->screen_name(), "system_view");
    with_alt(game, "key:g");
    ASSERT_TRUE(name_it(game, "page"));
    with_alt(game, "key:l");
    ASSERT_TRUE(name_it(game, "page"));
    game.walk->run_ticks(30);
    // (The page takes requests, as the chart does: what was asked is opened over it.)
    const auto names = game.run.session->screens().names();
    ASSERT_GE(names.size(), 2u);
    EXPECT_EQ(std::vector<std::string>(names.end() - 2, names.end()),
              (std::vector<std::string>{"system_view", "chart"}));
    EXPECT_TRUE(game.run.host->requests()->openings().empty());
    std::filesystem::remove_all(root);
}

// (The number drawn is not the same by every way: a saved game does not keep the place in the
// game's stream, which goes on from wherever it was, so only that the handler may draw is held.)
// (A game is not loaded over a fight that has begun: the pause menu refuses it there, and a
// practice fight offers no load. A fight of the game a load leaves is not counted: session tests
// hold that.)
TEST(long_ebb_saving, a_loads_handler_draws_whether_loaded_from_the_title_or_a_cockpit) {
    SKIP_WITHOUT_LARGE_FILES();
    const auto root = starspeed::test_files::temp_root() / "starspeed_long_ebb_saving_draws";
    play game("starspeed_long_ebb_saving_draws");
    game.run.more_mods.push_back(script_mod(root, draws_as_it_loads));
    ASSERT_TRUE(game.begin());
    ASSERT_TRUE(save_at_the_cockpit(game, "drawn"));
    const auto drawn = [&] { return game.var("mod.listener.drawn"); };
    // From the cockpit at Margin, with the Vellid's ships at peace in sight (no fight): its pause
    // menu.
    press(*game.walk, "key:escape");
    game.walk->run_ticks(6);
    ASSERT_TRUE(choose(game, "Load game"));
    ASSERT_TRUE(name_it(game, "drawn"));
    game.walk->run_ticks(30);
    EXPECT_GE(drawn(), 0) << "the handler drew over the old game's cockpit";
    // From the title.
    game.vars()["mod.listener.drawn"] = -2;
    ASSERT_TRUE(back_to_the_cockpit(game));
    ASSERT_TRUE(to_the_title(game));
    ASSERT_TRUE(load_from_the_title(game, "drawn"));
    EXPECT_GE(drawn(), 0) << "the handler drew at the title";
    // (A practice fight offers no load: neither its pause menu nor the load key.)
    games::hooks::screen_args practice;
    practice.numbers["species"] = 2;
    ASSERT_TRUE(back_to_the_cockpit(game));
    auto practicing = game.run.game->make_named("practice_fight", practice);
    ASSERT_NE(practicing, nullptr);
    game.run.session->screens().push(std::move(practicing));
    game.walk->run_ticks(30);
    with_alt(game, "key:l");
    EXPECT_EQ(game.walk->screen_name(), "practice_fight");
    std::filesystem::remove_all(root);
}

namespace {

/// Writes down the game's moments it hears, by name (`game_saved` with its checkpoint).
constexpr const char* writes_the_moments_down = R"(
    local ss = starspeed
    local seen = {}
    for _, name in ipairs({"game_loaded", "game_saved", "before_ending", "ending_reached",
                           "chart_opened", "chart_closed", "journey_chosen", "departed",
                           "leg_flown", "time_passed", "meeting", "system_reached", "drive_exit",
                           "arrived", "dock_approach", "docked", "undocked", "craft_launched",
                           "craft_recalled", "cockpit_opened", "ship_destroyed", "ship_lost",
                           "fight_started", "fight_ended", "talk_opened", "talk_said",
                           "talk_chose", "talk_action", "talk_closed"}) do
        ss.on(name, function(e)
            seen[#seen + 1] = name .. (e.checkpoint and (" " .. e.checkpoint) or "")
        end)
    end
    ss.on("before_save", function() ss.store.seen = seen end)
)";

std::vector<std::string> moments_of(play& game) {
    game.run.host->events().publish(games::hooks::before_save{});
    std::vector<std::string> out;
    const auto kept = game.run.host->mod_states()->collect();
    if (kept.contains("listener") && kept["listener"].contains("store") &&
        kept["listener"]["store"].contains("seen"))
        for (const auto& line : kept["listener"]["store"]["seen"])
            out.push_back(line.get<std::string>());
    return out;
}

} // namespace

TEST(long_ebb_saving, a_load_tells_nothing_of_the_games_moments_by_any_way_it_is_made) {
    SKIP_WITHOUT_LARGE_FILES();
    const auto root = starspeed::test_files::temp_root() / "starspeed_long_ebb_saving_moments";
    play game("starspeed_long_ebb_saving_moments");
    game.run.more_mods.push_back(script_mod(root, writes_the_moments_down));
    ASSERT_TRUE(game.begin());
    ASSERT_TRUE(save_at_the_cockpit(game, "moments"));
    {
        const auto told = moments_of(game);
        ASSERT_FALSE(told.empty());
        EXPECT_EQ(told.back(), "game_saved cockpit") << "told once the file is written";
        EXPECT_EQ(std::ranges::count(told, "game_saved cockpit"), 1);
    }
    // By the load key over the cockpit, the pause menu over it, and the title.
    const auto loaded_by = [&](const char* way, const std::function<void()>& load) {
        SCOPED_TRACE(way);
        const auto before = moments_of(game).size();
        load();
        ASSERT_EQ(game.walk->screen_name(), "cockpit");
        game.walk->run_ticks(120);
        const auto told = moments_of(game);
        std::string all;
        for (const auto& line : told)
            all += line + "; ";
        EXPECT_EQ(std::vector<std::string>(told.begin() + static_cast<std::ptrdiff_t>(before),
                                           told.end()),
                  std::vector<std::string>{"game_loaded"})
            << all;
    };
    loaded_by("the load key", [&] {
        with_alt(game, "key:l");
        ASSERT_TRUE(name_it(game, "moments"));
        game.walk->run_ticks(30);
    });
    loaded_by("the pause menu", [&] {
        press(*game.walk, "key:escape");
        game.walk->run_ticks(6);
        ASSERT_TRUE(choose(game, "Load game"));
        ASSERT_TRUE(name_it(game, "moments"));
        game.walk->run_ticks(30);
    });
    loaded_by("the title", [&] {
        ASSERT_TRUE(to_the_title(game));
        ASSERT_TRUE(load_from_the_title(game, "moments"));
    });
    std::filesystem::remove_all(root);
}

TEST(long_ebb_saving, a_load_in_a_talk_tells_nothing_of_the_talk_it_opens_again) {
    SKIP_WITHOUT_LARGE_FILES();
    const auto root = starspeed::test_files::temp_root() / "starspeed_long_ebb_saving_talk_moments";
    play game("starspeed_long_ebb_saving_talk_moments");
    game.run.more_mods.push_back(script_mod(root, writes_the_moments_down));
    ASSERT_TRUE(game.begin());
    ASSERT_TRUE(game.fly_to(1));
    ASSERT_TRUE(game.probe());
    ASSERT_NE(game.talk_with(2), nullptr);
    const std::string first = game.state();
    for (int step = 0; step < 6 && game.state() == first; ++step)
        game.talk()->pick(0), game.walk->run_ticks(40);
    with_alt(game, "key:g");
    ASSERT_TRUE(name_it(game, "talkmoments"));
    game.talk()->pick(0);
    game.walk->run_ticks(40);
    const auto before = moments_of(game).size();
    with_alt(game, "key:l");
    ASSERT_TRUE(name_it(game, "talkmoments"));
    game.walk->run_ticks(40);
    ASSERT_EQ(game.walk->screen_name(), "talk");
    const auto told = moments_of(game);
    std::string all;
    for (const auto& line : told)
        all += line + "; ";
    EXPECT_EQ(
        std::vector<std::string>(told.begin() + static_cast<std::ptrdiff_t>(before), told.end()),
        std::vector<std::string>{"game_loaded"})
        << all;
    // What the talk says and chooses from then on is told as ever.
    game.talk()->pick(0);
    game.walk->run_ticks(40);
    EXPECT_GT(moments_of(game).size(), before + 1);
    std::filesystem::remove_all(root);
}

TEST(long_ebb_saving, a_game_saved_docked_at_the_ark_loads_docked_and_tells_nothing_of_it) {
    SKIP_WITHOUT_LARGE_FILES();
    namespace wide = games::combat::wide;
    const auto root = starspeed::test_files::temp_root() / "starspeed_long_ebb_saving_docked";
    play game("starspeed_long_ebb_saving_docked");
    game.run.more_mods.push_back(script_mod(root, writes_the_moments_down));
    ASSERT_TRUE(game.begin());
    games::hooks::screen_args args;
    args.system = game.system(0); // (Harbour, where the ark is)
    auto& stack = game.run.session->screens();
    while (!stack.empty())
        stack.pop();
    stack.push(game.run.game->make_named("cockpit", args));
    game.walk->run_ticks(5);
    for (int i = 0; i < 400 && !game.at_rest(); ++i)
        game.walk->run_ticks(5);
    auto* const cockpit = dynamic_cast<games::screens::combat_screen*>(stack.top());
    ASSERT_NE(cockpit, nullptr);
    auto& world = wide_world_of(*cockpit);
    int ark = -1;
    for (int i = 1; i < world.count && ark < 0; ++i)
        if (world.dock_place_of(i))
            ark = i;
    ASSERT_GE(ark, 0);
    const auto place = *world.dock_place_of(ark);
    auto& tug = world.bodies[0];
    for (int t = 0; t < 200 && !world.is_docked(ark); ++t) {
        tug.at = tug.previous = {static_cast<std::int32_t>(place.at.x),
                                 static_cast<std::int32_t>(place.at.y),
                                 static_cast<std::int32_t>(place.at.z)};
        tug.set_facing(place.facing);
        tug.drift = {}, tug.speed = 0, tug.spin = {};
        game.walk->run_ticks(1);
    }
    ASSERT_TRUE(world.is_docked(ark));
    ASSERT_EQ(std::ranges::count(moments_of(game), "docked"), 1);
    press(*game.walk, "key:escape");
    game.walk->run_ticks(6);
    ASSERT_TRUE(choose(game, "Save game"));
    ASSERT_TRUE(name_it(game, "docked"));
    const auto file = game.run.game->save_file_named("docked");
    nlohmann::json saved;
    {
        std::ifstream in(file);
        saved = nlohmann::json::parse(in, nullptr, false);
    }
    ASSERT_TRUE(saved.is_object());
    ASSERT_EQ(saved.at("resume").at("texts").at("docked"), "harbour.dock");
    // (Away from the dock before the load, so that only the saved game can put the ship back.)
    press(*game.walk, "key:u");
    game.walk->run_ticks(20); // (the fight's next frame tells the leaving)
    ASSERT_FALSE(world.clamped_to());
    const auto before = moments_of(game).size();
    with_alt(game, "key:l");
    ASSERT_TRUE(name_it(game, "docked"));
    game.walk->run_ticks(300);
    const auto told = moments_of(game);
    std::string all;
    for (const auto& line : told)
        all += line + "; ";
    EXPECT_EQ(
        std::vector<std::string>(told.begin() + static_cast<std::ptrdiff_t>(before), told.end()),
        std::vector<std::string>{"game_loaded"})
        << all;
    // The ship is held at the mark again.
    const auto loaded_world = [&]() -> wide::wide_world* {
        auto* const shown = dynamic_cast<games::screens::combat_screen*>(stack.top());
        return shown ? &wide_world_of(*shown) : nullptr;
    };
    auto* held = loaded_world();
    ASSERT_NE(held, nullptr);
    ASSERT_TRUE(held->clamped_to());
    const auto at = *held->dock_place_of(held->clamped_to()->body, held->clamped_to()->port);
    EXPECT_EQ(held->bodies[0].at.x, at.at.x);
    EXPECT_EQ(held->bodies[0].at.y, at.at.y);
    EXPECT_EQ(held->bodies[0].at.z, at.at.z);
    // Saved from the chart over the docked cockpit, the game loads docked as well.
    ASSERT_TRUE(game.run.game->save_from("chart", args, file));
    {
        std::ifstream in(file);
        const auto from_chart = nlohmann::json::parse(in, nullptr, false);
        EXPECT_EQ(from_chart.at("resume").at("texts").at("docked"), "harbour.dock");
    }
    // Let go of the dock, the game is saved free.
    press(*game.walk, "key:u");
    game.walk->run_ticks(2);
    ASSERT_TRUE(game.run.game->save_from("cockpit", args, file));
    {
        std::ifstream in(file);
        const auto free_save = nlohmann::json::parse(in, nullptr, false);
        EXPECT_FALSE(free_save.at("resume").contains("texts"));
    }
    // A port the game does not have (and a save with none, as an older one) loads free.
    for (const char* port : {"harbour.gone", "margin.dock", ""}) {
        auto other = saved;
        if (*port)
            other["resume"]["texts"]["docked"] = port;
        else
            other["resume"].erase("texts");
        {
            std::ofstream out(file);
            out << other.dump();
        }
        with_alt(game, "key:l");
        ASSERT_TRUE(name_it(game, "docked"));
        game.walk->run_ticks(10);
        auto* const free_world = loaded_world();
        ASSERT_NE(free_world, nullptr) << port;
        EXPECT_FALSE(free_world->clamped_to()) << port;
    }
    std::filesystem::remove_all(root);
}
