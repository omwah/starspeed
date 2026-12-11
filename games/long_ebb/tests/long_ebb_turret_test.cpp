// The Long Ebb's blaster turret in a fight: its barrels fire with their bolts and their sound and
// land on what is in the turret's sight, out to the turret's own range; the view from it has the
// mark on the chosen target and the in-range box of the sight; and a gnat may be let go from it.
// The hornet's blasters too: their bolts reach what its sight's box says, from every side of every
// hull, and take the hornet's velocity.
// EBB_TURRET_FRAMES names a directory the pictures are written to for a person to look at.
#include "audio/cue_map.h"
#include "audio/sound_driver.h"
#include "content/content.h"
#include "formats/modern/png.h"
#include "games/common/campaign/campaign.h"
#include "games/common/combat/ship_model.h"
#include "games/common/combat/ship_shape.h"
#include "games/common/hooks/game_data.h"
#include "games/common/replay.h"
#include "games/common/screens/screens.h"
#include "games/common/session.h"
#include "games/long_ebb/tests/long_ebb_pilot.h"
#include "games/long_ebb/tests/long_ebb_run.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <gtest/gtest.h>
#include <memory>
#include <nlohmann/json.hpp>
#include <string>
#include <string_view>
#include <vector>

namespace {

using namespace starspeed;
using namespace long_ebb_tests;

/// A sound player with no cues, which notes each sound number the fight asks for.
struct heard_numbers {
    struct noting_driver final : audio::sound_driver {
        std::vector<int> numbers;
        void play(int effect, int) override { numbers.push_back(effect); }
        void stop() override {}
        void tick() override {}
    };
    audio::cue_map map;
    noting_driver driver;
    audio::cue_player player{map, driver};
    bool has(int number) const {
        return std::ranges::find(driver.numbers, number) != driver.numbers.end();
    }
};

/// The fight's sound numbers of a bolt leaving a barrel and of a launch (the game's cues name
/// them `effect.fight.blaster` and `effect.cockpit.launch`).
constexpr int bolt_sound = 3, launch_sound = 5;

/// The species of the staged fleet (fought), and one bound to the tug by a treaty.
constexpr int fleet_species = 4;
constexpr int treaty_species = 2;

/// The palette's entries of the target's mark, the sight and the words, as the cockpit's layout
/// has them.
constexpr int mark_entry = 221, sight_entry = 224, words_entry = 14;
/// The rows of the turret's view (of the 960 x 540 space) above the radar it has.
constexpr int above_radar = 420;

/// A new game with a fight open: the tug at rest at the middle of the fight facing along +y, the
/// fleet's ships held still far off, and then the ships a test stands where it wants them.
struct turret_fight {
    explicit turret_fight(const std::string& saves) : run(fresh_dir(saves.c_str())) {}

    ::testing::AssertionResult begin(int species = fleet_species, bool approach = false,
                                     void (*change)(games::hooks::game_data&) = nullptr) {
        if (auto ok = run.start(); !ok)
            return ok;
        walk = std::make_unique<games::headless_run>(*run.session);
        if (!through_the_title(*walk) || !press(*walk, "key:return") ||
            walk->screen_name() != "talk" || !leave_the_first_talk(*walk, *run.session, *run.game))
            return ::testing::AssertionFailure() << "a new game does not open the chart";
        if (change)
            change(run.host->data_to_set());
        auto made = run.game->make_combat(species, level, approach);
        screen = dynamic_cast<games::screens::combat_screen*>(made.get());
        if (!screen)
            return ::testing::AssertionFailure() << "the fight is not a cockpit";
        run.session->screens().push(std::move(made));
        walk->run_ticks(8);
        auto& w = world();
        int apart = 0;
        for (int i = 2; i < w.count; ++i) {
            auto& o = w.bodies[static_cast<std::size_t>(i)];
            if (o.category != 5 || o.state() == 0)
                continue;
            ships.push_back(i);
            o.speed = o.top_speed = o.want_speed = o.accel = o.turn_rate = 0;
            put_body(w, i, -300000 - 20000 * apart++, -300000, 0);
        }
        put_body(w, 0, 0, 0, 0);
        turn_body(w, 0, 0, 0, 0);
        w.bodies[0].speed = w.bodies[0].want_speed = 0;
        if (ships.size() < 2)
            return ::testing::AssertionFailure() << "the fleet has fewer than two ships";
        return ::testing::AssertionSuccess();
    }

    games::combat::wide::wide_world& world() { return wide_world_of(*screen); }
    games::combat::wide::body& body(int i) { return world().bodies[static_cast<std::size_t>(i)]; }

    /// Stands ship `n` of the fleet at a place from the tug (whole units), with a hull that lasts.
    int stand(std::size_t n, int x, int y, int z) {
        const int i = ships[n];
        put_body(world(), i, x, y, z);
        body(i).hull = 20000;
        return i;
    }

    /// Takes all of the fleet but the first `keep` ships out of the fight.
    void only(std::size_t keep) {
        for (std::size_t n = keep; n < ships.size(); ++n)
            body(ships[n]).set_state(0);
    }

    /// A frame of the fight.
    void frame() { walk->run_ticks(4); }

    /// The view key: the turret looks the way the tug does, until it is turned.
    ::testing::AssertionResult to_the_turret() {
        if (!press(*walk, "key:space"))
            return ::testing::AssertionFailure() << "the view key does nothing";
        frame();
        if (screen->sim().viewpoint() != 1)
            return ::testing::AssertionFailure() << "the view is not the turret's";
        return ::testing::AssertionSuccess();
    }

    /// The frames in which the barrels, empty as a fight begins, take their shots.
    void load() {
        for (int f = 0; f < 40; ++f)
            frame();
    }

    /// Frames with the fire key held; the most bolts seen at once.
    int fire(int frames) {
        int most = 0;
        walk->feed(key("key:return", true));
        for (int f = 0; f < frames; ++f) {
            frame();
            most = std::max(most, bolts());
        }
        walk->feed(key("key:return", false));
        return most;
    }

    /// How many bolts of the turret or a craft are flying (the lance's is another model).
    int bolts() {
        int n = 0;
        for (int i = 2; i < world().count; ++i)
            if (body(i).state() != 0 && body(i).category == 1 && body(i).model != 4)
                ++n;
        return n;
    }

    /// The gnats among the tug's spares.
    int gnats() {
        const int item = run.host->data().items->find("gnat");
        return screen->ship_model().declared()->spares[static_cast<std::size_t>(item)];
    }

    void keep(const std::string& name) {
        const char* const dir = std::getenv("EBB_TURRET_FRAMES");
        if (!dir)
            return;
        if (const auto png = formats::encode_png(walk->picture()))
            std::ofstream(std::string(dir) + "/" + name + ".png", std::ios::binary)
                .write(reinterpret_cast<const char*>(png->data()),
                       static_cast<std::streamsize>(png->size()));
    }

    long_ebb_run run;
    int level = 1; ///< the size of the fleet that is met
    std::unique_ptr<games::headless_run> walk;
    games::screens::combat_screen* screen = nullptr;
    std::vector<int> ships;
};

/// The pixels of one entry of the game's palette in a part of the 960 x 540 space (two pixels to a
/// unit): how many, and their middle in units.
struct found_pixels {
    int count = 0, x = 0, y = 0;
};
found_pixels find(const content::image& picture, int left, int top, int right, int bottom,
                  int entry) {
    std::ifstream palette(game_dir + "/tools/palette.json");
    const auto colour =
        nlohmann::json::parse(palette).at("colours").at(static_cast<std::size_t>(entry));
    found_pixels out;
    std::int64_t across = 0, down = 0;
    for (int y = 2 * top; y < 2 * bottom; ++y)
        for (int x = 2 * left; x < 2 * right; ++x) {
            const auto* const p = &picture.pixels[(static_cast<std::size_t>(y) *
                                                       static_cast<std::size_t>(picture.width) +
                                                   static_cast<std::size_t>(x)) *
                                                  4];
            if (p[0] == colour[0] && p[1] == colour[1] && p[2] == colour[2])
                ++out.count, across += x, down += y;
        }
    if (out.count > 0) {
        out.x = static_cast<int>(across / out.count / 2);
        out.y = static_cast<int>(down / out.count / 2);
    }
    return out;
}

} // namespace

TEST(long_ebb_turret, the_barrels_fire_with_bolts_and_sound_and_land_on_what_is_in_the_sight) {
    SKIP_WITHOUT_LARGE_FILES();
    turret_fight fight("starspeed_long_ebb_turret_fire");
    ASSERT_TRUE(fight.begin());
    fight.only(1);
    const int ahead = fight.stand(0, 0, 1500, 0);
    ASSERT_TRUE(fight.to_the_turret());
    heard_numbers heard;
    fight.run.session->set_sound(&heard.player);
    fight.load();
    fight.keep("fire_before");
    EXPECT_EQ(fight.body(ahead).damage_taken, 0);
    int most = 0;
    for (int f = 0; f < 16; ++f) {
        most = std::max(most, fight.fire(1));
        fight.keep("fire_" + std::to_string(100 + f));
    }
    EXPECT_GT(most, 0) << "no bolt was ever in flight";
    EXPECT_TRUE(heard.has(bolt_sound));
    EXPECT_GT(fight.body(ahead).damage_taken, 0);
}

TEST(long_ebb_turret, the_bolts_follow_the_turrets_aim_and_not_the_tugs_nose) {
    SKIP_WITHOUT_LARGE_FILES();
    turret_fight fight("starspeed_long_ebb_turret_aim");
    ASSERT_TRUE(fight.begin());
    fight.only(2);
    fight.stand(0, 0, 3000, 0);
    fight.stand(1, 3000, 0, 0);
    ASSERT_TRUE(fight.to_the_turret());
    // The turret keeps the way it looks (+y) while the tug turns a quarter: one ship is where the
    // turret looks, one where the tug's nose then points.
    turn_body(fight.world(), 0, 0x4000, 0, 0);
    fight.frame();
    const int along = fight.body(0).facing[1] > 0 ? 1 : -1;
    const int sighted = fight.stand(0, 0, 1500, 0);
    const int off_aim = fight.stand(1, 1500 * along, 0, 0);
    fight.load();
    fight.fire(40);
    EXPECT_GT(fight.body(sighted).damage_taken, 0);
    EXPECT_EQ(fight.body(off_aim).damage_taken, 0);
}

TEST(long_ebb_turret, the_bolts_reach_as_far_as_the_sights_box_says) {
    SKIP_WITHOUT_LARGE_FILES();
    turret_fight fight("starspeed_long_ebb_turret_range");
    ASSERT_TRUE(fight.begin());
    fight.only(1);
    const int far = fight.stand(0, 0, 2400, 0);
    ASSERT_TRUE(fight.to_the_turret());
    fight.load();
    fight.fire(60);
    EXPECT_GT(fight.body(far).damage_taken, 0) << "2400 units is the lance's range";
}

TEST(long_ebb_turret, a_bolt_takes_the_tugs_way_not_a_way_along_the_turrets_aim) {
    SKIP_WITHOUT_LARGE_FILES();
    turret_fight fight("starspeed_long_ebb_turret_way");
    ASSERT_TRUE(fight.begin());
    ASSERT_TRUE(fight.to_the_turret());
    fight.load();
    // The tug goes at a speed along its own nose (+y) while the turret is turned away from it.
    auto& world = fight.world();
    turn_body(world, 0, 0x4000, 0, 0);
    world.bodies[0].speed = 100;
    world.assist_player = false;
    fight.walk->feed(key("key:return", true));
    int bolt = -1;
    for (int f = 0; f < 12 && bolt < 0; ++f) {
        fight.walk->run_ticks(1);
        for (int i = 2; i < world.count; ++i)
            if (fight.body(i).state() != 0 && fight.body(i).category == 1)
                bolt = i;
    }
    fight.walk->feed(key("key:return", false));
    ASSERT_GE(bolt, 0) << "no bolt";
    const auto tug = world.velocity_of(world.bodies[0]);
    ASSERT_GT(std::abs(tug.x), 1000) << "the tug goes across the turret's aim";
    EXPECT_NEAR(fight.body(bolt).drift.x, tug.x, 256);
    EXPECT_NEAR(fight.body(bolt).drift.y, tug.y, 256);
}

TEST(long_ebb_turret, the_mark_in_the_turrets_view_follows_the_chosen_target) {
    SKIP_WITHOUT_LARGE_FILES();
    turret_fight fight("starspeed_long_ebb_turret_mark");
    ASSERT_TRUE(fight.begin());
    fight.only(2);
    const int left = fight.stand(0, -700, 2600, 0);
    const int right = fight.stand(1, 700, 2600, 0);
    ASSERT_TRUE(fight.to_the_turret());
    const auto marked = [&] {
        fight.frame();
        const int target = fight.screen->target();
        const auto mark = find(fight.walk->picture(), 0, 0, 960, above_radar, mark_entry);
        EXPECT_GT(mark.count, 20);
        EXPECT_LT(mark.count, 600) << "four short corners";
        if (target == left)
            EXPECT_LT(mark.x, 380);
        else
            EXPECT_GT(mark.x, 580);
        EXPECT_NEAR(mark.y, 270, 20);
        return target;
    };
    const int first = marked();
    ASSERT_TRUE(first == left || first == right);
    fight.keep("mark_first");
    // The target key works in the turret's view.
    ASSERT_TRUE(press(*fight.walk, "key:t"));
    const int second = marked();
    ASSERT_TRUE(second == left || second == right);
    EXPECT_NE(first, second);
    fight.keep("mark_second");
    // A target behind has the arrow at the edge of the turret's view.
    fight.stand(0, 900, -2600, 0);
    fight.stand(1, 900, -2600, 0);
    fight.frame();
    fight.frame();
    const auto arrow = find(fight.walk->picture(), 0, 0, 960, above_radar, mark_entry);
    EXPECT_GT(arrow.count, 20);
    EXPECT_GT(arrow.x, 900) << "it is behind and to the right";
    fight.keep("mark_arrow");
}

TEST(long_ebb_turret, the_sights_box_in_the_turrets_view_says_what_the_bolts_reach) {
    SKIP_WITHOUT_LARGE_FILES();
    turret_fight fight("starspeed_long_ebb_turret_box");
    at_a_pace_of_100(fight.run);
    ASSERT_TRUE(fight.begin());
    fight.only(1);
    fight.stand(0, 0, 4000, 0);
    ASSERT_TRUE(fight.to_the_turret());
    // (The box blinks: the most of the sight's colour about the middle over a run of frames.)
    const auto sight = [&] {
        int most = 0;
        for (int f = 0; f < 16; ++f) {
            fight.frame();
            const int now = find(fight.walk->picture(), 440, 250, 520, 290, sight_entry).count;
            if (now > most)
                fight.keep("box_in_range"); // (the last one kept is of the box)
            most = std::max(most, now);
        }
        return most;
    };
    const int beyond = sight();
    fight.stand(0, 0, 2000, 0);
    const int within = sight();
    EXPECT_GT(within, beyond);
}

TEST(long_ebb_turret, a_gnat_let_go_from_the_turret_follows_the_chosen_target) {
    SKIP_WITHOUT_LARGE_FILES();
    turret_fight fight("starspeed_long_ebb_turret_gnat");
    // (Balance tests run at the old speed until the fast setting is rebalanced.)
    at_a_ship_speed_of_100(fight.run);
    ASSERT_TRUE(fight.begin());
    fight.only(2);
    const int other = fight.stand(0, -1500, 2500, 0);
    const int wanted = fight.stand(1, 1500, 2500, 600);
    ASSERT_TRUE(fight.to_the_turret());
    for (int turn = 0; turn < 3 && fight.screen->target() != wanted; ++turn)
        ASSERT_TRUE(press(*fight.walk, "key:t"));
    ASSERT_EQ(fight.screen->target(), wanted);
    const int held = fight.gnats();
    const int stored = fight.screen->instruments().missiles;
    ASSERT_GT(held, 0);
    heard_numbers heard;
    fight.run.session->set_sound(&heard.player);
    ASSERT_TRUE(press(*fight.walk, "key:g"));
    fight.frame();
    EXPECT_EQ(fight.gnats(), held - 1);
    EXPECT_EQ(fight.screen->instruments().missiles, stored - 1);
    EXPECT_TRUE(heard.has(launch_sound));
    EXPECT_EQ(fight.screen->sim().viewpoint(), 1) << "the view stays the turret's";
    int gnat = -1;
    for (int i = 2; i < fight.world().count; ++i)
        if (fight.body(i).state() != 0 && fight.body(i).category == 2 && fight.body(i).kind != 0 &&
            fight.body(i).owner == 1)
            gnat = i;
    ASSERT_GE(gnat, 0);
    EXPECT_EQ(fight.body(gnat).target, wanted);
    fight.keep("gnat_away");
    for (int f = 0; f < 400 && fight.body(wanted).damage_taken == 0; ++f)
        fight.frame();
    EXPECT_GT(fight.body(wanted).damage_taken, 0);
    EXPECT_EQ(fight.body(other).damage_taken, 0);
}

TEST(long_ebb_turret, a_refusal_is_said_in_the_turrets_view_and_spends_no_gnat) {
    SKIP_WITHOUT_LARGE_FILES();
    turret_fight fight("starspeed_long_ebb_turret_words");
    ASSERT_TRUE(fight.begin(treaty_species, true));
    ASSERT_TRUE(fight.to_the_turret());
    ASSERT_GE(fight.screen->target(), 0);
    const int held = fight.gnats();
    ASSERT_TRUE(press(*fight.walk, "key:g"));
    fight.frame();
    EXPECT_EQ(fight.gnats(), held);
    EXPECT_FALSE(fight.screen->banner().empty());
    EXPECT_GT(find(fight.walk->picture(), 150, 505, 810, 535, words_entry).count, 40);
    fight.keep("refusal");
}

TEST(long_ebb_turret, the_hornets_blasters_are_not_turned_aside_by_the_fleets_hulls) {
    SKIP_WITHOUT_LARGE_FILES();
    turret_fight fight("starspeed_long_ebb_turret_hornet");
    // (Balance tests run at the old speed until the fast setting is rebalanced.)
    at_a_ship_speed_of_100(fight.run);
    ASSERT_TRUE(fight.begin());
    fight.only(1);
    const int ahead = fight.stand(0, 0, 6000, 0);
    ASSERT_TRUE(press(*fight.walk, "key:h"));
    fight.load();
    const int hornet = fight.screen->sim().viewpoint();
    ASSERT_GE(hornet, 2);
    // (The ship is held a little ahead of the craft, wherever it flies.)
    fight.walk->feed(key("key:return", true));
    for (int f = 0; f < 40 && fight.body(ahead).damage_taken == 0; ++f) {
        const auto& craft = fight.body(hornet);
        const auto along = [&](std::size_t row) {
            return static_cast<std::int32_t>((std::int64_t{420} * fine_units * craft.facing[row]) >>
                                             30);
        };
        auto& target = fight.body(ahead);
        target.at =
            target.previous = {craft.at.x + along(1), craft.at.y + along(4), craft.at.z + along(7)};
        fight.frame();
    }
    fight.walk->feed(key("key:return", false));
    EXPECT_GT(fight.body(ahead).damage_taken, 0);
}

TEST(long_ebb_turret, a_game_that_does_not_say_so_launches_nothing_from_the_turret) {
    SKIP_WITHOUT_LARGE_FILES();
    turret_fight fight("starspeed_long_ebb_turret_off");
    ASSERT_TRUE(fight.begin(fleet_species, false, [](games::hooks::game_data& data) {
        data.fight_numbers.turret_guided_launch = 0;
    }));
    ASSERT_TRUE(fight.to_the_turret());
    const int held = fight.gnats();
    ASSERT_TRUE(press(*fight.walk, "key:g"));
    fight.frame();
    EXPECT_EQ(fight.gnats(), held);
}

// ---- the hornet's blasters --------------------------------------------------------------------

namespace {

/// A fight with the hornet away and at rest well clear of the tug, nose along +y, and the places
/// of the ships measured from it.
struct hornet_fight : turret_fight {
    using turret_fight::turret_fight;
    static constexpr int aside = 3000; ///< how far to the side of the tug the hornet waits

    ::testing::AssertionResult launch(std::size_t keep = 1) {
        only(keep);
        // (The fleet is near enough for the fight to go on, behind and out of the sights.)
        for (std::size_t n = 0; n < keep; ++n)
            stand(n, 0, -6000, static_cast<int>(n) * 2000);
        if (!press(*walk, "key:h"))
            return ::testing::AssertionFailure() << "the hornet's key does nothing";
        for (int f = 0; f < 40; ++f)
            frame();
        hornet = screen->sim().viewpoint();
        if (hornet < 2)
            return ::testing::AssertionFailure() << "no craft is flown";
        // (Throttle down with Shift: stop.)
        if (!press_with(*walk, "key:left_shift", "key:_"))
            return ::testing::AssertionFailure() << "the hornet cannot be stopped";
        for (int f = 0; f < 60; ++f)
            frame();
        park();
        frame();
        if (body(hornet).speed != 0)
            return ::testing::AssertionFailure() << "the hornet is not at rest";
        return ::testing::AssertionSuccess();
    }
    void park() {
        auto& w = world();
        put_body(w, hornet, aside, 0, 0);
        turn_body(w, hornet, 0, 0, 0);
        body(hornet).speed = body(hornet).want_speed = 0;
    }
    /// Ship `n` at a place from the hornet.
    int ahead(std::size_t n, int x, int y, int z) { return stand(n, aside + x, y, z); }
    /// The hornet's bolts in flight.
    std::vector<int> flying() {
        std::vector<int> out;
        for (int i = 2; i < world().count; ++i)
            if (body(i).state() != 0 && body(i).category == 1 && body(i).owner == 1)
                out.push_back(i);
        return out;
    }
    /// One volley: the key down until the bolts are out.
    ::testing::AssertionResult volley() {
        walk->feed(key("key:return", false));
        frame();
        fired_from = body(hornet).at.y;
        walk->feed(key("key:return", true));
        for (int t = 0; t < 40 && flying().empty(); ++t)
            walk->run_ticks(1);
        walk->feed(key("key:return", false));
        if (flying().empty())
            return ::testing::AssertionFailure() << "the blasters do not fire";
        return ::testing::AssertionSuccess();
    }
    /// Frames until no bolt of the hornet's is left; the farthest one got ahead of where it was
    /// fired from. (Not of the hornet, which the recoil carries backward.)
    int flight() {
        int farthest = 0;
        for (int f = 0; f < 200 && !flying().empty(); ++f) {
            for (const int i : flying())
                farthest = std::max(farthest, (body(i).at.y - fired_from) / fine_units);
            frame();
        }
        return farthest;
    }

    int hornet = -1;
    std::int32_t fired_from = 0; ///< where the hornet was along y when the last volley left
};

} // namespace

TEST(long_ebb_hornet, both_barrels_bolts_fly_well_past_where_the_sights_box_first_shows) {
    SKIP_WITHOUT_LARGE_FILES();
    hornet_fight fight("starspeed_long_ebb_hornet_reach");
    at_a_pace_of_100(fight.run);
    ASSERT_TRUE(fight.begin());
    ASSERT_TRUE(fight.launch());
    ASSERT_TRUE(fight.volley());
    const auto bolts = fight.flying();
    ASSERT_EQ(bolts.size(), 2u);
    // (The two leave together: neither is slowed by the other's recoil.)
    EXPECT_EQ(fight.body(bolts[0]).drift.y, fight.body(bolts[1]).drift.y);
    const int reach = fight.flight();
    std::printf("the hornet's bolts reach %d units\n", reach);
    EXPECT_GE(reach, 3840) << "the hammer's belly at the box's edge is 3838 units off";
    EXPECT_LE(reach, 4200);
}

TEST(long_ebb_hornet, the_sights_box_shows_within_2400_of_what_is_ahead_and_not_beyond) {
    SKIP_WITHOUT_LARGE_FILES();
    hornet_fight fight("starspeed_long_ebb_hornet_box");
    at_a_pace_of_100(fight.run);
    ASSERT_TRUE(fight.begin());
    ASSERT_TRUE(fight.launch());
    const int radius = fight.body(fight.ships[0]).radius;
    // (The box blinks: the most of the sight's colour about the middle of the craft's view over a
    // run of frames.)
    const auto sight = [&](int gap) {
        int most = 0;
        for (int f = 0; f < 16; ++f) {
            fight.park();
            fight.ahead(0, 0, radius + gap, 0);
            fight.frame();
            most =
                std::max(most, find(fight.walk->picture(), 440, 180, 520, 220, sight_entry).count);
        }
        return most;
    };
    const int beyond = sight(2700);
    const int far_beyond = sight(5000);
    const int within = sight(2100);
    EXPECT_EQ(beyond, far_beyond);
    EXPECT_GT(within, beyond);
}

TEST(long_ebb_hornet, a_shot_at_the_boxs_edge_lands_on_every_fleets_hull_from_every_side) {
    SKIP_WITHOUT_LARGE_FILES();
    // (Heading and pitch: the ship's stern, bow, flanks, back and belly toward the hornet.)
    constexpr int sides[6][2] = {{0, 0},      {0x8000, 0}, {0x4000, 0},
                                 {0xC000, 0}, {0, 0x4000}, {0, 0xC000}};
    std::vector<int> radii;
    for (const int species : {3, 4}) {
        hornet_fight fight("starspeed_long_ebb_hornet_hulls" + std::to_string(species));
        fight.level = 2;
        ASSERT_TRUE(fight.begin(species));
        const std::size_t fleet = fight.ships.size();
        ASSERT_TRUE(fight.launch(fleet));
        for (std::size_t n = 0; n < fleet; ++n) {
            const int ship = fight.ships[n];
            const int radius = fight.body(ship).radius;
            if (std::ranges::find(radii, radius) != radii.end())
                continue; // (one of each kind)
            radii.push_back(radius);
            for (const auto& side : sides) {
                SCOPED_TRACE(::testing::Message()
                             << "species " << species << " radius " << radius << " heading "
                             << side[0] << " pitch " << side[1]);
                for (std::size_t other = 0; other < fleet; ++other)
                    fight.ahead(other, static_cast<int>(other) * 3000, -6000, 0);
                for (int f = 0; f < 60; ++f)
                    fight.frame(); // (the charge)
                fight.park();
                fight.body(fight.hornet).damage_taken = 0;
                fight.ahead(n, 0, radius + 2390, 0);
                turn_body(fight.world(), ship, side[0], side[1], 0);
                fight.body(ship).damage_taken = 0;
                ASSERT_LT(fight.screen->sim().in_sight(fight.hornet).gap, 2400);
                ASSERT_TRUE(fight.volley());
                fight.flight();
                EXPECT_GT(fight.body(ship).damage_taken, 0);
            }
        }
    }
    EXPECT_EQ(radii.size(), 3u) << "the hammer, the spark and the skiff";
}

TEST(long_ebb_hornet, a_skiff_crossing_at_its_top_speed_is_hit_when_it_is_led_and_only_then) {
    SKIP_WITHOUT_LARGE_FILES();
    hornet_fight fight("starspeed_long_ebb_hornet_lead");
    at_a_pace_of_100(fight.run);
    ASSERT_TRUE(fight.begin());
    ASSERT_TRUE(fight.launch());
    const int ship = fight.ships[0];
    const auto shot_at = [&](int start) {
        fight.ahead(0, 0, -6000, 0);
        for (int f = 0; f < 60; ++f)
            fight.frame(); // (the charge)
        fight.park();
        fight.ahead(0, start, 2000, 0);
        turn_body(fight.world(), ship, 0x4000, 0, 0);
        if (fight.body(ship).facing[1] < 0)
            turn_body(fight.world(), ship, 0xC000, 0, 0);
        fight.body(ship).speed = fight.body(ship).want_speed = fight.body(ship).top_speed = 575;
        fight.body(ship).damage_taken = 0;
        EXPECT_TRUE(fight.volley());
        fight.flight();
        const int harm = fight.body(ship).damage_taken;
        fight.body(ship).speed = fight.body(ship).want_speed = fight.body(ship).top_speed = 0;
        return harm;
    };
    // 2000 units are sixteen frames of a bolt, and the skiff goes 72 units in each.
    EXPECT_GT(shot_at(-16 * 72), 0) << "led by what it goes while the bolt flies";
    EXPECT_EQ(shot_at(0), 0) << "aimed where it was";
}

TEST(long_ebb_hornet, a_ship_that_goes_more_than_its_length_in_a_frame_is_not_passed_through) {
    SKIP_WITHOUT_LARGE_FILES();
    hornet_fight fight("starspeed_long_ebb_hornet_fast");
    ASSERT_TRUE(fight.begin());
    ASSERT_TRUE(fight.launch());
    const int ship = fight.ships[0];
    // From several distances, so that the meeting falls at different places in a frame; far enough
    // that the bolts meet it well before it could touch the hornet.
    for (int start = 5000; start < 5880; start += 125) {
        SCOPED_TRACE(start);
        fight.ahead(0, 0, -6000, 0);
        for (int f = 0; f < 60; ++f)
            fight.frame();
        fight.park();
        fight.body(fight.hornet).damage_taken = 0;
        fight.ahead(0, 0, start, 0);
        turn_body(fight.world(), ship, 0x8000, 0, 0);
        ASSERT_LT(fight.body(ship).facing[4], 0) << "its nose is to the hornet";
        ASSERT_TRUE(fight.volley());
        // 6000 is 750 units a frame, and the skiff is 740 long.
        fight.ahead(0, 0, start, 0);
        fight.body(ship).speed = fight.body(ship).want_speed = fight.body(ship).top_speed = 6000;
        fight.body(ship).damage_taken = 0;
        // (Until it is struck, or has come nearly to the hornet.)
        for (int f = 0; f < 10 && fight.body(ship).damage_taken == 0 &&
                        fight.body(ship).at.y > 700 * fine_units;
             ++f)
            fight.frame();
        EXPECT_GT(fight.body(ship).damage_taken, 0);
        EXPECT_LE(fight.body(ship).damage_taken, 20) << "by the two bolts, not by a ram";
        // (It is taken away before it can run the hornet down.)
        fight.body(ship).speed = fight.body(ship).want_speed = fight.body(ship).top_speed = 0;
        fight.ahead(0, 0, -6000, 0);
        fight.flight();
        ASSERT_EQ(fight.screen->sim().viewpoint(), fight.hornet);
    }
}

TEST(long_ebb_hornet, every_bolt_of_a_volley_takes_the_hornets_whole_velocity) {
    SKIP_WITHOUT_LARGE_FILES();
    hornet_fight fight("starspeed_long_ebb_hornet_way");
    ASSERT_TRUE(fight.begin());
    ASSERT_TRUE(fight.launch());
    auto& world = fight.world();
    // The hornet goes ahead along its nose and slides across and up.
    fight.body(fight.hornet).speed = 120;
    fight.body(fight.hornet).drift = {7000, 900, -3000};
    const auto before = world.velocity_of(fight.body(fight.hornet));
    ASSERT_TRUE(fight.flying().empty());
    world.fire_blasters(fight.hornet, 2, 2000);
    const auto bolts = fight.flying();
    ASSERT_EQ(bolts.size(), 2u);
    for (const int bolt : bolts) {
        EXPECT_EQ(fight.body(bolt).drift.x, before.x);
        EXPECT_EQ(fight.body(bolt).drift.y, before.y);
        EXPECT_EQ(fight.body(bolt).drift.z, before.z);
    }
}

TEST(long_ebb_hornet, a_game_that_does_not_say_so_keeps_the_short_bolts) {
    SKIP_WITHOUT_LARGE_FILES();
    hornet_fight fight("starspeed_long_ebb_hornet_off");
    at_a_pace_of_100(fight.run);
    ASSERT_TRUE(fight.begin(fleet_species, false, [](games::hooks::game_data& data) {
        data.fight_numbers.blaster_life_extra = 0;
        data.fight_numbers.blaster_sight_range = 0;
    }));
    ASSERT_TRUE(fight.launch());
    ASSERT_TRUE(fight.volley());
    const int reach = fight.flight();
    EXPECT_GT(reach, 1500) << "fifteen frames of 125";
    EXPECT_LT(reach, 1900);
}

TEST(long_ebb_hornet, a_volley_kicks_the_hornet_back_only_a_little) {
    SKIP_WITHOUT_LARGE_FILES();
    hornet_fight fight("starspeed_long_ebb_hornet_kick");
    at_a_pace_of_100(fight.run);
    ASSERT_TRUE(fight.begin());
    ASSERT_TRUE(fight.launch());
    ASSERT_TRUE(fight.volley());
    // (32 fine units a frame are a unit of speed.) A fiftieth of a mass unit leaves each barrel of
    // a craft of four at 1000.
    const auto back = -fight.world().velocity_of(fight.body(fight.hornet)).y;
    EXPECT_GE(back, 9 * 32);
    EXPECT_LE(back, 11 * 32);
    const auto bolts = fight.flying();
    ASSERT_EQ(bolts.size(), 2u);
    for (const int bolt : bolts) {
        EXPECT_EQ(fight.body(bolt).shot_mass, 20);
        EXPECT_EQ(fight.body(bolt).damage_dealt, 10);
    }
}

TEST(long_ebb_hornet, after_six_volleys_at_rest_a_shot_at_the_boxs_edge_still_lands) {
    SKIP_WITHOUT_LARGE_FILES();
    hornet_fight fight("starspeed_long_ebb_hornet_drift");
    at_a_pace_of_100(fight.run);
    ASSERT_TRUE(fight.begin());
    ASSERT_TRUE(fight.launch());
    const auto way = [&] { return fight.world().velocity_of(fight.body(fight.hornet)).y; };
    // The key is held until six volleys have left: each is a step backward.
    fight.walk->feed(key("key:return", true));
    int volleys = 0;
    for (auto last = way(); volleys < 6;) {
        fight.walk->run_ticks(1);
        if (way() < last)
            ++volleys;
        last = way();
    }
    fight.walk->feed(key("key:return", false));
    const auto drift = fight.body(fight.hornet).drift;
    EXPECT_GE(-way(), 57 * 32);
    EXPECT_LE(-way(), 63 * 32) << "under half the hornet's top speed of 150";
    for (int f = 0; f < 100; ++f)
        fight.frame(); // (the bolts are gone and the charge is back)
    EXPECT_EQ(fight.body(fight.hornet).drift.y, drift.y) << "at no throttle nothing takes it off";
    fight.park();
    fight.body(fight.hornet).drift = drift;
    const int ship = fight.ships[0];
    fight.ahead(0, 0, fight.body(ship).radius + 2390, 0);
    fight.body(ship).damage_taken = 0;
    ASSERT_TRUE(fight.volley());
    fight.flight();
    EXPECT_GT(fight.body(ship).damage_taken, 0);
}
