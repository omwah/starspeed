// A speed measure of the wide world against the original games' (the flat one): a 64-object melee,
// a fight of three skiffs, a fight of two hammers, and the worst a frame can be, a very fast ship
// shuttling through a packed crowd of boxes so that every frame is cut into as many parts as the
// pack allows and every pair is swept. 2000 frames of each in each world.
//
// Off unless asked for (the numbers depend on the machine and the build; use a release build):
// run starspeed_unit_tests with --gtest_also_run_disabled_tests --gtest_filter='*bench*'. The
// table is printed as text.
#include "wide_fight_crowd.h"

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <gtest/gtest.h>
#include <memory>
#include <string>

namespace {

using namespace starspeed;
using namespace starspeed::games;
using namespace starspeed::games::combat;
namespace toys = starspeed::test::toys;
using toys::crowd;
using toys::narrow_crowd;
using toys::wide_crowd;

constexpr int frames = 2000;

/// One scenario: the ships (as a crowd, or one of the toys' kinds) and how the player's ship flies.
struct scenario {
    const char* name;
    int objects;   ///< the table's size
    bool toy_kind; ///< the toys' fleet of `kind`, else the crowd
    toys::kind kind;
    crowd ships;
    int player_speed; ///< the player's speed and top speed (speed units)
    bool shuttle;     ///< turn about every frame, so that the ship stays in the crowd
};

/// The crowd that has the numbers of a toys' fleet (for the original games' world, which has no
/// ships of that kind).
crowd crowd_of(toys::kind k) {
    const auto f = toys::fleet_of(k);
    return {f.count, 2, 150, 30000, f.radius, f.speed, f.top_speed, f.turn_rate, f.away};
}

struct measured {
    double per_frame = 0, worst = 0; ///< microseconds
    int count = 0;
    bool over = false;
};

/// Flies the scenario's `frames` frames in one world and times each.
measured fly(const scenario& s, bool wide) {
    toys::rig rig;
    auto env = rig.env();
    env.shape.objects = s.objects;
    std::unique_ptr<enemy_species> species;
    if (wide)
        species = s.toy_kind ? std::unique_ptr<enemy_species>(
                                   std::make_unique<toys::wide_species>(s.kind, 30000))
                             : std::make_unique<wide_crowd>(s.ships);
    else
        species = std::make_unique<narrow_crowd>(s.toy_kind ? crowd_of(s.kind) : s.ships);
    std::unique_ptr<fight_sim> sim =
        wide ? std::unique_ptr<fight_sim>(std::make_unique<wide_fight>(env, fight_world{}))
             : std::make_unique<dos_fight>(env);
    sim->begin(toys::practice_setup(), species.get());
    sim->set_speed(0, s.player_speed);
    sim->set_top_speed(0, s.player_speed);
    measured out;
    frame_input in;
    std::chrono::nanoseconds total{0}, worst{0};
    for (int f = 0; f < frames; ++f) {
        if (s.shuttle)
            sim->face(0, static_cast<std::uint16_t>((f & 1) * 0x8000), 0, 0);
        else if (f % 7 == 0)
            sim->face(0, static_cast<std::uint16_t>(f * 37), static_cast<std::uint16_t>(f * 5), 0);
        const auto start = std::chrono::steady_clock::now();
        sim->step(in, species.get());
        const auto took = std::chrono::duration_cast<std::chrono::nanoseconds>(
            std::chrono::steady_clock::now() - start);
        total += took;
        worst = std::max(worst, took);
        sim->clear_events();
        sim->clear_impacts();
    }
    out.per_frame = static_cast<double>(total.count()) / 1000.0 / frames;
    out.worst = static_cast<double>(worst.count()) / 1000.0;
    out.count = sim->count();
    out.over = sim->status().over;
    return out;
}

} // namespace

// Off unless asked for (see the top of the file).
TEST(wide_fight_bench, DISABLED_two_thousand_frames_of_each_scenario_narrow_and_wide) {
    const scenario scenarios[] = {
        {"64-object melee", 64, false, toys::kind::plain, {}, 40, false},
        {"3-skiff fight", 30, true, toys::kind::skiff, {}, 40, false},
        {"hammer fight", 30, true, toys::kind::hammer, {}, 40, false},
        // The worst frame: 62 still ships packed (boxes overlap), the player's ship at a speed
        // that needs more parts than the cap, turning about every frame to stay among them.
        {"worst: fast ship in 62 boxes",
         64,
         false,
         toys::kind::plain,
         {62, 4, 120, 30000, 40, 0, 0, 0, 200},
         12800,
         true},
    };
    std::printf("%-30s %8s %10s %10s %10s %6s\n", "scenario", "world", "us/frame", "frames/s",
                "worst us", "ships");
    for (const auto& s : scenarios) {
        (void)fly(s, false); // (warm the caches)
        (void)fly(s, true);
        const auto narrow = fly(s, false);
        const auto wide = fly(s, true);
        for (const auto* m : {&narrow, &wide})
            std::printf("%-30s %8s %10.2f %10.0f %10.1f %6d\n", s.name,
                        m == &narrow ? "narrow" : "wide", m->per_frame, 1e6 / m->per_frame,
                        m->worst, m->count);
        std::printf("%-30s wide / narrow: %.2f\n", s.name, wide.per_frame / narrow.per_frame);
        EXPECT_GT(narrow.per_frame, 0.0);
        EXPECT_GT(wide.per_frame, 0.0);
    }
}
