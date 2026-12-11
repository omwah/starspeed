// The gnat of The Long Ebb: launched from several ranges and bearings at each fleet's ships, which
// fly as their scripts have them, it reaches the ship it was sent at. Set EBB_GNAT_REPORT to have
// each fleet's counts written to stderr, and EBB_GNAT_TRIALS to fly more of them.
#include "games/common/screens/screens.h"
#include "games/long_ebb/tests/long_ebb_pilot.h"
#include "games/long_ebb/tests/long_ebb_run.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <gtest/gtest.h>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace {

using namespace starspeed;
using namespace long_ebb_tests;
using games::combat::wide::wide_world;

/// The gnat's place in `rules/fight_shape.json`.
constexpr int gnat_kind = 1;
/// A gnat that is still out after this many frames (about 25 seconds) has failed.
constexpr int most_frames = 440;

/// How a gnat's flight ended.
struct flight {
    /// `got_away`: the ship ran out of the fight with the gnat behind it. `still_out`: the gnat is
    /// circling or trailing still when the time is up.
    enum class end { hit, other, shot_down, got_away, still_out, not_flown } how = end::still_out;
    int frames = 0;
    /// How far the gnat's nose turned in all, in degrees.
    double turned = 0;
};

/// What the flights of one fleet came to.
struct tally {
    int flown = 0, hit = 0, other = 0, shot_down = 0, got_away = 0, still_out = 0;
    std::vector<int> frames; ///< of the hits
    double most_turned = 0;  ///< of the hits
    void add(const flight& f) {
        if (f.how == flight::end::not_flown)
            return;
        ++flown;
        if (f.how == flight::end::hit) {
            ++hit;
            frames.push_back(f.frames);
            most_turned = std::max(most_turned, f.turned);
        } else if (f.how == flight::end::other) {
            ++other;
        } else if (f.how == flight::end::shot_down) {
            ++shot_down;
        } else if (f.how == flight::end::got_away) {
            ++got_away;
        } else {
            ++still_out;
        }
    }
    double share() const { return flown ? static_cast<double>(hit) / flown : 0; }
    std::string text() {
        std::sort(frames.begin(), frames.end());
        char out[320];
        const auto at = [this](std::size_t part) {
            return frames.empty() ? 0 : frames[std::min(frames.size() - 1, part)];
        };
        std::snprintf(out, sizeof out,
                      "flown %d: hit %d (%.0f%%), other ship %d, shot down %d, got away %d, still "
                      "out %d; frames to hit median %d, nine in ten %d, most %d; most turned %.0f "
                      "degrees",
                      flown, hit, 100 * share(), other, shot_down, got_away, still_out,
                      at(frames.size() / 2), at(frames.size() * 9 / 10), at(frames.size()),
                      most_turned);
        return out;
    }
};

/// A fleet to fly against, and how.
struct fleet {
    const char* name;
    int species, level;
    bool running = false; ///< one is lost first, so that the rest run
    int thrown = 0;       ///< the speed the tug goes sideways at as it launches
};

struct gnat_game {
    explicit gnat_game(const char* saves) : run(fresh_dir(saves)) {}

    ::testing::AssertionResult begin() {
        if (auto ok = run.start(); !ok)
            return ok;
        walk = std::make_unique<games::headless_run>(*run.session);
        if (!through_the_title(*walk) || !press(*walk, "key:return") ||
            walk->screen_name() != "talk" || !leave_the_first_talk(*walk, *run.session, *run.game))
            return ::testing::AssertionFailure() << "a new game does not open the chart";
        return ::testing::AssertionSuccess();
    }

    /// One gnat: a fight against the fleet is let run for a while, the tug is put `range` units
    /// from one of its ships with its nose `off` degrees from the bearing of it, and a gnat is
    /// launched at it.
    flight one(const fleet& f, std::uint32_t seed, int range, int off) {
        run.host->random().seed(seed);
        auto screen = run.game->make_combat(f.species, f.level, false);
        auto* const cockpit = dynamic_cast<games::screens::combat_screen*>(screen.get());
        if (!cockpit)
            throw std::logic_error("the fight is not a cockpit");
        run.session->screens().push(std::move(screen));
        const auto* const top = run.session->screens().top();
        walk->run_ticks(4);
        const auto out = flown(*cockpit, top, f, seed, range, off);
        if (run.session->screens().top() == top)
            run.session->screens().pop();
        return out;
    }

    template <class Screen>
    flight flown(games::screens::combat_screen& cockpit, const Screen* top, const fleet& f,
                 std::uint32_t seed, int range, int off) {
        flight result;
        result.how = flight::end::not_flown;
        auto& world = wide_world_of(cockpit);
        // (The fleet comes in and does what it does: from one to twelve seconds of it.)
        const int warm = 20 + static_cast<int>(seed * 37 % 180);
        for (int frame = 0; frame < warm; ++frame) {
            walk->run_ticks(4);
            if (run.session->screens().top() != top)
                return result;
        }
        auto ships = ships_of(world);
        // (The skiffs run when the first of them is lost: the rest are then flying from the tug.)
        if (f.running && ships.size() > 1) {
            world.remove(ships.front());
            ships.erase(ships.begin());
        }
        if (ships.empty() || world.over)
            return result;
        const int target = ships[seed % ships.size()];
        const double pi = std::acos(-1.0);
        // The bearing of the ship from the tug, any way round; the tug's nose is `off` from it.
        const double bearing = (seed * 101 % 360) * pi / 180;
        const auto& t = world.bodies[at(target)];
        const int x =
            t.at.x / fine_units - static_cast<int>(std::lround(range * std::sin(bearing)));
        const int y =
            t.at.y / fine_units - static_cast<int>(std::lround(range * std::cos(bearing)));
        put_body(world, 0, x, y, t.at.z / fine_units);
        const double nose = bearing + (seed % 2 ? off : -off) * pi / 180;
        turn_body(world, 0, static_cast<int>(std::lround(nose / (2 * pi) * 65536)), 0, 0);
        world.bodies[0].speed = 0;
        // (A tug that a ram has thrown goes across its own nose.)
        world.bodies[0].drift = {static_cast<int>(std::lround(std::cos(nose) * f.thrown * 32)),
                                 static_cast<int>(std::lround(-std::sin(nose) * f.thrown * 32)), 0};
        const int gnat = world.launch_missile(gnat_kind, target);
        if (gnat < 0)
            return result;
        result.how = flight::end::still_out;
        auto facing = world.bodies[at(gnat)].facing;
        for (int frame = 1; frame <= most_frames; ++frame) {
            std::vector<std::int64_t> damage(at(world.count), 0);
            for (const int s : ships)
                if (world.bodies[at(s)].state() != 0)
                    damage[at(s)] = world.bodies[at(s)].damage_taken;
            const auto before = world.bodies[at(gnat)];
            const auto aimed = world.bodies[at(target)];
            walk->run_ticks(4);
            if (run.session->screens().top() != top)
                return result;
            result.frames = frame;
            const auto& now = world.bodies[at(gnat)];
            const bool gone = now.state() == 0 || now.launch_type != gnat_kind || now.owner != 1;
            if (!gone) {
                const auto dot = [&](int c) {
                    return static_cast<double>(facing[at(c)]) * now.facing[at(c)];
                };
                const double cosine = (dot(1) + dot(4) + dot(7)) / std::pow(2.0, 60);
                result.turned += std::acos(std::clamp(cosine, -1.0, 1.0)) * 180 / pi;
                facing = now.facing;
                continue;
            }
            const auto& t_now = world.bodies[at(target)];
            const bool target_gone =
                t_now.state() == 0 || (t_now.owner & 0x80) != 0 || t_now.category != 5;
            const double gap = std::hypot(std::hypot(static_cast<double>(aimed.at.x) - before.at.x,
                                                     static_cast<double>(aimed.at.y) - before.at.y),
                                          static_cast<double>(aimed.at.z) - before.at.z) /
                               fine_units;
            const double reach = aimed.radius + 2 * (before.speed + aimed.speed) / 8.0 + 200;
            if (target_gone ? gap <= reach : t_now.damage_taken - damage[at(target)] >= 240) {
                result.how = flight::end::hit;
            } else if (target_gone) {
                result.how = flight::end::got_away;
            } else {
                result.how = flight::end::shot_down;
                for (const int s : ships)
                    if (s != target && world.bodies[at(s)].state() != 0 &&
                        world.bodies[at(s)].damage_taken - damage[at(s)] >= 240)
                        result.how = flight::end::other;
            }
            return result;
        }
        return result;
    }

    static std::vector<int> ships_of(const wide_world& world) {
        std::vector<int> ships;
        for (int i = 2; i < world.count; ++i)
            if (world.bodies[at(i)].category == 5 && world.bodies[at(i)].owner >= 2 &&
                world.bodies[at(i)].owner < 0x80)
                ships.push_back(i);
        return ships;
    }

    static std::size_t at(int i) { return static_cast<std::size_t>(i); }

    long_ebb_run run;
    std::unique_ptr<games::headless_run> walk;
};

TEST(long_ebb_gnat, reaches_the_ship_it_is_sent_at_in_every_fleet) {
    SKIP_WITHOUT_LARGE_FILES();
    gnat_game game("starspeed_long_ebb_gnat");
    // (Balance tests run at the old speed until the fast setting is rebalanced.)
    at_a_ship_speed_of_100(game.run);
    ASSERT_TRUE(game.begin());
    const char* const more = std::getenv("EBB_GNAT_TRIALS");
    const int each = more ? std::atoi(more) : 4;
    const bool report = std::getenv("EBB_GNAT_REPORT") != nullptr;
    for (const fleet f :
         {fleet{"kites", 2, 1}, fleet{"two sparks", 3, 0}, fleet{"hammer and sparks", 3, 1},
          fleet{"two skiffs", 4, 0}, fleet{"three skiffs", 4, 1},
          fleet{"running skiffs", 4, 1, true}, fleet{"kites, the tug thrown", 2, 1, false, 250}}) {
        tally all;
        std::uint32_t seed = 1;
        for (const int range : {700, 1500, 3000, 6000, 9000}) {
            // (A ship that runs from further off is out of the fight in a few seconds.)
            if (f.running && range > 3000)
                continue;
            for (const int off : {0, 90, 180}) {
                tally here;
                for (int k = 0; k < each; ++k, ++seed) {
                    const auto got = game.one(f, seed, range, off);
                    all.add(got);
                    here.add(got);
                }
                if (report)
                    std::fprintf(stderr, "%s range %d off %d: %s\n", f.name, range, off,
                                 here.text().c_str());
            }
        }
        if (report)
            std::fprintf(stderr, "== %s: %s\n", f.name, all.text().c_str());
        EXPECT_GE(all.flown, each * 8) << f.name;
        EXPECT_GE(all.share(), 0.95) << f.name << ": " << all.text();
        EXPECT_EQ(all.still_out, 0) << f.name << ": a gnat circles or trails; " << all.text();
        // (Ships keep their velocity: a gnat sent at a spark that overlaps the tug may come round
        // twice before it strikes. At the pace of 200 one in the hammer's fleet does too: 630.)
        EXPECT_LT(all.most_turned, std::string_view(f.name) == "two sparks" ||
                                           std::string_view(f.name) == "hammer and sparks"
                                       ? 720
                                       : 540)
            << f.name << ": " << all.text();
    }
}

/// A fight with the kites in which one of them is still, side on, straight ahead of where the
/// tug's gnats leave and `ahead` units from there, and the others far off.
struct still_kite {
    wide_world* world = nullptr;
    int kite = -1;

    void set(gnat_game& game, int ahead) {
        game.run.host->random().seed(1);
        auto screen = game.run.game->make_combat(2, 1, false);
        auto* const cockpit = dynamic_cast<games::screens::combat_screen*>(screen.get());
        ASSERT_NE(cockpit, nullptr);
        game.run.session->screens().push(std::move(screen));
        game.walk->run_ticks(4);
        world = &wide_world_of(*cockpit);
        const auto ships = gnat_game::ships_of(*world);
        ASSERT_GE(ships.size(), 2u);
        kite = ships[0];
        put_body(*world, 0, 0, 0, 0);
        turn_body(*world, 0, 0, 0, 0);
        world->bodies[0].speed = 0;
        for (const int s : ships) {
            auto& b = world->bodies[gnat_game::at(s)];
            b.speed = b.top_speed = b.want_speed = b.accel = b.turn_rate = 0;
            put_body(*world, s, s == kite ? 156 : 9000, s == kite ? 399 + ahead : -9000,
                     s == kite ? -102 : 0);
            turn_body(*world, s, 0x4000, 0, 0);
        }
    }
};

TEST(long_ebb_gnat, does_not_pass_through_a_ship_between_two_frames) {
    SKIP_WITHOUT_LARGE_FILES();
    gnat_game game("starspeed_long_ebb_gnat_sweep");
    ASSERT_TRUE(game.begin());
    // At its top speed a gnat goes some 112 units a frame: the ship is set at places a few units
    // apart over more than two such steps, so that the gnat's frames fall on every side of it.
    for (int ahead = 2000; ahead < 2240; ahead += 12) {
        still_kite at;
        ASSERT_NO_FATAL_FAILURE(at.set(game, ahead));
        const int gnat = at.world->launch_missile(gnat_kind, at.kite);
        ASSERT_GE(gnat, 2);
        auto& g = at.world->bodies[gnat_game::at(gnat)];
        g.speed = g.top_speed;
        for (int frame = 0; frame < 60 && g.state() != 0; ++frame)
            game.walk->run_ticks(4);
        EXPECT_EQ(g.state(), 0) << ahead;
        EXPECT_GE(at.world->bodies[gnat_game::at(at.kite)].damage_taken, 240) << ahead;
        game.run.session->screens().pop();
    }
}

TEST(long_ebb_gnat, is_still_shot_down_by_a_bolt_at_its_top_speed) {
    SKIP_WITHOUT_LARGE_FILES();
    gnat_game game("starspeed_long_ebb_gnat_shot");
    // (Balance tests run at the old speed until the fast setting is rebalanced.)
    at_a_ship_speed_of_100(game.run);
    ASSERT_TRUE(game.begin());
    still_kite at;
    ASSERT_NO_FATAL_FAILURE(at.set(game, 4000));
    auto& world = *at.world;
    const int gnat = world.launch_missile(gnat_kind, at.kite);
    ASSERT_GE(gnat, 2);
    auto& g = world.bodies[gnat_game::at(gnat)];
    g.speed = g.top_speed;
    // A bolt from the kite's place, its nose turned back at the gnat.
    turn_body(world, at.kite, 0x8000, 0, 0);
    const int bolt = world.fire_bolt(at.kite, 0, 4000, 40, 60);
    ASSERT_GE(bolt, 2);
    auto& b = world.bodies[gnat_game::at(bolt)];
    b.category = 1, b.owner = world.bodies[gnat_game::at(at.kite)].owner;
    for (int frame = 0; frame < 40 && g.state() != 0 && g.owner == 1; ++frame)
        game.walk->run_ticks(4);
    EXPECT_TRUE(g.state() == 0 || g.owner != 1) << "the gnat is gone";
    EXPECT_EQ(world.bodies[gnat_game::at(at.kite)].damage_taken, 0) << "before it reached the ship";
}

TEST(long_ebb_gnat, is_not_seen_to_go_through_the_tug_wherever_its_ship_is) {
    SKIP_WITHOUT_LARGE_FILES();
    namespace wide = games::combat::wide;
    gnat_game game("starspeed_long_ebb_gnat_clear");
    ASSERT_TRUE(game.begin());
    // A ship ahead, to either side, astern, above and below. (The gnat cannot strike its own
    // ship; this asks that it is not seen to go through it either.)
    const int places[6][3] = {{0, 3000, 0},  {3000, 0, 0}, {-3000, 0, 0},
                              {0, -3000, 0}, {0, 0, 3000}, {0, 0, -3000}};
    for (const int speed : {0, 45, 90}) {
        for (const auto& place : places) {
            still_kite at;
            ASSERT_NO_FATAL_FAILURE(at.set(game, 3000));
            auto& world = *at.world;
            put_body(world, at.kite, place[0], place[1], place[2]);
            world.bodies[0].speed = speed;
            const int gnat = world.launch_missile(gnat_kind, at.kite);
            ASSERT_GE(gnat, 2);
            auto& g = world.bodies[gnat_game::at(gnat)];
            int met = 0, first = -1;
            for (int frame = 0; frame < 300 && g.state() != 0; ++frame) {
                const auto was = g.at;
                const auto tug_was = world.bodies[0].at;
                world.bodies[0].speed = speed;
                game.walk->run_ticks(4);
                if (g.state() == 0)
                    break;
                const auto& tug = world.bodies[0].at;
                const wide::vec from{was.x - tug_was.x + tug.x, was.y - tug_was.y + tug.y,
                                     was.z - tug_was.z + tug.z};
                if (wide::segment(from, g.at, 25 * fine_units, world.shape_of_body(0),
                                  world.pose_of(0))
                        .hit) {
                    ++met;
                    if (first < 0)
                        first = frame;
                }
            }
            EXPECT_EQ(met, 0) << "speed " << speed << ", ship at " << place[0] << " " << place[1]
                              << " " << place[2] << ", first at frame " << first;
            game.run.session->screens().pop();
        }
    }
}

} // namespace
