// The Long Ebb's Wingman, the part that flies a hornet the player has launched whenever the player
// is not flying it: when it flies and fires and when it does not, what it attacks, that it never
// launches and never rams, and the Sesh's wager that gives it. Set EBB_WINGMAN_REPORT to a file
// name to have the table of what the hornet does alone and beside a pilot appended there.
#include "games/common/campaign/campaign.h"
#include "games/common/campaign/campaign_view_adapter.h"
#include "games/common/combat/ship_model.h"
#include "games/common/combat/ship_shape.h"
#include "games/common/hooks/game_data.h"
#include "games/common/hooks/talk_actions.h"
#include "games/common/replay.h"
#include "games/common/screens/screens.h"
#include "games/common/session.h"
#include "games/long_ebb/long_ebb_gauntlet.h"
#include "games/long_ebb/tests/long_ebb_pilot.h"
#include "games/long_ebb/tests/long_ebb_play.h"

#include <algorithm>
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

constexpr std::size_t eyes_bay = 4, wingman_socket = 3;

/// Puts the Wingman in the left socket of the eyes of `ship`, or takes it out.
void fit_wingman(games::combat::ship_model& ship, int item, bool fitted = true) {
    auto& declared = *ship.declared();
    auto& socket = declared.bays[eyes_bay][wingman_socket];
    socket.part = fitted ? item : -1;
    socket.hit = false;
    declared.refresh();
}

/// A new game with a fight open and the Wingman fitted: the tug at rest at the middle facing along
/// +y, the fleet's ships held still far off until a test stands them somewhere.
struct wing_fight {
    explicit wing_fight(const std::string& saves) : game(saves.c_str()) {}

    ::testing::AssertionResult begin(bool fitted = true, bool approach = false) {
        if (auto ok = game.begin(); !ok)
            return ok;
        return open_fight(fitted, approach);
    }

    /// The fight of `begin`, in a game already begun.
    ::testing::AssertionResult open_fight(bool fitted = true, bool approach = false) {
        fit_wingman(game.view().player_model(), game.item("wing_mind"), fitted);
        auto made = game.run.game->make_combat(4, 1, approach);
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
            o.top_speed = 100; // (a ship that could move is a threat)
            o.hull = 20000;
            put_body(w, i, -300000 - 20000 * apart++, -300000, 0);
        }
        put_body(w, 0, 0, 0, 0);
        turn_body(w, 0, 0, 0, 0);
        w.bodies[0].speed = w.bodies[0].want_speed = 0;
        if (ships.size() < 3)
            return ::testing::AssertionFailure() << "the fleet has fewer than three ships";
        return ::testing::AssertionSuccess();
    }

    games::combat::wide::wide_world& world() { return wide_world_of(*screen); }
    games::combat::wide::body& body(int i) { return world().bodies[static_cast<std::size_t>(i)]; }
    games::combat::ship_model& tug() {
        return const_cast<games::combat::ship_model&>(screen->ship_model());
    }
    int stand(std::size_t n, int x, int y, int z) {
        put_body(world(), ships[n], x, y, z);
        return ships[n];
    }

    void frames(int n) {
        for (int f = 0; f < n; ++f) {
            for (const int i : ships)
                if (body(i).state() != 0)
                    body(i).cooldown = 1000;
            game.walk->run_ticks(4);
        }
    }

    /// The bolts of the tug's side that are new over `n` frames.
    int bolts_over(int n) {
        int made = 0;
        std::vector<bool> was(256, false);
        const auto flying = [&](int i) {
            const auto& b = body(i);
            return b.state() != 0 && b.category == 1 && b.owner == 1;
        };
        for (int i = 2; i < world().count; ++i)
            was[static_cast<std::size_t>(i)] = flying(i);
        for (int f = 0; f < n; ++f) {
            frames(1);
            for (int i = 2; i < world().count; ++i) {
                made += flying(i) && !was[static_cast<std::size_t>(i)];
                was[static_cast<std::size_t>(i)] = flying(i);
            }
        }
        return made;
    }

    /// Launches a hornet (the view goes with it) and gives its place; -1 if none left the bay.
    int launch() {
        press(*game.walk, "key:h");
        frames(40);
        return screen->sim().viewpoint() > 1 ? screen->sim().viewpoint() : -1;
    }
    /// Leaves the craft in view for the cockpit.
    bool leave() {
        for (int k = 0; k < 6 && screen->sim().viewpoint() != 0; ++k) {
            press(*game.walk, "key:space");
            frames(1);
        }
        return screen->sim().viewpoint() == 0;
    }

    play game;
    games::screens::combat_screen* screen = nullptr;
    std::vector<int> ships;
};

/// The gap between the surfaces of two bodies, in whole units.
} // namespace

TEST(long_ebb_wingman, it_flies_a_launched_hornet_only_while_the_player_does_not) {
    SKIP_WITHOUT_LARGE_FILES();
    wing_fight fight("starspeed_long_ebb_wingman_flies");
    // (Balance tests run at the old speed until the fast setting is rebalanced.)
    at_a_ship_speed_of_100(fight.game.run);
    ASSERT_TRUE(fight.begin());
    const int near = fight.stand(0, 300, 2600, 200);
    // It never launches one.
    const int stored = fight.screen->instruments().missiles;
    EXPECT_EQ(fight.bolts_over(120), 0);
    EXPECT_EQ(fight.world().wingman_craft(), -1);
    EXPECT_EQ(fight.screen->instruments().missiles, stored);
    const int hornet = fight.launch();
    ASSERT_GT(hornet, 1);
    // While the player has it, the Wingman leaves it alone.
    EXPECT_EQ(fight.world().wingman_craft(), -1);
    EXPECT_EQ(fight.bolts_over(60), 0);
    ASSERT_TRUE(fight.leave());
    put_body(fight.world(), near, 300, 2600, 200);
    EXPECT_GT(fight.bolts_over(450), 0);
    EXPECT_EQ(fight.world().wingman_craft(), hornet);
    EXPECT_EQ(fight.world().wingman_target(), near);
    EXPECT_GT(fight.body(near).damage_taken, 0) << "and it hits what stands still";
    EXPECT_FALSE(fight.world().keeps_station(hornet));
    // Taken back it is the player's: nothing fires without the fire key.
    for (int k = 0; k < 4 && fight.screen->sim().viewpoint() != hornet; ++k) {
        ASSERT_TRUE(press(*fight.game.walk, "key:space"));
        fight.frames(1);
    }
    ASSERT_EQ(fight.screen->sim().viewpoint(), hornet);
    fight.frames(40);
    EXPECT_EQ(fight.world().wingman_craft(), -1);
    EXPECT_EQ(fight.bolts_over(90), 0);
    // And it can still be recalled into its bay, which the Wingman does not undo.
    const int out = fight.screen->instruments().missiles;
    put_body(fight.world(), near, 90000, 0, 0);
    put_body(fight.world(), hornet, 2500, 1500, 800);
    ASSERT_TRUE(press_with(*fight.game.walk, "key:left_ctrl", "key:r"));
    ASSERT_TRUE(fight.leave());
    put_body(fight.world(), near, 300, 2600, 200);
    for (int f = 0; f < 1500 && fight.screen->instruments().missiles == out; ++f) {
        fight.frames(1);
        ASSERT_EQ(fight.world().wingman_craft(), -1) << "frame " << f;
    }
    EXPECT_EQ(fight.screen->instruments().missiles, out + 1) << "taken aboard";
}

TEST(long_ebb_wingman, with_no_target_to_attack_the_hornet_comes_back_to_the_tug) {
    SKIP_WITHOUT_LARGE_FILES();
    wing_fight fight("starspeed_long_ebb_wingman_rests");
    ASSERT_TRUE(fight.begin());
    const int hornet = fight.launch();
    ASSERT_GT(hornet, 1);
    ASSERT_TRUE(fight.leave());
    const int near = fight.stand(0, 300, 2600, 200);
    fight.frames(150);
    EXPECT_EQ(fight.world().wingman_craft(), hornet);
    put_body(fight.world(), near, 90000, 0, 0);
    fight.frames(600);
    EXPECT_EQ(fight.world().wingman_craft(), -1);
    EXPECT_TRUE(fight.world().keeps_station(hornet));
    EXPECT_LT(fight.world().distance(0, hornet), fight.world().numbers().craft_station * 2);
}

TEST(long_ebb_wingman, it_takes_the_chosen_ship_else_one_that_can_move_and_comes_near_the_tug) {
    SKIP_WITHOUT_LARGE_FILES();
    wing_fight fight("starspeed_long_ebb_wingman_target");
    ASSERT_TRUE(fight.begin());
    ASSERT_GT(fight.launch(), 1);
    ASSERT_TRUE(fight.leave());
    auto& w = fight.world();
    const int guard = w.numbers().wingman_guard, range = w.numbers().wingman_range;
    ASSERT_GT(range, guard);
    const int near = fight.stand(0, 0, 2000, 0);
    const int other = fight.stand(1, 2600, 1000, 0);
    const auto taken = [&](int chosen) {
        w.wingman_rest();
        w.wingman_fly(chosen);
        return w.wingman_target();
    };
    EXPECT_EQ(taken(-1), near);
    EXPECT_EQ(taken(other), other);
    // Past what it guards, a ship is attacked only if chosen; past its range, not even then.
    put_body(w, other, guard + 2000, 0, 0);
    put_body(w, near, 0, guard + 2000, 0);
    EXPECT_EQ(taken(-1), -1);
    EXPECT_EQ(w.wingman_craft(), -1);
    EXPECT_EQ(taken(other), other);
    put_body(w, other, range + 4000, 0, 0);
    EXPECT_EQ(taken(other), -1);
    // A ship that cannot move is attacked only when chosen.
    put_body(w, near, 0, 2000, 0);
    fight.body(near).top_speed = 0;
    EXPECT_EQ(taken(-1), -1);
    EXPECT_EQ(taken(near), near);
    fight.body(near).top_speed = 100;
    // Not the tug's own, another people's or a dying ship's, nor what a bolt cannot hurt, nor a
    // missile.
    const auto whole = fight.body(near);
    for (const int owner : {1, 3, 4 | 0x80}) {
        fight.body(near).owner = static_cast<std::uint8_t>(owner);
        EXPECT_EQ(taken(near), -1) << "owner " << owner;
    }
    fight.body(near) = whole;
    fight.body(near).weapons = 1;
    EXPECT_EQ(taken(near), -1);
    fight.body(near) = whole;
    fight.body(near).category = 2;
    EXPECT_EQ(taken(near), -1);
}

TEST(long_ebb_wingman, it_does_not_fly_or_fire_until_the_fight_has_begun) {
    SKIP_WITHOUT_LARGE_FILES();
    wing_fight fight("starspeed_long_ebb_wingman_before");
    // (Balance tests run at the old speed until the fast setting is rebalanced.)
    at_a_ship_speed_of_100(fight.game.run);
    ASSERT_TRUE(fight.begin());
    const int hornet = fight.launch();
    ASSERT_GT(hornet, 1);
    ASSERT_TRUE(fight.leave());
    fight.stand(0, 300, 2600, 200);
    // While a fleet is met or warns (held there a frame at a time).
    for (const int phase : {0, 1}) {
        fight.world().phase = phase;
        fight.bolts_over(1);
        int made = 0;
        for (int f = 0; f < 90; ++f) {
            fight.world().phase = phase;
            made += fight.bolts_over(1);
            ASSERT_EQ(fight.world().wingman_craft(), -1) << "phase " << phase;
        }
        EXPECT_EQ(made, 0) << "phase " << phase;
    }
    fight.world().phase = 2;
    EXPECT_GT(fight.bolts_over(450), 0);
}

TEST(long_ebb_wingman, it_never_rams_a_ship) {
    SKIP_WITHOUT_LARGE_FILES();
    wing_fight fight("starspeed_long_ebb_wingman_ram");
    // (Balance tests run at the old speed until the fast setting is rebalanced.)
    at_a_ship_speed_of_100(fight.game.run);
    ASSERT_TRUE(fight.begin());
    const int hornet = fight.launch();
    ASSERT_GT(hornet, 1);
    ASSERT_TRUE(fight.leave());
    // Ships close ahead, to a side and above, for two minutes.
    fight.stand(0, 0, 1900, 0);
    fight.stand(1, -1900, 1200, 500);
    fight.stand(2, 1500, 2600, -600);
    int rams = 0;
    for (int f = 0; f < 1800; ++f) {
        fight.frames(1);
        ASSERT_NE(fight.body(hornet).state(), 0) << "frame " << f;
        // (A body keeps what it bumped last, so a ram is seen however long ago in the frame, or
        // the frames, it was.)
        const auto& bump = fight.body(hornet).last_bump;
        rams += bump.frames >= 0 &&
                std::find(fight.ships.begin(), fight.ships.end(), bump.other) != fight.ships.end();
    }
    EXPECT_EQ(rams, 0);
    int harm = 0;
    for (const int i : fight.ships)
        harm += fight.body(i).damage_taken;
    EXPECT_GT(harm, 0) << "and it attacks all the while";
}

TEST(long_ebb_wingman, it_gets_out_of_the_way_of_a_fast_ship_that_crosses_in_front_of_it) {
    SKIP_WITHOUT_LARGE_FILES();
    wing_fight fight("starspeed_long_ebb_wingman_crossing");
    ASSERT_TRUE(fight.begin());
    const int hornet = fight.launch();
    ASSERT_GT(hornet, 1);
    ASSERT_TRUE(fight.leave());
    const int ship = fight.ships[0];
    // A skiff at the speed of its dart comes at the hornet and does not give way: head on, and
    // across its path from either side by up to 34 degrees, to pass through the hornet's place or a
    // little to one side of it. (The mind aims ahead of a ship that crosses, so the hornet's nose
    // is on the side the ship is going to; and they close from further off than the room it asks.)
    constexpr int skiff_speed = 860, hornet_speed = 200, frames_to_meet = 30;
    int cases = 0;
    std::string rammed;
    for (const int turn : {-0x1800, -0x1000, -0x0800, 0, 0x0800, 0x1000, 0x1800})
        for (const int aside : {-150, 0, 150}) {
            ++cases;
            auto& w = fight.world();
            w.wingman_rest();
            put_body(w, hornet, 0, 1500, 0);
            turn_body(w, hornet, 0, 0, 0);
            fight.body(hornet).speed = hornet_speed;
            fight.body(hornet).last_bump = {};
            turn_body(w, ship, 0x8000 + turn, 0, 0);
            // (Back along its own nose from where the two would meet; a speed unit is an eighth of
            // a unit a frame.)
            const auto nose = fight.body(ship).facing;
            const auto back = [&nose](std::size_t axis) {
                constexpr std::int64_t far = skiff_speed * frames_to_meet / 8;
                return static_cast<int>((far * nose[axis]) >> 30);
            };
            put_body(w, ship, aside - back(1), 1500 + hornet_speed * frames_to_meet / 8 - back(4),
                     -back(7));
            bool flown_at_it = false, met = false;
            for (int f = 0; f < 2 * frames_to_meet && !met; ++f) {
                turn_body(w, ship, 0x8000 + turn, 0, 0);
                fight.body(ship).speed = skiff_speed;
                fight.body(ship).drift = {};
                fight.frames(1);
                ASSERT_NE(fight.body(hornet).state(), 0);
                flown_at_it |= w.wingman_craft() == hornet && w.wingman_target() == ship;
                const auto& last = fight.body(hornet).last_bump;
                met = last.frames >= 0 && last.other == ship;
            }
            EXPECT_TRUE(flown_at_it) << "turn " << turn << ", aside " << aside;
            if (met)
                rammed += " (" + std::to_string(turn) + ", " + std::to_string(aside) + ")";
        }
    EXPECT_EQ(rammed, "") << "of " << cases << " crossings (turn, aside)";
}

TEST(long_ebb_wingman, it_lives_by_its_own_part_and_the_console_says_once_that_it_is_flying) {
    SKIP_WITHOUT_LARGE_FILES();
    wing_fight fight("starspeed_long_ebb_wingman_part");
    // (Balance tests run at the old speed until the fast setting is rebalanced.)
    at_a_ship_speed_of_100(fight.game.run);
    ASSERT_TRUE(fight.begin());
    fight.frames(90); // (what the fight's start says has gone)
    const int hornet = fight.launch();
    ASSERT_GT(hornet, 1);
    ASSERT_TRUE(fight.leave());
    fight.frames(90);
    fight.stand(0, 300, 2600, 200);
    int said = 0;
    std::string was;
    for (int f = 0; f < 450; ++f) {
        fight.frames(1);
        const auto& now = fight.screen->banner();
        said += now == "The Wingman is flying the Hornet." && was != now;
        was = now;
    }
    EXPECT_EQ(said, 1);
    EXPECT_TRUE(fight.tug().flies_craft());
    auto& mind = fight.tug().declared()->bays[eyes_bay][wingman_socket];
    mind.working = false;
    EXPECT_FALSE(fight.tug().flies_craft());
    fight.frames(40);
    EXPECT_EQ(fight.world().wingman_craft(), -1);
    EXPECT_TRUE(fight.world().keeps_station(hornet));
    EXPECT_EQ(fight.bolts_over(120), 0);
}

TEST(long_ebb_wingman, without_it_the_hornet_holds_its_fire_and_a_fight_with_it_repeats) {
    SKIP_WITHOUT_LARGE_FILES();
    wing_fight bare("starspeed_long_ebb_wingman_bare");
    ASSERT_TRUE(bare.begin(false));
    ASSERT_GT(bare.launch(), 1);
    ASSERT_TRUE(bare.leave());
    bare.stand(0, 300, 2600, 200);
    EXPECT_EQ(bare.bolts_over(300), 0);
    EXPECT_EQ(bare.world().wingman_craft(), -1);
    std::vector<std::uint64_t> first;
    for (int run = 0; run < 2; ++run) {
        wing_fight fight("starspeed_long_ebb_wingman_twice_" + std::to_string(run));
        ASSERT_TRUE(fight.game.begin());
        fit_wingman(fight.game.view().player_model(), fight.game.item("wing_mind"));
        fight.game.run.host->random().seed(7);
        auto made = fight.game.run.game->make_combat(4, 1, false);
        auto* const screen = dynamic_cast<games::screens::combat_screen*>(made.get());
        ASSERT_NE(screen, nullptr);
        const auto watching = screen->watch();
        fight.game.run.session->screens().push(std::move(made));
        fight.game.walk->run_ticks(40);
        press(*fight.game.walk, "key:h");
        fight.game.walk->run_ticks(40);
        press(*fight.game.walk, "key:space");
        std::vector<std::uint64_t> seen;
        int flown = 0;
        for (int f = 0; f < 900 && !watching.expired(); ++f) {
            fight.game.walk->run_ticks(4);
            if (watching.expired())
                break;
            flown += wide_world_of(*screen).wingman_craft() >= 0;
            if (f % 30 == 0)
                seen.push_back(screen->sim().hash());
        }
        EXPECT_GT(flown, 0);
        if (run == 0)
            first = seen;
        else
            EXPECT_EQ(seen, first);
    }
}

// ------------------------------------------------------------------ the Sesh's wager

namespace {

constexpr int sesh = 4, shepherd = 5;
const char* const ask = "Wager me a Wingman.";

/// The tug is put at the system at `index` (no journey is flown).
void put_at(play& game, int index) {
    game.run.game->world().get<games::location>(game.player()).system =
        index < 0 ? entt::entity{entt::null} : game.system(index);
}

/// Opens the Sesh's talk at Shepherd and says whether the wager's line is offered.
bool offered(play& game) {
    if (!game.talk_with(sesh))
        return false;
    const bool there = game.option_for(ask) >= 0;
    game.run.session->screens().pop();
    return there;
}

} // namespace

TEST(long_ebb_wingman, the_wager_is_asked_for_at_shepherd_whatever_was_done_about_the_line) {
    SKIP_WITHOUT_LARGE_FILES();
    play game("starspeed_long_ebb_wingman_offer");
    ASSERT_TRUE(game.begin());
    put_at(game, shepherd);
    EXPECT_TRUE(offered(game)) << "at the first visit";
    // Declined, nothing waits.
    ASSERT_TRUE(game.talk_with(sesh));
    ASSERT_TRUE(game.say_all({ask, "Another matter."}));
    EXPECT_EQ(game.state(), "tent");
    EXPECT_EQ(game.var("ebb.wing_wager"), 0);
    // Taken, it waits, and neither it nor the gauntlet is offered meanwhile.
    ASSERT_TRUE(game.say_all({ask, "Done.", "Go on"}));
    EXPECT_EQ(game.state(), "tent");
    EXPECT_EQ(game.var("ebb.wing_wager"), 1);
    EXPECT_LT(game.option_for(ask), 0);
    ASSERT_TRUE(game.say("We need a wake line."));
    EXPECT_LT(game.option_for("I will run your gauntlet."), 0);
    game.run.session->screens().pop();
    // While the gauntlet waits it is not offered; with the gauntlet won it is, from the greeting
    // that asks what the two are now and from the tent after it.
    game.vars()["ebb.wing_wager"] = 0;
    game.vars()["ebb.gauntlet"] = 1;
    EXPECT_FALSE(offered(game));
    game.vars()["ebb.skiffs_beaten"] = 1;
    ASSERT_TRUE(game.talk_with(sesh));
    ASSERT_EQ(game.state(), "won");
    ASSERT_TRUE(game.say_all({ask, "Done.", "Go on"}));
    EXPECT_EQ(game.state(), "won");
    EXPECT_EQ(game.var("ebb.wing_wager"), 1);
    EXPECT_LT(game.option_for(ask), 0);
    game.run.session->screens().pop();
    game.vars()["ebb.wing_wager"] = 0;
    game.vars()["ebb.even"] = 1;
    EXPECT_TRUE(offered(game));
    // Not while a Wingman is aboard; again once it is lost.
    const int mind = game.item("wing_mind");
    game.view().cargo().add(mind, 1);
    EXPECT_FALSE(offered(game));
    game.view().cargo().add(mind, -1);
    {
        auto view = game.view();
        fit_wingman(view.player_model(), mind);
    }
    EXPECT_FALSE(offered(game));
    {
        auto view = game.view();
        auto& socket = view.player_model().declared()->bays[eyes_bay][wingman_socket];
        socket.working = false, socket.hit = true, socket.lost = mind, socket.part = -1;
    }
    EXPECT_TRUE(offered(game));
}

TEST(long_ebb_wingman, only_the_wagers_own_fight_wins_it) {
    SKIP_WITHOUT_LARGE_FILES();
    play game("starspeed_long_ebb_wingman_wins");
    ASSERT_TRUE(game.begin());
    const auto fought = [&](int species, int level) {
        auto view = game.view();
        games::long_ebb::gauntlet::wing_won(view, view.vars(), species, level);
        return game.held("wing_mind");
    };
    put_at(game, -1);
    EXPECT_EQ(fought(sesh, 1), 0) << "no wager waits: a bounty's skiffs, or any other fight";
    game.vars()["ebb.wing_wager"] = 1;
    EXPECT_EQ(fought(3, 1), 0) << "another people";
    EXPECT_EQ(fought(sesh, 0), 0) << "two skiffs, not three";
    put_at(game, shepherd);
    EXPECT_EQ(fought(sesh, 1), 0) << "a fight picked at a system";
    put_at(game, -1);
    EXPECT_EQ(fought(sesh, 1), 1);
    EXPECT_EQ(game.var("ebb.wing_wager"), 0);
    EXPECT_EQ(game.var("ebb.wing_skiffs"), 1);
    EXPECT_EQ(game.var("ebb.skiffs_beaten"), 0) << "not the gauntlet's";
    EXPECT_EQ(game.held("wake_line"), 0);
    EXPECT_EQ(game.view().player_model().declared()->spares[static_cast<std::size_t>(
                  game.item("wing_mind"))],
              1)
        << "the engine room counts it";
    EXPECT_EQ(fought(sesh, 1), 1) << "once";
    // The Orrow's bounty counts these skiffs as it counts the gauntlet's.
    {
        auto view = game.view();
        games::hooks::talk_call call;
        call.species = 3;
        call.name = "ebb";
        call.arg = "where";
        call.vars = &view.vars();
        game.service<games::hooks::talk_actions>().run(view, call);
    }
    EXPECT_EQ(game.var("ebb.skiffs_broken"), 1);
    // The console says so, once; and again for one won again.
    put_at(game, 0);
    const auto line = [&] {
        auto made = game.run.game->make_named("cockpit", {});
        auto* const cockpit = dynamic_cast<games::screens::combat_screen*>(made.get());
        if (!cockpit)
            return std::string("no cockpit");
        game.run.session->screens().push(std::move(made));
        std::string said;
        for (int t = 0; t < 8; ++t) {
            game.walk->run_ticks(1);
            said = cockpit->banner();
        }
        game.run.session->screens().pop();
        return said;
    };
    const char* const aboard = "The Sesh put a Wingman aboard. Fit it at the left eye.";
    std::vector<std::string> said;
    for (int k = 0; k < 4; ++k)
        said.push_back(line());
    EXPECT_EQ(std::count(said.begin(), said.end(), aboard), 1);
    game.view().cargo().add(game.item("wing_mind"), -1);
    game.vars()["ebb.wing_wager"] = 1;
    put_at(game, -1);
    EXPECT_EQ(fought(sesh, 1), 1) << "won again";
    put_at(game, 0);
    said.clear();
    for (int k = 0; k < 4; ++k)
        said.push_back(line());
    EXPECT_EQ(std::count(said.begin(), said.end(), aboard), 1);
}

// ------------------------------------------------------------------ what it is worth

namespace {

/// The fleets of the pacing test, and the seeds each is flown with.
constexpr std::pair<int, int> measured_fleets[] = {{3, 0}, {3, 1}, {4, 0}, {4, 1}};
constexpr std::uint32_t measured_seeds = 5;

void report_line(const std::string& line) {
    if (const char* const file = std::getenv("EBB_WINGMAN_REPORT"))
        std::ofstream(file, std::ios::app) << line << '\n';
}

/// A new game whose tug is given back, before each fight, as new, with the Wingman fitted or not.
struct measured_game {
    explicit measured_game(const char* saves) : game(saves) {}

    games::screens::combat_screen* fight(int species, int level, std::uint32_t seed, bool wingman) {
        auto view = game.view();
        auto& ship = view.player_model();
        if (!new_ship)
            new_ship = ship.clone();
        ship.assign(*new_ship);
        fit_wingman(ship, game.item("wing_mind"), wingman);
        // (A hornet in the hold for each fight.)
        const int hornet = game.item("hornet");
        view.cargo().add(hornet, 3 - view.cargo().count(hornet));
        ship.declared()->spares[static_cast<std::size_t>(hornet)] = 3;
        game.run.host->random().seed(seed);
        auto made = game.run.game->make_combat(species, level, false);
        auto* const cockpit = dynamic_cast<games::screens::combat_screen*>(made.get());
        if (cockpit)
            game.run.session->screens().push(std::move(made));
        return cockpit;
    }

    /// Launches a hornet and leaves it at once; its place, or -1.
    int send_out(games::screens::combat_screen& cockpit) {
        game.walk->run_ticks(8);
        press(*game.walk, "key:h");
        game.walk->run_ticks(8);
        const int hornet = cockpit.sim().viewpoint();
        for (int k = 0; k < 4 && cockpit.sim().viewpoint() != 0; ++k)
            press(*game.walk, "key:space");
        return hornet > 1 && cockpit.sim().viewpoint() == 0 ? hornet : -1;
    }

    play game;
    std::unique_ptr<games::combat::ship_model> new_ship;
};

int enemies(const games::combat::fight_sim& sim, int species) {
    int left = 0;
    for (int i = 2; i < sim.count(); ++i) {
        const auto o = sim.at(i);
        left += is_enemy_ship(o) && o.owner == species;
    }
    return left;
}

} // namespace

TEST(long_ebb_wingman, alone_it_wins_less_than_a_pilot_does) {
    SKIP_WITHOUT_LARGE_FILES();
    measured_game measured("starspeed_long_ebb_wingman_alone");
    ASSERT_TRUE(measured.game.begin());
    int wins = 0, fights = 0;
    for (const auto& [species, level] : measured_fleets) {
        int won_here = 0;
        double kills = 0, damage = 0, lasted = 0, rams = 0, bolts_made = 0, into_tug = 0;
        for (std::uint32_t seed = 1; seed <= measured_seeds; ++seed, ++fights) {
            auto* const cockpit = measured.fight(species, level, seed, true);
            ASSERT_NE(cockpit, nullptr);
            const auto watching = cockpit->watch();
            const int hornet = measured.send_out(*cockpit);
            ASSERT_GT(hornet, 1);
            int ships = enemies(cockpit->sim(), species), left = ships, tick = 0, alive = 0;
            int bolts = 0, dealt = 0, bumped = 0, home = 0, touched = -1;
            bool won = false, out = true;
            std::vector<bool> flying(256, false), fleet(256, false);
            std::vector<int> had(256, 0);
            for (; tick < give_up_ticks && !watching.expired() && !won; ++tick) {
                measured.game.walk->tick();
                if (watching.expired() || cockpit->exploding())
                    break;
                left = enemies(cockpit->sim(), species);
                won = cockpit->won();
                if (tick % 4 != 0)
                    continue;
                const auto& world = wide_world_of(*cockpit);
                const auto& me = world.bodies[static_cast<std::size_t>(hornet)];
                const bool was_out = out;
                if (out && (me.state() == 0 || me.category != 3 || (me.owner & 0x80)))
                    out = false;
                alive += out;
                for (int i = 2; i < world.count; ++i) {
                    const auto at = static_cast<std::size_t>(i);
                    const auto& b = world.bodies[at];
                    const bool bolt = b.state() != 0 && b.category == 1 && b.owner == 1;
                    bolts += bolt && !flying[at];
                    flying[at] = bolt;
                    if (b.category == 5 && b.owner == species) {
                        fleet[at] = true;
                        dealt += std::max(0, static_cast<int>(b.damage_taken) - had[at]);
                        had[at] = b.damage_taken;
                    }
                }
                // (A bump of the hornet's with the tug, or with one of the fleet's ships. The
                // record's frame count is 1 when the frame that bumped is over, and stays 0 only
                // in a hornet the bump destroyed. Every frame is looked at, some twice: a touch
                // that goes on is counted once.)
                const auto& last = me.last_bump;
                const int met = was_out && last.frames >= 0 && last.frames <= 1 ? last.other : -1;
                if (met >= 0 && met != touched) {
                    home += met == 0;
                    bumped += fleet[static_cast<std::size_t>(met)];
                }
                touched = met;
            }
            std::ostringstream line;
            line << "alone: species " << species << " level " << level << " seed " << seed << ": "
                 << ships - left << " of " << ships << " ships, " << (won ? "won" : "not won")
                 << " at " << tick / ticks_a_second << " s, hornet out "
                 << alive * 4 / ticks_a_second << " s" << (out ? " (still flying)" : "")
                 << ", bolts " << bolts << ", damage done " << dealt << ", bumps " << bumped
                 << ", into the tug " << home;
            report_line(line.str());
            wins += won, won_here += won;
            kills += ships - left, damage += dealt, lasted += alive * 4.0 / ticks_a_second;
            rams += bumped, bolts_made += bolts, into_tug += home;
            if (!watching.expired())
                measured.game.run.session->screens().pop();
        }
        std::ostringstream mean;
        mean << "mean alone: species " << species << " level " << level << ": won " << won_here
             << " of " << measured_seeds << ", ships " << kills / measured_seeds << ", damage "
             << damage / measured_seeds << ", hornet out " << lasted / measured_seeds
             << " s, bolts " << bolts_made / measured_seeds << ", bumps " << rams
             << ", into the tug " << into_tug;
        report_line(mean.str());
    }
    // (The test pilot wins every one of these.)
    EXPECT_LE(wins * 2, fights);
}

TEST(long_ebb_wingman, each_of_its_numbers_at_its_least_and_at_its_most_is_flown) {
    SKIP_WITHOUT_LARGE_FILES();
    using numbers = games::combat::fight_world;
    struct bounds {
        const char* name;
        int numbers::* field;
        int least, most;
    };
    // (As the schema of the file has them.)
    const bounds all[] = {{"range", &numbers::wingman_range, 1, 32767},
                          {"guard", &numbers::wingman_guard, 0, 32767},
                          {"fire_range", &numbers::wingman_fire_range, 1, 32767},
                          {"clear", &numbers::wingman_clear, 0, 8000},
                          {"speed", &numbers::wingman_speed, 0, 32767},
                          {"turn", &numbers::wingman_turn, 1, 16384},
                          {"error", &numbers::wingman_error, 0, 8192},
                          {"error_frames", &numbers::wingman_error_frames, 1, 1000},
                          {"settle_frames", &numbers::wingman_settle_frames, 0, 1000},
                          {"fire_within", &numbers::wingman_fire_within, 1, 16384},
                          {"lead", &numbers::wingman_lead, 0, 100},
                          {"wait_frames", &numbers::wingman_wait_frames, 1, 1000}};
    for (const auto& b : all)
        for (const int value : {b.least, b.most}) {
            SCOPED_TRACE(std::string(b.name) + " " + std::to_string(value));
            wing_fight fight("starspeed_long_ebb_wingman_limits");
            // (Balance tests run at the old speed until the fast setting is rebalanced.)
            at_a_ship_speed_of_100(fight.game.run);
            auto made = fight.game.begin();
            ASSERT_TRUE(made);
            const_cast<games::hooks::game_data&>(fight.game.run.host->data()).fight_world.*b.field =
                value;
            ASSERT_TRUE(fight.open_fight());
            fight.stand(0, 0, 1900, 0);
            fight.stand(1, -1900, 1200, 500);
            const int hornet = fight.launch();
            ASSERT_GT(hornet, 1);
            ASSERT_TRUE(fight.leave());
            fight.frames(200);
            const auto& w = fight.world();
            for (int i = 0; i < w.count; ++i) {
                const auto& o = w.bodies[static_cast<std::size_t>(i)];
                if (o.state() == 0)
                    continue;
                EXPECT_LE(std::abs(static_cast<std::int64_t>(o.at.x)), std::int64_t{1} << 30) << i;
                EXPECT_LE(std::abs(static_cast<std::int64_t>(o.at.y)), std::int64_t{1} << 30) << i;
                EXPECT_LE(std::abs(static_cast<std::int64_t>(o.at.z)), std::int64_t{1} << 30) << i;
            }
        }
}

// Waits for difficulty tuning: at a pace of 200 the pilot without a hornet does not win two of
// these fights (hammer and sparks, seeds 2 and 5: 76 and 74 s, 13 and 12 parts lost).
TEST(long_ebb_wingman, DISABLED_beside_a_pilot_every_fight_is_still_won) {
    SKIP_WITHOUT_LARGE_FILES();
    measured_game measured("starspeed_long_ebb_wingman_beside");
    ASSERT_TRUE(measured.game.begin());
    // (The pilot alone, with a hornet that only keeps its station, and with one the Wingman has.)
    const char* const names[] = {"no hornet", "hornet idle", "with wingman"};
    for (const auto& [species, level] : measured_fleets)
        for (const int how : {0, 1, 2}) {
            double seconds = 0, parts = 0, hits = 0;
            for (std::uint32_t seed = 1; seed <= measured_seeds; ++seed) {
                auto* const cockpit = measured.fight(species, level, seed, how == 2);
                ASSERT_NE(cockpit, nullptr);
                const auto watching = cockpit->watch();
                if (how > 0)
                    ASSERT_GT(measured.send_out(*cockpit), 1);
                const auto r = fly_cockpit(*measured.game.walk, cockpit, species, level, seed);
                std::ostringstream one;
                one << names[how] << ": species " << species << " level " << level << " seed "
                    << seed << ": " << (r.won ? "won" : "not won") << " in " << r.seconds()
                    << " s, parts lost " << r.parts_lost << ", hits " << r.hits;
                report_line(one.str());
                EXPECT_TRUE(r.won) << one.str();
                seconds += r.seconds(), parts += r.parts_lost, hits += r.hits;
                measured.game.walk->run_ticks(240);
                if (!watching.expired())
                    measured.game.run.session->screens().pop();
            }
            std::ostringstream line;
            line << "mean " << names[how] << ": species " << species << " level " << level << ": "
                 << seconds / measured_seeds << " s, parts lost " << parts / measured_seeds
                 << ", hits " << hits / measured_seeds;
            report_line(line.str());
        }
}
