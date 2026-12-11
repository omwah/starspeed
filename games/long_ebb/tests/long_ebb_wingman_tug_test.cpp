// The Long Ebb's Wingman holding the tug while the player flies a hornet: when it has the tug and
// when it does not, that the player gets the tug back as it was set, that it gets out of the way of
// a hammer, weaves under fire, settles where it was left and fires nothing, and whether the tug
// is better off with it than coasting. Set EBB_WINGMAN_TUG_REPORT to a file name to have the table
// of what happens to the tug, with and without, appended there.
#include "games/common/campaign/campaign.h"
#include "games/common/campaign/campaign_view_adapter.h"
#include "games/common/combat/ship_model.h"
#include "games/common/combat/ship_shape.h"
#include "games/common/replay.h"
#include "games/common/screens/screens.h"
#include "games/common/session.h"
#include "games/long_ebb/tests/long_ebb_pilot.h"
#include "games/long_ebb/tests/long_ebb_play.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <fstream>
#include <gtest/gtest.h>
#include <memory>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

namespace {

using namespace starspeed;
using namespace long_ebb_tests;

constexpr std::size_t eyes_bay = 4, gunner_socket = 1, wingman_socket = 3, power_bay = 3;

/// Puts the part `item` in a socket of the eyes of `ship`, or takes it out.
void fit_eye(games::combat::ship_model& ship, std::size_t at, int item, bool fitted) {
    auto& declared = *ship.declared();
    auto& socket = declared.bays[eyes_bay][at];
    socket.part = fitted ? item : -1;
    socket.hit = false;
    declared.refresh();
}

using vec_units = std::array<int, 3>;

/// A new game with a fight open and the Wingman fitted: the tug at rest at the middle facing along
/// +y, the fleet's ships held still far off until a test stands them somewhere.
struct tug_fight {
    explicit tug_fight(const std::string& saves) : game(saves.c_str()) {}

    ::testing::AssertionResult begin(bool fitted = true) {
        if (auto ok = game.begin(); !ok)
            return ok;
        return open_fight(fitted);
    }

    ::testing::AssertionResult open_fight(bool fitted = true) {
        fit_eye(game.view().player_model(), wingman_socket, game.item("wing_mind"), fitted);
        fit_eye(game.view().player_model(), gunner_socket, game.item("gun_mind"), false);
        auto made = game.run.game->make_combat(3, 1, false);
        screen = dynamic_cast<games::screens::combat_screen*>(made.get());
        if (!screen)
            return ::testing::AssertionFailure() << "the fight is not a cockpit";
        game.run.session->screens().push(std::move(made));
        frames(2);
        auto& w = world();
        int apart = 0;
        for (int i = 2; i < w.count; ++i) {
            auto& o = w.bodies[static_cast<std::size_t>(i)];
            if (o.category != 5 || o.state() == 0)
                continue;
            ships.push_back(i);
            o.speed = o.want_speed = o.accel = o.turn_rate = 0;
            o.hull = 20000;
            put_body(w, i, -300000 - 20000 * apart++, -300000, 0);
        }
        // (The hammer is the heaviest.)
        std::sort(ships.begin(), ships.end(),
                  [&](int a, int b) { return w.mass_of(a) > w.mass_of(b); });
        rest_the_tug();
        if (ships.size() < 3)
            return ::testing::AssertionFailure() << "the fleet has fewer than three ships";
        return ::testing::AssertionSuccess();
    }

    void rest_the_tug() {
        auto& w = world();
        put_body(w, 0, 0, 0, 0);
        turn_body(w, 0, 0, 0, 0);
        w.bodies[0].speed = w.bodies[0].want_speed = 0;
        w.bodies[0].last_bump = {};
    }

    games::combat::wide::wide_world& world() { return wide_world_of(*screen); }
    games::combat::wide::body& body(int i) { return world().bodies[static_cast<std::size_t>(i)]; }
    games::combat::ship_model& tug() {
        return const_cast<games::combat::ship_model&>(screen->ship_model());
    }

    /// The fleet's ships hold their fire.
    void hush() {
        for (const int i : ships)
            if (body(i).state() != 0)
                body(i).cooldown = 1000;
    }
    void frames(int n) {
        for (int f = 0; f < n; ++f) {
            hush();
            game.walk->run_ticks(4);
        }
    }

    /// Launches a hornet (the view goes with it), puts it far off and still, and gives its place.
    int launch() {
        press(*game.walk, "key:h");
        frames(40);
        hornet = screen->sim().viewpoint() > 1 ? screen->sim().viewpoint() : -1;
        if (hornet > 1) {
            park_hornet();
            rest_the_tug();
        }
        return hornet;
    }
    /// The hornet stays far above, out of everything's way.
    void park_hornet() {
        if (hornet < 2 || body(hornet).state() == 0)
            return;
        put_body(world(), hornet, 0, 0, 20000);
        body(hornet).speed = 0;
        body(hornet).hull = 20000;
    }
    /// Frames flown with the hornet held where it is.
    void away(int n) {
        for (int f = 0; f < n; ++f) {
            park_hornet();
            frames(1);
        }
    }
    /// Leaves the craft in view for the cockpit.
    bool leave() {
        for (int k = 0; k < 6 && screen->sim().viewpoint() != 0; ++k) {
            press(*game.walk, "key:space");
            frames(1);
        }
        return screen->sim().viewpoint() == 0;
    }
    /// Turns the view on to the hornet.
    bool back_to_hornet() {
        for (int k = 0; k < 6 && screen->sim().viewpoint() != hornet; ++k) {
            press(*game.walk, "key:space");
            frames(1);
        }
        return screen->sim().viewpoint() == hornet;
    }

    double speed_of(int i) {
        const auto v = world().velocity_of(body(i));
        return std::hypot(std::hypot(v.x, v.y), v.z) / (fine_units / 8.0);
    }
    double from_middle() {
        const auto at = body(0).at;
        return std::hypot(std::hypot(at.x, at.y), at.z) / fine_units;
    }

    play game;
    games::screens::combat_screen* screen = nullptr;
    std::vector<int> ships;
    int hornet = -1;
};

/// A ship that comes at the middle on a straight line and does not give way: it starts `far`
/// units back along its line, which passes `aside` units to a side of the middle.
struct run_at_tug {
    int heading = 0x8000, pitch = 0; ///< the way it flies
    int aside = 0;
    int far = 6000;
    int speed = 240; ///< a hammer's top at the game's pace
};

void set_running(tug_fight& fight, int ship, const run_at_tug& r) {
    auto& w = fight.world();
    turn_body(w, ship, r.heading, r.pitch, 0);
    const auto nose = fight.body(ship).facing;
    const auto side = [&](std::size_t axis, std::size_t column) {
        return static_cast<std::int64_t>(nose[3 * axis + column]);
    };
    const auto place = [&](std::size_t axis) {
        return static_cast<int>((r.aside * side(axis, 0) - r.far * side(axis, 1)) >> 30);
    };
    put_body(w, ship, place(0), place(1), place(2));
    fight.body(ship).speed = r.speed;
    fight.body(ship).last_bump = {};
}

/// Flies `n` frames with the ship held to its line. True when it met the tug.
bool meets(tug_fight& fight, int ship, const run_at_tug& r, int n) {
    fight.body(0).last_bump = {};
    for (int f = 0; f < n; ++f) {
        turn_body(fight.world(), ship, r.heading, r.pitch, 0);
        fight.body(ship).speed = r.speed;
        fight.body(ship).drift = {};
        fight.park_hornet();
        fight.frames(1);
        // (A body keeps what it bumped last, and its count of frames reads 1 once the frame that
        // bumped is over.)
        const auto& bump = fight.body(0).last_bump;
        if (bump.frames >= 0 && bump.other == ship)
            return true;
    }
    return false;
}

} // namespace

TEST(long_ebb_wingman_tug, it_steps_out_of_the_way_of_a_hammer_that_would_hit_a_coasting_tug) {
    SKIP_WITHOUT_LARGE_FILES();
    tug_fight with("starspeed_long_ebb_tug_hammer_with");
    ASSERT_TRUE(with.begin(true));
    ASSERT_GT(with.launch(), 1);
    tug_fight without("starspeed_long_ebb_tug_hammer_without");
    ASSERT_TRUE(without.begin(false));
    ASSERT_GT(without.launch(), 1);
    const int hammer = with.ships[0];
    ASSERT_EQ(without.ships[0], hammer);
    ASSERT_GT(with.world().mass_of(hammer), with.world().mass_of(0)) << "the hammer";
    int cases = 0, coasting_hit = 0;
    std::string hit_with;
    const std::vector<std::pair<int, int>> ways{{0x8000, 0},      {0x6000, 0}, {0x4000, 0},
                                                {0xC000, 0},      {0, 0},      {0x8000, 0x1800},
                                                {0xA000, -0x1000}};
    for (const auto& [heading, pitch] : ways)
        for (const int aside : {-500, 0, 500}) {
            ++cases;
            const run_at_tug r{.heading = heading, .pitch = pitch, .aside = aside};
            for (tug_fight* fight : {&without, &with}) {
                // (The tug is let go and set at rest again, so that each case starts alike.)
                ASSERT_TRUE(fight->leave());
                fight->rest_the_tug();
                set_running(*fight, hammer, {.far = 100000});
                fight->body(hammer).speed = 0;
                ASSERT_TRUE(fight->back_to_hornet());
                fight->rest_the_tug();
                set_running(*fight, hammer, r);
            }
            if (!meets(without, hammer, r, 320))
                continue;
            ++coasting_hit;
            if (meets(with, hammer, r, 320))
                hit_with += " (" + std::to_string(heading) + ", " + std::to_string(pitch) + ", " +
                            std::to_string(aside) + ")";
        }
    EXPECT_GE(coasting_hit, cases * 3 / 4) << "the lines are lines that hit";
    EXPECT_EQ(hit_with, "") << "of " << coasting_hit << " (heading, pitch, aside)";
}

TEST(long_ebb_wingman_tug, it_has_the_tug_only_with_a_wingman_a_hornet_flown_and_a_fight_begun) {
    SKIP_WITHOUT_LARGE_FILES();
    tug_fight fight("starspeed_long_ebb_tug_when");
    // (Balance tests run at the old speed until the fast setting is rebalanced.)
    at_a_ship_speed_of_100(fight.game.run);
    ASSERT_TRUE(fight.begin(true));
    auto& w = fight.world();
    const int ship = fight.ships[0];
    const run_at_tug r{.far = 4000};
    // A hammer is coming all the while, set back each time: something to get out of the way of.
    const auto idle = [&](const char* where, int throttle) {
        fight.rest_the_tug();
        set_running(fight, ship, r);
        const auto facing = fight.body(0).facing;
        for (int f = 0; f < 40; ++f) {
            fight.frames(1);
            ASSERT_FALSE(w.wingman_has_tug()) << where << " frame " << f;
            ASSERT_EQ(w.player_throttle, throttle) << where;
        }
        EXPECT_EQ(fight.body(0).facing, facing) << where;
        EXPECT_LT(fight.speed_of(0), 1.0) << where;
    };
    idle("the cockpit", 0);
    press(*fight.game.walk, "key:v");
    idle("a window", 0);
    for (int k = 0; k < 3; ++k)
        press(*fight.game.walk, "key:v");
    ASSERT_TRUE(press(*fight.game.walk, "key:space"));
    ASSERT_EQ(fight.screen->sim().viewpoint(), 1);
    idle("the turret", -1);
    ASSERT_TRUE(fight.leave());
    // The maul, the kamikaze craft.
    {
        auto view = fight.game.view();
        const int maul = fight.game.item("maul");
        view.cargo().add(maul, 1);
        view.player_model().declared()->spares[static_cast<std::size_t>(maul)] += 1;
        fight.tug().declared()->spares[static_cast<std::size_t>(maul)] = 1;
    }
    press(*fight.game.walk, "key:m");
    fight.frames(10);
    const int maul = fight.screen->sim().viewpoint();
    ASSERT_GT(maul, 1) << "a maul left the bay";
    ASSERT_EQ(fight.body(maul).weapons, 0) << "and it is no fighter";
    put_body(w, maul, 0, 0, -30000);
    fight.body(maul).hull = 20000;
    idle("a maul", -1);
    ASSERT_TRUE(fight.leave());
    // The hornet, before the fight has begun.
    ASSERT_GT(fight.launch(), 1);
    for (const int phase : {0, 1}) {
        w.phase = phase;
        fight.frames(1);
        fight.rest_the_tug();
        set_running(fight, ship, r);
        for (int f = 0; f < 40; ++f) {
            w.phase = phase;
            fight.park_hornet();
            fight.frames(1);
            ASSERT_FALSE(w.wingman_has_tug()) << "phase " << phase;
            ASSERT_EQ(w.player_throttle, -1) << "phase " << phase;
        }
        EXPECT_LT(fight.speed_of(0), 1.0) << "phase " << phase;
    }
    // And with the fight begun it takes it, and moves it.
    w.phase = 2;
    fight.rest_the_tug();
    set_running(fight, ship, r);
    fight.away(60);
    EXPECT_TRUE(w.wingman_has_tug());
    EXPECT_GE(w.player_throttle, 0);
    EXPECT_GT(fight.speed_of(0), 10.0);
    // A broken Wingman lets go.
    auto& mind = fight.tug().declared()->bays[eyes_bay][wingman_socket];
    mind.working = false;
    fight.away(3);
    EXPECT_FALSE(w.wingman_has_tug());
    EXPECT_EQ(w.player_throttle, -1);
    mind.working = true;
    fight.away(3);
    EXPECT_TRUE(w.wingman_has_tug());
    // With no working cell stack there is no drive to fly with.
    for (auto& socket : fight.tug().declared()->bays[power_bay])
        socket.working = false;
    fight.away(3);
    EXPECT_FALSE(w.wingman_has_tug());
    EXPECT_EQ(w.player_throttle, -1);
}

TEST(long_ebb_wingman_tug, the_player_gets_the_tug_back_as_it_was_set) {
    SKIP_WITHOUT_LARGE_FILES();
    for (const bool assist : {true, false}) {
        SCOPED_TRACE(assist ? "assist on" : "assist off");
        tug_fight fight(assist ? "starspeed_long_ebb_tug_back_on"
                               : "starspeed_long_ebb_tug_back_off");
        ASSERT_TRUE(fight.begin(true));
        auto& w = fight.world();
        for (int k = 0; k < 3; ++k) {
            press(*fight.game.walk, "key:=");
            fight.frames(2);
        }
        if (!assist)
            press_with(*fight.game.walk, "key:left_alt", "key:b");
        fight.frames(2);
        const int throttle = w.player_throttle;
        ASSERT_GT(throttle, 0);
        ASSERT_EQ(w.assist_player, assist);
        ASSERT_GT(fight.launch(), 1);
        const int ship = fight.ships[0];
        set_running(fight, ship, {.far = 4000});
        fight.away(70);
        ASSERT_TRUE(w.wingman_has_tug());
        EXPECT_TRUE(w.assist_player) << "it flies with the assist";
        EXPECT_NE(w.player_throttle, throttle);
        // The hammer is taken away and the player comes back while the tug is still turning.
        put_body(w, ship, 300000, 0, 0);
        fight.body(ship).speed = 0;
        ASSERT_TRUE(press(*fight.game.walk, "key:space"));
        ASSERT_EQ(fight.screen->sim().viewpoint(), 0);
        EXPECT_FALSE(w.wingman_has_tug());
        EXPECT_EQ(w.player_throttle, throttle);
        EXPECT_EQ(w.assist_player, assist);
        EXPECT_EQ(w.player_thrusters.sway, 0);
        EXPECT_EQ(w.player_thrusters.heave, 0);
        EXPECT_EQ(w.player_thrusters.surge, 0);
        EXPECT_EQ(fight.body(0).want_yaw, 0);
        EXPECT_EQ(fight.body(0).want_pitch, 0);
        const auto facing = fight.body(0).facing;
        fight.frames(30);
        EXPECT_EQ(fight.body(0).facing, facing) << "nothing turns it on";
        EXPECT_EQ(w.player_throttle, throttle);
        // A thruster held reaches the tug.
        fight.game.walk->feed(key("key:a", true));
        fight.frames(8);
        EXPECT_EQ(w.player_thrusters.sway, -1);
        fight.game.walk->feed(key("key:a", false));
        fight.frames(2);
        EXPECT_EQ(w.player_thrusters.sway, 0);
    }
}

TEST(long_ebb_wingman_tug, left_alone_it_settles_where_it_was_left_and_fires_nothing) {
    SKIP_WITHOUT_LARGE_FILES();
    std::array<double, 2> away{}, speed{};
    for (const bool fitted : {false, true}) {
        tug_fight fight(fitted ? "starspeed_long_ebb_tug_settle_with"
                               : "starspeed_long_ebb_tug_settle_without");
        ASSERT_TRUE(fight.begin(fitted));
        ASSERT_GT(fight.launch(), 1);
        ASSERT_TRUE(fight.leave());
        // Left under way at its top speed.
        fight.rest_the_tug();
        fight.body(0).speed = fight.body(0).top_speed;
        ASSERT_GT(fight.body(0).speed, 50);
        press(*fight.game.walk, "key:+");
        fight.frames(1);
        ASSERT_TRUE(fight.back_to_hornet());
        fight.rest_the_tug();
        fight.body(0).speed = fight.body(0).top_speed;
        int shots = 0;
        for (int f = 0; f < 900; ++f) {
            fight.away(1);
            for (int i = 2; i < fight.world().count; ++i) {
                const auto& b = fight.body(i);
                shots += b.state() != 0 && b.category == 1 && b.owner == 1;
            }
        }
        EXPECT_EQ(shots, 0);
        away[fitted] = fight.from_middle();
        speed[fitted] = fight.speed_of(0);
        if (!fitted)
            continue;
        EXPECT_LE(away[fitted], fight.world().numbers().wingman_tug_home);
        // The mind fails, the ship ends up far off, and the mind works again: it flies back to the
        // same place.
        auto& mind = fight.tug().declared()->bays[eyes_bay][wingman_socket];
        mind.working = false;
        fight.away(3);
        ASSERT_FALSE(fight.world().wingman_has_tug());
        put_body(fight.world(), 0, 9000, 0, 0);
        mind.working = true;
        fight.away(900);
        EXPECT_LE(fight.from_middle(), fight.world().numbers().wingman_tug_home);
    }
    EXPECT_GT(away[0], 10000) << "coasting it goes on and on";
    EXPECT_LT(speed[1], 2.0);
    EXPECT_GT(speed[0], 50.0);
}

TEST(long_ebb_wingman_tug, it_weaves_while_bolts_come_near_and_then_comes_to_rest_again) {
    SKIP_WITHOUT_LARGE_FILES();
    tug_fight fight("starspeed_long_ebb_tug_weave");
    // (Balance tests run at the old speed until the fast setting is rebalanced.)
    at_a_ship_speed_of_100(fight.game.run);
    ASSERT_TRUE(fight.begin(true));
    ASSERT_GT(fight.launch(), 1);
    auto& w = fight.world();
    const int ship = fight.ships[1];
    fight.away(60);
    ASSERT_LT(fight.speed_of(0), 1.0) << "with nothing to fear it holds still";
    // A bolt of the fleet's every second from far ahead, at where the tug is.
    const auto& home = fight.body(0).at;
    const auto start = home;
    double most_speed = 0, most_away = 0;
    int thrusted = 0;
    for (int f = 0; f < 450; ++f) {
        if (f % 15 == 0) {
            const int n = w.allocate();
            ASSERT_GE(n, 0);
            auto& b = fight.body(n);
            b.category = 1;
            b.owner = 3;
            b.model = 3;
            b.radius = 4;
            b.timer = 60;
            b.speed = 2000;
            const auto& at = fight.body(0).at;
            put_body(w, n, at.x / fine_units, at.y / fine_units + 6000, at.z / fine_units);
            turn_body(w, n, 0x8000, 0, 0);
        }
        fight.away(1);
        most_speed = std::max(most_speed, fight.speed_of(0));
        const auto& at = fight.body(0).at;
        most_away = std::max(
            most_away,
            std::hypot(std::hypot(at.x - start.x, at.y - start.y), at.z - start.z) / fine_units);
        thrusted += w.player_thrusters.sway != 0 || w.player_thrusters.heave != 0;
    }
    EXPECT_GT(most_speed, 60.0);
    EXPECT_GT(thrusted, 30);
    EXPECT_LT(most_away, 3 * w.numbers().wingman_tug_home) << "and stays about its place";
    EXPECT_GT(fight.body(ship).category, 0);
    fight.away(600);
    EXPECT_LT(fight.speed_of(0), 2.0);
}

TEST(long_ebb_wingman_tug, the_console_says_once_that_it_has_the_tug_and_a_fight_with_it_repeats) {
    SKIP_WITHOUT_LARGE_FILES();
    tug_fight fight("starspeed_long_ebb_tug_says");
    ASSERT_TRUE(fight.begin(true));
    fight.frames(90); // (what the fight's start says has gone)
    int said = 0;
    std::string was;
    const auto listen = [&](int n) {
        for (int f = 0; f < n; ++f) {
            fight.away(1);
            const auto now = fight.screen->banner();
            said += now == "The Wingman has the tug." && was != now;
            was = now;
        }
    };
    listen(60);
    EXPECT_EQ(said, 0) << "not from the cockpit";
    ASSERT_GT(fight.launch(), 1);
    listen(200);
    ASSERT_TRUE(fight.leave());
    listen(30);
    ASSERT_TRUE(fight.back_to_hornet());
    listen(200);
    EXPECT_EQ(said, 1);

    std::vector<std::uint64_t> first;
    for (int run = 0; run < 2; ++run) {
        tug_fight again("starspeed_long_ebb_tug_twice_" + std::to_string(run));
        ASSERT_TRUE(again.game.begin());
        fit_eye(again.game.view().player_model(), wingman_socket, again.game.item("wing_mind"),
                true);
        again.game.run.host->random().seed(7);
        auto made = again.game.run.game->make_combat(3, 1, false);
        auto* const screen = dynamic_cast<games::screens::combat_screen*>(made.get());
        ASSERT_NE(screen, nullptr);
        const auto watching = screen->watch();
        again.game.run.session->screens().push(std::move(made));
        again.game.walk->run_ticks(40);
        press(*again.game.walk, "key:h");
        std::vector<std::uint64_t> seen;
        int had = 0;
        for (int f = 0; f < 900 && !watching.expired(); ++f) {
            again.game.walk->run_ticks(4);
            if (watching.expired())
                break;
            had += wide_world_of(*screen).wingman_has_tug();
            if (f % 30 == 0)
                seen.push_back(screen->sim().hash());
        }
        EXPECT_GT(had, 0);
        if (run == 0)
            first = seen;
        else
            EXPECT_EQ(seen, first);
    }
}

TEST(long_ebb_wingman_tug, a_hornet_recalled_while_flown_is_still_taken_aboard) {
    SKIP_WITHOUT_LARGE_FILES();
    tug_fight fight("starspeed_long_ebb_tug_recall");
    ASSERT_TRUE(fight.begin(true));
    ASSERT_GT(fight.launch(), 1);
    auto& w = fight.world();
    put_body(w, fight.hornet, 2500, 1500, 800);
    const int out = fight.screen->instruments().missiles;
    ASSERT_TRUE(press_with(*fight.game.walk, "key:left_ctrl", "key:r"));
    ASSERT_EQ(fight.screen->sim().viewpoint(), fight.hornet);
    // A hammer comes while it is on its way, so that the tug is flying as it docks.
    const run_at_tug r{.far = 4000};
    set_running(fight, fight.ships[0], r);
    bool flew = false;
    for (int f = 0; f < 1500 && fight.screen->instruments().missiles == out; ++f) {
        turn_body(w, fight.ships[0], r.heading, r.pitch, 0);
        fight.body(fight.ships[0]).speed = r.speed;
        fight.frames(1);
        flew |= w.wingman_has_tug() && fight.speed_of(0) > 10;
    }
    EXPECT_TRUE(flew);
    EXPECT_EQ(fight.screen->instruments().missiles, out + 1) << "taken aboard";
    fight.frames(2);
    EXPECT_EQ(fight.screen->sim().viewpoint(), 0);
    EXPECT_FALSE(w.wingman_has_tug());
}

TEST(long_ebb_wingman_tug, it_comes_through_with_each_of_its_numbers_at_the_least_and_the_most) {
    SKIP_WITHOUT_LARGE_FILES();
    tug_fight fight("starspeed_long_ebb_tug_extremes");
    ASSERT_TRUE(fight.begin(true));
    ASSERT_GT(fight.launch(), 1);
    auto& w = fight.world();
    auto& numbers = const_cast<games::combat::fight_world&>(w.numbers());
    const auto pack = numbers;
    using games::combat::fight_world;
    struct bound {
        int fight_world::* number;
        int least, most;
    };
    // (The documented ends; the speeds and distances also as the fastest pace, 400, makes them.)
    const std::vector<bound> bounds{
        {&fight_world::wingman_tug_look, 1, 600},
        {&fight_world::wingman_tug_room, 0, 32000},
        {&fight_world::wingman_tug_react, 0, 600},
        {&fight_world::wingman_tug_turn, 1, 16384},
        {&fight_world::wingman_tug_error, 0, 8192},
        {&fight_world::wingman_tug_speed, 0, 131068},
        {&fight_world::wingman_tug_home, 0, 131068},
        {&fight_world::wingman_tug_near, 0, 32000},
        {&fight_world::wingman_tug_weave_frames, 0, 10000},
        {&fight_world::wingman_tug_loop, 1, 131068},
    };
    const int ship = fight.ships[0];
    // (Each frame the ship is made new: a ram or a bolt would else break the mind or the cells.)
    const auto whole = fight.tug().clone();
    const auto flies = [&](const std::string& with) {
        SCOPED_TRACE(with);
        ASSERT_TRUE(fight.leave());
        ASSERT_TRUE(fight.back_to_hornet());
        fight.rest_the_tug();
        set_running(fight, ship, {.aside = 100, .far = 3000});
        for (int f = 0; f < 200; ++f) {
            // A bolt of the fleet's now and then from ahead.
            if (f % 20 == 0) {
                const int n = w.allocate();
                ASSERT_GE(n, 0);
                auto& b = fight.body(n);
                b.category = 1, b.owner = 3, b.model = 3, b.radius = 4, b.timer = 60;
                b.speed = 2000;
                const auto& at = fight.body(0).at;
                put_body(w, n, at.x / fine_units, at.y / fine_units + 3000, at.z / fine_units);
                turn_body(w, n, 0x8000, 0, 0);
            }
            fight.tug().assign(*whole);
            fight.away(1);
            ASSERT_TRUE(w.wingman_has_tug()) << f;
            ASSERT_LT(fight.from_middle(), 200000.0) << f;
        }
    };
    for (const bool most : {false, true}) {
        for (std::size_t k = 0; k < bounds.size(); ++k) {
            numbers = pack;
            numbers.*bounds[k].number = most ? bounds[k].most : bounds[k].least;
            flies("number " + std::to_string(k) + (most ? " at its most" : " at its least"));
        }
        numbers = pack;
        for (const auto& b : bounds)
            numbers.*b.number = most ? b.most : b.least;
        flies(most ? "all at their most" : "all at their least");
    }
}

// ------------------------------------------------------------------ what it is worth

namespace {

constexpr std::uint32_t measured_seeds = 24;
/// How long the player is away in each fight, in frames (two minutes).
constexpr int away_frames = 1800;

void report_line(const std::string& line) {
    if (const char* const file = std::getenv("EBB_WINGMAN_TUG_REPORT"))
        std::ofstream(file, std::ios::app) << line << '\n';
}

/// What happened to the tug while the player was away.
struct tug_record {
    double hull = 0;                ///< percent of the hull worn away
    double points = 0;              ///< points of damage that reached the ship
    double hits = 0;                ///< times damage reached it
    double rams = 0;                ///< times a ship of the fleet met it (30 frames apart)
    double costly = 0;              ///< and of those, bumps that cost something
    double farthest = 0, ended = 0; ///< distance from where it was left (units)
    /// Fights at whose end the Wingman and the drive still worked, and the distance then in them.
    double whole = 0, whole_ended = 0;
    double destroyed = 0; ///< fights in which the tug broke up
    double gunner = 0;    ///< damage the fleet took (with the Gunner, its doing)
    double shots = 0;     ///< bolts the tug's turret fired (the Gunner's)
    double seconds = 0;

    void add(const tug_record& r) {
        hull += r.hull, points += r.points, hits += r.hits, rams += r.rams, costly += r.costly;
        farthest += r.farthest, ended += r.ended, destroyed += r.destroyed, gunner += r.gunner;
        seconds += r.seconds, whole += r.whole, whole_ended += r.whole_ended, shots += r.shots;
    }
    std::string mean(int n) const {
        std::ostringstream out;
        out.precision(1);
        out << std::fixed << "hull lost " << hull / n << "%, damage " << points / n << " in "
            << hits / n << " hits, rams " << rams / n << " (" << costly / n << " costly), farthest "
            << farthest / n << ", ended " << ended / n << " from its place";
        if (whole > 0)
            out << " (" << whole_ended / whole << " in the " << static_cast<int>(whole)
                << " that ended with Wingman and drive working)";
        out << ", destroyed " << static_cast<int>(destroyed) << " of " << n << ", flown "
            << seconds / n << " s, damage a minute " << (seconds > 0 ? points * 60 / seconds : 0);
        return out.str();
    }
};

/// A new game whose tug is given back, before each fight, as new.
struct measured_game {
    explicit measured_game(const char* saves) : game(saves) {}

    /// A fight with the player gone to a hornet that is held far off (so that all the fleet does
    /// is done to the tug), the tug left at `throttle_steps` presses of the throttle and facing a
    /// way the seed gives.
    ::testing::AssertionResult fly(int species, int level, std::uint32_t seed, bool wingman,
                                   bool gunner, int throttle_steps, tug_record& out) {
        auto view = game.view();
        auto& ship = view.player_model();
        if (!new_ship)
            new_ship = ship.clone();
        ship.assign(*new_ship);
        fit_eye(ship, wingman_socket, game.item("wing_mind"), wingman);
        fit_eye(ship, gunner_socket, game.item("gun_mind"), gunner);
        const int hornet_item = game.item("hornet");
        view.cargo().add(hornet_item, 3 - view.cargo().count(hornet_item));
        ship.declared()->spares[static_cast<std::size_t>(hornet_item)] = 3;
        game.run.host->random().seed(seed);
        auto made = game.run.game->make_combat(species, level, false);
        auto* const cockpit = dynamic_cast<games::screens::combat_screen*>(made.get());
        if (!cockpit)
            return ::testing::AssertionFailure() << "no cockpit";
        const auto watching = cockpit->watch();
        game.run.session->screens().push(std::move(made));
        auto& walk = *game.walk;
        walk.run_ticks(8);
        auto& world = wide_world_of(*cockpit);
        turn_body(world, 0, static_cast<int>(seed * 0x3A7B),
                  static_cast<int>(seed % 5) * 0x500 - 0xA00, 0);
        for (int k = 0; k < throttle_steps; ++k)
            press(walk, "key:=");
        walk.run_ticks(4 * (1 + static_cast<int>((seed * 37) % 60)));
        press(walk, "key:h");
        walk.run_ticks(8);
        const int hornet = cockpit->sim().viewpoint();
        if (hornet < 2)
            return ::testing::AssertionFailure() << "no hornet left the bay";
        const auto home = world.bodies[0].at;
        const auto hull_of = [cockpit] { return cockpit->ship_model().declared()->hull; };
        const int hull_at_start = hull_of();
        const int points_at_start = cockpit->hits_taken();
        int points = points_at_start, last_ram = -1000, hull = hull_at_start;
        std::vector<int> had(64, 0);
        std::vector<bool> bolt(64, false);
        for (int f = 0; f < away_frames && !watching.expired(); ++f) {
            auto& me = world.bodies[static_cast<std::size_t>(hornet)];
            put_body(world, hornet, home.x / fine_units, home.y / fine_units,
                     home.z / fine_units + 24000);
            me.speed = 0;
            me.hull = 20000;
            walk.run_ticks(4);
            if (watching.expired() || cockpit->won())
                break;
            out.seconds = (f + 1) / 15.0;
            if (!cockpit->exploding() && cockpit->sim().viewpoint() != hornet)
                return ::testing::AssertionFailure() << "the player is out of the hornet";
            if (cockpit->hits_taken() > points)
                ++out.hits;
            points = cockpit->hits_taken();
            hull = hull_of();
            const auto& tug = world.bodies[0];
            const auto& bump = tug.last_bump;
            if (bump.frames >= 0 && bump.frames <= 1 && bump.other >= 2 && f - last_ram > 30) {
                const auto& other = world.bodies[static_cast<std::size_t>(bump.other)];
                if (other.category == 5 && other.owner == species) {
                    ++out.rams;
                    out.costly += bump.damaging;
                    last_ram = f;
                }
            }
            const double away =
                std::hypot(std::hypot(double(tug.at.x) - home.x, double(tug.at.y) - home.y),
                           double(tug.at.z) - home.z) /
                fine_units;
            out.farthest = std::max(out.farthest, away);
            out.ended = away;
            for (int i = 2; i < 64; ++i) {
                const auto& b = world.bodies[static_cast<std::size_t>(i)];
                // (The hornet is not fired, so a bolt of the player's side is the turret's.)
                const bool ours =
                    i < world.count && b.state() != 0 && b.category == 1 && b.owner == 1;
                out.shots += ours && !bolt[static_cast<std::size_t>(i)];
                bolt[static_cast<std::size_t>(i)] = ours;
                if (i >= world.count || b.category != 5 || b.owner != species)
                    continue;
                out.gunner += std::max(0, static_cast<int>(b.damage_taken) -
                                              had[static_cast<std::size_t>(i)]);
                had[static_cast<std::size_t>(i)] = b.damage_taken;
            }
            if (cockpit->exploding()) {
                out.destroyed = 1;
                hull = 0;
                break;
            }
        }
        if (!watching.expired() && !out.destroyed &&
            cockpit->ship_model().is_working(static_cast<int>(eyes_bay),
                                             static_cast<int>(wingman_socket)) &&
            world.bodies[0].top_speed > 0) {
            out.whole = 1;
            out.whole_ended = out.ended;
        }
        out.hull = hull_at_start - hull;
        out.points = points - points_at_start;
        if (!watching.expired())
            game.run.session->screens().pop();
        return ::testing::AssertionSuccess();
    }

    play game;
    std::unique_ptr<games::combat::ship_model> new_ship;
};

/// Flies every seed of a fleet with and without the Wingman and gives the two sums.
::testing::AssertionResult compare(measured_game& measured, const char* name, int species,
                                   int level, bool gunner, int throttle_steps,
                                   std::array<tug_record, 2>& sums, std::array<double, 2>& dealt) {
    for (const bool wingman : {false, true}) {
        for (std::uint32_t seed = 1; seed <= measured_seeds; ++seed) {
            tug_record one;
            if (auto ok = measured.fly(species, level, seed, wingman, gunner, throttle_steps, one);
                !ok)
                return ok << " (seed " << seed << ")";
            sums[wingman].add(one);
        }
        dealt[wingman] = sums[wingman].gunner / measured_seeds;
        std::ostringstream line;
        line << name << (throttle_steps ? ", left under way" : ", left at rest")
             << (gunner ? ", with the Gunner" : "") << (wingman ? ", Wingman:  " : ", coasting: ")
             << sums[wingman].mean(measured_seeds);
        if (gunner)
            line << ", damage done by the Gunner " << dealt[wingman] << " with "
                 << sums[wingman].shots / measured_seeds << " bolts";
        report_line(line.str());
    }
    return ::testing::AssertionSuccess();
}

struct measured_fleet {
    const char* name;
    int species, level;
};
constexpr measured_fleet hammers_small{"two sparks", 3, 0}, hammers_full{"hammer and sparks", 3, 1},
    skiffs_small{"two skiffs", 4, 0}, skiffs_full{"three skiffs", 4, 1}, kites{"kites", 2, 1};

} // namespace

// What it is worth is not the same against every fleet, and each is held to what it does: against
// the hammer's fleet the tug takes far less damage a minute with the Wingman, against two sparks a
// little less, the kites never fire, and against the skiffs it takes about as much either way
// (their bolts are quick and near, and the tug is long).
TEST(long_ebb_wingman_tug, the_tug_takes_less_damage_from_the_hammers_with_it_than_coasting) {
    SKIP_WITHOUT_LARGE_FILES();
    measured_game measured("starspeed_long_ebb_tug_worth");
    // (Balance tests run at the old speed until the fast setting is rebalanced.)
    at_a_ship_speed_of_100(measured.game.run);
    ASSERT_TRUE(measured.game.begin());
    for (const int throttle : {0, 3}) {
        SCOPED_TRACE(throttle ? "left under way" : "left at rest");
        std::array<double, 2> skiff_points{}, skiff_seconds{};
        for (const auto& fleet : {hammers_small, hammers_full, skiffs_small, skiffs_full, kites}) {
            SCOPED_TRACE(fleet.name);
            std::array<tug_record, 2> sums;
            std::array<double, 2> dealt{};
            ASSERT_TRUE(compare(measured, fleet.name, fleet.species, fleet.level, false, throttle,
                                sums, dealt));
            if (fleet.species == kites.species) {
                EXPECT_EQ(sums[0].points, 0);
                EXPECT_EQ(sums[1].points, 0);
                continue;
            }
            ASSERT_GT(sums[0].points, 0);
            // Damage a second: a tug that is destroyed sooner has had less time to be hit.
            const double coasting = sums[0].points / sums[0].seconds,
                         flown = sums[1].points / sums[1].seconds;
            if (fleet.species == skiffs_full.species) {
                for (std::size_t w = 0; w < 2; ++w) {
                    skiff_points[w] += sums[w].points;
                    skiff_seconds[w] += sums[w].seconds;
                }
            } else if (fleet.level == hammers_full.level) {
                EXPECT_LT(flown * 2, coasting);
                EXPECT_LT(sums[1].hits * 2, sums[0].hits);
            } else {
                EXPECT_LT(flown, coasting);
                EXPECT_GT(sums[1].seconds, sums[0].seconds) << "and lasts longer";
            }
        }
        // (No better against the skiffs, and not much worse.)
        EXPECT_LT(skiff_points[1] / skiff_seconds[1], 1.15 * skiff_points[0] / skiff_seconds[0]);
    }
}

TEST(long_ebb_wingman_tug, the_gunner_aims_as_well_from_a_tug_that_the_wingman_turns) {
    SKIP_WITHOUT_LARGE_FILES();
    measured_game measured("starspeed_long_ebb_tug_gunner");
    // (Balance tests run at the old speed until the fast setting is rebalanced.)
    at_a_ship_speed_of_100(measured.game.run);
    ASSERT_TRUE(measured.game.begin());
    for (const auto& fleet : {hammers_full, skiffs_full}) {
        SCOPED_TRACE(fleet.name);
        std::array<tug_record, 2> sums;
        std::array<double, 2> dealt{};
        ASSERT_TRUE(
            compare(measured, fleet.name, fleet.species, fleet.level, true, 0, sums, dealt));
        ASSERT_GT(sums[0].shots, 100);
        ASSERT_GT(sums[1].shots, 100);
        // The damage each bolt of the Gunner's does, over all it fires.
        EXPECT_GT(sums[1].gunner / sums[1].shots, 0.8 * sums[0].gunner / sums[0].shots);
    }
}
