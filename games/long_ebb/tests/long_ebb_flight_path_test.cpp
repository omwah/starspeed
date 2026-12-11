// What The Long Ebb's cockpit shows of where the tug is really going: the blue flight path marker,
// on the sight while the tug goes where it points, off toward the way it still slides in a turn and
// two chevrons at the view's edge when that is out of sight, always under the sight; and the speed
// slider at the tug's true speed with a mark at the part along the nose, and beside it the pointer
// at the throttle's setting. All only show the fight.
// Set EBB_PATH_SHOTS to a folder to have the pictures the tests look at written there
// (1920 x 1080).
#include "content/content.h"
#include "formats/modern/png.h"
#include "games/common/combat/wide/wide_fight.h"
#include "games/common/combat/wide/wide_world.h"
#include "games/common/replay.h"
#include "games/common/screens/screens.h"
#include "games/common/session.h"
#include "games/long_ebb/tests/long_ebb_pilot.h"
#include "games/long_ebb/tests/long_ebb_play.h"
#include "games/long_ebb/tests/long_ebb_run.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <gtest/gtest.h>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace {

using namespace starspeed;
using namespace long_ebb_tests;
using wide_world = games::combat::wide::wide_world;

/// The view's middle (the sight's) in the cockpit's units, and the same from the view's corner.
constexpr int sight_x = 479, sight_y = 176, view_x = 64, view_y = 12;
constexpr int middle_x = sight_x - view_x, middle_y = sight_y - view_y;

/// A new game's fight with the fleet taken far off and held still, and the tug at rest and level.
struct path_game {
    explicit path_game(const char* saves, bool plain = false) : run(fresh_dir(saves)) {
        if (!plain)
            return;
        // (The pack's cockpit without the marker, with the slider of the speed along the nose and
        // no tick for the throttle.)
        auto layout = json_of("layouts/cockpit.json");
        layout.erase("flight_path");
        layout.at("slider").erase("true_speed");
        layout.at("slider").erase("throttle_tick");
        auto source = std::make_unique<vfs::memory_source>();
        source->add("layouts/cockpit.json", layout.dump());
        run.files.mount("plain", std::move(source));
    }

    bool open() {
        if (!run.start())
            return false;
        walk = std::make_unique<games::headless_run>(*run.session);
        if (!through_the_title(*walk) || !press(*walk, "key:return") ||
            walk->screen_name() != "talk" || !leave_the_first_talk(*walk, *run.session, *run.game))
            return false;
        auto screen = run.game->make_combat(2, 1, false);
        cockpit = dynamic_cast<games::screens::combat_screen*>(screen.get());
        if (!cockpit)
            return false;
        run.session->screens().push(std::move(screen));
        walk->run_ticks(4);
        auto& w = world();
        int apart = 0;
        for (int i = 2; i < w.count; ++i)
            if (w.bodies[static_cast<std::size_t>(i)].category == 5) {
                put_body(w, i, 90000 + 1000 * apart++, -90000, 0);
                auto& b = w.bodies[static_cast<std::size_t>(i)];
                b.speed = b.top_speed = b.want_speed = b.accel = b.turn_rate = 0;
            }
        put_body(w, 0, 0, 0, 0);
        turn_body(w, 0, 0, 0, 0);
        w.bodies[0].speed = 0;
        // (The line of the arrival goes, and the bay's doors are open.)
        walk->run_ticks(600);
        put_body(w, 0, 0, 0, 0);
        turn_body(w, 0, 0, 0, 0);
        return true;
    }

    wide_world& world() { return wide_world_of(*cockpit); }
    void frames(int n) { walk->run_ticks(static_cast<std::uint64_t>(4 * n)); }
    /// A key held for `n` frames from its press: with its automatic repeats, as a keyboard gives
    /// them (a turn is made once for each).
    void hold(const char* code, int n) {
        auto held = key(code, true);
        held.repeat = n > 0;
        walk->feed(held);
        frames(1);
    }
    void let_go(const char* code) { walk->feed(key(code, false)); }

    /// The tug given a velocity of `ahead`, `right` and `up` speed units by its own axes, with the
    /// engines left no frame to change it.
    void going(int ahead, int right, int up) {
        auto& b = world().bodies[0];
        const auto& f = b.facing;
        const auto part = [&](int row) {
            const std::int64_t sum =
                std::int64_t{f[static_cast<std::size_t>(3 * row)]} * right +
                std::int64_t{f[static_cast<std::size_t>(3 * row + 1)]} * ahead +
                std::int64_t{f[static_cast<std::size_t>(3 * row + 2)]} * up;
            return static_cast<std::int32_t>(sum * 32 >> 30);
        };
        b.speed = 0;
        b.drift = {part(0), part(1), part(2)};
    }

    long_ebb_run run;
    std::unique_ptr<games::headless_run> walk;
    games::screens::combat_screen* cockpit = nullptr;
};

struct rgb {
    int r = 0, g = 0, b = 0;
    bool operator==(const rgb&) const = default;
};

/// The colour of the unit (x, y) of the 960 x 540 space in a picture of 1920 x 1080.
rgb unit(const content::image& picture, int x, int y) {
    const auto* const p =
        &picture.pixels[(static_cast<std::size_t>(2 * y) * static_cast<std::size_t>(picture.width) +
                         static_cast<std::size_t>(2 * x)) *
                        4];
    return {p[0], p[1], p[2]};
}

rgb entry(int number) {
    const auto c = json_of("tools/palette.json").at("colours").at(static_cast<std::size_t>(number));
    return {c[0].get<int>(), c[1].get<int>(), c[2].get<int>()};
}

/// The marker's blue, as the layout gives it.
rgb blue() {
    const auto c = json_of("layouts/cockpit.json").at("flight_path").at("rgb");
    return {c[0].get<int>(), c[1].get<int>(), c[2].get<int>()};
}

/// How many units of the whole picture are the marker's blue.
int blues(const content::image& picture) {
    const auto colour = blue();
    int found = 0;
    for (int y = 0; y < 540; ++y)
        for (int x = 0; x < 960; ++x)
            found += unit(picture, x, y) == colour;
    return found;
}

void shoot(const content::image& picture, const std::string& name) {
    const char* const folder = std::getenv("EBB_PATH_SHOTS");
    if (!folder || picture.format != content::pixel_format::rgba8)
        return;
    std::filesystem::create_directories(folder);
    if (const auto png = formats::encode_png(picture))
        std::ofstream(std::filesystem::path(folder) / name, std::ios::binary)
            .write(reinterpret_cast<const char*>(png->data()),
                   static_cast<std::streamsize>(png->size()));
}

/// The row of the slider's column that stands for a reading, by the pack's layout.
int slider_row(int reading) {
    const auto s = json_of("layouts/cockpit.json").at("slider");
    const int full = s.at("full").get<int>(), travel = s.at("travel").get<int>();
    return s.at("top").get<int>() + (full - std::clamp(reading, 0, full)) * travel / full;
}

} // namespace

TEST(long_ebb_flight_path, a_tug_that_is_almost_still_has_no_marker) {
    SKIP_WITHOUT_LARGE_FILES();
    path_game game("starspeed_long_ebb_path_still");
    at_a_pace_of_100(game.run);
    ASSERT_TRUE(game.open());
    EXPECT_FALSE(game.cockpit->flight_path_now());
    EXPECT_EQ(blues(game.walk->picture()), 0);
    game.going(3, 0, 0);
    EXPECT_FALSE(game.cockpit->flight_path_now());
    game.going(4, 0, 0);
    ASSERT_TRUE(game.cockpit->flight_path_now());
    EXPECT_GT(blues(game.walk->picture()), 0);
}

TEST(long_ebb_flight_path, flying_straight_the_marker_stays_on_the_sight_which_is_over_it) {
    SKIP_WITHOUT_LARGE_FILES();
    path_game game("starspeed_long_ebb_path_straight");
    ASSERT_TRUE(game.open());
    ASSERT_TRUE(press(*game.walk, "key:+"));
    // (Several ways of pointing, none of them along the world's axes but the first.)
    const std::array<std::array<int, 3>, 4> attitudes{
        {{0, 0, 0}, {9000, 3000, 0}, {41000, -7000, 12000}, {23456, 12345, 54321}}};
    for (const auto& a : attitudes) {
        turn_body(game.world(), 0, a[0], a[1], a[2]);
        game.frames(160);
        for (int f = 0; f < 20; ++f) {
            game.frames(1);
            const auto at = game.cockpit->flight_path_now();
            ASSERT_TRUE(at);
            EXPECT_TRUE(at->in_view);
            EXPECT_EQ(at->x, middle_x) << a[0] << " " << a[1];
            EXPECT_EQ(at->y, middle_y) << a[0] << " " << a[1];
        }
    }
    turn_body(game.world(), 0, 0, 0, 0);
    game.frames(160);
    const auto& picture = game.walk->picture();
    shoot(picture, "straight.png");
    // Every unit of the sight's four ticks is the sight's colour, those the ring (8 from the
    // middle), the wings (9 to 15) and the fin (9 to 13) cross among them.
    const auto sight = entry(json_of("layouts/cockpit.json").at("sight_colour").get<int>());
    for (int out = 4; out <= 10; ++out) {
        EXPECT_EQ(unit(picture, sight_x - out, sight_y), sight) << out;
        EXPECT_EQ(unit(picture, sight_x + out, sight_y), sight) << out;
        EXPECT_EQ(unit(picture, sight_x, sight_y - out), sight) << out;
        EXPECT_EQ(unit(picture, sight_x, sight_y + out), sight) << out;
    }
    // And the marker shows round it: the ring between the ticks, the wings and the fin past them.
    for (const auto& [x, y] :
         std::vector<std::pair<int, int>>{{6, 6}, {-6, -6}, {-7, 4}, {13, 0}, {-15, 0}, {0, -12}})
        EXPECT_EQ(unit(picture, sight_x + x, sight_y + y), blue()) << x << " " << y;
    EXPECT_FALSE(unit(picture, sight_x, sight_y) == blue()) << "the middle is left clear";
}

TEST(long_ebb_flight_path, in_a_turn_the_marker_trails_smoothly_to_the_outside_and_comes_back) {
    SKIP_WITHOUT_LARGE_FILES();
    path_game game("starspeed_long_ebb_path_turn");
    ASSERT_TRUE(game.open());
    ASSERT_TRUE(press(*game.walk, "key:+"));
    game.frames(120);
    const auto before = game.cockpit->instruments();
    ASSERT_TRUE(before.true_speed);
    // (Straight, the part along the nose is the whole, and what the slider read before.)
    EXPECT_EQ(before.true_speed->ahead, before.true_speed->speed);
    EXPECT_EQ(before.true_speed->ahead, before.speed);
    int last = middle_x, furthest = 0, jump = 0;
    bool turn_shot = false;
    for (int f = 0; f < 24; ++f) {
        game.hold("key:left", f);
        const auto at = game.cockpit->flight_path_now();
        ASSERT_TRUE(at);
        if (!at->in_view)
            break;
        // (The nose goes left: where the tug still goes is to its right.)
        EXPECT_GE(at->x, last - 2) << f;
        jump = std::max(jump, std::abs(at->x - last));
        last = at->x;
        furthest = std::max(furthest, at->x - middle_x);
        if (!turn_shot && at->x - middle_x > 120) {
            turn_shot = true;
            shoot(game.walk->picture(), "turn.png");
        }
    }
    EXPECT_GT(furthest, 100);
    EXPECT_LT(jump, 80) << "the most it moves in a frame";
    // The turn held on: the slider's mark falls well under its column, which keeps most of its
    // height.
    for (int f = 1; f <= 20; ++f)
        game.hold("key:left", f);
    const auto hard = game.cockpit->instruments().true_speed;
    ASSERT_TRUE(hard);
    EXPECT_LT(hard->ahead * 4, hard->speed * 3) << hard->ahead << " of " << hard->speed;
    shoot(game.walk->picture(), "turn_hard.png");
    game.let_go("key:left");
    for (int f = 0; f < 200; ++f)
        game.frames(1);
    const auto back = game.cockpit->flight_path_now();
    ASSERT_TRUE(back);
    EXPECT_EQ(back->x, middle_x);
    EXPECT_EQ(back->y, middle_y);
}

TEST(long_ebb_flight_path, a_slide_out_of_the_view_has_two_chevrons_on_its_side) {
    SKIP_WITHOUT_LARGE_FILES();
    path_game game("starspeed_long_ebb_path_slide");
    ASSERT_TRUE(game.open());
    const auto arrow = [&](int ahead, int right, int up) {
        game.going(ahead, right, up);
        const auto at = game.cockpit->flight_path_now();
        EXPECT_TRUE(at);
        if (at) {
            EXPECT_FALSE(at->in_view) << ahead << " " << right << " " << up;
        }
        return at.value_or(games::screens::flight_path_place{});
    };
    // (20 units inside the view's edges: it is 832 by 330.)
    EXPECT_EQ(arrow(10, 80, 0).x, 810);
    shoot(game.walk->picture(), "slide.png");
    EXPECT_GT(blues(game.walk->picture()), 30);
    EXPECT_EQ(arrow(10, -80, 0).x, 20);
    EXPECT_EQ(arrow(10, 0, 60).y, 20);
    EXPECT_EQ(arrow(10, 0, -60).y, 308);
    // Backward, with a little drift either way: at the foot of the view.
    for (const int side : {-2, 0, 2}) {
        const auto at = arrow(-60, side, 0);
        EXPECT_EQ(at.x, middle_x) << side;
        EXPECT_EQ(at.y, 308) << side;
    }
    shoot(game.walk->picture(), "backward.png");
    // Out of the window astern, a tug going ahead has the arrow as that window's camera sees it.
    game.going(60, 0, 0);
    ASSERT_TRUE(press(*game.walk, "key:v"));
    ASSERT_TRUE(press(*game.walk, "key:v"));
    ASSERT_TRUE(press(*game.walk, "key:v"));
    game.going(60, 0, 0);
    const auto astern = game.cockpit->flight_path_now();
    ASSERT_TRUE(astern);
    EXPECT_FALSE(astern->in_view);
}

TEST(long_ebb_flight_path, the_turret_has_no_marker) {
    SKIP_WITHOUT_LARGE_FILES();
    path_game game("starspeed_long_ebb_path_turret");
    ASSERT_TRUE(game.open());
    ASSERT_TRUE(press(*game.walk, "key:+"));
    game.frames(60);
    ASSERT_GT(blues(game.walk->picture()), 0);
    ASSERT_TRUE(press(*game.walk, "key:space"));
    game.frames(4);
    ASSERT_EQ(game.cockpit->sim().viewpoint(), 1);
    EXPECT_EQ(blues(game.walk->picture()), 0);
}

TEST(long_ebb_flight_path, the_slider_stands_at_the_true_speed_with_a_mark_at_the_part_ahead) {
    SKIP_WITHOUT_LARGE_FILES();
    path_game game("starspeed_long_ebb_path_slider");
    at_a_pace_of_100(game.run);
    ASSERT_TRUE(game.open());
    const auto slider = json_of("layouts/cockpit.json").at("slider");
    const auto mark = entry(slider.at("true_speed").at("colour").get<int>());
    const int x = slider.at("x").get<int>(), w = slider.at("w").get<int>();
    const auto black = entry(0);
    // The column's mark is at `ahead`, and the column reaches up to `whole` and no further (both
    // in the engines' power: four fifths of a speed).
    const auto expect_column = [&](int whole, int ahead, const char* name) {
        const auto read = game.cockpit->instruments();
        ASSERT_TRUE(read.true_speed) << name;
        EXPECT_NEAR(read.true_speed->speed, whole, 1) << name;
        EXPECT_NEAR(read.true_speed->ahead, ahead, 1) << name;
        const auto& picture = game.walk->picture();
        shoot(picture, std::string(name) + ".png");
        const int row = slider_row(read.true_speed->ahead);
        const int top = slider_row(read.true_speed->speed);
        for (const int across : {x - 3, x, x + w / 2, x + w - 1, x + w + 2}) {
            EXPECT_EQ(unit(picture, across, row), mark) << name << " " << across;
            EXPECT_EQ(unit(picture, across, row + 1), mark) << name << " " << across;
        }
        if (top < row - 3) {
            EXPECT_FALSE(unit(picture, x + w / 2, top) == black) << name << ": the column's top";
            EXPECT_FALSE(unit(picture, x + w / 2, top) == mark) << name;
        }
        if (top > slider.at("top").get<int>() + 1 && top < row - 1) {
            EXPECT_EQ(unit(picture, x + w / 2, top - 1), black) << name << ": over the column";
        }
    };
    // (A new tug's top speed is 1,034 at the shipped ships' percent: it was 90.)
    game.going(1034, 0, 0);
    expect_column(72, 72, "meter_straight");
    // Half of it along the nose (a turn of 60 degrees): 517 ahead, 896 across.
    game.going(517, 896, 0);
    expect_column(72, 36, "meter_turn");
    // Wholly across, or backward, the mark is at the column's rest.
    game.going(0, 0, 1034);
    expect_column(72, 0, "meter_across");
    game.going(-1034, 0, 0);
    expect_column(72, 0, "meter_backward");
    // Faster than the column's top (166 of power, 2,379 of speed): both stand at the top.
    game.going(3450, 3450, 0);
    const auto over = game.cockpit->instruments();
    ASSERT_TRUE(over.true_speed);
    EXPECT_GT(over.true_speed->speed, slider.at("full").get<int>());
    const auto& picture = game.walk->picture();
    EXPECT_EQ(unit(picture, x + w / 2, slider.at("top").get<int>()), mark);
}

TEST(long_ebb_flight_path, the_marker_and_the_slider_change_nothing_of_the_fight) {
    SKIP_WITHOUT_LARGE_FILES();
    path_game with("starspeed_long_ebb_path_with");
    path_game without("starspeed_long_ebb_path_without", true);
    ASSERT_TRUE(with.open());
    ASSERT_TRUE(without.open());
    const auto both = [&](const auto& act) {
        act(with);
        act(without);
    };
    both([](path_game& g) { press(*g.walk, "key:+"); });
    both([](path_game& g) { g.frames(60); });
    for (int f = 0; f < 40; ++f) {
        both([f](path_game& g) {
            g.hold("key:left", f);
            static_cast<void>(g.walk->picture());
        });
        ASSERT_EQ(with.cockpit->sim().hash(), without.cockpit->sim().hash()) << f;
        EXPECT_EQ(with.cockpit->throttle(), without.cockpit->throttle());
        EXPECT_EQ(with.cockpit->instruments().speed, without.cockpit->instruments().speed);
    }
    // (The turn was a real one: the tug was slid well off its nose by it.)
    const auto slid = with.cockpit->instruments().true_speed;
    ASSERT_TRUE(slid);
    EXPECT_LT(slid->ahead, slid->speed);
    EXPECT_FALSE(without.cockpit->flight_path_now());
    EXPECT_FALSE(without.cockpit->instruments().true_speed);
    EXPECT_TRUE(with.cockpit->instruments().throttle);
    EXPECT_FALSE(without.cockpit->instruments().throttle);
    EXPECT_EQ(blues(without.walk->picture()), 0);
}

namespace {

/// The slider's tick at a reading: across its middle two rows, from the pointer's base to its
/// point, all its colour where it is solid, with the rim's colour inside where it is hollow.
void expect_tick(const content::image& picture, int reading, bool hollow, const std::string& name) {
    const auto slider = json_of("layouts/cockpit.json").at("slider");
    const auto& tick = slider.at("throttle_tick");
    const auto colour = entry(tick.at("colour").get<int>());
    const auto rim = entry(tick.at("edge").get<int>());
    const int length = tick.at("length").get<int>();
    const int left = slider.at("x").get<int>() - tick.at("gap").get<int>() - length;
    const int row = slider_row(reading);
    for (const int y : {row, row + 1}) {
        EXPECT_EQ(unit(picture, left, y), colour) << name << " " << y;
        EXPECT_EQ(unit(picture, left + length - 1, y), colour) << name << " " << y;
        for (int k = 1; k < length - 2; ++k)
            EXPECT_EQ(unit(picture, left + k, y), hollow ? rim : colour) << name << " " << k;
        // (The rim is round it, and between it and the column's mark.)
        EXPECT_EQ(unit(picture, left - 1, y), rim) << name;
        EXPECT_EQ(unit(picture, left + length, y), rim) << name;
    }
}

/// How many units of the picture left of the slider's column are the tick's colour.
int tick_units(const content::image& picture) {
    const auto slider = json_of("layouts/cockpit.json").at("slider");
    const auto colour = entry(slider.at("throttle_tick").at("colour").get<int>());
    const int top = slider.at("top").get<int>(), x = slider.at("x").get<int>();
    int found = 0;
    for (int y = top - 8; y < top + slider.at("h").get<int>(); ++y)
        for (int across = x - 16; across < x; ++across)
            found += unit(picture, across, y) == colour;
    return found;
}

} // namespace

TEST(long_ebb_flight_path, the_throttles_tick_stays_where_it_is_asked_while_the_speed_comes_to_it) {
    SKIP_WITHOUT_LARGE_FILES();
    path_game game("starspeed_long_ebb_path_tick");
    at_a_pace_of_100(game.run);
    ASSERT_TRUE(game.open());
    // At rest with nothing asked: all three at the column's foot, and the tick is seen.
    auto read = game.cockpit->instruments();
    ASSERT_TRUE(read.throttle);
    EXPECT_EQ(read.throttle->at, 0);
    EXPECT_FALSE(read.throttle->thrust);
    shoot(game.walk->picture(), "throttle_zero.png");
    expect_tick(game.walk->picture(), 0, false, "zero");
    // Full: the tick is up at once, before the speed is.
    ASSERT_TRUE(press(*game.walk, "key:+"));
    game.frames(14);
    read = game.cockpit->instruments();
    ASSERT_TRUE(read.throttle);
    ASSERT_TRUE(read.true_speed);
    const int asked = read.throttle->at;
    EXPECT_GT(read.true_speed->speed, 0);
    EXPECT_GT(asked, read.true_speed->speed + 10);
    shoot(game.walk->picture(), "throttle_above.png");
    expect_tick(game.walk->picture(), asked, false, "above");
    for (int f = 0; f < 12; ++f) {
        game.frames(10);
        ASSERT_TRUE(game.cockpit->instruments().throttle);
        EXPECT_EQ(game.cockpit->instruments().throttle->at, asked) << f;
    }
    // Settled: the speed along the nose is the one asked, so the three are level.
    read = game.cockpit->instruments();
    ASSERT_TRUE(read.true_speed);
    EXPECT_EQ(read.true_speed->ahead, asked);
    EXPECT_EQ(read.true_speed->speed, asked);
    shoot(game.walk->picture(), "throttle_level.png");
    expect_tick(game.walk->picture(), asked, false, "level");
    // A step down moves the tick at once.
    ASSERT_TRUE(press(*game.walk, "key:_"));
    read = game.cockpit->instruments();
    ASSERT_TRUE(read.throttle);
    EXPECT_LT(read.throttle->at, asked);
    // (The throttle in the engines' power: at 1,437 percent, to the nearest.)
    EXPECT_EQ(read.throttle->at,
              static_cast<int>(std::lround(game.cockpit->throttle() * 100.0 / 1437)));
    // Past the column's top the tick stops there, as the bar does.
    const int full = json_of("layouts/cockpit.json").at("slider").at("full").get<int>();
    game.world().bodies[0].top_speed = 3450; // (300 at the old speed)
    ASSERT_TRUE(press(*game.walk, "key:+"));
    read = game.cockpit->instruments();
    ASSERT_TRUE(read.throttle);
    EXPECT_GT(read.throttle->at, full);
    shoot(game.walk->picture(), "throttle_full.png");
    expect_tick(game.walk->picture(), full, false, "full");
}

TEST(long_ebb_flight_path, with_the_flight_assist_off_the_tick_is_hollow) {
    SKIP_WITHOUT_LARGE_FILES();
    path_game game("starspeed_long_ebb_path_tick_free");
    ASSERT_TRUE(game.open());
    ASSERT_TRUE(press(*game.walk, "key:="));
    ASSERT_TRUE(press(*game.walk, "key:="));
    ASSERT_TRUE(press_with(*game.walk, "key:left_alt", "key:b"));
    const auto read = game.cockpit->instruments();
    ASSERT_TRUE(read.throttle);
    EXPECT_TRUE(read.throttle->thrust);
    EXPECT_GT(read.throttle->at, 0);
    game.frames(200);
    // (The engines go on pushing: the speed passes the setting, which stays.)
    const auto later = game.cockpit->instruments();
    ASSERT_TRUE(later.throttle);
    ASSERT_TRUE(later.true_speed);
    EXPECT_EQ(later.throttle->at, read.throttle->at);
    EXPECT_GT(later.true_speed->speed, later.throttle->at);
    shoot(game.walk->picture(), "throttle_assist_off.png");
    expect_tick(game.walk->picture(), later.throttle->at, true, "assist off");
}

TEST(long_ebb_flight_path, the_tick_is_only_there_while_the_throttle_works_the_tugs_engines) {
    SKIP_WITHOUT_LARGE_FILES();
    path_game game("starspeed_long_ebb_path_tick_where");
    ASSERT_TRUE(game.open());
    ASSERT_TRUE(press(*game.walk, "key:+"));
    game.frames(30);
    ASSERT_GT(tick_units(game.walk->picture()), 0);
    // From the turret the engines are not worked: the tug coasts.
    ASSERT_TRUE(press(*game.walk, "key:space"));
    game.frames(4);
    ASSERT_EQ(game.cockpit->sim().viewpoint(), 1);
    EXPECT_FALSE(game.cockpit->instruments().throttle);
    ASSERT_TRUE(press(*game.walk, "key:space"));
    game.frames(4);
    ASSERT_EQ(game.cockpit->sim().viewpoint(), 0);
    EXPECT_TRUE(game.cockpit->instruments().throttle);
    // Coming out of the drive takes no orders.
    game.cockpit->come_out_of_drive();
    EXPECT_FALSE(game.cockpit->instruments().throttle);
    game.frames(1);
    EXPECT_EQ(tick_units(game.walk->picture()), 0);
    game.frames(200);
    ASSERT_FALSE(game.cockpit->coming_in());
    // A meeting is flown by the throttle, as a speed whatever the flight assist is.
    ASSERT_TRUE(press_with(*game.walk, "key:left_alt", "key:b"));
    game.cockpit->meet("They wait.", {});
    const auto met = game.cockpit->instruments().throttle;
    ASSERT_TRUE(met);
    EXPECT_EQ(met->at, 0);
    EXPECT_FALSE(met->thrust);
}
