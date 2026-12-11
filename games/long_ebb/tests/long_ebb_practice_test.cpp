// The practice engine room of The Long Ebb: opened from inside a practice fight by the key that
// opens the engine room in a game, with the practice tug's spares to hand; the fight holds still
// meanwhile and goes on after with the tug as it was fitted; what the fight breaks or spends is
// mended only with spares there and is whole again in the next fight, while what was moved stays;
// a button makes the tug new again; and nothing of it touches the game being played or its saves.
// EBB_PRACTICE_SHOTS names a folder the pictures are written to for a person to look at.
#include "core/rng.h"
#include "formats/modern/png.h"
#include "games/common/campaign/world_vars.h"
#include "games/common/combat/ship_model.h"
#include "games/common/combat/ship_shape.h"
#include "games/common/hooks/screen_catalog.h"
#include "games/common/screens/engine_room.h"
#include "games/common/screens/screens.h"
#include "games/common/sequence/menu_screen.h"
#include "games/long_ebb/tests/long_ebb_pilot.h"
#include "games/long_ebb/tests/long_ebb_play.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <gtest/gtest.h>
#include <map>
#include <set>
#include <sstream>
#include <string>
#include <vector>

namespace {

using namespace starspeed;
using namespace long_ebb_tests;
using box = std::array<int, 4>;

/// How many of each craft and of plating the practice tug is stocked with (rules/ship.json).
constexpr int stocked_craft = 20, stocked_plating = 24;

void keep(const content::image& image, const std::string& name) {
    const char* const folder = std::getenv("EBB_PRACTICE_SHOTS");
    if (!folder)
        return;
    if (const auto png = formats::encode_png(image)) {
        std::ofstream out(std::filesystem::path(folder) / (name + ".png"), std::ios::binary);
        out.write(reinterpret_cast<const char*>(png->data()),
                  static_cast<std::streamsize>(png->size()));
    }
}

json room_record() {
    return json_of("layouts/engine_room.json");
}

std::array<int, 2> middle(const box& at) {
    return {(at[0] + at[2]) / 2, (at[1] + at[3]) / 2};
}

/// The middle of the place a socket is clicked at.
std::array<int, 2> socket_at(std::size_t bay, std::size_t socket) {
    return middle(room_record().at("picks").at(bay).at(socket).at("area").get<box>());
}

/// The game at its main menu.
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
    int item(const char* id) const { return run.host->data().items->find(id); }
    games::sequence::menu_screen* page() const {
        return dynamic_cast<games::sequence::menu_screen*>(run.session->screens().top());
    }
    /// Moves the cursor of the page to `line` with the keys and chooses it.
    bool pick(std::size_t line) {
        for (int guard = 0; guard < 12; ++guard) {
            const auto* const shown = page();
            if (!shown)
                return false;
            const auto at = static_cast<std::size_t>(shown->selected());
            if (at == line)
                return press(*walk, "key:return");
            if (!press(*walk, at < line ? "key:down" : "key:up"))
                return false;
        }
        return false;
    }
    /// From the main menu to the practice page.
    bool to_practice() {
        return pick(3) && walk->screen_name() == "extras" && pick(1) &&
               walk->screen_name() == "practice";
    }
    games::screens::combat_screen* fight() const {
        return dynamic_cast<games::screens::combat_screen*>(run.session->screens().top());
    }
    bool leave_fight() {
        return press(*walk, "key:escape") && walk->screen_name() == "pause_menu" &&
               press(*walk, "key:down") && press(*walk, "key:return");
    }
    /// The practice ship that is kept from one fight to the next.
    games::combat::declared_ship& tug() { return *run.game->practice_ship()->declared(); }
    std::string written() { return games::combat::write_ship(tug()); }
    /// From the practice page into the fight of a line.
    ::testing::AssertionResult to_fight(std::size_t line = 0) {
        if (!pick(line) || walk->screen_name() != "practice_fight")
            return ::testing::AssertionFailure() << "no practice fight of line " << line;
        walk->run_ticks(30);
        flying = fight();
        return flying ? ::testing::AssertionSuccess()
                      : ::testing::AssertionFailure() << "the fight is not on top";
    }
    /// The ship the fight flies (its room's spares are its own while the room is open).
    games::combat::declared_ship& aboard() {
        return *const_cast<games::combat::ship_model&>(flying->ship_model()).declared();
    }
    /// The key that opens the engine room.
    ::testing::AssertionResult open_room() {
        if (!press(*walk, "key:tab") || walk->screen_name() != "practice_engine_room")
            return ::testing::AssertionFailure() << "no room, but " << walk->screen_name();
        walk->run_ticks(2);
        return ::testing::AssertionSuccess();
    }
    /// Leaves the room by `code` for the fight it was opened from.
    ::testing::AssertionResult close_room(const char* code = "key:escape") {
        if (!press(*walk, code) || walk->screen_name() != "practice_fight" || fight() != flying)
            return ::testing::AssertionFailure() << "not back in the fight";
        walk->run_ticks(16);
        return ::testing::AssertionSuccess();
    }
    int spare(const char* id) { return aboard().spares[static_cast<std::size_t>(item(id))]; }

    void point_at(std::array<int, 2> at) {
        walk->feed({input::input_event::kind::pointer, {}, false, at[0], at[1]});
        walk->run_ticks(2);
    }
    void click_at(std::array<int, 2> at, const char* button = "mouse:left") {
        point_at({at[0] + 1, at[1]});
        point_at(at);
        walk->feed(key(button, true));
        walk->run_ticks(1);
        walk->feed(key(button, false));
        walk->run_ticks(2);
    }
    void notch(const char* code) {
        walk->feed(key(code, true));
        walk->feed(key(code, false));
        walk->run_ticks(2);
    }
    /// Clicks the cell of the rack that holds the part `id`, scrolling to it.
    ::testing::AssertionResult click_in_rack(const std::string& id) {
        static const std::vector<std::string> order{
            "spin_coil",  "thrust_bell", "lance_emitter", "lance_lens", "fore_screen",
            "aft_screen", "cell_stack",  "star_compass",  "range_eye",  "plating",
            "gun_mind",   "wing_mind",   "gnat",          "hornet",     "maul",
            "scoop_pod",  "hail_buoy",   "seed_case"};
        std::size_t index = 0;
        for (const auto& other : order) {
            if (other == id)
                break;
            index += spare(other.c_str()) > 0 ? 1 : 0;
        }
        if (spare(id.c_str()) <= 0)
            return ::testing::AssertionFailure() << "no spare " << id;
        const auto cells = room_record().at("rack").at("cells").get<std::vector<box>>();
        point_at(middle(cells[4]));
        for (int i = 0; i < 20; ++i)
            notch("mouse:wheel_up");
        std::size_t cell = index;
        for (; cell >= cells.size(); --cell)
            notch("mouse:wheel_down");
        click_at(middle(cells[cell]));
        return ::testing::AssertionSuccess();
    }
    /// With the room open: takes the part out of every socket of the bay that takes `id` and
    /// fills each with it, by clicking the sockets.
    ::testing::AssertionResult fill_bay(std::size_t bay, const std::string& id) {
        const int part = item(id.c_str());
        std::vector<std::size_t> takes;
        for (std::size_t s = 0; s < aboard().bays[bay].size(); ++s)
            if (aboard().layout->bays[bay].sockets[s].takes.front() == part)
                takes.push_back(s);
        for (const auto s : takes)
            if (aboard().bays[bay][s].part >= 0)
                click_at(socket_at(bay, s));
        for (const auto s : takes)
            click_at(socket_at(bay, s));
        for (const auto s : takes)
            if (aboard().bays[bay][s].part != part)
                return ::testing::AssertionFailure()
                       << "bay " << bay << " socket " << s << " did not take " << id;
        if (takes.empty())
            return ::testing::AssertionFailure() << "no socket of bay " << bay << " takes " << id;
        return ::testing::AssertionSuccess();
    }
    /// The same without the screen, for a test of the fight.
    void fit(std::size_t bay, std::size_t socket, const char* id) {
        tug().bays[bay][socket].part = id ? item(id) : -1;
        tug().refresh();
    }

    /// Hits that land, as the fight gives them to the ship, until the bay has lost a part.
    ::testing::AssertionResult break_a_part_of(std::size_t bay) {
        auto& ship = const_cast<games::combat::ship_model&>(flying->ship_model());
        const int before = aboard().working_in(static_cast<int>(bay));
        core::msc_lcg rng(7);
        for (int i = 0; i < 600; ++i) {
            ship.hit(games::combat::hit_effect::breaks, 40, rng);
            if (aboard().working_in(static_cast<int>(bay)) < before) {
                walk->run_ticks(16);
                return ::testing::AssertionSuccess();
            }
        }
        return ::testing::AssertionFailure() << "nothing of bay " << bay << " broke";
    }

    long_ebb_run run;
    std::unique_ptr<games::headless_run> walk;
    games::screens::combat_screen* flying = nullptr;
};

/// The parts of a ship's sockets, bay by bay.
std::vector<int> fitting(const games::combat::declared_ship& ship) {
    std::vector<int> parts;
    for (const auto& bay : ship.bays)
        for (const auto& socket : bay)
            parts.push_back(socket.part);
    return parts;
}

constexpr std::size_t drive = 0, lance = 1, screens_bay = 2, power = 3, eyes = 4;

TEST(long_ebb_practice, the_room_is_opened_in_a_practice_fight_and_left_for_the_same_fight) {
    SKIP_WITHOUT_LARGE_FILES();
    front game("starspeed_long_ebb_practice_reach");
    ASSERT_TRUE(game.begin());
    const auto screens =
        ext::service_ref<games::hooks::screen_catalog>(game.run.host->services())->names();
    EXPECT_EQ(std::ranges::find(screens, "practice_engine_room"), screens.end());
    ASSERT_TRUE(game.to_practice());
    std::vector<std::string> lines;
    for (const auto& item : game.page()->items())
        lines.push_back(item.label);
    ASSERT_EQ(lines.size(), 6u) << "the five fleets and Back";
    for (const auto& line : lines)
        EXPECT_EQ(line.find("Engine"), std::string::npos) << line;
    game.walk->run_ticks(3);
    keep(game.walk->picture(), "practice_menu");
    ASSERT_TRUE(game.to_fight(2));
    // The key; the fight holds still while the room is open, and Escape goes back to it.
    ASSERT_TRUE(game.open_room());
    keep(game.walk->picture(), "practice_room");
    const auto held = wide_world_of(*game.flying).hash();
    const int frames = game.flying->frames();
    game.walk->run_ticks(300);
    EXPECT_EQ(wide_world_of(*game.flying).hash(), held);
    EXPECT_EQ(game.flying->frames(), frames);
    game.point_at(socket_at(lance, 4));
    game.point_at(socket_at(lance, 5)); // (an empty socket, whose words say what it takes)
    keep(game.walk->picture(), "practice_room_empty_socket");
    ASSERT_TRUE(game.close_room());
    EXPECT_GT(game.flying->frames(), frames) << "the same fight goes on";
    // The key that opened it, the right button and the pad's east button leave it too.
    ASSERT_TRUE(game.open_room());
    ASSERT_TRUE(game.close_room("key:tab"));
    ASSERT_TRUE(game.open_room());
    game.click_at({700, 500}, "mouse:right");
    EXPECT_EQ(game.walk->screen_name(), "practice_fight");
    ASSERT_TRUE(game.open_room());
    ASSERT_TRUE(game.close_room("pad:east"));
    // From the blaster turret as well.
    ASSERT_TRUE(press(*game.walk, "key:space"));
    game.walk->run_ticks(10);
    ASSERT_EQ(game.flying->sim().viewpoint(), 1);
    ASSERT_TRUE(game.open_room());
    ASSERT_TRUE(game.close_room());
    EXPECT_EQ(game.flying->sim().viewpoint(), 1);
}

TEST(long_ebb_practice, the_wheel_over_the_rack_scrolls_it_and_nowhere_else) {
    SKIP_WITHOUT_LARGE_FILES();
    front game("starspeed_long_ebb_practice_wheel");
    ASSERT_TRUE(game.begin());
    ASSERT_TRUE(game.to_practice());
    ASSERT_TRUE(game.to_fight());
    ASSERT_TRUE(game.open_room());
    const auto cells = room_record().at("rack").at("cells").get<std::vector<box>>();
    auto* const room = dynamic_cast<games::screens::engine_room_screen*>(
        game.run.session->screens().top());
    ASSERT_NE(room, nullptr);
    // (The stocked tug holds more kinds than the rack shows at once. The room takes the mouse's
    // place when it moves.)
    game.point_at({middle(cells[4])[0] + 1, middle(cells[4])[1]});
    game.point_at(middle(cells[4]));
    EXPECT_EQ(room->rack_scroll(), 0);
    game.notch("mouse:wheel_down");
    EXPECT_EQ(room->rack_scroll(), 1);
    game.notch("mouse:wheel_down");
    EXPECT_EQ(room->rack_scroll(), 2);
    game.notch("mouse:wheel_up");
    EXPECT_EQ(room->rack_scroll(), 1);
    game.point_at(socket_at(lance, 0));
    game.notch("mouse:wheel_down");
    EXPECT_EQ(room->rack_scroll(), 1) << "the wheel away from the rack";
}

TEST(long_ebb_practice, the_tug_is_a_new_games_and_is_stocked_for_every_socket) {
    SKIP_WITHOUT_LARGE_FILES();
    front game("starspeed_long_ebb_practice_stock");
    ASSERT_TRUE(game.begin());
    const auto& layout = game.run.host->data().ship_layout;
    ASSERT_NE(layout, nullptr);
    const auto fresh = games::combat::declared_ship::fresh(layout);
    const auto& tug = game.tug();
    for (std::size_t b = 0; b < fresh.bays.size(); ++b)
        for (std::size_t s = 0; s < fresh.bays[b].size(); ++s)
            EXPECT_EQ(tug.bays[b][s].part, fresh.bays[b][s].part) << "bay " << b << " " << s;
    std::map<int, int> places;
    for (const auto& bay : layout->bays)
        for (const auto& socket : bay.sockets)
            for (const int part : socket.takes)
                ++places[part];
    // (To what the new game has loose, the second Ebb clock and range eye, a spare is added for
    // every socket.)
    EXPECT_EQ(places.size(), 11u);
    for (const auto& [part, count] : places) {
        const auto& id = layout->item_ids[static_cast<std::size_t>(part)];
        const int loose = id == "star_compass" || id == "range_eye" ? 1 : 0;
        EXPECT_EQ(tug.spares[static_cast<std::size_t>(part)], count + loose) << id;
    }
    const std::map<std::string, int> carried{{"gnat", stocked_craft}, {"hornet", stocked_craft},
                                             {"maul", stocked_craft}, {"plating", stocked_plating},
                                             {"hail_buoy", 6},        {"seed_case", 6},
                                             {"scoop_pod", 2}};
    for (const auto& [id, count] : carried)
        EXPECT_EQ(tug.spares[static_cast<std::size_t>(game.item(id.c_str()))], count) << id;
}

TEST(long_ebb_practice, every_socket_can_be_filled_from_the_stock) {
    SKIP_WITHOUT_LARGE_FILES();
    front game("starspeed_long_ebb_practice_fill");
    ASSERT_TRUE(game.begin());
    ASSERT_TRUE(game.to_practice());
    const auto stocked = game.tug().spares;
    ASSERT_TRUE(game.to_fight());
    ASSERT_TRUE(game.open_room());
    EXPECT_EQ(game.aboard().spares, stocked) << "the practice tug's spares are to hand";
    const auto layout = game.run.host->data().ship_layout;
    for (std::size_t bay = 0; bay < layout->bays.size(); ++bay) {
        std::set<int> kinds;
        for (const auto& socket : layout->bays[bay].sockets)
            kinds.insert(socket.takes.front());
        for (const int part : kinds)
            EXPECT_TRUE(game.fill_bay(bay, layout->item_ids[static_cast<std::size_t>(part)]));
    }
    EXPECT_EQ(game.aboard().fitted_count(), 28);
    EXPECT_EQ(game.aboard().bays[eyes][3].part, game.item("wing_mind"));
    game.point_at(socket_at(eyes, 3));
    keep(game.walk->picture(), "practice_room_filled");
    // What was set is the practice tug's, and is there in the room again and in the next fight.
    const auto left = fitting(game.aboard());
    ASSERT_TRUE(game.close_room());
    EXPECT_EQ(fitting(game.tug()), left);
    for (const char* id : {"spin_coil", "thrust_bell", "lance_emitter", "lance_lens"})
        EXPECT_EQ(game.spare(id), 0) << "the spare parts stay behind in a fight: " << id;
    ASSERT_TRUE(game.open_room());
    EXPECT_EQ(fitting(game.aboard()), left);
    EXPECT_EQ(game.aboard().spares, game.tug().spares);
    ASSERT_TRUE(game.close_room());
    ASSERT_TRUE(game.leave_fight());
    ASSERT_TRUE(game.to_fight());
    EXPECT_EQ(fitting(game.aboard()), left);
}

TEST(long_ebb_practice, a_part_fitted_in_a_fight_counts_at_once) {
    SKIP_WITHOUT_LARGE_FILES();
    front game("starspeed_long_ebb_practice_midfight");
    at_a_pace_of_100(game.run);
    ASSERT_TRUE(game.begin());
    ASSERT_TRUE(game.to_practice());
    ASSERT_TRUE(game.to_fight(2));
    const auto& ship = game.flying->ship_model();
    ASSERT_EQ(ship.main_gun_delay(), 24);
    ASSERT_EQ(game.flying->sim().at(0).top_speed, 1034); // (90 at the old speed)
    ASSERT_EQ(game.flying->radar().reach(), 150);
    const auto objects = game.flying->sim().count();
    const int hits = game.flying->hits_taken();
    ASSERT_TRUE(game.open_room());
    ASSERT_TRUE(game.fill_bay(lance, "lance_emitter"));
    ASSERT_TRUE(game.fill_bay(screens_bay, "fore_screen"));
    ASSERT_TRUE(game.fill_bay(power, "cell_stack"));
    ASSERT_TRUE(game.fill_bay(eyes, "range_eye"));
    ASSERT_TRUE(game.fill_bay(drive, "thrust_bell"));
    ASSERT_TRUE(game.close_room());
    EXPECT_EQ(game.flying->sim().count(), objects) << "the fight was not begun again";
    EXPECT_GE(game.flying->hits_taken(), hits);
    EXPECT_EQ(ship.main_gun_delay(), 20);
    EXPECT_EQ(ship.main_gun_damage(), 150) << "its two lenses stay";
    EXPECT_EQ(ship.shield_front(), 4);
    EXPECT_EQ(ship.shield_front_extra(), 40);
    EXPECT_EQ(ship.shield_back(), 4);
    EXPECT_EQ(ship.drive_percent(), 115);
    // (Four cell stacks and the bells' 15 percent: 2,379 at the shipped speed, 207 at the old.)
    EXPECT_EQ(game.flying->sim().at(0).top_speed, 4 * 36 * 115 * at_the_ships_speed(125) / 10000);
    EXPECT_EQ(game.flying->sim().at(0).top_speed, 2379);
    EXPECT_EQ(game.flying->radar().reach(), 150);
    EXPECT_EQ(ship.turret().barrels.size(), 4u);
    EXPECT_TRUE(ship.turret().barrels[3].present);
    auto& world = wide_world_of(*game.flying);
    EXPECT_EQ(world.shield_front_extra, 40);
    EXPECT_EQ(world.player_drive_percent, 115);
    EXPECT_EQ(world.thrust_of_player(), at_the_ships_speed(64) * 115 / 100); // (846; was 73)
    // The lance fires at its new pace, and the coils turn the tug faster.
    game.walk->run_ticks(100);
    game.walk->feed(key("key:return", true));
    game.walk->run_ticks(20);
    game.walk->feed(key("key:return", false));
    EXPECT_EQ(game.flying->instruments().gun_delay, 20);
    keep(game.walk->picture(), "practice_fight_refitted");
    ASSERT_TRUE(game.open_room());
    ASSERT_TRUE(game.fill_bay(drive, "spin_coil"));
    ASSERT_TRUE(game.close_room());
    EXPECT_EQ(world.bodies[0].turn_rate, 8192 * 115 / 100);
}

TEST(long_ebb_practice, what_a_fight_breaks_is_mended_only_with_spares_and_nothing_else_is) {
    SKIP_WITHOUT_LARGE_FILES();
    front game("starspeed_long_ebb_practice_mend");
    ASSERT_TRUE(game.begin());
    ASSERT_TRUE(game.to_practice());
    const auto before = game.written();
    ASSERT_TRUE(game.to_fight());
    ASSERT_TRUE(press(*game.walk, "key:t"));
    ASSERT_TRUE(press(*game.walk, "key:g"));
    game.walk->run_ticks(30);
    const int gnats = game.spare("gnat");
    ASSERT_EQ(gnats, stocked_craft - 1);
    ASSERT_TRUE(game.break_a_part_of(screens_bay));
    const int plating = game.spare("plating");
    const auto& bay = game.aboard().bays[screens_bay];
    const auto broken = static_cast<std::size_t>(
        std::ranges::find_if(bay, [](const auto& s) { return s.part < 0 && s.hit; }) - bay.begin());
    ASSERT_LT(broken, bay.size());
    const auto fitted = fitting(game.aboard());
    // Looked at and left: nothing is mended, and the practice tug has the part still.
    ASSERT_TRUE(game.open_room());
    EXPECT_TRUE(game.aboard().bays[screens_bay][broken].hit) << "it is shown as broken";
    keep(game.walk->picture(), "practice_room_broken");
    ASSERT_TRUE(game.close_room());
    EXPECT_EQ(fitting(game.aboard()), fitted);
    EXPECT_EQ(game.written(), before);
    // A click on the broken socket fits a spare, from the stock.
    ASSERT_TRUE(game.open_room());
    const int fore = game.spare("fore_screen"), aft = game.spare("aft_screen");
    // (The hull's damage toward the next broken part, which no work in the room takes away.)
    auto& world = wide_world_of(*game.flying);
    world.bodies[0].damage_taken = 5;
    game.click_at(socket_at(screens_bay, broken));
    EXPECT_EQ(world.bodies[0].damage_taken, 5);
    ASSERT_GE(game.aboard().bays[screens_bay][broken].part, 0);
    EXPECT_FALSE(game.aboard().bays[screens_bay][broken].hit);
    EXPECT_EQ(game.spare("fore_screen") + game.spare("aft_screen"), fore + aft - 1);
    ASSERT_TRUE(game.close_room());
    EXPECT_EQ(game.spare("gnat"), gnats) << "the craft spent stay spent";
    EXPECT_EQ(game.spare("plating"), plating);
    // The stock the fight has to hand is the less by that part, in this fight only.
    ASSERT_TRUE(game.open_room());
    EXPECT_EQ(game.spare("fore_screen") + game.spare("aft_screen"), fore + aft - 1);
    ASSERT_TRUE(game.close_room());
    ASSERT_TRUE(game.leave_fight());
    ASSERT_TRUE(game.to_fight());
    ASSERT_TRUE(game.open_room());
    EXPECT_EQ(game.spare("gnat"), stocked_craft);
    EXPECT_EQ(game.spare("plating"), stocked_plating);
    EXPECT_EQ(game.aboard().fitted_count(), 18);
}

TEST(long_ebb_practice, a_practice_fight_flies_the_tug_as_it_is_fitted) {
    SKIP_WITHOUT_LARGE_FILES();
    front game("starspeed_long_ebb_practice_effects");
    at_a_pace_of_100(game.run);
    ASSERT_TRUE(game.begin());
    ASSERT_TRUE(game.to_practice());
    struct numbers {
        int delay, damage, power, front, back, reach, top, barrels;
        std::array<int, 5> gauges;
    };
    const auto flown = [&](const char* picture) {
        numbers out{};
        EXPECT_TRUE(game.pick(0));
        EXPECT_EQ(game.walk->screen_name(), "practice_fight");
        game.walk->run_ticks(30);
        auto* const fight = game.fight();
        if (!fight)
            return out;
        const auto& ship = fight->ship_model();
        out.delay = ship.main_gun_delay();
        out.damage = ship.main_gun_damage();
        out.power = ship.power_capacity();
        out.front = ship.shield_front();
        out.back = ship.shield_back();
        out.reach = fight->radar().reach();
        out.top = fight->sim().at(0).top_speed;
        for (const auto& barrel : ship.turret().barrels)
            out.barrels += barrel.present ? 1 : 0;
        for (int i = 0; i < 5; ++i)
            out.gauges[static_cast<std::size_t>(i)] = ship.gauge_total(i).value_or(-1);
        // The spare parts stay behind; the craft and the plating go.
        const auto* const aboard = ship.declared();
        for (const char* id :
             {"spin_coil", "thrust_bell", "lance_emitter", "lance_lens", "fore_screen",
              "aft_screen", "cell_stack", "star_compass", "range_eye"})
            EXPECT_EQ(aboard->spares[static_cast<std::size_t>(game.item(id))], 0) << id;
        EXPECT_EQ(aboard->spares[static_cast<std::size_t>(game.item("gnat"))], stocked_craft);
        keep(game.walk->picture(), picture);
        EXPECT_TRUE(game.leave_fight());
        return out;
    };
    const auto as_new = flown("fight_as_new");
    EXPECT_EQ(as_new.delay, 24);
    EXPECT_EQ(as_new.damage, 150);
    EXPECT_EQ(as_new.power, 72);
    EXPECT_EQ(as_new.reach, 150);
    EXPECT_EQ(as_new.barrels, 4);

    // Maxed out: every socket but the wingman's holds its part.
    for (std::size_t s = 0; s < 8; ++s)
        game.fit(drive, s, s % 2 ? "thrust_bell" : "spin_coil");
    for (std::size_t s = 0; s < 6; ++s) {
        game.fit(lance, s, s < 3 ? "lance_emitter" : "lance_lens");
        game.fit(screens_bay, s, s % 2 ? "aft_screen" : "fore_screen");
    }
    for (std::size_t s = 0; s < 4; ++s)
        game.fit(power, s, "cell_stack");
    const std::array<const char*, 4> every_eye{"range_eye", "gun_mind", "star_compass", nullptr};
    for (std::size_t s = 0; s < 4; ++s)
        game.fit(eyes, s, every_eye[s]);
    const auto maxed = flown("fight_maxed");
    EXPECT_EQ(maxed.delay, 20);
    EXPECT_EQ(maxed.damage, 280);
    EXPECT_EQ(maxed.power, 144);
    EXPECT_EQ(maxed.front, 4);
    EXPECT_EQ(maxed.back, 4);
    EXPECT_EQ(maxed.reach, 150);
    // (Power 144 at 1,437 percent, and the bells' 15: 144 * 115 * 1,437 / 10,000 = 2,379; it was
    // 207 at the old speed.)
    EXPECT_EQ(maxed.top, 144 * 115 * at_the_ships_speed(125) / 10000);
    EXPECT_EQ(maxed.top, 2379);
    EXPECT_EQ(maxed.barrels, 4);
    for (std::size_t i = 0; i < 5; ++i)
        EXPECT_GE(maxed.gauges[i], as_new.gauges[i]) << "gauge " << i;
    EXPECT_GT(maxed.gauges[power], as_new.gauges[power]);

    // Stripped: one lens as the whole lance, no screens, one cell, no eyes.
    for (std::size_t s = 0; s < 6; ++s) {
        game.fit(lance, s, s == 3 ? "lance_lens" : nullptr);
        game.fit(screens_bay, s, nullptr);
    }
    for (std::size_t s = 0; s < 4; ++s) {
        game.fit(power, s, s == 0 ? "cell_stack" : nullptr);
        game.fit(eyes, s, nullptr);
    }
    const auto bare = flown("fight_bare");
    EXPECT_EQ(bare.delay, 60);
    EXPECT_EQ(bare.damage, 120);
    EXPECT_EQ(bare.power, 36);
    EXPECT_EQ(bare.front, 0);
    EXPECT_EQ(bare.back, 0);
    EXPECT_EQ(bare.reach, 100);
    EXPECT_LT(bare.top, as_new.top);
    EXPECT_EQ(bare.barrels, 1);

    // No bell is needed for speed: coils alone fly as fast as three pairs do.
    // (The drive still has the four bells of the maxed tug above, one past the count.)
    // (One cell stack, 36 of power, with the bells' 15: 594; without them 517. It was 51 and 45.)
    EXPECT_EQ(bare.top, 36 * 115 * at_the_ships_speed(125) / 10000);
    EXPECT_EQ(bare.top, 594);
    for (std::size_t s = 0; s < 8; ++s)
        game.fit(drive, s, s % 2 ? nullptr : "spin_coil");
    const auto coils = flown("fight_coils");
    EXPECT_EQ(coils.top, tug_top_speed(36));
    EXPECT_EQ(coils.top, 517);
    EXPECT_EQ(coils.power, bare.power);
    EXPECT_EQ(coils.delay, bare.delay);

    // Past a new tug's counts, in a practice fight as in a game.
    for (std::size_t s = 0; s < 6; ++s) {
        game.fit(lance, s, s < 3 ? "lance_emitter" : "lance_lens");
        game.fit(screens_bay, s, s % 2 ? "aft_screen" : "fore_screen");
    }
    for (std::size_t s = 0; s < 8; ++s)
        game.fit(drive, s, s % 2 ? "thrust_bell" : "spin_coil");
    EXPECT_TRUE(game.pick(0));
    ASSERT_EQ(game.walk->screen_name(), "practice_fight");
    game.walk->run_ticks(30);
    ASSERT_NE(game.fight(), nullptr);
    const auto& over = game.fight()->ship_model();
    EXPECT_EQ(over.main_gun_delay(), 20);
    EXPECT_EQ(over.shield_front_extra(), 40);
    EXPECT_EQ(over.shield_back_extra(), 40);
    EXPECT_EQ(over.drive_percent(), 115);
    EXPECT_EQ(game.fight()->sim().at(0).top_speed, 594); // (51 at the old speed)
}

TEST(long_ebb_practice, what_a_fight_breaks_and_spends_is_there_for_the_next) {
    SKIP_WITHOUT_LARGE_FILES();
    front game("starspeed_long_ebb_practice_spent");
    ASSERT_TRUE(game.begin());
    ASSERT_TRUE(game.to_practice());
    const auto before = game.written();
    ASSERT_TRUE(game.pick(2)); // (the hammer, whose bolts break parts, and its sparks)
    ASSERT_TRUE(game.walk->run_ticks(30));
    auto* fight = game.fight();
    ASSERT_NE(fight, nullptr);
    const auto gnats = [&] {
        return fight->ship_model().declared()->spares[static_cast<std::size_t>(game.item("gnat"))];
    };
    ASSERT_TRUE(press(*game.walk, "key:t"));
    ASSERT_TRUE(press(*game.walk, "key:g"));
    ASSERT_TRUE(game.walk->run_ticks(30));
    EXPECT_LT(gnats(), stocked_craft) << "a gnat is spent";
    const auto fitted = fight->ship_model().fitted_count();
    for (int i = 0; i < 600 && game.walk->screen_name() == "practice_fight" &&
                    fight->ship_model().fitted_count() >= fitted;
         ++i)
        ASSERT_TRUE(game.walk->run_ticks(30));
    ASSERT_EQ(game.walk->screen_name(), "practice_fight");
    EXPECT_GT(fight->hits_taken(), 0);
    EXPECT_LT(fight->ship_model().fitted_count(), fitted) << "parts are broken";
    ASSERT_TRUE(game.leave_fight());
    EXPECT_EQ(game.walk->screen_name(), "practice");
    EXPECT_EQ(game.written(), before);
    ASSERT_TRUE(game.pick(2));
    ASSERT_TRUE(game.walk->run_ticks(2));
    fight = game.fight();
    ASSERT_NE(fight, nullptr);
    EXPECT_EQ(fight->ship_model().fitted_count(), fitted);
    EXPECT_EQ(gnats(), stocked_craft);
}

TEST(long_ebb_practice, a_button_in_the_room_makes_the_tug_new_again) {
    SKIP_WITHOUT_LARGE_FILES();
    front game("starspeed_long_ebb_practice_reset");
    at_a_pace_of_100(game.run);
    ASSERT_TRUE(game.begin());
    ASSERT_TRUE(game.to_practice());
    const auto as_new = game.written();
    const auto fresh = fitting(game.tug());
    const auto button = middle(room_record().at("refit").at("area").get<box>());
    ASSERT_TRUE(game.to_fight());
    ASSERT_TRUE(press(*game.walk, "key:t"));
    ASSERT_TRUE(press(*game.walk, "key:g"));
    game.walk->run_ticks(30);
    ASSERT_TRUE(game.open_room());
    ASSERT_TRUE(game.fill_bay(drive, "thrust_bell"));
    ASSERT_TRUE(game.close_room());
    EXPECT_NE(game.written(), as_new);
    ASSERT_TRUE(game.break_a_part_of(lance));
    const int plating = game.spare("plating"), gnats = game.spare("gnat");
    ASSERT_TRUE(game.open_room());
    game.point_at({button[0] + 1, button[1]}); // (the room follows the pointer when it moves)
    game.point_at(button);
    keep(game.walk->picture(), "practice_room_refit_button");
    game.click_at(button);
    EXPECT_EQ(fitting(game.aboard()), fresh);
    EXPECT_EQ(game.spare("gnat"), gnats) << "the button gives no craft";
    EXPECT_EQ(game.spare("plating"), plating) << "and no plating";
    EXPECT_EQ(game.written(), as_new) << "the practice tug is as at first";
    keep(game.walk->picture(), "practice_room_refitted");
    ASSERT_TRUE(game.close_room());
    EXPECT_EQ(fitting(game.aboard()), fresh);
    EXPECT_EQ(game.flying->sim().at(0).top_speed, 1034); // (90 at the old speed)
    EXPECT_EQ(game.written(), as_new);
    // By the keys: the pointer is moved onto the button and the select key pressed.
    ASSERT_TRUE(game.open_room());
    game.click_at(socket_at(drive, 0));
    ASSERT_NE(fitting(game.aboard()), fresh);
    game.point_at({button[0] + 33 * 4, button[1] + 33 * 3});
    for (int i = 0; i < 4; ++i)
        ASSERT_TRUE(press(*game.walk, "key:left"));
    for (int i = 0; i < 3; ++i)
        ASSERT_TRUE(press(*game.walk, "key:up"));
    ASSERT_TRUE(press(*game.walk, "key:return"));
    EXPECT_EQ(fitting(game.aboard()), fresh);
    ASSERT_TRUE(game.close_room());
}

TEST(long_ebb_practice, the_room_of_a_game_has_no_such_button_and_changes_the_ship_in_flight) {
    SKIP_WITHOUT_LARGE_FILES();
    play game("starspeed_long_ebb_practice_campaign_room");
    at_a_pace_of_100(game.run);
    ASSERT_TRUE(game.begin());
    auto screen = game.run.game->make_combat(2, 0, false);
    auto* const cockpit = dynamic_cast<games::screens::combat_screen*>(screen.get());
    ASSERT_NE(cockpit, nullptr);
    game.run.session->screens().push(std::move(screen));
    game.walk->run_ticks(30);
    const auto& ship = cockpit->ship_model();
    ASSERT_EQ(ship.main_gun_delay(), 24);
    ASSERT_EQ(cockpit->sim().at(0).top_speed, 1034); // (90 at the old speed)
    ASSERT_TRUE(press(*game.walk, "key:tab"));
    ASSERT_EQ(game.walk->screen_name(), "engine_room");
    const auto click = [&](std::array<int, 2> at) {
        game.walk->feed({input::input_event::kind::pointer, {}, false, at[0] + 1, at[1]});
        game.walk->run_ticks(2);
        game.walk->feed({input::input_event::kind::pointer, {}, false, at[0], at[1]});
        game.walk->run_ticks(2);
        ASSERT_TRUE(press(*game.walk, "key:return"));
    };
    const auto parts = ship.fitted_count();
    click(middle(room_record().at("refit").at("area").get<box>()));
    EXPECT_EQ(ship.fitted_count(), parts);
    keep(game.walk->picture(), "game_room");
    click(socket_at(lance, 0));
    click(socket_at(power, 0));
    ASSERT_TRUE(press(*game.walk, "key:escape"));
    ASSERT_EQ(game.walk->screen_name(), "cockpit");
    game.walk->run_ticks(10);
    EXPECT_EQ(ship.main_gun_delay(), 42);
    EXPECT_EQ(cockpit->sim().at(0).top_speed, 517); // (45 at the old speed)
}

/// The bytes of a file.
std::string bytes_of(const std::filesystem::path& file) {
    std::ifstream in(file, std::ios::binary);
    std::ostringstream out;
    out << in.rdbuf();
    return out.str();
}

TEST(long_ebb_practice, a_tug_that_explodes_in_practice_goes_back_to_the_practice_page) {
    SKIP_WITHOUT_LARGE_FILES();
    front game("starspeed_long_ebb_practice_explodes");
    ASSERT_TRUE(game.begin());
    ASSERT_TRUE(game.to_practice());
    ASSERT_TRUE(game.to_fight());
    ASSERT_EQ(game.aboard().hull, 100);
    const auto saved = game.run.game->saved_names();
    game.aboard().hull = 0;
    game.walk->run_ticks(8);
    ASSERT_TRUE(game.flying->exploding());
    game.walk->run_ticks(400);
    ASSERT_EQ(game.walk->screen_name(), "practice");
    EXPECT_EQ(game.run.game->saved_names(), saved);
    // The next fight has a whole tug.
    ASSERT_TRUE(game.to_fight());
    EXPECT_EQ(game.aboard().hull, 100);
    EXPECT_FALSE(game.flying->exploding());
}

TEST(long_ebb_practice, plating_mends_the_practice_tug_in_a_fight_and_the_next_has_it_whole) {
    SKIP_WITHOUT_LARGE_FILES();
    front game("starspeed_long_ebb_practice_mends");
    ASSERT_TRUE(game.begin());
    ASSERT_TRUE(game.to_practice());
    ASSERT_TRUE(game.to_fight());
    game.aboard().hull = 40;
    ASSERT_TRUE(game.open_room());
    ASSERT_TRUE(game.click_in_rack("plating"));
    const auto gauge = middle(room_record().at("hull").at("area").get<box>());
    game.click_at(gauge);
    EXPECT_EQ(game.aboard().hull, 50);
    EXPECT_EQ(game.spare("plating"), stocked_plating - 1);
    ASSERT_TRUE(game.close_room());
    EXPECT_EQ(game.aboard().hull, 50);
    ASSERT_TRUE(game.leave_fight());
    ASSERT_TRUE(game.to_fight());
    EXPECT_EQ(game.aboard().hull, 100);
    EXPECT_EQ(game.spare("plating"), stocked_plating);
}

TEST(long_ebb_practice, the_room_and_its_fights_leave_the_game_and_its_saves_as_they_were) {
    SKIP_WITHOUT_LARGE_FILES();
    play game("starspeed_long_ebb_practice_save");
    ASSERT_TRUE(game.begin());
    auto& campaign = *game.run.game;
    // (A system is chosen on the chart, as the drive's key would fly to.)
    game.vars()[games::common::world_var::chart_selected] = 2;
    const auto before = campaign.save_file_named("before");
    ASSERT_TRUE(campaign.save_to(before));
    const auto ship_before = games::combat::write_ship(*campaign.player_model().declared());
    const auto files_before =
        std::distance(std::filesystem::directory_iterator(before.parent_path()),
                      std::filesystem::directory_iterator{});
    const auto variables_before = game.vars();
    const auto here = campaign.world().get<games::location>(game.player()).system;
    const auto open = [&](const char* name, games::hooks::screen_args args) {
        auto screen = game.service<games::hooks::screen_catalog>().make(*game.run.host, name, args);
        EXPECT_NE(screen, nullptr) << name;
        game.run.session->screens().push(std::move(screen));
        game.walk->run_ticks(10);
    };
    const auto close = [&] {
        game.run.session->screens().pop();
        game.walk->run_ticks(2);
    };
    games::hooks::screen_args args;
    args.numbers = {{"species", 2}, {"level", 0}};
    open("practice_fight", args);
    ASSERT_EQ(game.walk->screen_name(), "practice_fight");
    ASSERT_TRUE(press(*game.walk, "key:tab"));
    ASSERT_EQ(game.walk->screen_name(), "practice_engine_room");
    // A part comes out and goes back in; the room has no save or load of its own.
    const auto socket = socket_at(drive, 0);
    for (int i = 0; i < 2; ++i) {
        game.walk->feed({input::input_event::kind::pointer, {}, false, socket[0] + i, socket[1]});
        game.walk->run_ticks(2);
        ASSERT_TRUE(press(*game.walk, "key:return"));
    }
    ASSERT_TRUE(press_with(*game.walk, "key:left_alt", "key:g"));
    EXPECT_EQ(game.walk->screen_name(), "practice_engine_room") << "no save from the room";
    ASSERT_TRUE(press(*game.walk, "key:escape"));
    ASSERT_EQ(game.walk->screen_name(), "practice_fight");
    ASSERT_TRUE(press_with(*game.walk, "key:left_alt", "key:g"));
    EXPECT_EQ(game.walk->screen_name(), "practice_fight") << "no save from a practice fight";
    ASSERT_TRUE(press(*game.walk, "key:j")); // (the drive goes nowhere)
    game.walk->run_ticks(300);
    EXPECT_EQ(game.walk->screen_name(), "practice_fight");
    ASSERT_TRUE(press_with(*game.walk, "key:left_alt", "key:j"));
    game.walk->run_ticks(300);
    EXPECT_EQ(game.walk->screen_name(), "practice_fight");
    close();
    EXPECT_EQ(std::distance(std::filesystem::directory_iterator(before.parent_path()),
                            std::filesystem::directory_iterator{}),
              files_before)
        << "no save file was made";
    const auto after = campaign.save_file_named("after");
    ASSERT_TRUE(campaign.save_to(after));
    EXPECT_EQ(bytes_of(before), bytes_of(after)) << "a save made after is the save made before";
    EXPECT_EQ(games::combat::write_ship(*campaign.player_model().declared()), ship_before);
    EXPECT_EQ(game.vars(), variables_before);
    EXPECT_EQ(campaign.world().get<games::location>(game.player()).system, here);
}

} // namespace
