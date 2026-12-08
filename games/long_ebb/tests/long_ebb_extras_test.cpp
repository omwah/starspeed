// The Extras menu of The Long Ebb, with the keys a player presses: the ship viewer shows the ten
// ship models of the game, the ark and the three stations in turn, each with its name and a line
// about it; practice
// combat starts each fleet in a new ship of its own and leaving goes back to the menus; and neither
// touches a saved game.
#include "formats/modern/png.h"
#include "games/common/hooks/screen_catalog.h"
#include "games/common/screens/screens.h"
#include "games/common/sequence/menu_screen.h"
#include "games/common/space3d/computed_tables.h"
#include "games/common/space3d/object_renderer.h"
#include "games/long_ebb/tests/long_ebb_play.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <gtest/gtest.h>
#include <map>
#include <set>
#include <sstream>
#include <string>
#include <tuple>
#include <vector>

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

/// The game at its main menu, with what is needed to walk the menus.
struct front {
    explicit front(const char* saves) : run(fresh_dir(saves)) {}

    ::testing::AssertionResult begin() {
        if (auto ok = run.start(); !ok)
            return ok;
        walk = std::make_unique<games::headless_run>(*run.session);
        if (!through_the_title(*walk))
            return ::testing::AssertionFailure() << "the title does not end";
        return ::testing::AssertionSuccess();
    }
    games::sequence::menu_screen* page() const {
        return dynamic_cast<games::sequence::menu_screen*>(run.session->screens().top());
    }
    /// The words of the lines of the page on display.
    std::vector<std::string> lines() const {
        std::vector<std::string> out;
        if (const auto* const shown = page())
            for (const auto& item : shown->items())
                out.push_back(item.label);
        return out;
    }
    /// Presses down `times` times, then return.
    bool choose(int times) {
        for (int i = 0; i < times; ++i)
            if (!press(*walk, "key:down"))
                return false;
        return press(*walk, "key:return");
    }
    long_ebb_run run;
    std::unique_ptr<games::headless_run> walk;
};

TEST(long_ebb_extras, the_main_menu_has_extras_which_has_the_viewer_and_practice_combat) {
    SKIP_WITHOUT_LARGE_FILES();
    front game("starspeed_long_ebb_extras_menus");
    ASSERT_TRUE(game.begin());
    EXPECT_EQ(game.lines(),
              (std::vector<std::string>{"New game", "Load game", "Settings", "Extras", "Quit"}));
    keep(game.walk->picture(), "main_menu");
    ASSERT_TRUE(game.choose(2));
    ASSERT_EQ(game.walk->screen_name(), "extras");
    EXPECT_EQ(game.lines(), (std::vector<std::string>{"View ships", "Practice combat", "Back"}));
    for (const auto& item : game.page()->items())
        EXPECT_TRUE(item.enabled) << item.label << ": unlocked for now";
    keep(game.walk->picture(), "extras_menu");
    ASSERT_TRUE(game.choose(1));
    ASSERT_EQ(game.walk->screen_name(), "practice");
    EXPECT_EQ(game.lines().size(), 6u);
    keep(game.walk->picture(), "practice_menu");
    ASSERT_TRUE(press(*game.walk, "key:escape"));
    EXPECT_EQ(game.walk->screen_name(), "extras") << "Escape goes back a page";
    ASSERT_TRUE(press(*game.walk, "key:escape"));
    EXPECT_EQ(game.walk->screen_name(), "main_menu");
}

namespace {

/// How many pixels of the upper two thirds of a picture (the viewer's view, above its words) are
/// lit: what a model covers of it, and the few stars.
int lit_pixels(const content::image& picture) {
    if (picture.format != content::pixel_format::rgba8)
        return -1;
    int lit = 0;
    for (int y = 0; y < picture.height * 2 / 3; ++y)
        for (int x = 0; x < picture.width; ++x) {
            const auto* p = &picture.pixels[(static_cast<std::size_t>(y) *
                                                 static_cast<std::size_t>(picture.width) +
                                             static_cast<std::size_t>(x)) *
                                            4];
            lit += p[0] > 40 || p[1] > 40 || p[2] > 40;
        }
    return lit;
}

} // namespace

TEST(long_ebb_extras,
     the_viewer_shows_the_ten_ships_the_ark_and_the_three_stations_each_with_its_name_and_a_line) {
    SKIP_WITHOUT_LARGE_FILES();
    front game("starspeed_long_ebb_extras_viewer");
    ASSERT_TRUE(game.begin());
    ASSERT_TRUE(game.choose(2));
    ASSERT_EQ(game.walk->screen_name(), "extras");
    ASSERT_TRUE(game.choose(0));
    ASSERT_EQ(game.walk->screen_name(), "ship_view");
    std::vector<std::string> names;
    std::set<std::string> lines;
    int tug_lit = 0, ark_lit = 0;
    std::map<std::string, int> station_lit;
    for (int shown = 0; shown < 14 && game.walk->screen_name() == "ship_view"; ++shown) {
        const auto* const viewer = dynamic_cast<const games::screens::ship_view_screen*>(
            game.run.session->screens().top());
        ASSERT_NE(viewer, nullptr);
        const auto& ship = viewer->showing();
        names.push_back(ship.name);
        lines.insert(ship.about);
        EXPECT_FALSE(ship.about.empty()) << ship.name;
        EXPECT_GT(ship.distance, 0) << ship.name << ": the model's size is its distance";
        // (The ship comes up out of the distance, turning; the picture shows it.)
        ASSERT_TRUE(game.walk->run_ticks(240));
        const auto& picture = game.walk->picture();
        if (shown == 0) {
            keep(picture, "viewer_tug");
            tug_lit = lit_pixels(picture);
        }
        if (ship.name == "The Patient Hand") {
            keep(picture, "viewer_ark");
            ark_lit = lit_pixels(picture);
            EXPECT_EQ(ship.model, 18) << "(her mesh, after the fights' eighteen)";
        }
        // (The three stations' meshes come after the ark's, in the order of their systems.)
        for (const auto& [name, model, shot] :
             {std::tuple{"The great lantern of Lectern", 19, "viewer_station_lectern"},
              std::tuple{"The forge of Anvil", 20, "viewer_station_anvil"},
              std::tuple{"The riding station of Shepherd", 21, "viewer_station_shepherd"}})
            if (ship.name == name) {
                keep(picture, shot);
                station_lit[name] = lit_pixels(picture);
                EXPECT_EQ(ship.model, model) << name;
            }
        if (ship.name == "Orrow hammer")
            keep(picture, "viewer_hammer");
        if (ship.name == "Sesh skiff")
            keep(picture, "viewer_skiff");
        ASSERT_TRUE(press(*game.walk, "key:space")); // (the next ship)
    }
    EXPECT_EQ(names, (std::vector<std::string>{"The Marrow, salvage tug", "The Patient Hand",
                                               "The great lantern of Lectern", "The forge of Anvil",
                                               "The riding station of Shepherd", "Hornet", "Gnat",
                                               "Maul", "Hail buoy", "Heavy bolt", "Vellid kite",
                                               "Orrow hammer", "Orrow spark", "Sesh skiff"}));
    EXPECT_EQ(lines.size(), 14u) << "each has a line of its own";
    // The ark is brought as near as she is large, as every model is: she covers as much of the
    // view as the tug does, give or take (she is a thin hull with a ring and a mast).
    EXPECT_GT(tug_lit, 5000);
    EXPECT_GT(ark_lit, tug_lit / 4);
    EXPECT_LT(ark_lit, tug_lit * 4);
    // Each station is brought as near as it is large too, and is seen: a spine with its rings,
    // spokes and lines covers less of the view than a hull does, and not nothing.
    ASSERT_EQ(station_lit.size(), 3u);
    for (const auto& [name, lit] : station_lit) {
        EXPECT_GT(lit, tug_lit / 12) << name;
        EXPECT_LT(lit, tug_lit * 4) << name;
    }
    EXPECT_EQ(game.walk->screen_name(), "ship_view") << "after the last, the first again";
    const auto* const again =
        dynamic_cast<const games::screens::ship_view_screen*>(game.run.session->screens().top());
    ASSERT_NE(again, nullptr);
    EXPECT_EQ(again->showing().name, "The Marrow, salvage tug");
    EXPECT_EQ(again->zoom(), 16) << "square again";
    ASSERT_TRUE(game.walk->run_ticks(240));
    EXPECT_EQ(game.walk->screen_name(), "ship_view") << "it does not end by itself";
    ASSERT_TRUE(press(*game.walk, "key:escape"));
    EXPECT_EQ(game.walk->screen_name(), "extras") << "Escape leaves, back where it was opened";
}

/// A fingerprint of a picture (FNV-1a over its pixels).
std::uint64_t fingerprint(const content::image& image) {
    std::uint64_t h = 1469598103934665603ull;
    for (const auto b : image.pixels)
        h = (h ^ b) * 1099511628211ull;
    return h;
}

/// The game at the first ship of its viewer.
bool open_viewer(front& game) {
    return game.begin() && game.choose(2) && game.walk->screen_name() == "extras" &&
           game.choose(0) && game.walk->screen_name() == "ship_view";
}

const games::screens::ship_view_screen* viewer_of(front& game) {
    return dynamic_cast<const games::screens::ship_view_screen*>(game.run.session->screens().top());
}

void pointer_to(front& game, int x, int y) {
    const int per_unit =
        game.walk->picture().width / std::max(1, game.run.session->screens().top()->layout().width);
    game.walk->feed({input::input_event::kind::pointer, "", false, x * per_unit, y * per_unit});
}

TEST(long_ebb_extras, a_viewer_left_alone_turns_by_itself_as_it_always_did) {
    SKIP_WITHOUT_LARGE_FILES();
    front game("starspeed_long_ebb_extras_hand_none");
    ASSERT_TRUE(open_viewer(game));
    ASSERT_TRUE(game.walk->run_ticks(240));
    EXPECT_EQ(fingerprint(game.walk->picture()), 5710283062623219418ull)
        << "the picture of 240 ticks";
    EXPECT_EQ(viewer_of(game)->hand_yaw(), 0);
    EXPECT_EQ(viewer_of(game)->hand_pitch(), 0);
}

TEST(long_ebb_extras,
     dragging_with_the_left_button_turns_the_model_by_hand_and_holds_the_auto_turn) {
    SKIP_WITHOUT_LARGE_FILES();
    front game("starspeed_long_ebb_extras_hand_drag");
    ASSERT_TRUE(open_viewer(game));
    ASSERT_TRUE(game.walk->run_ticks(60));
    pointer_to(game, 400, 300);
    ASSERT_TRUE(game.walk->run_ticks(2));
    const auto* const viewer = viewer_of(game);
    // A move across the picture's width is half a turn of yaw; a move of its height-wise pixels
    // pitches likewise.
    game.walk->feed(key("mouse:left", true));
    ASSERT_TRUE(game.walk->run_ticks(1));
    pointer_to(game, 496, 300); // 96 units right
    ASSERT_TRUE(game.walk->run_ticks(1));
    const int yaw_per_unit_numerator = 0x8000;
    const int width = viewer->layout().width;
    EXPECT_EQ(viewer->hand_yaw(), 96 * yaw_per_unit_numerator / width);
    EXPECT_EQ(viewer->hand_pitch(), 0);
    pointer_to(game, 496, 260); // 40 units up
    ASSERT_TRUE(game.walk->run_ticks(1));
    EXPECT_EQ(viewer->hand_pitch(),
              static_cast<std::uint16_t>(-40 * yaw_per_unit_numerator / width));
    pointer_to(game, 400, 260); // and back 96 to the left
    ASSERT_TRUE(game.walk->run_ticks(1));
    EXPECT_EQ(viewer->hand_yaw(), 0);
    pointer_to(game, 432, 260);
    ASSERT_TRUE(game.walk->run_ticks(1));
    const auto held_yaw = viewer->hand_yaw();
    ASSERT_NE(held_yaw, 0);
    // While the button is down the model does not turn by itself.
    ASSERT_TRUE(game.walk->run_ticks(8));
    keep(game.walk->picture(), "viewer_held");
    const auto auto_spin = viewer->spin();
    ASSERT_TRUE(game.walk->run_ticks(60));
    EXPECT_EQ(viewer->spin(), auto_spin);
    EXPECT_EQ(viewer->hand_yaw(), held_yaw);
    EXPECT_EQ(viewer->posed().heading, static_cast<std::uint16_t>(auto_spin + held_yaw));
    // Released, it goes on turning from where it was left: the hand's angle stays, the turn goes on
    // beneath it.
    game.walk->feed(key("mouse:left", false));
    ASSERT_TRUE(game.walk->run_ticks(60));
    EXPECT_NE(viewer->spin(), auto_spin);
    EXPECT_EQ(viewer->hand_yaw(), held_yaw);
    EXPECT_EQ(viewer->posed().heading, static_cast<std::uint16_t>(viewer->spin() + held_yaw));
    // Moving the pointer with the button up does nothing.
    const auto yaw = viewer->hand_yaw(), pitch = viewer->hand_pitch();
    pointer_to(game, 100, 100);
    ASSERT_TRUE(game.walk->run_ticks(4));
    EXPECT_EQ(viewer->hand_yaw(), yaw);
    EXPECT_EQ(viewer->hand_pitch(), pitch);
    keep(game.walk->picture(), "viewer_dragged");
    // The next ship starts square.
    ASSERT_TRUE(press(*game.walk, "key:space"));
    EXPECT_EQ(viewer_of(game)->hand_yaw(), 0);
    EXPECT_EQ(viewer_of(game)->hand_pitch(), 0);
}

/// One notch of the wheel: pressed and let go before the tick, as the platform gives it.
void notch(front& game, const char* code) {
    game.walk->feed(key(code, true));
    game.walk->feed(key(code, false));
    ASSERT_TRUE(game.walk->run_ticks(1));
}

TEST(long_ebb_extras,
     the_wheel_zooms_the_model_between_half_and_three_times_and_the_next_one_starts_square) {
    SKIP_WITHOUT_LARGE_FILES();
    front game("starspeed_long_ebb_extras_zoom");
    ASSERT_TRUE(open_viewer(game));
    ASSERT_TRUE(game.walk->run_ticks(240));
    const auto* const viewer = viewer_of(game);
    EXPECT_EQ(viewer->zoom(), 16) << "sixteenths: 16 is the usual framing";
    const auto at_rest = fingerprint(game.walk->picture());
    notch(game, "mouse:wheel_up");
    EXPECT_EQ(viewer->zoom(), 18);
    EXPECT_EQ(viewer->showing().name, "The Marrow, salvage tug")
        << "a notch of the wheel is no key to move on";
    EXPECT_EQ(viewer->posed().zoom, 18);
    notch(game, "mouse:wheel_down");
    notch(game, "mouse:wheel_down");
    EXPECT_EQ(viewer->zoom(), 14);
    for (int i = 0; i < 40; ++i)
        notch(game, "mouse:wheel_down");
    EXPECT_EQ(viewer->zoom(), 8) << "half the usual size at the least";
    keep(game.walk->picture(), "viewer_zoom_out");
    for (int i = 0; i < 40; ++i)
        notch(game, "mouse:wheel_up");
    EXPECT_EQ(viewer->zoom(), 48) << "three times at the most";
    keep(game.walk->picture(), "viewer_zoom_in");
    EXPECT_NE(fingerprint(game.walk->picture()), at_rest);
    EXPECT_EQ(game.walk->screen_name(), "ship_view");
    // The next ship starts at the usual framing.
    ASSERT_TRUE(press(*game.walk, "key:space"));
    EXPECT_EQ(viewer_of(game)->zoom(), 16);
    EXPECT_EQ(viewer_of(game)->showing().name, "The Patient Hand");
}

/// Where a point of the model, `z` units ahead of its centre, stands in the space the eye looks
/// into: x across, y down, z away from the eye.
std::array<int, 3> point_of(const games::space3d::mat3& orientation, int z) {
    const auto v = games::space3d::transform({0, 0, static_cast<std::int16_t>(z)}, orientation);
    return {v[0], v[1], v[2]};
}

/// Which end of the model, ahead (1000) or behind (-1000) its centre, is nearer the eye.
int near_end_of(const games::space3d::mat3& orientation) {
    return point_of(orientation, 1000)[2] < point_of(orientation, -1000)[2] ? 1000 : -1000;
}

TEST(ship_view, a_tip_of_the_hand_lifts_the_near_end_from_any_heading) {
    const auto& tables = games::space3d::computed_trig_tables();
    const games::space3d::trig trig{tables.tables, tables.octants};
    using games::screens::ship_view_screen;
    constexpr std::uint16_t up = 0xF800, down = 0x0800; // (a drag up is a tip by the lesser angle)
    for (const std::uint16_t heading : {0x0000, 0x1000, 0x2000, 0x5000, 0x7000, 0xA000}) {
        const auto level = ship_view_screen::oriented(trig, heading, 0, 0);
        const auto level_half = ship_view_screen::oriented(trig, heading + 0x8000, 0, 0);
        const int near_end = near_end_of(level);
        if (std::abs(point_of(level, 1000)[2] - point_of(level, -1000)[2]) < 400)
            continue; // (seen from the side, neither end is the near one)
        ASSERT_EQ(near_end_of(level_half), -near_end) << "half a turn on, the other end is near";
        for (const auto tip : {up, down}) {
            const auto tipped = ship_view_screen::oriented(trig, heading, 0, tip);
            const auto tipped_half = ship_view_screen::oriented(trig, heading + 0x8000, 0, tip);
            const auto from = point_of(level, near_end), to = point_of(tipped, near_end);
            const auto from_half = point_of(level_half, -near_end),
                       to_half = point_of(tipped_half, -near_end);
            const int sign = tip == up ? -1 : 1; // (the eye's y is down)
            EXPECT_GT(sign * (to[1] - from[1]), 30) << "heading " << heading << " tip " << tip;
            for (int axis = 0; axis < 3; ++axis)
                EXPECT_NEAR(to[axis] - from[axis], to_half[axis] - from_half[axis], 3)
                    << "heading " << heading << " axis " << axis << ": the same on the screen";
            EXPECT_NEAR(to[0], from[0], 2) << "and not across it";
        }
    }
    // A ship its species tips is tipped by the hand about the same axis: the near end still rises.
    for (const std::uint16_t heading : {0x0000, 0x4000, 0x8000, 0xC000}) {
        const auto level = ship_view_screen::oriented(trig, heading, 0x0400, 0);
        const auto tipped = ship_view_screen::oriented(trig, heading, 0x0400, up);
        const int near_end = near_end_of(level);
        if (std::abs(point_of(level, 1000)[2] - point_of(level, -1000)[2]) >= 400)
            EXPECT_LT(point_of(tipped, near_end)[1], point_of(level, near_end)[1]) << heading;
    }
    // Without a tip the orientation is the one the original draws.
    EXPECT_EQ(ship_view_screen::oriented(trig, 0x1234, 0x0400, 0),
              games::space3d::object_orientation(trig, 0x1234, 0x0400, 0));
}

TEST(long_ebb_extras,
     a_drag_up_lifts_the_near_end_of_the_model_at_the_heading_it_has_and_half_a_turn_on) {
    SKIP_WITHOUT_LARGE_FILES();
    // The same viewer at the same tick; one run turns the model by hand across the page first (a
    // whole page is half a turn, to the last unit), and then both drag up by the same amount.
    std::array<int, 3> before[2], after[2];
    int near_end[2] = {};
    for (int turned = 0; turned < 2; ++turned) {
        front game(turned ? "starspeed_long_ebb_extras_pitch_turned"
                          : "starspeed_long_ebb_extras_pitch_plain");
        ASSERT_TRUE(open_viewer(game));
        const auto* const viewer = viewer_of(game);
        ASSERT_TRUE(game.walk->run_ticks(120));
        pointer_to(game, 0, 400);
        ASSERT_TRUE(game.walk->run_ticks(2));
        game.walk->feed(key("mouse:left", true));
        ASSERT_TRUE(game.walk->run_ticks(3)); // (held: its own turn waits)
        if (turned) {
            pointer_to(game, 959, 400);
            ASSERT_TRUE(game.walk->run_ticks(2));
            EXPECT_NEAR(viewer->hand_yaw(), 0x8000, 0x60) << "half a turn, to the unit";
        }
        const auto level = viewer->posed().orientation;
        near_end[turned] = near_end_of(level);
        before[turned] = point_of(level, near_end[turned]);
        pointer_to(game, turned ? 959 : 0, 340); // 60 units up
        ASSERT_TRUE(game.walk->run_ticks(2));
        EXPECT_EQ(viewer->hand_pitch(),
                  static_cast<std::uint16_t>(-60 * 0x8000 / viewer->layout().width));
        after[turned] = point_of(viewer->posed().orientation, near_end[turned]);
        keep(game.walk->picture(), turned ? "viewer_pitch_turned" : "viewer_pitch_plain");
        game.walk->feed(key("mouse:left", false));
        ASSERT_TRUE(game.walk->run_ticks(1));
    }
    EXPECT_EQ(near_end[0], -near_end[1]) << "half a turn on, the other end of the model is near";
    for (int turned = 0; turned < 2; ++turned) {
        EXPECT_LT(after[turned][1], before[turned][1]) << "the near end goes up";
        EXPECT_NEAR(after[turned][0], before[turned][0], 3) << "and not across";
    }
    EXPECT_NEAR(after[0][1] - before[0][1], after[1][1] - before[1][1], 12)
        << "the same rise at both headings";
}

TEST(long_ebb_extras, a_drag_on_another_screen_is_ignored_by_the_viewer_opened_after_it) {
    SKIP_WITHOUT_LARGE_FILES();
    front game("starspeed_long_ebb_extras_hand_other");
    ASSERT_TRUE(game.begin());
    ASSERT_TRUE(game.choose(2));
    ASSERT_EQ(game.walk->screen_name(), "extras");
    pointer_to(game, 400, 300);
    game.walk->feed(key("mouse:left", true));
    pointer_to(game, 600, 200);
    ASSERT_TRUE(game.walk->run_ticks(2));
    game.walk->feed(key("mouse:left", false));
    ASSERT_TRUE(game.walk->run_ticks(2));
    if (game.walk->screen_name() != "extras") // (a click on a line may have chosen it)
        GTEST_SKIP();
    ASSERT_TRUE(game.choose(0));
    ASSERT_EQ(game.walk->screen_name(), "ship_view");
    EXPECT_EQ(viewer_of(game)->hand_yaw(), 0);
    EXPECT_EQ(viewer_of(game)->hand_pitch(), 0);
}

/// Moves the cursor of the page on display to line `line` with the keys, and chooses it.
bool pick(front& game, std::size_t line) {
    for (int guard = 0; guard < 12; ++guard) {
        const auto* const shown = game.page();
        if (!shown)
            return false;
        if (static_cast<std::size_t>(shown->selected()) == line)
            return press(*game.walk, "key:return");
        if (!press(*game.walk, "key:down"))
            return false;
    }
    return false;
}

/// How many ships of the owner `side` the fight on display has in space now.
int ships_of(const front& game, int side) {
    const auto* const fight =
        dynamic_cast<const games::screens::combat_screen*>(game.run.session->screens().top());
    int count = 0;
    if (fight)
        for (int i = 0; i < fight->sim().count(); ++i)
            count += fight->sim().at(i).category == 5 && fight->sim().at(i).owner == side;
    return count;
}

/// Leaves a practice fight with the keys: Escape, the line that leaves, Return.
bool leave_practice(front& game) {
    return press(*game.walk, "key:escape") && game.walk->screen_name() == "pause_menu" &&
           press(*game.walk, "key:down") && press(*game.walk, "key:return");
}

TEST(long_ebb_extras, practice_combat_starts_each_fleet_and_leaving_goes_back_to_the_menus) {
    SKIP_WITHOUT_LARGE_FILES();
    front game("starspeed_long_ebb_extras_practice");
    ASSERT_TRUE(game.begin());
    ASSERT_TRUE(pick(game, 3)); // (Extras)
    struct fleet {
        std::size_t line;
        int side, ships;
    };
    // The kites (2 of the second people), two sparks, the hammer and its sparks, two skiffs, three.
    for (const auto& [line, side, ships] :
         std::vector<fleet>{{0, 2, 2}, {1, 3, 2}, {2, 3, 3}, {3, 4, 2}, {4, 4, 3}}) {
        ASSERT_EQ(game.walk->screen_name(), "extras");
        ASSERT_TRUE(pick(game, 1)); // (Practice combat)
        ASSERT_EQ(game.walk->screen_name(), "practice");
        ASSERT_TRUE(pick(game, line));
        ASSERT_EQ(game.walk->screen_name(), "practice_fight") << "line " << line;
        ASSERT_TRUE(game.walk->run_ticks(30));
        EXPECT_EQ(ships_of(game, side), ships) << "line " << line;
        // The tug is whole, with the practice tug's craft and plating aboard (rules/ship.json).
        const auto* const fight =
            dynamic_cast<const games::screens::combat_screen*>(game.run.session->screens().top());
        ASSERT_NE(fight, nullptr);
        const auto* const ship = fight->ship_model().declared();
        ASSERT_NE(ship, nullptr);
        EXPECT_EQ(ship->fitted_count(), 22);
        const auto& items = *game.run.host->data().items;
        for (const auto& [id, count] : std::vector<std::pair<const char*, int>>{
                 {"gnat", 20}, {"hornet", 20}, {"maul", 20}, {"hail_buoy", 3}, {"plating", 24}})
            EXPECT_EQ(ship->spares[static_cast<std::size_t>(items.find(id))], count) << id;
        if (line == 2)
            keep(game.walk->picture(), "practice_fight");
        ASSERT_TRUE(leave_practice(game)) << "line " << line;
        EXPECT_EQ(game.walk->screen_name(), "practice") << "leaving goes back to the fleets";
        ASSERT_TRUE(press(*game.walk, "key:escape"));
    }
    EXPECT_EQ(game.walk->screen_name(), "extras");
}

/// The bytes of a file.
std::string bytes_of(const std::filesystem::path& file) {
    std::ifstream in(file, std::ios::binary);
    std::ostringstream out;
    out << in.rdbuf();
    return out.str();
}

TEST(long_ebb_extras,
     practice_combat_and_the_viewer_leave_the_saved_game_and_the_ship_as_they_were) {
    SKIP_WITHOUT_LARGE_FILES();
    play game("starspeed_long_ebb_extras_save");
    ASSERT_TRUE(game.begin());
    auto& campaign = *game.run.game;
    // The game is played a little first, so that the ship is no new one: seven lumps of ice are in
    // the hold and the hornet is gone from it.
    {
        auto& cargo = campaign.world().get<games::trade::ship_cargo>(game.player());
        cargo.goods.add(game.item("ballast_ice"), 7 - cargo.goods.count(game.item("ballast_ice")));
        cargo.goods.add(game.item("hornet"), -cargo.goods.count(game.item("hornet")));
    }
    const auto before = campaign.save_file_named("before");
    ASSERT_TRUE(campaign.save_to(before));
    const auto ice_before = campaign.hold_count_of("ballast_ice");
    ASSERT_EQ(ice_before, std::optional<long long>(7));
    const auto hornets_before = campaign.hold_count_of("hornet");
    const auto variables_before = game.vars();
    const auto fight = [&](int species, int level) {
        games::hooks::screen_args args;
        args.numbers["species"] = species;
        args.numbers["level"] = level;
        auto screen = game.service<games::hooks::screen_catalog>().make(*game.run.host,
                                                                        "practice_fight", args);
        ASSERT_NE(screen, nullptr);
        game.run.session->screens().push(std::move(screen));
        ASSERT_TRUE(game.walk->run_ticks(30));
        // The ship fights: the fire key is held for a while, and the fleet shoots back.
        game.walk->feed(key("key:space", true));
        ASSERT_TRUE(game.walk->run_ticks(600));
        game.walk->feed(key("key:space", false));
        ASSERT_EQ(game.walk->screen_name(), "practice_fight");
        game.run.session->screens().pop();
        ASSERT_TRUE(game.walk->run_ticks(2));
    };
    for (const auto& [species, level] : {std::pair{2, 0}, {3, 1}, {4, 1}})
        fight(species, level);
    {
        auto viewer =
            game.service<games::hooks::screen_catalog>().make(*game.run.host, "ship_view", {});
        ASSERT_NE(viewer, nullptr);
        game.run.session->screens().push(std::move(viewer));
        ASSERT_TRUE(game.walk->run_ticks(60));
        game.run.session->screens().pop();
    }
    const auto after = campaign.save_file_named("after");
    ASSERT_TRUE(campaign.save_to(after));
    EXPECT_EQ(bytes_of(before), bytes_of(after)) << "a save made after is the save made before";
    EXPECT_EQ(campaign.hold_count_of("ballast_ice"), ice_before) << "the hold is as it was";
    EXPECT_EQ(campaign.hold_count_of("hornet"), hornets_before);
    EXPECT_EQ(game.vars(), variables_before) << "the story's variables are not touched";
}

} // namespace
