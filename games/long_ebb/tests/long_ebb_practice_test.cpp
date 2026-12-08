// The practice engine room of The Long Ebb: reached from Practice combat by keys, mouse and pad;
// its tug is a new game's with spares to fill every socket with any part it takes; a practice fight
// flies it as it is fitted and breaks or spends nothing of it; one line makes it new again; and
// nothing of it touches the game being played or its saves. EBB_PRACTICE_SHOTS names a folder the
// pictures are written to for a person to look at.
#include "formats/modern/png.h"
#include "games/common/campaign/world_vars.h"
#include "games/common/combat/ship_model.h"
#include "games/common/combat/ship_shape.h"
#include "games/common/hooks/screen_catalog.h"
#include "games/common/screens/engine_room.h"
#include "games/common/screens/screens.h"
#include "games/common/sequence/menu_screen.h"
#include "games/long_ebb/tests/long_ebb_play.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <gtest/gtest.h>
#include <map>
#include <sstream>
#include <string>
#include <vector>

namespace {

using namespace starspeed;
using namespace long_ebb_tests;
using box = std::array<int, 4>;

/// The lines of the practice page after the five fleets.
constexpr std::size_t room_line = 5, refit_line = 6;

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
    games::combat::declared_ship& tug() { return *run.game->practice_ship()->declared(); }
    std::string written() { return games::combat::write_ship(tug()); }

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
            "spin_coil",   "thrust_bell", "lance_emitter", "lance_lens",
            "fore_screen", "aft_screen",  "cell_stack",    "star_compass",
            "range_eye",   "plating",     "gnat",          "hornet",
            "maul",        "scoop_pod",   "hail_buoy",     "seed_case"};
        std::size_t index = 0;
        for (const auto& other : order) {
            if (other == id)
                break;
            index += tug().spares[static_cast<std::size_t>(item(other.c_str()))] > 0 ? 1 : 0;
        }
        if (tug().spares[static_cast<std::size_t>(item(id.c_str()))] <= 0)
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
    /// With the room open: takes every part out of the bay and fills each socket with `id`, by
    /// choosing it in the rack and clicking the sockets.
    ::testing::AssertionResult fill_bay(std::size_t bay, const std::string& id) {
        const std::size_t sockets = tug().bays[bay].size();
        for (std::size_t s = 0; s < sockets; ++s)
            if (tug().bays[bay][s].part >= 0)
                click_at(socket_at(bay, s));
        if (auto ok = click_in_rack(id); !ok)
            return ok;
        for (std::size_t s = 0; s < sockets; ++s)
            click_at(socket_at(bay, s));
        for (std::size_t s = 0; s < sockets; ++s)
            if (tug().bays[bay][s].part != item(id.c_str()))
                return ::testing::AssertionFailure()
                       << "bay " << bay << " socket " << s << " did not take " << id;
        return ::testing::AssertionSuccess();
    }
    /// The same without the screen, for a test of the fight.
    void fit(std::size_t bay, std::size_t socket, const char* id) {
        tug().bays[bay][socket].part = id ? item(id) : -1;
        tug().refresh();
    }

    long_ebb_run run;
    std::unique_ptr<games::headless_run> walk;
};

constexpr std::size_t drive = 0, lance = 1, screens_bay = 2, power = 3, eyes = 4;

TEST(long_ebb_practice, the_room_is_reached_and_left_by_keys_mouse_and_pad) {
    SKIP_WITHOUT_LARGE_FILES();
    front game("starspeed_long_ebb_practice_reach");
    ASSERT_TRUE(game.begin());
    const auto screens =
        ext::service_ref<games::hooks::screen_catalog>(game.run.host->services())->names();
    EXPECT_NE(std::ranges::find(screens, "practice_engine_room"), screens.end());
    ASSERT_TRUE(game.to_practice());
    std::vector<std::string> lines;
    for (const auto& item : game.page()->items()) {
        lines.push_back(item.label);
        EXPECT_TRUE(item.enabled) << item.label;
    }
    ASSERT_EQ(lines.size(), 8u);
    EXPECT_EQ(lines[room_line], "Engine room");
    EXPECT_EQ(lines[refit_line], "Refit as a new tug");
    game.walk->run_ticks(3);
    keep(game.walk->picture(), "practice_menu");
    // Keys.
    ASSERT_TRUE(game.pick(room_line));
    ASSERT_EQ(game.walk->screen_name(), "practice_engine_room");
    game.walk->run_ticks(3);
    keep(game.walk->picture(), "practice_room");
    game.point_at(socket_at(lance, 4));
    game.point_at(socket_at(lance, 5)); // (an empty socket, whose words say how to choose)
    keep(game.walk->picture(), "practice_room_empty_socket");
    ASSERT_TRUE(press(*game.walk, "key:escape"));
    EXPECT_EQ(game.walk->screen_name(), "practice");
    game.walk->run_ticks(3);
    keep(game.walk->picture(), "practice_menu_after");
    ASSERT_TRUE(game.pick(room_line));
    ASSERT_TRUE(press(*game.walk, "key:tab"));
    EXPECT_EQ(game.walk->screen_name(), "practice") << "the key that leaves the room in a game";
    // Mouse: a click on the line, and the right button to go back.
    const auto page = json_of("menus.json").at("pages").at("practice").at("lines");
    const int x = page.at("x").get<int>() + 40;
    const int y =
        page.at("y").get<int>() + page.at("step").get<int>() * static_cast<int>(room_line) + 4;
    // (The pointer's events are in the picture's pixels, two to a unit of the menu.)
    const int per_unit = game.walk->picture().width / game.page()->layout().width;
    game.click_at({x * per_unit, y * per_unit});
    ASSERT_EQ(game.walk->screen_name(), "practice_engine_room");
    game.click_at({700, 500}, "mouse:right");
    EXPECT_EQ(game.walk->screen_name(), "practice");
    // Pad: down to the line, the south button, and the east button to go back.
    for (int guard = 0;
         guard < 12 && static_cast<std::size_t>(game.page()->selected()) != room_line; ++guard)
        ASSERT_TRUE(press(*game.walk, static_cast<std::size_t>(game.page()->selected()) < room_line
                                          ? "pad:dpad_down"
                                          : "pad:dpad_up"));
    ASSERT_TRUE(press(*game.walk, "pad:south"));
    ASSERT_EQ(game.walk->screen_name(), "practice_engine_room");
    ASSERT_TRUE(press(*game.walk, "pad:east"));
    EXPECT_EQ(game.walk->screen_name(), "practice");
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
    EXPECT_EQ(places.size(), 9u);
    for (const auto& [part, count] : places)
        EXPECT_EQ(tug.spares[static_cast<std::size_t>(part)], count) << layout->item_ids[part];
    const std::map<std::string, int> carried{{"gnat", stocked_craft}, {"hornet", stocked_craft},
                                             {"maul", stocked_craft}, {"plating", stocked_plating},
                                             {"hail_buoy", 3},        {"seed_case", 6},
                                             {"scoop_pod", 2}};
    for (const auto& [id, count] : carried)
        EXPECT_EQ(tug.spares[static_cast<std::size_t>(game.item(id.c_str()))], count) << id;
}

TEST(long_ebb_practice, every_socket_can_be_filled_with_any_part_it_takes) {
    SKIP_WITHOUT_LARGE_FILES();
    front game("starspeed_long_ebb_practice_fill");
    ASSERT_TRUE(game.begin());
    ASSERT_TRUE(game.to_practice());
    ASSERT_TRUE(game.pick(room_line));
    const auto layout = game.run.host->data().ship_layout;
    for (std::size_t bay = 0; bay < layout->bays.size(); ++bay)
        for (const int part : layout->bays[bay].sockets.front().takes)
            EXPECT_TRUE(game.fill_bay(bay, layout->item_ids[static_cast<std::size_t>(part)]));
    // A whole drive of bells, a lance of lenses: what the first part each socket takes would
    // not give. Then a part is chosen, and its outline is seen.
    ASSERT_TRUE(game.fill_bay(drive, "thrust_bell"));
    ASSERT_TRUE(game.fill_bay(lance, "lance_lens"));
    ASSERT_TRUE(game.click_in_rack("lance_emitter"));
    game.point_at(socket_at(lance, 5));
    keep(game.walk->picture(), "practice_room_chosen");
    // The choice is only for a socket that takes it: a drive socket still takes its own.
    game.click_at(socket_at(drive, 0));
    game.click_at(socket_at(drive, 0));
    EXPECT_GE(game.tug().bays[drive][0].part, 0);
    EXPECT_NE(game.tug().bays[drive][0].part, game.item("lance_emitter"));
    // A second click lets the choice go: an empty socket takes the first part there is.
    ASSERT_TRUE(game.click_in_rack("lance_emitter"));
    ASSERT_TRUE(game.click_in_rack("lance_lens"));
    ASSERT_TRUE(game.click_in_rack("lance_lens"));
    game.click_at(socket_at(lance, 0));
    game.click_at(socket_at(lance, 0));
    EXPECT_EQ(game.tug().bays[lance][0].part, game.item("lance_emitter"));
    // What was set is there the next time the room is opened.
    const auto left = game.written();
    ASSERT_TRUE(press(*game.walk, "key:escape"));
    ASSERT_TRUE(game.pick(room_line));
    EXPECT_EQ(game.written(), left);
}

TEST(long_ebb_practice, a_practice_fight_flies_the_tug_as_it_is_fitted) {
    SKIP_WITHOUT_LARGE_FILES();
    front game("starspeed_long_ebb_practice_effects");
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

    // Maxed out: pairs in the whole drive, three emitters and three lenses, three screens a side,
    // every cell and eye.
    for (std::size_t s = 0; s < 8; ++s)
        game.fit(drive, s, s % 2 ? "thrust_bell" : "spin_coil");
    for (std::size_t s = 0; s < 6; ++s) {
        game.fit(lance, s, s < 3 ? "lance_emitter" : "lance_lens");
        game.fit(screens_bay, s, s % 2 ? "aft_screen" : "fore_screen");
    }
    for (std::size_t s = 0; s < 4; ++s) {
        game.fit(power, s, "cell_stack");
        game.fit(eyes, s, "range_eye");
    }
    const auto maxed = flown("fight_maxed");
    EXPECT_EQ(maxed.delay, 24) << "three emitters, as a new tug has";
    EXPECT_EQ(maxed.damage, 180);
    EXPECT_EQ(maxed.power, 96);
    EXPECT_EQ(maxed.front, 4);
    EXPECT_EQ(maxed.back, 4);
    EXPECT_EQ(maxed.reach, 200);
    EXPECT_GT(maxed.top, as_new.top);
    EXPECT_EQ(maxed.barrels, 4);
    for (std::size_t i = 0; i < 5; ++i)
        EXPECT_GE(maxed.gauges[i], as_new.gauges[i]) << "gauge " << i;
    EXPECT_GT(maxed.gauges[power], as_new.gauges[power]);

    // Stripped: one lens as the whole lance, no screens, one cell, no eyes.
    for (std::size_t s = 0; s < 6; ++s) {
        game.fit(lance, s, s == 0 ? "lance_lens" : nullptr);
        game.fit(screens_bay, s, nullptr);
    }
    for (std::size_t s = 0; s < 4; ++s) {
        game.fit(power, s, s == 0 ? "cell_stack" : nullptr);
        game.fit(eyes, s, nullptr);
    }
    const auto bare = flown("fight_bare");
    EXPECT_EQ(bare.delay, 60);
    EXPECT_EQ(bare.damage, 120);
    EXPECT_EQ(bare.power, 24);
    EXPECT_EQ(bare.front, 0);
    EXPECT_EQ(bare.back, 0);
    EXPECT_EQ(bare.reach, 100);
    EXPECT_LT(bare.top, as_new.top);
    EXPECT_EQ(bare.barrels, 1);

    // No bell is needed for speed: all coils flies as fast as three pairs do (they turn faster).
    // (The drive still has the four bells of the maxed tug above, one past the count.)
    EXPECT_EQ(bare.top, 24 * 125 * 108 / 10000);
    for (std::size_t s = 0; s < 8; ++s)
        game.fit(drive, s, "spin_coil");
    const auto coils = flown("fight_coils");
    EXPECT_EQ(coils.top, 24 * 125 / 100);
    EXPECT_EQ(coils.power, bare.power);
    EXPECT_EQ(coils.delay, bare.delay);

    // Past a new tug's counts, in a practice fight as in a game: five emitters, five fore screens.
    for (std::size_t s = 0; s < 6; ++s) {
        game.fit(lance, s, s < 5 ? "lance_emitter" : "lance_lens");
        game.fit(screens_bay, s, s < 5 ? "fore_screen" : "aft_screen");
    }
    for (std::size_t s = 0; s < 8; ++s)
        game.fit(drive, s, "thrust_bell");
    EXPECT_TRUE(game.pick(0));
    ASSERT_EQ(game.walk->screen_name(), "practice_fight");
    game.walk->run_ticks(30);
    ASSERT_NE(game.fight(), nullptr);
    const auto& over = game.fight()->ship_model();
    EXPECT_EQ(over.main_gun_delay(), 20);
    EXPECT_EQ(over.shield_front_extra(), 30);
    EXPECT_EQ(over.shield_back_extra(), 0);
    EXPECT_EQ(over.drive_percent(), 140);
    EXPECT_EQ(game.fight()->sim().at(0).top_speed, 24 * 125 * 140 / 10000);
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

TEST(long_ebb_practice, one_line_makes_the_tug_new_again) {
    SKIP_WITHOUT_LARGE_FILES();
    front game("starspeed_long_ebb_practice_reset");
    ASSERT_TRUE(game.begin());
    ASSERT_TRUE(game.to_practice());
    const auto as_new = game.written();
    ASSERT_TRUE(game.pick(room_line));
    ASSERT_TRUE(game.fill_bay(drive, "thrust_bell"));
    EXPECT_NE(game.written(), as_new);
    ASSERT_TRUE(press(*game.walk, "key:escape"));
    ASSERT_TRUE(game.pick(refit_line));
    EXPECT_EQ(game.walk->screen_name(), "practice_engine_room") << "which shows what it did";
    EXPECT_EQ(game.written(), as_new);
    ASSERT_TRUE(press(*game.walk, "key:escape"));
    EXPECT_EQ(game.walk->screen_name(), "practice");
}

/// The bytes of a file.
std::string bytes_of(const std::filesystem::path& file) {
    std::ifstream in(file, std::ios::binary);
    std::ostringstream out;
    out << in.rdbuf();
    return out.str();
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
    open("practice_engine_room", {});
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
    close();
    games::hooks::screen_args args;
    args.numbers = {{"species", 2}, {"level", 0}};
    open("practice_fight", args);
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
    open("practice_engine_room", {});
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
