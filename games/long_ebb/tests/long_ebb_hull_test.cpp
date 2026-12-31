// The hull of The Long Ebb's tug: where a hit lands and what it wears, what is kept between fights
// and in saves, the plating that mends it in the engine room, Harbour, what the cockpit shows and
// says of it, and the end of a tug whose hull is gone.
// EBB_SHOTS names a folder the pictures are written to for a person to look at.
#include "core/rng.h"
#include "formats/modern/png.h"
#include "games/common/combat/ship_model.h"
#include "games/common/combat/ship_shape.h"
#include "games/common/screens/cockpit_menu.h"
#include "games/common/screens/engine_room.h"
#include "games/common/screens/screens.h"
#include "games/common/sequence/menu_screen.h"
#include "games/long_ebb/tests/long_ebb_pilot.h"
#include "games/long_ebb/tests/long_ebb_play.h"
#include "games/wide/screens/wide_combat_screen.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <gtest/gtest.h>
#include <set>
#include <string>
#include <vector>

namespace {

using namespace starspeed;
using namespace long_ebb_tests;
namespace ss = games::combat::standard_ship;
using games::combat::declared_ship;
using games::combat::hit_effect;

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

/// The tug as the game holds it.
declared_ship& tug(play& game) {
    return *game.view().player_model().declared();
}

int plating_of(play& game, const declared_ship& ship) {
    return ship.spares[static_cast<std::size_t>(game.item("plating"))];
}

int working_in(const declared_ship& ship, int bay) {
    return ship.working_in(bay);
}

int working(const declared_ship& ship) {
    int count = 0;
    for (std::size_t bay = 0; bay < ship.bays.size(); ++bay)
        count += ship.working_in(static_cast<int>(bay));
    return count;
}

games::screens::combat_screen* cockpit_of(play& game) {
    return dynamic_cast<games::screens::combat_screen*>(game.run.session->screens().top());
}

/// The ship a cockpit flies.
declared_ship& aboard(const games::screens::combat_screen& cockpit) {
    return *const_cast<games::combat::ship_model&>(cockpit.ship_model()).declared();
}

/// A fight of the game against `species`, on top and begun.
games::screens::combat_screen* a_fight(play& game, int species = 3, int level = 0) {
    game.run.session->screens().push(game.run.game->make_combat(species, level, false));
    game.walk->run_ticks(30);
    return cockpit_of(game);
}

/// Puts the fleet far behind the tug, so that it does nothing while a test looks at the tug.
void keep_the_fleet_away(const games::screens::combat_screen& cockpit) {
    auto& world = wide_world_of(cockpit);
    int n = 0;
    for (int i = 2; i < world.count; ++i)
        if (world.bodies[static_cast<std::size_t>(i)].category == 5) {
            put_body(world, i, 2000 * n, -60000, 0);
            world.bodies[static_cast<std::size_t>(i)].cooldown = 30000;
            ++n;
        }
}

void point_at(play& game, int x, int y) {
    game.walk->feed({input::input_event::kind::pointer, {}, false, x, y});
    game.walk->run_ticks(2);
}

void click_at(play& game, int x, int y) {
    point_at(game, x + 1, y);
    point_at(game, x, y);
    game.walk->feed(key("mouse:left", true));
    game.walk->run_ticks(1);
    game.walk->feed(key("mouse:left", false));
    game.walk->run_ticks(2);
}

games::screens::engine_room_screen* room_of(play& game) {
    return dynamic_cast<games::screens::engine_room_screen*>(game.run.session->screens().top());
}

/// Leaves the tug's rack with plating only, so that it stands in the first cell.
void only_plating(play& game, declared_ship& ship, int pieces) {
    std::fill(ship.spares.begin(), ship.spares.end(), 0);
    ship.spares[static_cast<std::size_t>(game.item("plating"))] = pieces;
    game.walk->run_ticks(3);
}

std::array<int, 2> first_cell() {
    const auto at =
        json_of("layouts/engine_room.json").at("rack").at("cells").at(0).get<std::array<int, 4>>();
    return {(at[0] + at[2]) / 2, (at[1] + at[3]) / 2};
}

std::array<int, 4> gauge_box() {
    return json_of("layouts/engine_room.json").at("hull").at("area").get<std::array<int, 4>>();
}

std::array<int, 2> gauge() {
    const auto at = gauge_box();
    return {(at[0] + at[2]) / 2, (at[1] + at[3]) / 2};
}

/// Moves the room's pointer from the rack to the gauge with the four directions of `codes` (left,
/// right, up, down) and says whether it got there.
bool steer_to_the_gauge(play& game, const std::array<const char*, 4>& codes) {
    const auto record = json_of("layouts/engine_room.json");
    const int step = record.value("key_step", 32);
    auto [x, y] = first_cell();
    const auto box = gauge_box();
    while (x < box[0] || x > box[2]) {
        const bool right = x < box[0];
        if (!press(*game.walk, codes[right ? 1 : 0]))
            return false;
        x += right ? step : -step;
        if (x < 0 || x > 4000)
            return false;
    }
    while (y < box[1] || y > box[3]) {
        const bool down = y < box[1];
        if (!press(*game.walk, codes[down ? 3 : 2]))
            return false;
        y += down ? step : -step;
        if (y < 0 || y > 4000)
            return false;
    }
    return true;
}

} // namespace

TEST(long_ebb_hull, a_hit_lands_where_the_table_says_it_may) {
    SKIP_WITHOUT_LARGE_FILES();
    play game("starspeed_long_ebb_hull_table");
    ASSERT_TRUE(game.begin());
    const declared_ship fresh = tug(game);
    ASSERT_TRUE(fresh.layout->hull);
    ASSERT_EQ(fresh.hull, 100);
    core::msc_lcg rng(11);
    constexpr int hits = 6000;
    std::vector<int> landed(fresh.bays.size() + 1, 0);
    for (int i = 0; i < hits; ++i) {
        auto ship = fresh;
        ss::hit_with_hull(ship, hit_effect::breaks, 40, 40, rng);
        ++landed[static_cast<std::size_t>(ship.last_hit)];
        if (ship.last_hit == ship.bay_count()) {
            ASSERT_EQ(ship.hull, 95);
            ASSERT_EQ(working(ship), working(fresh));
        } else {
            ASSERT_EQ(ship.hull, 100);
            ASSERT_EQ(working(ship), working(fresh) - 1);
        }
        ASSERT_EQ(ship.spares, fresh.spares);
        ASSERT_EQ(ship.plating, fresh.plating);
    }
    // The bays in the ship's order (drive, lance, screens, power, eyes), then the bare hull.
    const std::array<int, 6> percent{10, 15, 20, 10, 15, 30};
    ASSERT_EQ(landed.size(), percent.size());
    for (std::size_t i = 0; i < landed.size(); ++i)
        EXPECT_NEAR(100.0 * landed[i] / hits, percent[i], 2.0) << i;
}

TEST(long_ebb_hull, any_working_part_of_the_bay_may_be_the_one_that_breaks) {
    SKIP_WITHOUT_LARGE_FILES();
    play game("starspeed_long_ebb_hull_any_part");
    ASSERT_TRUE(game.begin());
    const declared_ship fresh = tug(game);
    core::msc_lcg rng(3);
    std::vector<std::set<std::size_t>> broken(fresh.bays.size());
    for (int i = 0; i < 4000; ++i) {
        auto ship = fresh;
        ss::hit_with_hull(ship, hit_effect::breaks, 40, 40, rng);
        if (ship.last_hit < ship.bay_count()) {
            const auto bay = static_cast<std::size_t>(ship.last_hit);
            for (std::size_t s = 0; s < ship.bays[bay].size(); ++s)
                if (fresh.bays[bay][s].working && !ship.bays[bay][s].working)
                    broken[bay].insert(s);
        }
    }
    for (std::size_t bay = 0; bay < broken.size(); ++bay)
        EXPECT_EQ(static_cast<int>(broken[bay].size()), working_in(fresh, static_cast<int>(bay)))
            << bay;
}

TEST(long_ebb_hull, what_breaks_nothing_wears_the_hull_in_proportion_and_spends_nothing) {
    SKIP_WITHOUT_LARGE_FILES();
    play game("starspeed_long_ebb_hull_wear");
    ASSERT_TRUE(game.begin());
    declared_ship ship = tug(game);
    ship.spares[static_cast<std::size_t>(game.item("plating"))] = 9;
    // A tug with nothing left to break anywhere: every hit is the hull's.
    for (auto& bay : ship.bays)
        for (auto& socket : bay)
            socket.part = -1, socket.hit = false;
    ship.refresh();
    const auto spares = ship.spares;
    core::msc_lcg rng(5);
    ss::hit_with_hull(ship, hit_effect::breaks, 40, 40, rng);
    EXPECT_EQ(ship.hull, 95);
    EXPECT_EQ(ship.last_hit, ship.bay_count());
    ss::hit_with_hull(ship, hit_effect::breaks, 80, 40, rng);
    EXPECT_EQ(ship.hull, 85);
    ss::hit_with_hull(ship, hit_effect::breaks, 120, 40, rng);
    EXPECT_EQ(ship.hull, 70);
    // A knock under a part wears by its size, to the nearest percent.
    ss::hit_with_hull(ship, hit_effect::breaks, 25, 40, rng);
    EXPECT_EQ(ship.hull, 67);
    ss::hit_with_hull(ship, hit_effect::upsets, 40, 40, rng);
    EXPECT_EQ(ship.hull, 62);
    // A point or two wears nothing and draws no number.
    const auto next = core::msc_lcg(rng).next15();
    ss::hit_with_hull(ship, hit_effect::breaks, 1, 40, rng);
    EXPECT_EQ(ship.hull, 62);
    EXPECT_EQ(core::msc_lcg(rng).next15(), next);
    for (int i = 0; i < 40; ++i)
        ss::hit_with_hull(ship, hit_effect::breaks, 80, 40, rng);
    EXPECT_EQ(ship.hull, 0);
    EXPECT_EQ(ship.spares, spares) << "no hit takes plating or a spare";
}

TEST(long_ebb_hull, the_hull_is_kept_in_saves_and_an_older_save_loads_whole) {
    SKIP_WITHOUT_LARGE_FILES();
    play game("starspeed_long_ebb_hull_saves");
    ASSERT_TRUE(game.begin());
    const auto layout = tug(game).layout;
    declared_ship ship = tug(game);
    const auto whole = games::combat::write_ship(ship);
    EXPECT_EQ(whole.find("\"hull\""), std::string::npos) << "a whole hull is not written";
    ship.hull = 55;
    const auto worn = games::combat::write_ship(ship);
    EXPECT_NE(worn.find("\"hull\":55"), std::string::npos);
    const auto read = games::combat::read_ship(layout, worn);
    ASSERT_TRUE(read) << read.error().message;
    EXPECT_EQ(read->hull, 55);
    const auto older = games::combat::read_ship(layout, whole);
    ASSERT_TRUE(older) << older.error().message;
    EXPECT_EQ(older->hull, 100);
    for (const char* bad : {"0", "101", "-3", "\"55\""}) {
        auto text = worn;
        text.replace(text.find("\"hull\":55") + 7, 2, bad);
        EXPECT_FALSE(games::combat::read_ship(layout, text)) << bad;
    }
    // Through the game, away from Harbour (which would mend it).
    ASSERT_TRUE(game.fly_to(1));
    tug(game).hull = 55;
    const auto file = game.run.game->save_file_named("worn");
    ASSERT_TRUE(game.run.game->save_to(file));
    tug(game).hull = 90;
    ASSERT_TRUE(game.run.game->load_from(file));
    EXPECT_EQ(tug(game).hull, 55);
}

TEST(long_ebb_hull, plating_chosen_in_the_rack_mends_ten_percent_a_click) {
    SKIP_WITHOUT_LARGE_FILES();
    play game("starspeed_long_ebb_hull_mend");
    ASSERT_TRUE(game.begin());
    tug(game).hull = 35;
    auto opened = game.run.game->make_named("engine_room", {});
    ASSERT_NE(opened, nullptr);
    game.run.session->screens().push(std::move(opened));
    game.walk->run_ticks(3);
    ASSERT_NE(room_of(game), nullptr);
    auto& ship = tug(game);
    only_plating(game, ship, 9);
    const auto [gx, gy] = gauge();
    const auto [rx, ry] = first_cell();

    // Without the plating chosen the gauge takes no click.
    click_at(game, gx, gy);
    EXPECT_EQ(ship.hull, 35);
    EXPECT_EQ(plating_of(game, ship), 9);
    // The mouse: choose it, then one piece a click.
    click_at(game, rx, ry);
    keep(game.walk->picture(), "engine_room_plating_chosen");
    click_at(game, gx, gy);
    EXPECT_EQ(ship.hull, 45);
    EXPECT_EQ(plating_of(game, ship), 8);
    click_at(game, gx, gy);
    EXPECT_EQ(ship.hull, 55);
    EXPECT_EQ(plating_of(game, ship), 7);
    keep(game.walk->picture(), "engine_room_hull_55");
    // A second click on it lets it go.
    click_at(game, rx, ry);
    click_at(game, gx, gy);
    EXPECT_EQ(ship.hull, 55);

    // The keys.
    point_at(game, rx + 1, ry);
    point_at(game, rx, ry);
    ASSERT_TRUE(press(*game.walk, "key:return"));
    ASSERT_TRUE(steer_to_the_gauge(game, {"key:left", "key:right", "key:up", "key:down"}));
    ASSERT_TRUE(press(*game.walk, "key:return"));
    EXPECT_EQ(ship.hull, 65);
    EXPECT_EQ(plating_of(game, ship), 6);

    // The pad (the plating is still chosen: let it go and choose it again).
    point_at(game, rx + 1, ry);
    point_at(game, rx, ry);
    ASSERT_TRUE(press(*game.walk, "pad:south"));
    ASSERT_TRUE(press(*game.walk, "pad:south"));
    ASSERT_TRUE(steer_to_the_gauge(
        game, {"pad:dpad_left", "pad:dpad_right", "pad:dpad_up", "pad:dpad_down"}));
    ASSERT_TRUE(press(*game.walk, "pad:south"));
    EXPECT_EQ(ship.hull, 75);
    EXPECT_EQ(plating_of(game, ship), 5);

    // The last of a mend stops at 100, and at 100 a click does nothing.
    ship.hull = 96;
    click_at(game, gx, gy);
    EXPECT_EQ(ship.hull, 100);
    EXPECT_EQ(plating_of(game, ship), 4);
    click_at(game, gx, gy);
    EXPECT_EQ(plating_of(game, ship), 4);

    // Leaving the room keeps what was done, and the hold has what is left.
    ASSERT_TRUE(press(*game.walk, "key:escape"));
    EXPECT_EQ(tug(game).hull, 100);
    EXPECT_EQ(game.held("plating"), 4);
}

TEST(long_ebb_hull, the_room_opened_in_a_fight_mends_the_ship_that_flies) {
    SKIP_WITHOUT_LARGE_FILES();
    play game("starspeed_long_ebb_hull_mend_in_a_fight");
    ASSERT_TRUE(game.begin());
    auto* const cockpit = a_fight(game);
    ASSERT_NE(cockpit, nullptr);
    keep_the_fleet_away(*cockpit);
    aboard(*cockpit).hull = 40;
    ASSERT_TRUE(press(*game.walk, "key:tab"));
    game.walk->run_ticks(2);
    ASSERT_NE(room_of(game), nullptr) << game.walk->screen_name();
    only_plating(game, aboard(*cockpit), 2);
    const auto [gx, gy] = gauge();
    const auto [rx, ry] = first_cell();
    click_at(game, rx, ry);
    click_at(game, gx, gy);
    click_at(game, gx, gy);
    EXPECT_EQ(aboard(*cockpit).hull, 60);
    EXPECT_EQ(plating_of(game, aboard(*cockpit)), 0);
    click_at(game, gx, gy);
    EXPECT_EQ(aboard(*cockpit).hull, 60) << "no plating is left";
    ASSERT_TRUE(press(*game.walk, "key:escape"));
    ASSERT_EQ(cockpit_of(game), cockpit);
    EXPECT_EQ(aboard(*cockpit).hull, 60);
    EXPECT_EQ(tug(game).hull, 60);
}

TEST(long_ebb_hull, harbour_mends_the_hull_and_says_so_once) {
    SKIP_WITHOUT_LARGE_FILES();
    play game("starspeed_long_ebb_hull_harbour");
    ASSERT_TRUE(game.begin());
    const int home = game.view().species_of("warden");
    int harbour = -1;
    for (int i = 0; i < 7; ++i)
        if (game.info(i).species == home)
            harbour = i;
    ASSERT_GE(harbour, 0);
    ASSERT_TRUE(game.fly_to(1));
    tug(game).hull = 40;
    ASSERT_TRUE(game.fly_to(harbour));
    for (int i = 0; i < 200 && !cockpit_of(game); ++i)
        game.walk->run_ticks(5);
    EXPECT_EQ(tug(game).hull, 100);
    const auto* const cockpit = cockpit_of(game);
    ASSERT_NE(cockpit, nullptr) << game.walk->screen_name();
    EXPECT_EQ(aboard(*cockpit).hull, 100);
    EXPECT_EQ(cockpit->banner(), "Harbour has mended your hull to 100 percent.");
    // Once: a cockpit made after says nothing of it.
    const auto again = game.run.game->make_combat(3, 0, false);
    const auto* const next = dynamic_cast<games::screens::combat_screen*>(again.get());
    ASSERT_NE(next, nullptr);
    EXPECT_NE(next->banner(), "Harbour has mended your hull to 100 percent.");
}

TEST(long_ebb_hull, the_cockpit_shows_the_hull_and_warns_in_red_when_it_is_low) {
    SKIP_WITHOUT_LARGE_FILES();
    play game("starspeed_long_ebb_hull_cockpit");
    ASSERT_TRUE(game.begin());
    auto* const cockpit = a_fight(game);
    ASSERT_NE(cockpit, nullptr);
    keep_the_fleet_away(*cockpit);
    json plate;
    for (const auto whole = json_of("layouts/cockpit.json"); const auto& dial : whole.at("dials"))
        if (dial.at("kind") == "plate")
            plate = dial.at("plate");
    ASSERT_FALSE(plate.is_null());
    const auto at = plate.at("at").get<std::array<int, 2>>();
    const auto size = plate.at("size").get<std::array<int, 2>>();
    const auto shown = [&](int hull, const char* name) {
        aboard(*cockpit).hull = hull;
        game.walk->run_ticks(16);
        const auto picture = game.walk->picture();
        keep(picture, name);
        const auto bytes = picture.pixels.size() / (static_cast<std::size_t>(picture.width) *
                                                    static_cast<std::size_t>(picture.height));
        // (The layout is of 960 across; the picture may be drawn larger.)
        const int scale = picture.width / 960;
        std::vector<std::uint8_t> out;
        for (int y = at[1] * scale; y < (at[1] + size[1]) * scale; ++y)
            for (int x = at[0] * scale * static_cast<int>(bytes);
                 x < (at[0] + size[0]) * scale * static_cast<int>(bytes); ++x)
                out.push_back(picture.pixels[static_cast<std::size_t>(
                    y * picture.width * static_cast<int>(bytes) + x)]);
        // The number stands in the middle of its window, both ways, whatever its length: the
        // window is the black of its corner, and what is not is the number. (Across, the middle
        // is the nearest whole unit to it; a numeral's own white is a pixel or two wider on one
        // side than the other.)
        const int wide = size[0] * scale, high = size[1] * scale, each = static_cast<int>(bytes);
        int left = wide, right = -1, top = high, bottom = -1;
        for (int y = 0; y < high; ++y)
            for (int x = 0; x < wide; ++x)
                for (int b = 0; b < each; ++b)
                    if (out[static_cast<std::size_t>((y * wide + x) * each + b)] !=
                        out[static_cast<std::size_t>(b)])
                        left = std::min(left, x), right = std::max(right, x),
                        top = std::min(top, y), bottom = std::max(bottom, y);
        EXPECT_GE(right, left) << name << ": no number is written";
        EXPECT_GE(left, 2 * scale) << name;
        EXPECT_GE(top, 2 * scale) << name;
        EXPECT_LE(std::abs(left - (wide - 1 - right)), 2 * scale) << name << ": across";
        EXPECT_LE(std::abs(top - (high - 1 - bottom)), scale) << name << ": down";
        return out;
    };
    const auto whole = shown(100, "cockpit_hull_100");
    const auto worn = shown(65, "cockpit_hull_65");
    const auto low = shown(20, "cockpit_hull_20");
    const auto least = shown(8, "cockpit_hull_8");
    EXPECT_NE(whole, worn);
    EXPECT_NE(worn, low);
    EXPECT_NE(low, least);
    // (At nought the tug is breaking up and the cockpit shakes, so its window is not where the
    // layout has it: the picture is kept to be looked at, and nothing is measured in it.)
    aboard(*cockpit).hull = 0;
    game.walk->run_ticks(16);
    keep(game.walk->picture(), "cockpit_hull_0");
}

TEST(long_ebb_hull, a_hit_is_said_the_low_hull_is_warned_of_and_at_nought_the_tug_explodes) {
    SKIP_WITHOUT_LARGE_FILES();
    play game("starspeed_long_ebb_hull_struck");
    ASSERT_TRUE(game.begin());
    auto* const cockpit = a_fight(game, 3, 1);
    ASSERT_NE(cockpit, nullptr);
    aboard(*cockpit).hull = 31;
    bool warned = false, burst = false;
    const auto watching = cockpit->watch();
    // (The tug sits with its hands off the keys while the fleet hits it: the first wear takes it
    // under 30, and it is then left all but gone for a later hit to finish.)
    for (int tick = 0; tick < 70 * 600 && !watching.expired(); tick += 2) {
        game.walk->run_ticks(2);
        if (watching.expired())
            break;
        if (!warned && cockpit->banner().find("WARNING: hull at ") == 0) {
            warned = true;
            EXPECT_LE(aboard(*cockpit).hull, 30);
            EXPECT_GT(aboard(*cockpit).hull, 0);
            aboard(*cockpit).hull = 1;
        }
        if (cockpit->exploding()) {
            EXPECT_EQ(aboard(*cockpit).hull, 0);
            EXPECT_EQ(cockpit->banner(), "Hull breached. The Marrow is breaking up.");
            if (!burst && !dynamic_cast<const games::screens::wide_combat_screen&>(*cockpit)
                               .death_bursts()
                               .items()
                               .empty()) {
                game.walk->run_ticks(24);
                keep(game.walk->picture(), "cockpit_exploding");
                burst = true;
            }
        }
    }
    EXPECT_TRUE(warned);
    EXPECT_TRUE(burst);
    EXPECT_EQ(game.walk->screen_name(), "destroyed");
}

TEST(long_ebb_hull, a_tug_destroyed_ends_the_game_and_a_save_may_be_loaded) {
    SKIP_WITHOUT_LARGE_FILES();
    play game("starspeed_long_ebb_hull_game_over");
    ASSERT_TRUE(game.begin());
    ASSERT_TRUE(game.fly_to(1));
    tug(game).hull = 55;
    ASSERT_TRUE(game.run.game->save_to(game.run.game->save_file_named("before")));
    const auto saved = game.run.game->saved_names();
    auto* const cockpit = a_fight(game);
    ASSERT_NE(cockpit, nullptr);
    keep_the_fleet_away(*cockpit);
    aboard(*cockpit).hull = 0;
    game.walk->run_ticks(8);
    ASSERT_TRUE(cockpit->exploding());
    // No order is taken: no pause, no save, no pod.
    ASSERT_TRUE(press(*game.walk, "key:escape"));
    ASSERT_EQ(cockpit_of(game), cockpit);
    ASSERT_TRUE(press_with(*game.walk, "key:left_alt", "key:g"));
    ASSERT_EQ(cockpit_of(game), cockpit);
    game.walk->run_ticks(400);
    ASSERT_EQ(game.walk->screen_name(), "destroyed");
    keep(game.walk->picture(), "destroyed_page");
    EXPECT_EQ(game.run.game->saved_names(), saved) << "nothing is saved of a tug destroyed";
    EXPECT_EQ(tug(game).hull, 100) << "the game that was is forgotten";
    // Load game is the first line.
    ASSERT_TRUE(press(*game.walk, "key:return"));
    game.walk->run_ticks(6);
    ASSERT_EQ(game.walk->screen_name(), "file_dialog");
    for (const char c : std::string("before"))
        ASSERT_TRUE(press(*game.walk, ("key:" + std::string(1, c)).c_str()));
    ASSERT_TRUE(press(*game.walk, "key:return"));
    game.walk->run_ticks(400);
    EXPECT_NE(game.walk->screen_name(), "destroyed");
    EXPECT_NE(game.walk->screen_name(), "file_dialog");
    EXPECT_NE(game.walk->screen_name(), "main_menu") << "the game read is played";
    EXPECT_EQ(tug(game).hull, 55);
}

TEST(long_ebb_hull, the_page_after_the_end_goes_to_the_main_menu) {
    SKIP_WITHOUT_LARGE_FILES();
    play game("starspeed_long_ebb_hull_main_menu");
    ASSERT_TRUE(game.begin());
    auto* const cockpit = a_fight(game);
    ASSERT_NE(cockpit, nullptr);
    keep_the_fleet_away(*cockpit);
    // From the turret.
    ASSERT_TRUE(press(*game.walk, "key:space"));
    game.walk->run_ticks(20);
    ASSERT_EQ(cockpit->sim().viewpoint(), 1);
    aboard(*cockpit).hull = 0;
    game.walk->run_ticks(30);
    ASSERT_TRUE(cockpit->exploding());
    EXPECT_EQ(cockpit->sim().viewpoint(), 1) << "the end is seen from the turret";
    keep(game.walk->picture(), "turret_exploding");
    game.walk->run_ticks(400);
    ASSERT_EQ(game.walk->screen_name(), "destroyed");
    ASSERT_TRUE(press(*game.walk, "key:down"));
    ASSERT_TRUE(press(*game.walk, "key:return"));
    game.walk->run_ticks(60);
    EXPECT_TRUE(through_the_title(*game.walk)) << game.walk->screen_name();
}

TEST(long_ebb_hull, a_drone_flown_as_the_tug_explodes_is_left_for_the_cockpit) {
    SKIP_WITHOUT_LARGE_FILES();
    play game("starspeed_long_ebb_hull_drone");
    ASSERT_TRUE(game.begin());
    auto* const cockpit = a_fight(game);
    ASSERT_NE(cockpit, nullptr);
    keep_the_fleet_away(*cockpit);
    ASSERT_TRUE(press(*game.walk, "key:h"));
    game.walk->run_ticks(60);
    ASSERT_GE(cockpit->sim().viewpoint(), 2);
    aboard(*cockpit).hull = 0;
    game.walk->run_ticks(30);
    ASSERT_TRUE(cockpit->exploding());
    EXPECT_EQ(cockpit->sim().viewpoint(), 0);
    game.walk->run_ticks(400);
    EXPECT_EQ(game.walk->screen_name(), "destroyed");
}

TEST(long_ebb_hull, a_tug_whose_pod_is_away_does_not_end_the_game) {
    SKIP_WITHOUT_LARGE_FILES();
    play game("starspeed_long_ebb_hull_pod");
    ASSERT_TRUE(game.begin());
    auto* const cockpit = a_fight(game);
    ASSERT_NE(cockpit, nullptr);
    keep_the_fleet_away(*cockpit);
    ASSERT_TRUE(press_with(*game.walk, "key:left_shift", "key:escape"));
    game.walk->run_ticks(20);
    ASSERT_GE(cockpit->sim().viewpoint(), 2) << "the pod is away";
    const auto watching = cockpit->watch();
    aboard(*cockpit).hull = 0;
    bool exploded = false;
    for (int tick = 0; tick < 70 * 90 && !watching.expired(); tick += 10) {
        game.walk->run_ticks(10);
        if (!watching.expired())
            exploded = exploded || cockpit->exploding();
    }
    EXPECT_FALSE(exploded);
    EXPECT_TRUE(watching.expired()) << "the pod's flight ends";
    EXPECT_NE(game.walk->screen_name(), "destroyed");
    EXPECT_GT(tug(game).hull, 0);
}
