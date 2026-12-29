// The Long Ebb's Wingman holding the tug while the player flies a hornet: when it has the tug and
// when it does not, that the player gets the tug back as it was set, that it gets out of the way of
// a hammer, weaves under fire, settles where it was left and fires nothing.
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
#include <gtest/gtest.h>
#include <memory>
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
