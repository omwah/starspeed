// A recorded walk of keys played into a practice fight of the wide world, twice: the marks and the
// pictures are the same, and a changed walk is another fight. Then the save of a game made before
// a wide fight and after it: a fight of the wide world leaves a save as it was.
#include "cockpit_test_assets.h"
#include "core/rng.h"
#include "games/builtin_modules.h"
#include "games/common/campaign/campaign.h"
#include "games/common/combat/fight_world.h"
#include "games/common/replay.h"
#include "games/common/screens/cockpit_layout.h"
#include "games/common/screens/screens.h"
#include "games/common/session.h"
#include "games/common/ui/ui.h"
#include "games/wide/combat/wide_fight.h"
#include "games/wide/pack/pack_game.h"
#include "input/recording.h"
#include "temp_root.h"
#include "vfs/vfs.h"
#include "wide_fight_toys.h"

#include <cstdint>
#include <filesystem>
#include <fstream>
#include <gtest/gtest.h>
#include <iterator>
#include <map>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace {

using namespace starspeed;
using namespace starspeed::games;
namespace toys = starspeed::test::toys;

/// A session with a practice fight of the wide world on top, flown by the keys it is given.
struct wide_practice {
    session run{test::block_font(), ui::default_bindings()};
    screens::combat_screen* screen = nullptr;
    explicit wide_practice(toys::kind k) {
        auto a = test::cockpit_assets(screens::original_cockpit_layout());
        a.species = std::make_shared<toys::wide_species>(k);
        a.approach = false;
        a.boxes = std::make_shared<combat::hit_boxes>(toys::box_table(), toys::box_base,
                                                      toys::box_pointers);
        a.weapons = std::make_shared<combat::weapon_stats>(toys::weapon_table());
        a.world_numbers.world = combat::fight_world::kind::wide;
        auto cockpit = games::make_cockpit_maker()->make(std::move(a), core::shared_rng(5));
        screen = cockpit.get();
        run.screens().push(std::move(cockpit));
    }
    headless_run::probe probe() {
        // (A fight that has ended has left the stack: its hash is then a number of its own.)
        return [this] { return run.screens().top() == screen ? screen->sim().hash() : ~0ull; };
    }
};

input::input_event key(const char* code, bool down) {
    return {input::input_event::kind::button, code, down, 0, 0};
}

/// A walk of `ticks` ticks: a key now and then, held for a while, from a generator seeded with
/// `seed` (the one the recording is made from; it is not read again while it is played), with a
/// mark every 200 ticks.
input::recording a_walk(std::uint32_t seed, std::uint64_t ticks) {
    static const char* const keys[] = {"key:left", "key:right",  "key:up",
                                       "key:down", "key:return", "key:+"};
    input::recorder rec;
    rec.set_seed(seed);
    std::uint32_t chance = seed * 2654435761u + 12345u;
    const auto next = [&] {
        chance = chance * 1664525u + 1013904223u;
        return chance >> 8;
    };
    std::map<std::uint64_t, std::vector<const char*>> releases;
    int numbered = 0;
    for (std::uint64_t t = 0; t < ticks; ++t) {
        for (const char* code : releases[t])
            rec.note(t, key(code, false));
        if (t % 200 == 0 && t > 0)
            rec.mark(t, "m" + std::to_string(numbered++));
        if (next() % 9 == 0) {
            const char* code = keys[next() % 6];
            rec.note(t, key(code, true));
            releases[t + 1 + next() % 40].push_back(code);
        }
    }
    for (const auto& [t, codes] : releases)
        if (t >= ticks)
            for (const char* code : codes)
                rec.note(ticks - 1, key(code, false));
    return rec.finish(ticks);
}

constexpr std::uint64_t walk_ticks = 2400;

/// What playing a walk into a fresh practice fight of `k` gave.
struct played {
    std::vector<state_mark> marks;
    std::uint64_t picture = 0, state = 0;
    std::string where;
    bool done = false;
};

played play(const input::recording& walk, toys::kind k) {
    wide_practice fight(k);
    headless_run run(fight.run, fight.probe());
    played out;
    out.done = run.play(walk);
    out.marks = run.marks();
    out.picture = run.picture_hash();
    out.state = run.state_hash();
    out.where = run.screen_name();
    return out;
}

/// What playing a walk gave when, as the fight goes on, the ship is struck now and then (its own
/// flash set by the test after every 50th tick: on the hull, then on the shield, as a blow does,
/// the same in every run) and the view looks from a free eye, outside the ship, or from the ship.
/// The eye is 1,600 units astern of the ship and 300 above it, looking at it, put there again after
/// every tick so that it goes where the ship goes. (The run's test for stopping is asked after
/// each tick and is used here only to be called then: it never stops.)
struct played_struck : played {
    bool was_struck = false; ///< the ship's flash was other than 0 at some tick
    bool was_free = false;   ///< the view was from the free eye at some tick
    /// The picture at tick 300, while the fight is still being flown (the picture at the end is of
    /// whatever follows the fight, when it ends early, and is the same from any eye).
    std::uint64_t early_picture = 0;
};

played_struck play_struck(const input::recording& walk, toys::kind k, bool from_outside) {
    wide_practice fight(k);
    headless_run run(fight.run, fight.probe());
    auto* const wide = const_cast<combat::wide_fight*>(fight.screen->sim().wide());
    played_struck out;
    // (A fight over before the walk is destroyed with its screen: `wide` is then no more.)
    const auto fight_screen = run.screen_name();
    run.stop_when([&] {
        if (run.screen_name() != fight_screen)
            return false;
        auto& world = wide->world_ref();
        // (Before the fight's bodies are made there is no ship to be beside, and no eye.)
        if (from_outside)
            if (const auto eye = world.eye_beside(0, {0, -1600, 300}, {0, 0, 0}))
                wide->set_free_eye(*eye);
        auto& ship = world.bodies[0];
        if (ship.category == 5 && run.ticks() % 50 == 7)
            ship.flash = static_cast<std::uint8_t>(run.ticks() % 100 == 7 ? 6 : -3);
        out.was_struck = out.was_struck || ship.flash != 0;
        out.was_free = out.was_free || wide->eye_is_free(0);
        if (run.ticks() == 300)
            out.early_picture = run.picture_hash();
        return false;
    });
    out.done = run.play(walk);
    out.marks = run.marks();
    out.picture = run.picture_hash();
    out.state = run.state_hash();
    out.where = run.screen_name();
    return out;
}

} // namespace

TEST(wide_fight_replay,
     a_walk_played_into_a_wide_practice_fight_twice_gives_the_same_marks_and_pictures) {
    const auto walk = a_walk(5, walk_ticks);
    // (It goes through its text, as a file would.)
    const auto read = input::parse_recording(input::recording_text(walk), "wide_walk");
    ASSERT_TRUE(read) << read.error().message;
    const auto first = play(*read, toys::kind::hammer);
    const auto second = play(*read, toys::kind::hammer);
    ASSERT_TRUE(first.done);
    ASSERT_EQ(first.marks.size(), 11u);
    EXPECT_EQ(first.marks, second.marks);
    EXPECT_EQ(first.picture, second.picture);
    EXPECT_EQ(first.state, second.state);
    EXPECT_EQ(first.where, second.where);
    // The fight went on between the marks: the hash is not one number.
    EXPECT_NE(first.marks.front().hash, first.marks.back().hash);
    EXPECT_NE(first.marks[1].hash, first.marks[2].hash);
}

TEST(wide_fight_replay, another_walk_or_another_fleet_is_another_fight_in_hash_and_picture) {
    const auto walk = a_walk(5, walk_ticks);
    const auto same = play(walk, toys::kind::skiff);
    const auto again = play(walk, toys::kind::skiff);
    EXPECT_EQ(same.marks, again.marks);
    EXPECT_EQ(same.picture, again.picture);
    const auto other_walk = play(a_walk(6, walk_ticks), toys::kind::skiff);
    EXPECT_NE(same.marks.back().hash, other_walk.marks.back().hash);
    // (The picture is taken early, while there is a fight to see.)
    EXPECT_NE(play(a_walk(5, 300), toys::kind::skiff).picture,
              play(a_walk(6, 300), toys::kind::skiff).picture);
    const auto other_fleet = play(walk, toys::kind::hammer);
    EXPECT_NE(same.marks.back().hash, other_fleet.marks.back().hash);
}

// The hash of a recorded fight is the same with the view looking from a free eye outside the ship
// as it is looking from the ship, over 2,000 ticks, for each kind of fleet: the eye changes the
// picture and nothing of the fight. (The ship's own flash is part of the hash: its being left
// alone is what keeps the two the same, and the picture is not.)
TEST(wide_fight_replay, a_free_eye_outside_the_ship_changes_the_picture_and_not_the_hash) {
    constexpr std::uint64_t ticks = 2000;
    bool struck = false, looked_elsewhere = false;
    for (const auto k : {toys::kind::hammer, toys::kind::skiff}) {
        const auto walk = a_walk(5, ticks);
        const auto inside = play_struck(walk, k, false);
        const auto outside = play_struck(walk, k, true);
        // (A fight that is over before the 2,000 ticks are is over at the same tick in both.)
        EXPECT_EQ(inside.done, outside.done);
        EXPECT_GE(inside.marks.size(), 1u);
        EXPECT_EQ(inside.marks, outside.marks) << "the hash at every mark";
        EXPECT_EQ(inside.state, outside.state);
        EXPECT_EQ(inside.where, outside.where);
        // The eye was in use, and what it showed is another picture, however the fight ends.
        EXPECT_TRUE(outside.was_free);
        EXPECT_FALSE(inside.was_free);
        EXPECT_NE(inside.early_picture, 0u);
        // (A fleet far off may be out of both views, which are then the same empty sky: the eye
        // shows something else in at least one of the kinds, whatever the fight does later.)
        looked_elsewhere = looked_elsewhere || inside.early_picture != outside.early_picture;
        // (The picture and the length of a fight are those of a fight that is still going.)
        if (inside.done) {
            EXPECT_NE(inside.picture, outside.picture) << "it did look from somewhere else";
            EXPECT_NE(inside.marks.front().hash, inside.marks.back().hash) << "a fight";
        }
        struck = struck || outside.was_struck;
    }
    // (The ship's own flash is part of the hash, and the one thing a view from outside could
    // count down: it was set every 50 ticks and still held at the marks, so the equal hashes above
    // are about it too.)
    EXPECT_TRUE(struck) << "the ship was struck in a fight";
    EXPECT_TRUE(looked_elsewhere) << "the eye changed the picture while the fight was flown";
}

namespace {

namespace fs = std::filesystem;
namespace common = games::common;

/// The contents of a file.
std::string contents(const fs::path& file) {
    std::ifstream in(file, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

/// The fixture pack started as a game, in a directory of its own.
struct saving_game {
    vfs::vfs files;
    fs::path dir;
    core::result<pack::loaded_pack> loaded = core::fail(core::errc::not_found, "not loaded");
    explicit saving_game(const char* name) {
        dir = starspeed::test_files::temp_root() / name;
        fs::remove_all(dir);
        fs::create_directories(dir / "saves");
        fs::copy(std::string(STARSPEED_SOURCE_DIR) + "/tests/fixtures/pack", dir / "pack",
                 fs::copy_options::recursive);
        auto source = vfs::directory_source::open((dir / "pack").string());
        EXPECT_TRUE(source);
        if (source)
            files.mount("pack", std::move(*source));
        loaded = pack::load_pack(files, dir / "saves");
    }
    common::campaign* game() { return loaded ? loaded->campaign.get() : nullptr; }
};

/// A wide fight in its approach phase (the phase of a cockpit before anything is fired), flown for
/// `frames` frames through `fight_sim` alone.
std::uint64_t fly_a_wide_fight(int frames) {
    toys::rig rig;
    const toys::wide_species species(toys::kind::hammer);
    combat::wide_fight sim(rig.env(), combat::fight_world{});
    auto setup = toys::practice_setup();
    setup.approach = true;
    sim.begin(setup, &species);
    EXPECT_EQ(sim.status().phase, 0);
    for (int f = 0; f < frames; ++f)
        toys::frame(sim, &species, f);
    return sim.hash();
}

} // namespace

TEST(wide_fight_replay,
     a_save_made_before_a_wide_fight_is_the_save_made_after_it_and_loads_the_same) {
    saving_game g("starspeed_wide_fight_save");
    ASSERT_NE(g.game(), nullptr) << g.loaded.error().message;
    auto& game = *g.game();
    ASSERT_NE(game.begin_new_game(1), nullptr);
    const auto before_file = g.dir / "saves" / "before.json";
    const auto after_file = g.dir / "saves" / "after.json";
    ASSERT_TRUE(game.save_to(before_file));
    const auto state_before = game.state_hash();

    // A fight of the wide world, from its first (approach) phase through 600 frames of the fight.
    const auto fight_hash = fly_a_wide_fight(600);
    EXPECT_NE(fight_hash, fly_a_wide_fight(1));

    // The game does not hold the fight: its state and the file it saves are what they were.
    EXPECT_EQ(game.state_hash(), state_before);
    ASSERT_TRUE(game.save_to(after_file));
    EXPECT_EQ(contents(before_file), contents(after_file));
    EXPECT_EQ(contents(before_file).find("wide"), std::string::npos);
    EXPECT_EQ(contents(before_file).find("fight_world"), std::string::npos);

    // Loading either one gives the same game.
    const auto loaded = game.load_from(before_file);
    ASSERT_TRUE(loaded) << loaded.error().message;
    EXPECT_EQ(game.state_hash(), state_before);
    ASSERT_TRUE(game.load_from(after_file));
    EXPECT_EQ(game.state_hash(), state_before);
    // And the fight that follows a load is the fight that followed the start.
    EXPECT_EQ(fly_a_wide_fight(600), fight_hash);
}
