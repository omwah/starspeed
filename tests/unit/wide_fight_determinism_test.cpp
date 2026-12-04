// A wide fight over time: two kinds of fight flown for 3000 frames from fixed orders with their
// hashes every 60 frames written down (the same table on every compiler), a copy taken in the
// middle of a fight, and a speed measure of the wide world against the original games' (off unless
// asked for: run with --gtest_also_run_disabled_tests).
//
// The hashes are of whole numbers only, so they are the same on gcc and clang, and on MSVC; this
// file is checked there by the Windows check, which is the one place the table has not been seen
// to agree.
#include "wide_fight_toys.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <gtest/gtest.h>
#include <memory>
#include <set>
#include <sstream>
#include <string>
#include <vector>

namespace {

using namespace starspeed;
using namespace starspeed::games;
using namespace starspeed::games::combat;
namespace toys = starspeed::test::toys;

constexpr int frames = 3000, every = 60;
constexpr std::size_t marks = frames / every;

/// What a fight left after its frames: the hash every `every` frames and a few counts that say it
/// was a fight (blows taken, the most ships alive).
struct flown {
    std::array<std::uint64_t, marks> hashes{};
    int impacts = 0, blasts = 0, most_ships = 0;
    int ended = -1; ///< the frame the fight was over on (-1: it was not)
};

/// Flies `frames` frames of a wide fight of `k` through `fight_sim` alone.
flown fly_wide(toys::kind k) {
    toys::rig rig;
    const toys::wide_species species(k);
    std::unique_ptr<fight_sim> sim = std::make_unique<wide_fight>(rig.env(), fight_world{});
    sim->begin(toys::practice_setup(), &species);
    flown out;
    for (int f = 0; f < frames; ++f) {
        toys::order(*sim, f);
        frame_input in;
        sim->step(in, &species);
        out.impacts += static_cast<int>(sim->impacts().size());
        for (const auto& e : sim->events())
            out.blasts += e.what == event::kind::ship_destroyed ? 1 : 0;
        out.most_ships = std::max(out.most_ships, sim->count());
        sim->clear_events();
        sim->clear_impacts();
        if (out.ended < 0 && sim->status().over)
            out.ended = f;
        if ((f + 1) % every == 0)
            out.hashes[static_cast<std::size_t>((f + 1) / every - 1)] = sim->hash();
    }
    return out;
}

/// The table as the text to paste into this file, for when a number of it has to change on purpose.
std::string table_text(const std::array<std::uint64_t, marks>& table) {
    std::ostringstream out;
    out << std::hex;
    for (std::size_t i = 0; i < table.size(); ++i)
        out << (i % 3 == 0 ? "\n    " : " ") << "0x" << table[i] << "ull,";
    return out.str();
}

// The hash of a fight after frames 60, 120, ... 3000 (see above for what it is the hash of).
// clang-format off
constexpr std::array<std::uint64_t, marks> hammer_golden{
    0xc67984f59c8afa8cull, 0x568a403b9534a877ull, 0x52deff4221da186dull,
    0xa3eb24ca7c185c2dull, 0x2c9c2d9a0666ddull, 0xd8dd43c1d6e702caull,
    0xbe8c0bc91dc0512cull, 0x5d3969243685c3f3ull, 0xff9dcc7b3968bb63ull,
    0x525348974257aafeull, 0x519d4144e4c03a72ull, 0x9dfe18e31704858dull,
    0x4cac8d7e5bc69e94ull, 0xe37ac6fbf764c97aull, 0x557c3f58d54b98a5ull,
    0xfc8630dadecb77faull, 0xde2bb86deca171f7ull, 0x2c3519bedf2a598cull,
    0x90204300cca05797ull, 0x5895d2fed715df54ull, 0xec648ec9a48e4b11ull,
    0x4ae8e7b036883b24ull, 0xde22643c885c891dull, 0x1c6723b82be3f701ull,
    0xeb7e6853031c6d57ull, 0x26240a823c82b075ull, 0xc0073ce1b8a1acdull,
    0x71f0846ab8878039ull, 0xc6471162c38e5961ull, 0x3a332faa9e8d922cull,
    0x5bb21088ea848d66ull, 0x9ba671d3c0b5021ull, 0xa05a926390dc2abaull,
    0x270ea81ae7aaf6bdull, 0x5833dbfb111f67e1ull, 0x6706ce5cd69dccf9ull,
    0xe8b3ba34999a6a71ull, 0xf77982abecf9fc9ull, 0x544eb04360c62a23ull,
    0xaeae08749a362982ull, 0x61373d0f311f09d2ull, 0xcf2e10ee8415ba95ull,
    0x8e73bf3dc0e8f54cull, 0x97115c0bb14cc3ceull, 0x93ce00250b6d5ea4ull,
    0xdf27b63ed1cb3da2ull, 0xa71bcad2ceab6233ull, 0xe85b3c1803b96274ull,
    0xfee8d6047691e65ull, 0x7141aaff12e1c75full,
};
constexpr std::array<std::uint64_t, marks> skiff_golden{
    0x85342c4812f60ba2ull, 0x55ced3939c80b9ecull, 0x6fd10934756735d6ull,
    0xd3d3b88d63e7de32ull, 0x775cf8bbe2ccd8e4ull, 0xe59646c91d160636ull,
    0xe12bad397cef5deeull, 0x2b56082af5a2532aull, 0x33768a0c9de714c0ull,
    0x6c2ca9220c62cf0cull, 0xc4b683bde3761af9ull, 0x6cc19a7728a1e0c5ull,
    0x4ae8ab11c0061a1eull, 0x740067f425f3430dull, 0x3587e45bb8b4fe13ull,
    0x5fcee7a8e6daaef6ull, 0xc66ddbc3535e3e77ull, 0x9776447993d8f0aull,
    0x712f3280d2302b7full, 0xdea0d28a124cbf36ull, 0x1c177b08b74c6bb2ull,
    0x61799b333c8e42b9ull, 0x9097dc292c1661c6ull, 0xae8372a64bd6970cull,
    0xd6e154f159509e2cull, 0xe909a64decea1488ull, 0x5d3cac15d4ea26b5ull,
    0xc398e73d90548790ull, 0xadae6f9fb151eeebull, 0xc4cc5c7b4edf209aull,
    0xbef6a36f56634e8dull, 0x313a30b4df9aa1b1ull, 0x3d0f44f7e1a9779bull,
    0xec7fb129316971f2ull, 0xe1d112723019f1f5ull, 0x9cde4fc548fd0ebcull,
    0xab38cb8338d34b73ull, 0x42563a3dbcbda44aull, 0xfaf9b8668cda4a3aull,
    0x9534d788fd1ae89ull, 0x6334f5f23e44a137ull, 0xf380a63bdec08abdull,
    0x758de24c4db98278ull, 0x45df573ce088237dull, 0x4243f71dc2d98b05ull,
    0x2a5463ea1297aff5ull, 0x73967dc61c0beabdull, 0x84fa144351637da2ull,
    0xe75c187737ae6c26ull, 0x7f4d58109cde815ull,
};
// clang-format on

} // namespace

TEST(wide_fight_determinism, a_hammer_fight_with_two_rams_is_the_golden_table_every_60_frames) {
    const auto run = fly_wide(toys::kind::hammer);
    EXPECT_GT(run.impacts, 0) << "the two hammers were to ram the player's ship";
    EXPECT_EQ(run.hashes, hammer_golden) << "as it is now:" << table_text(run.hashes);
    EXPECT_EQ(std::set<std::uint64_t>(run.hashes.begin(), run.hashes.end()).size(), marks)
        << "(the fight goes on: no two marks are alike)";
    EXPECT_EQ(run.hashes, fly_wide(toys::kind::hammer).hashes) << "(and again, the same)";
}

TEST(wide_fight_determinism, a_skiff_fight_is_the_golden_table_every_60_frames) {
    const auto run = fly_wide(toys::kind::skiff);
    EXPECT_GT(run.most_ships, 5) << "(the skiffs and the shots they fire)";
    EXPECT_EQ(run.hashes, skiff_golden) << "as it is now:" << table_text(run.hashes);
    EXPECT_EQ(std::set<std::uint64_t>(run.hashes.begin(), run.hashes.end()).size(), marks)
        << "(the fight goes on: no two marks are alike)";
    EXPECT_EQ(run.hashes, fly_wide(toys::kind::skiff).hashes) << "(and again, the same)";
    EXPECT_NE(run.hashes, fly_wide(toys::kind::hammer).hashes);
}

namespace {
/// What a fight of `frames` frames came to in one world (the wide one, or the original games'), and
/// whether it ended.
struct finished {
    std::uint64_t hash = 0;
    int frame_over = -1; ///< the frame the fight was over on (-1: it was not)
    int count = 0;
};

finished fly_to_the_end(bool wide) {
    toys::rig rig;
    const toys::wide_species wide_ships(toys::kind::plain);
    const toys::narrow_species narrow_ships;
    const enemy_species* species =
        wide ? static_cast<const enemy_species*>(&wide_ships) : &narrow_ships;
    std::unique_ptr<fight_sim> sim =
        wide ? std::unique_ptr<fight_sim>(std::make_unique<wide_fight>(rig.env(), fight_world{}))
             : std::make_unique<dos_fight>(rig.env());
    sim->begin(toys::practice_setup(), species);
    finished out;
    for (int f = 0; f < frames && out.frame_over < 0; ++f) {
        toys::frame(*sim, species, f);
        if (sim->status().over)
            out.frame_over = f;
    }
    out.hash = sim->hash();
    out.count = sim->count();
    return out;
}
} // namespace

TEST(wide_fight_determinism, the_same_toy_fight_runs_in_the_flat_world_and_in_the_wide_one) {
    const auto flat = fly_to_the_end(false);
    const auto wide = fly_to_the_end(true);
    // Both ran until the fleet was destroyed (ships of a hull of 100, and the player's guns).
    EXPECT_GE(flat.frame_over, 0) << "the flat fight ran to its end";
    EXPECT_GE(wide.frame_over, 0) << "the wide fight ran to its end";
    // Both are what they were when flown again.
    EXPECT_EQ(flat.hash, fly_to_the_end(false).hash);
    EXPECT_EQ(wide.hash, fly_to_the_end(true).hash);
    EXPECT_EQ(flat.frame_over, fly_to_the_end(false).frame_over);
    EXPECT_EQ(wide.frame_over, fly_to_the_end(true).frame_over);
    // They are two worlds: the same orders do not give the same fight.
    EXPECT_NE(flat.hash, wide.hash);
}

TEST(wide_fight_determinism,
     a_copy_taken_mid_fight_leaves_the_fight_as_it_was_and_runs_on_the_same) {
    const toys::wide_species species(toys::kind::plain, 30000); // (a fight that lasts)
    constexpr int middle = 1000;
    // The fight without a copy, to its end.
    const auto without = [&] {
        toys::rig rig;
        std::unique_ptr<fight_sim> sim = std::make_unique<wide_fight>(rig.env(), fight_world{});
        sim->begin(toys::practice_setup(), &species);
        for (int f = 0; f < frames; ++f)
            toys::frame(*sim, &species, f);
        return sim->hash();
    }();

    toys::rig rig;
    std::unique_ptr<fight_sim> sim = std::make_unique<wide_fight>(rig.env(), fight_world{});
    sim->begin(toys::practice_setup(), &species);
    for (int f = 0; f < middle; ++f)
        toys::frame(*sim, &species, f);
    const auto at_middle = sim->hash();
    EXPECT_FALSE(sim->status().over) << "(it is a fight that is copied)";
    EXPECT_GT(sim->count(), 2);
    const auto saved_chance = rig.rng; // (a copy shares the generator: the run on takes it back)
    auto copy = sim->clone();
    ASSERT_NE(copy, nullptr);
    EXPECT_NE(copy.get(), sim.get());
    EXPECT_EQ(copy->hash(), at_middle);
    EXPECT_EQ(copy->count(), sim->count());
    EXPECT_NE(copy->wide(), nullptr);

    // The fight goes on to its end and is what it is without a copy.
    for (int f = middle; f < frames; ++f)
        toys::frame(*sim, &species, f);
    EXPECT_EQ(sim->hash(), without);
    EXPECT_NE(sim->hash(), at_middle);
    EXPECT_EQ(copy->hash(), at_middle) << "(the copy did not move with it)";

    // The copy, given the generator as it was, runs on to the same end.
    rig.rng = saved_chance;
    for (int f = middle; f < frames; ++f)
        toys::frame(*copy, &species, f);
    EXPECT_EQ(copy->hash(), without);
}

/// The time 10,000 calls of `step` take, in microseconds for each, with the fight's own setup
/// outside the clock.
static double microseconds_a_step(bool wide, int calls, int* count, bool* over = nullptr) {
    toys::rig rig;
    // (Ships with a hull that outlasts the 10,000 calls, so that every call is a fight's.)
    const toys::wide_species wide_ships(toys::kind::plain, 30000);
    const toys::narrow_species narrow_ships(30000);
    const enemy_species* species =
        wide ? static_cast<const enemy_species*>(&wide_ships) : &narrow_ships;
    std::unique_ptr<fight_sim> sim =
        wide ? std::unique_ptr<fight_sim>(std::make_unique<wide_fight>(rig.env(), fight_world{}))
             : std::make_unique<dos_fight>(rig.env());
    sim->begin(toys::practice_setup(), species);
    frame_input in;
    const auto start = std::chrono::steady_clock::now();
    for (int i = 0; i < calls; ++i) {
        if (i == 0)
            sim->set_speed(0, 40);
        if (i % 7 == 0)
            sim->face(0, static_cast<std::uint16_t>(i * 37), static_cast<std::uint16_t>(i * 5), 0);
        sim->step(in, species);
        sim->clear_events();
        sim->clear_impacts();
    }
    const auto taken = std::chrono::steady_clock::now() - start;
    *count = sim->count();
    if (over)
        *over = sim->status().over;
    return static_cast<double>(
               std::chrono::duration_cast<std::chrono::nanoseconds>(taken).count()) /
           1000.0 / calls;
}

// Off unless asked for, for the numbers depend on the machine and the build (a debug build is
// slow).
TEST(wide_fight_determinism, DISABLED_ten_thousand_steps_narrow_and_wide) {
    constexpr int calls = 10000;
    int narrow_count = 0, wide_count = 0;
    bool narrow_over = false, wide_over = false;
    // (One run of each first, to warm the caches; then the ones measured.)
    (void)microseconds_a_step(false, 500, &narrow_count);
    (void)microseconds_a_step(true, 500, &wide_count);
    const double narrow = microseconds_a_step(false, calls, &narrow_count, &narrow_over);
    const double wide = microseconds_a_step(true, calls, &wide_count, &wide_over);
    std::printf("narrow: %.2f us a step (%d objects, fight %s at the end), wide: %.2f us a step "
                "(%d bodies, fight %s at the end), wide / narrow: %.2f\n",
                narrow, narrow_count, narrow_over ? "over" : "on", wide, wide_count,
                wide_over ? "over" : "on", narrow > 0 ? wide / narrow : 0.0);
    EXPECT_GT(narrow, 0.0);
    EXPECT_GT(wide, 0.0);
}
