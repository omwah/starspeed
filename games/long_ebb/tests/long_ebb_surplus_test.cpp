// The parts of The Long Ebb's tug past a new tug's count (rules/ship.json, above_count): what each
// count of each part gives in a fight, measured by flying it; that a part knocked out takes its
// share with it; that a new tug is as it would be without them; and that the console's shield bars
// show what is past two screens. EBB_SURPLUS_REPORT names a file the measured table is written to,
// EBB_SURPLUS_SHOTS a folder for pictures.
#include "core/rng.h"
#include "formats/modern/png.h"
#include "games/common/combat/ship_model.h"
#include "games/common/combat/ship_shape.h"
#include "games/common/screens/screens.h"
#include "games/long_ebb/tests/long_ebb_pilot.h"
#include "games/long_ebb/tests/long_ebb_play.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <gtest/gtest.h>
#include <memory>
#include <nlohmann/json.hpp>
#include <string>
#include <vector>

namespace {

using namespace starspeed;
using namespace long_ebb_tests;
using games::combat::wide::wide_world;

constexpr std::size_t drive = 0, lance = 1, screens_bay = 2, power = 3;

/// A new game's fight against the Vellid's kites, with the fleet taken far off and held still.
struct surplus_game {
    explicit surplus_game(const char* saves) : run(fresh_dir(saves)) {}

    ::testing::AssertionResult open() {
        if (auto ok = run.start(); !ok)
            return ok;
        return enter();
    }
    /// The same, with the game already started.
    ::testing::AssertionResult enter() {
        walk = std::make_unique<games::headless_run>(*run.session);
        if (!through_the_title(*walk) || !press(*walk, "key:return") ||
            walk->screen_name() != "talk" || !leave_the_first_talk(*walk, *run.session, *run.game))
            return ::testing::AssertionFailure() << "the game does not begin";
        auto screen = run.game->make_combat(2, 1, false);
        cockpit = dynamic_cast<games::screens::combat_screen*>(screen.get());
        if (!cockpit)
            return ::testing::AssertionFailure() << "no fight";
        run.session->screens().push(std::move(screen));
        walk->run_ticks(4);
        auto& w = world();
        int apart = 0;
        for (int i = 2; i < w.count; ++i)
            if (w.bodies[static_cast<std::size_t>(i)].category == 5) {
                put_body(w, i, 900000 + 1000 * apart++, 900000, 0);
                auto& b = w.bodies[static_cast<std::size_t>(i)];
                b.speed = b.top_speed = b.want_speed = b.accel = b.turn_rate = 0;
            }
        still();
        return ::testing::AssertionSuccess();
    }

    wide_world& world() { return wide_world_of(*cockpit); }
    games::combat::ship_model& tug() {
        return const_cast<games::combat::ship_model&>(cockpit->ship_model());
    }
    games::combat::declared_ship& ship() { return *tug().declared(); }
    int item(const char* id) const { return run.host->data().items->find(id); }
    void frame() { walk->run_ticks(4); }
    /// Enough ticks for the fight to have taken the ship as it is now (a frame is four ticks of a
    /// clock that misses one in seven).
    void settle() { walk->run_ticks(12); }

    /// The first `count` of the bay's sockets that take the item hold it and the others of them
    /// nothing; the bay's other sockets are left as they are.
    void fill(std::size_t bay, const char* id, int count) {
        auto& sockets = ship().bays[bay];
        const int part = item(id);
        for (std::size_t s = 0; s < sockets.size(); ++s) {
            if (ship().layout->bays[bay].sockets[s].takes.front() != part)
                continue;
            sockets[s].part = count-- > 0 ? part : -1;
            sockets[s].hit = false;
        }
        ship().refresh();
        settle();
    }
    /// How many of the item are fitted in the bay and working.
    int working(std::size_t bay, const char* id) {
        int n = 0;
        for (const auto& socket : ship().bays[bay])
            n += socket.working && socket.part == item(id);
        return n;
    }
    /// The bays as a new tug has them.
    void as_new() {
        const auto fresh = games::combat::declared_ship::fresh(ship().layout);
        ship().bays = fresh.bays;
        ship().refresh();
    }

    /// The tug stands still at the middle, level, with its throttle shut.
    void still() {
        walk->feed(key("key:left_shift", true));
        press(*walk, "key:_");
        walk->feed(key("key:left_shift", false));
        walk->run_ticks(2);
        put_body(world(), 0, 0, 0, 0);
        turn_body(world(), 0, 0, 0, 0);
        world().bodies[0].speed = world().bodies[0].want_speed = 0;
    }
    /// The tug's speed, as `body::speed` counts it.
    double pace() {
        const auto& b = world().bodies[0];
        const double sp = b.speed * 32.0, one = 1073741824.0;
        const double x = sp * b.facing[1] / one + b.drift.x, y = sp * b.facing[4] / one + b.drift.y,
                     z = sp * b.facing[7] / one + b.drift.z;
        return std::sqrt(x * x + y * y + z * z) / 32.0;
    }

    /// The lance held down for `ticks`: how many shots it fires.
    int shots(int ticks) {
        // (Whatever it still waits for is waited out first.)
        walk->run_ticks(100);
        int count = 0, before = 0;
        walk->feed(key("key:return", true));
        for (int t = 0; t < ticks; ++t) {
            walk->run_ticks(1);
            const int wait = cockpit->instruments().gun_wait;
            count += wait > before;
            before = wait;
        }
        walk->feed(key("key:return", false));
        walk->run_ticks(2);
        return count;
    }

    /// The share of hits from `from` (0 ahead, 0x7000 astern) the screens turn aside, in a
    /// thousand, of `hits` hits that are then forgotten.
    int turned_aside(int from, int hits = 40000) {
        frame();
        auto& w = world();
        const int unit = w.damage_unit;
        const auto taken = w.bodies[0].damage_taken;
        w.damage_unit = 1 << 30;
        w.bodies[0].damage_taken = 0;
        for (int i = 0; i < hits; ++i)
            w.hit_player(1, from);
        const auto landed = static_cast<long long>(w.bodies[0].damage_taken);
        w.damage_unit = unit;
        w.bodies[0].damage_taken = taken;
        w.events.clear();
        still();
        return static_cast<int>((hits - landed) * 1000 / hits);
    }

    /// Runs until the fight has run `count` frames more.
    void frames(int count) {
        const int until = cockpit->frames() + count;
        for (int tick = 0; tick < count * 8 && cockpit->frames() < until; ++tick)
            walk->run_ticks(1);
    }
    /// Which way the nose points.
    std::array<double, 3> nose() {
        const auto& f = world().bodies[0].facing;
        const double one = 1073741824.0;
        return {f[1] / one, f[4] / one, f[7] / one};
    }
    /// The angle the nose goes round a frame (16-bit angle units) while the right key is struck
    /// for two dozen frames, as a pilot gives it.
    double turn_rate() {
        still();
        frames(10);
        still();
        double turned = 0;
        auto last = nose();
        const int first = cockpit->frames();
        for (int i = 0; i < 24; ++i) {
            walk->feed(key("key:right", true));
            walk->run_ticks(1);
            walk->feed(key("key:right", false));
            walk->run_ticks(3);
            const auto now = nose();
            const double dot = last[0] * now[0] + last[1] * now[1] + last[2] * now[2];
            turned += std::acos(std::clamp(dot, -1.0, 1.0)) * 65536 / (2 * 3.14159265358979);
            last = now;
        }
        const int run = std::max(1, cockpit->frames() - first);
        frames(10);
        return turned / run;
    }

    /// From rest with the throttle full: the speed after twenty frames, and the speed it comes to.
    std::pair<double, double> speeds() {
        still();
        frames(8);
        still();
        walk->feed(key("key:+", true));
        walk->feed(key("key:+", false));
        frames(20);
        const double early = pace();
        frames(120);
        const double top = pace();
        still();
        return {early, top};
    }

    void keep(const std::string& name) {
        const char* const folder = std::getenv("EBB_SURPLUS_SHOTS");
        if (!folder)
            return;
        if (const auto png = formats::encode_png(walk->picture()))
            std::ofstream(std::filesystem::path(folder) / (name + ".png"), std::ios::binary)
                .write(reinterpret_cast<const char*>(png->data()),
                       static_cast<std::streamsize>(png->size()));
    }

    long_ebb_run run;
    std::unique_ptr<games::headless_run> walk;
    games::screens::combat_screen* cockpit = nullptr;
};

void report(const std::string& line) {
    if (const char* const file = std::getenv("EBB_SURPLUS_REPORT"))
        std::ofstream(file, std::ios::app) << line << '\n';
}

TEST(long_ebb_surplus, a_wait_shortens_by_the_rate_and_by_a_tick_at_least_for_each_part) {
    using games::combat::quicker_delay;
    EXPECT_EQ(quicker_delay(24, 0, 10), 24);
    EXPECT_EQ(quicker_delay(24, 1, 10), 22);
    EXPECT_EQ(quicker_delay(24, 2, 10), 20);
    EXPECT_EQ(quicker_delay(24, 3, 10), 18);
    EXPECT_EQ(quicker_delay(24, 3, 0), 24);
    // (A step too small for a whole tick still takes one.)
    EXPECT_EQ(quicker_delay(10, 1, 1), 9);
    EXPECT_EQ(quicker_delay(10, 3, 1), 7);
    EXPECT_EQ(quicker_delay(3, 20, 100), 1);
    EXPECT_EQ(quicker_delay(1, 3, 10), 1);
}

TEST(long_ebb_surplus, a_new_tug_flies_and_fights_as_it_did) {
    SKIP_WITHOUT_LARGE_FILES();
    surplus_game game("starspeed_long_ebb_surplus_new");
    at_a_pace_of_100(game.run);
    ASSERT_TRUE(game.open());
    EXPECT_EQ(game.tug().main_gun_delay(), 24);
    EXPECT_EQ(game.tug().main_gun_damage(), 150);
    EXPECT_EQ(game.tug().shield_front(), 4);
    EXPECT_EQ(game.tug().shield_back(), 4);
    EXPECT_EQ(game.tug().shield_front_extra(), 0);
    EXPECT_EQ(game.tug().shield_back_extra(), 0);
    EXPECT_EQ(game.tug().drive_percent(), 100);
    EXPECT_EQ(game.tug().turn_percent(), 100);
    EXPECT_EQ(game.world().player_drive_percent, 100);
    // (The speed and the thrust are the file's 90 and 64 at the ships' percent: 72 * 1,437 / 100 =
    // 1,034 and 64 * 11.5 = 736; the turn is not taken by it.)
    EXPECT_EQ(game.world().bodies[0].top_speed, tug_top_speed(72));
    EXPECT_EQ(game.world().bodies[0].top_speed, 1034);
    EXPECT_EQ(game.world().bodies[0].turn_rate, 8192);
    EXPECT_EQ(game.world().thrust_of_player(), at_the_ships_speed(64));
    EXPECT_EQ(game.world().thrust_of_player(), 736);
}

TEST(long_ebb_surplus, a_third_lance_emitter_fires_the_lance_faster) {
    SKIP_WITHOUT_LARGE_FILES();
    surplus_game game("starspeed_long_ebb_surplus_gun");
    ASSERT_TRUE(game.open());
    const std::array<int, 4> waits{60, 42, 24, 20};
    int before = 0;
    for (int n = 0; n <= 3; ++n) {
        game.fill(lance, "lance_emitter", n);
        EXPECT_EQ(game.tug().main_gun_delay(), waits[static_cast<std::size_t>(n)]) << n;
        const int fired = game.shots(2520);
        report("emitters " + std::to_string(n) + ": wait " +
               std::to_string(game.tug().main_gun_delay()) + " ticks, " + std::to_string(fired) +
               " shots in 2520 ticks");
        EXPECT_GT(fired, before) << n << " emitters fire no faster than " << n - 1;
        before = fired;
    }
}

TEST(long_ebb_surplus, a_third_lance_lens_makes_a_shot_do_280) {
    SKIP_WITHOUT_LARGE_FILES();
    surplus_game game("starspeed_long_ebb_surplus_lens");
    ASSERT_TRUE(game.open());
    const std::array<int, 4> damage{90, 120, 150, 280};
    for (int n = 0; n <= 3; ++n) {
        game.fill(lance, "lance_lens", n);
        EXPECT_EQ(game.tug().main_gun_damage(), damage[static_cast<std::size_t>(n)]) << n;
    }
}

TEST(long_ebb_surplus, a_third_screen_turns_more_of_that_sides_hits_aside) {
    SKIP_WITHOUT_LARGE_FILES();
    surplus_game game("starspeed_long_ebb_surplus_screens");
    ASSERT_TRUE(game.open());
    const std::array<int, 4> expected{0, 250, 500, 900};
    for (int n = 0; n <= 3; ++n) {
        const auto want = expected[static_cast<std::size_t>(n)];
        game.fill(screens_bay, "fore_screen", n);
        game.fill(screens_bay, "aft_screen", 0);
        const int ahead = game.turned_aside(0);
        const int astern_of_fore = game.turned_aside(0x7000);
        game.fill(screens_bay, "aft_screen", n);
        const int astern = game.turned_aside(0x7000);
        report("screens " + std::to_string(n) + " a side: turned aside " + std::to_string(ahead) +
               " (fore) and " + std::to_string(astern) + " (aft) in 1000");
        EXPECT_NEAR(ahead, want, 12) << n << " fore screens";
        EXPECT_NEAR(astern, want, 12) << n << " aft screens";
        EXPECT_EQ(astern_of_fore, 0) << "a fore screen does nothing astern";
    }
}

TEST(long_ebb_surplus, a_fourth_thrust_bell_adds_to_top_speed_and_thrust) {
    SKIP_WITHOUT_LARGE_FILES();
    surplus_game game("starspeed_long_ebb_surplus_bells");
    at_a_pace_of_100(game.run);
    ASSERT_TRUE(game.open());
    // (A new tug's 90 and 64 and the fourth bell's 103 and 73, at the ships' percent: 1,034 and
    // 736; 72 * 115 * 1,437 / 10,000 = 1,189 and a thrust of 736 * 115 / 100 = 846.)
    const std::array<int, 5> tops{1034, 1034, 1034, 1034, 1189};
    const std::array<int, 5> thrusts{736, 736, 736, 736, 846};
    double early_before = 0, top_before = 0;
    for (int n = 0; n <= 4; ++n) {
        game.fill(drive, "thrust_bell", n);
        game.frame();
        const auto at = static_cast<std::size_t>(n);
        EXPECT_EQ(game.world().bodies[0].top_speed, tops[at]) << n;
        EXPECT_EQ(game.world().thrust_of_player(), thrusts[at]) << n;
        const auto [early, top] = game.speeds();
        report("bells " + std::to_string(n) + ": top " + std::to_string(top) + ", thrust " +
               std::to_string(game.world().thrust_of_player()) + ", speed after 20 frames " +
               std::to_string(early));
        EXPECT_NEAR(top, tops[at], 1.0) << n;
        if (n > 3) {
            // (The margins of 5 and 1 speed units, at 11.5 times the speed.)
            EXPECT_GT(top, top_before + 5 * 11.5) << n;
            EXPECT_GT(early, early_before + 1 * 11.5) << n;
        } else if (n > 0) {
            EXPECT_NEAR(top, top_before, 0.5) << "no penalty for fewer: " << n;
            EXPECT_NEAR(early, early_before, 0.5) << n;
        }
        early_before = early;
        top_before = top;
    }
}

TEST(long_ebb_surplus, a_fourth_spin_coil_turns_the_tug_faster) {
    SKIP_WITHOUT_LARGE_FILES();
    surplus_game game("starspeed_long_ebb_surplus_coils");
    ASSERT_TRUE(game.open());
    const std::array<int, 5> rates{8192, 8192, 8192, 8192, 9420};
    double before = 0;
    for (int n = 0; n <= 4; ++n) {
        game.fill(drive, "spin_coil", n);
        game.frame();
        EXPECT_EQ(game.world().bodies[0].turn_rate, rates[static_cast<std::size_t>(n)]) << n;
        const double turned = game.turn_rate();
        report("coils " + std::to_string(n) + ": turn rate " +
               std::to_string(game.world().bodies[0].turn_rate) + ", turns " +
               std::to_string(turned) + " of 65536 a frame under the key");
        if (n > 3)
            EXPECT_GT(turned, before * 1.04) << n;
        else if (n > 0)
            EXPECT_NEAR(turned, before, before * 0.01) << "no penalty for fewer: " << n;
        before = turned;
    }
}

TEST(long_ebb_surplus, the_coils_turn_the_tug_faster_under_the_quick_controls_too) {
    SKIP_WITHOUT_LARGE_FILES();
    surplus_game game("starspeed_long_ebb_surplus_quick");
    ASSERT_TRUE(game.run.start());
    game.run.preferences->change([](settings::settings& s) { s.controls.flight = "quick"; });
    ASSERT_TRUE(game.enter());
    game.fill(drive, "spin_coil", 3);
    const double three = game.turn_rate();
    game.fill(drive, "spin_coil", 4);
    const double four = game.turn_rate();
    report("quick controls: coils 3 turn " + std::to_string(three) + ", coils 4 turn " +
           std::to_string(four));
    EXPECT_NEAR(four / three, 1.15, 0.03);
}

TEST(long_ebb_surplus, the_power_and_the_drive_parts_work_together) {
    SKIP_WITHOUT_LARGE_FILES();
    surplus_game game("starspeed_long_ebb_surplus_cells");
    at_a_pace_of_100(game.run);
    ASSERT_TRUE(game.open());
    game.fill(drive, "thrust_bell", 4);
    for (int cells = 0; cells <= 4; ++cells) {
        game.fill(power, "cell_stack", cells);
        game.frame();
        game.frame();
        // (A cell stack is 36 of power at 1,437 percent: 517 a stack; the bells add 15 percent.)
        EXPECT_EQ(game.world().bodies[0].top_speed,
                  cells * 36 * 115 * at_the_ships_speed(125) / 10000)
            << cells;
        // (The thrust is capped at a new tug's power, and the bells are over the cap.)
        EXPECT_EQ(game.world().thrust_of_player(),
                  at_the_ships_speed(64) * std::min(cells * 517, 1034) * 115 / (1034 * 100))
            << cells;
        report("4 bells, cells " + std::to_string(cells) + ": top " +
               std::to_string(game.world().bodies[0].top_speed) + ", thrust " +
               std::to_string(game.world().thrust_of_player()));
    }
}

TEST(long_ebb_surplus, a_part_a_hit_knocks_out_takes_its_share_with_it) {
    SKIP_WITHOUT_LARGE_FILES();
    surplus_game game("starspeed_long_ebb_surplus_hit");
    at_a_pace_of_100(game.run);
    ASSERT_TRUE(game.open());
    game.fill(drive, "thrust_bell", 4);
    game.fill(lance, "lance_emitter", 3);
    game.fill(screens_bay, "fore_screen", 3);
    game.frame();
    ASSERT_EQ(game.tug().main_gun_delay(), 20);
    ASSERT_EQ(game.tug().shield_front_extra(), 40);
    ASSERT_EQ(game.world().bodies[0].top_speed, 1189); // (103 at the old speed)
    const auto bells = [&] { return game.working(drive, "thrust_bell"); };
    const auto emitters = [&] { return game.working(lance, "lance_emitter"); };
    const auto fores = [&] { return game.working(screens_bay, "fore_screen"); };
    // Hits that land, as the fight gives them to the ship, until one of each of the three kinds
    // has been lost.
    core::msc_lcg rng(7);
    for (int i = 0; i < 400 && (bells() == 4 || emitters() == 3 || fores() == 3); ++i)
        game.tug().hit(games::combat::hit_effect::breaks, 40, rng);
    ASSERT_LT(bells(), 4);
    ASSERT_LT(emitters(), 3);
    ASSERT_LT(fores(), 3);
    game.settle();
    const auto above = [](int count, int part) { return std::max(0, count - part); };
    EXPECT_EQ(game.tug().main_gun_delay(), emitters() >= 2 ? 24 : 60 - 18 * emitters());
    EXPECT_EQ(game.tug().shield_front_extra(), above(fores(), 2) * 40);
    EXPECT_EQ(game.world().shield_front_extra, above(fores(), 2) * 40);
    EXPECT_EQ(game.tug().drive_percent(), 100 + above(bells(), 3) * 15);
    EXPECT_EQ(game.world().player_drive_percent, game.tug().drive_percent());
}

TEST(long_ebb_surplus, the_consoles_shield_bars_show_what_is_past_two_screens) {
    SKIP_WITHOUT_LARGE_FILES();
    surplus_game game("starspeed_long_ebb_surplus_bars");
    ASSERT_TRUE(game.open());
    const auto layout = json_of("layouts/cockpit.json");
    std::vector<std::array<int, 4>> bars;
    int colour = 0;
    for (const auto& bar : layout.at("bars"))
        if (bar.contains("over")) {
            const auto& a = bar.at("area");
            bars.push_back({a.at("x").get<int>(), a.at("y").get<int>(), a.at("w").get<int>(),
                            a.at("h").get<int>()});
            colour = bar.at("over").at("colour").get<int>();
            EXPECT_EQ(bar.at("over").at("full").get<int>(), 40);
        }
    ASSERT_EQ(bars.size(), 2u);
    const auto palette = json_of("tools/palette.json").at("colours").at(colour);
    // The units of the bar's middle row that have the colour of what is laid over it.
    const auto laid = [&](std::size_t bar) {
        const auto picture = game.walk->picture();
        const int per_unit = picture.width / game.cockpit->layout().width;
        const auto [x, y, w, h] = bars[bar];
        int count = 0;
        for (int column = x; column < x + w; ++column) {
            const auto* const p =
                &picture.pixels[(static_cast<std::size_t>((y + h / 2) * per_unit) *
                                     static_cast<std::size_t>(picture.width) +
                                 static_cast<std::size_t>(column * per_unit)) *
                                4];
            count += p[0] == palette.at(0).get<int>() && p[1] == palette.at(1).get<int>() &&
                     p[2] == palette.at(2).get<int>();
        }
        return count;
    };
    game.frame();
    game.frame();
    EXPECT_EQ(laid(0), 0);
    EXPECT_EQ(laid(1), 0);
    game.keep("bars_new_tug");
    const int length = bars[0][2] - 2; // (the frame)
    game.fill(screens_bay, "fore_screen", 3);
    game.frame();
    game.frame();
    EXPECT_EQ(laid(0), length);
    EXPECT_EQ(laid(1), 0);
    game.keep("bars_three_fore");
    game.fill(screens_bay, "aft_screen", 3);
    game.frame();
    game.frame();
    EXPECT_EQ(laid(0), length);
    EXPECT_EQ(laid(1), length);
    game.keep("bars_three_a_side");
}

/// A copy of the game's folder, so that its own ship's file can be changed (only the pack's own
/// file of the ship counts: nothing mounted over it does).
std::filesystem::path copy_of_the_game(const char* name) {
    const auto dir = fresh_dir(name);
    std::filesystem::copy(game_dir, dir, std::filesystem::copy_options::recursive);
    return dir;
}

/// The run reads the copy as its pack, with `change` made to the ship's file.
template <typename Change>
void with_ship_file(long_ebb_run& run, const std::filesystem::path& copy, Change&& change) {
    auto ship = nlohmann::json::parse(std::ifstream(game_dir + "/rules/ship.json"));
    change(ship);
    std::ofstream(copy / "rules" / "ship.json", std::ios::trunc) << ship.dump();
    auto source = vfs::directory_source::open(copy.string());
    ASSERT_TRUE(source);
    run.files = vfs::vfs{};
    run.files.mount("pack", std::move(*source));
}

TEST(long_ebb_surplus, a_ship_that_gives_no_above_count_has_nothing_past_a_new_tugs_parts) {
    SKIP_WITHOUT_LARGE_FILES();
    const auto copy = copy_of_the_game("starspeed_long_ebb_surplus_none_pack");
    surplus_game game("starspeed_long_ebb_surplus_none");
    at_a_pace_of_100(game.run);
    with_ship_file(game.run, copy, [](nlohmann::json& ship) { ship.erase("above_count"); });
    ASSERT_TRUE(game.open());
    game.fill(lance, "lance_emitter", 3);
    game.fill(screens_bay, "fore_screen", 3);
    game.fill(drive, "thrust_bell", 4);
    EXPECT_EQ(game.tug().main_gun_delay(), 24);
    EXPECT_EQ(game.tug().shield_front_extra(), 0);
    EXPECT_EQ(game.tug().drive_percent(), 100);
    EXPECT_EQ(game.world().bodies[0].top_speed, 1034); // (90 at the old speed)
    EXPECT_NEAR(game.turned_aside(0), 500, 12);
    game.fill(drive, "spin_coil", 4);
    EXPECT_EQ(game.world().bodies[0].turn_rate, 8192);
}

TEST(long_ebb_surplus, the_numbers_are_the_ship_files_and_a_wrong_one_is_refused) {
    SKIP_WITHOUT_LARGE_FILES();
    const auto copy = copy_of_the_game("starspeed_long_ebb_surplus_tuned_pack");
    {
        surplus_game game("starspeed_long_ebb_surplus_tuned");
        with_ship_file(game.run, copy, [](nlohmann::json& ship) {
            ship["above_count"]["gun_rate"]["percent"] = 50;
            ship["above_count"]["drive"] = {{"part", "thrust_bell"}, {"above", 0}, {"percent", 5}};
        });
        ASSERT_TRUE(game.open());
        EXPECT_EQ(game.tug().drive_percent(), 115);
        game.fill(lance, "lance_emitter", 3);
        EXPECT_EQ(game.tug().main_gun_delay(), 16);
    }
    for (const auto& wrong :
         {nlohmann::json{{"gun_rate", {{"part", "no_such_part"}, {"above", 3}, {"percent", 1}}}},
          nlohmann::json{{"gun_rate", {{"part", "lance_emitter"}, {"above", 3}}}},
          nlohmann::json{{"turn", {{"part", "spin_coil"}, {"above", 3}, {"percent", 101}}}},
          nlohmann::json{{"speed", {{"part", "spin_coil"}, {"above", 3}, {"percent", 1}}}}}) {
        surplus_game game("starspeed_long_ebb_surplus_wrong");
        with_ship_file(game.run, copy, [&](nlohmann::json& ship) { ship["above_count"] = wrong; });
        EXPECT_FALSE(game.run.start()) << wrong.dump();
    }
}

} // namespace
