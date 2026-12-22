// The pictures of the original games' fights at every tick: fixed scripts of keys flown in practice
// fights of both games, and the picture drawn (its pixels and its palette) and hashed after every
// tick of the game's clock, not now and then as the pins and the walks take them. The hashes of a
// second of ticks are folded into one, and those are kept in fight_pictures.txt, next to this
// file. They freeze what the original games' fights show, tick by tick: the cockpit and its
// instruments, the turret's view, a fighter's and a kamikaze's, a guided missile launched, the
// blows, the blinking and the glowing colours, the end of a fight and the screen after it, so that
// a change meant for other code that moves any of them is found at once. To take them anew (only
// when a change to the fights' pictures is approved), see docs/contributing/fight_pins.md.
#include "core/fnv.h"
#include "game_data.h"
#include "games/common/replay.h"
#include "games/common/screens/screens.h"
#include "started_game.h"
#include "temp_root.h"
#include "tests/fight_pin_script.h"
#include "vfs/vfs.h"

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <gtest/gtest.h>
#include <iterator>
#include <memory>
#include <set>
#include <sstream>
#include <string>
#include <vector>

namespace {

using namespace starspeed;

/// The ticks whose pictures' hashes are folded into one: a second of the game's clock.
constexpr int ticks_a_part = 70;

/// The scripts flown.
enum class script {
    pins,  ///< the pins' script: the cockpit, the gun, a fighter flown and given up, a chase
    views, ///< the turret's view, a guided missile, a kamikaze flown and given up, a chase
    still, ///< nothing pressed: the ship sits as the fight goes on (to its end, where it ends)
};

/// A fight flown for its pictures.
struct fight {
    const char* name;
    bool hyperspeed;
    int species, level;
    script keys;
    int frames;
};

/// The fights: the pins' script for a few species of each game, the views' script for a few
/// more, and the ship left still: in the first game the fight of species 11, whose enemies are
/// destroyed without it (the fight's end, and the screen after it), and in the second that of
/// species 27, the second game's own, whose ships come into the view and stay near it. (The second
/// game's species 11 showed the very pictures of the first game's until the screen after the
/// fight.)
constexpr fight fights[] = {
    {"first_pins_2", false, 2, 2, script::pins, 450},
    {"first_pins_10", false, 10, 2, script::pins, 450},
    {"first_views_5", false, 5, 2, script::views, 360},
    {"first_views_12", false, 12, 2, script::views, 360},
    {"first_still_11", false, 11, 2, script::still, 520},
    {"second_pins_5", true, 5, 2, script::pins, 450},
    {"second_pins_12", true, 12, 2, script::pins, 450},
    {"second_views_9", true, 9, 2, script::views, 360},
    {"second_views_10", true, 10, 2, script::views, 360},
    {"second_still_27", true, 27, 2, script::still, 520},
};

/// The text of the file of hashes.
std::string recorded() {
    std::ifstream in(std::string(STARSPEED_SOURCE_DIR) + "/tests/assets/fight_pictures.txt",
                     std::ios::binary);
    return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

/// The hashes of a fight's pictures, a tick at a time, folded a part at a time.
struct pictures {
    std::vector<std::uint64_t> parts;
    core::fnv1a part;
    int in_part = 0;
    std::uint64_t ticks = 0;
    std::string last_screen;
    void add(std::uint64_t picture) {
        part.add_number(picture);
        ++ticks;
        if (++in_part == ticks_a_part) {
            parts.push_back(part.value());
            part = {};
            in_part = 0;
        }
    }
    std::string line(const std::string& name) const {
        std::ostringstream out;
        out << name << ' ' << std::dec << ticks << std::hex;
        for (const auto h : parts)
            out << ' ' << h;
        if (in_part > 0)
            out << ' ' << part.value();
        return out.str();
    }
};

/// The views' script: throttle up, the turret's view firing as the ship turns, the ship's again,
/// the next target chosen and a guided missile launched at it, then a kamikaze launched and flown,
/// given up, and the chase of the pins' script to the end.
void fly_views(games::headless_run& run,
               std::weak_ptr<games::screens::combat_screen* const> cockpit, int frames,
               const test::after_each_tick& after) {
    const auto hold = [&](const char* code, bool down) {
        run.feed({input::input_event::kind::button, code, down, 0, 0});
    };
    const std::string fighting = run.screen_name();
    for (int frame = 0; frame < frames; ++frame) {
        const auto alive = cockpit.lock();
        if (!alive || run.screen_name() != fighting)
            break;
        const auto& sim = (*alive)->sim();
        if (frame < 24 && frame % 4 == 0)
            test::pin_pulse(run, "key:=", after);
        if (frame == 10)
            test::pin_pulse(run, "key:space", after);
        if (frame == 12)
            hold("key:return", true);
        if (frame == 30)
            hold("key:right", true);
        if (frame == 60) {
            hold("key:right", false);
            hold("key:return", false);
        }
        if (frame == 70)
            test::pin_pulse(run, "key:space", after);
        if (frame == 80)
            test::pin_pulse(run, "key:t", after);
        if (frame == 84)
            test::pin_pulse(run, "key:g", after);
        if (frame == 100)
            test::pin_pulse(run, "key:k", after);
        if (frame == 104)
            hold("key:up", true);
        if (frame == 140)
            hold("key:up", false);
        if (frame == 200)
            test::pin_pulse(run, "key:r", after);
        if (frame >= 210) {
            // (As the pins' script: turn at the nearest live ship, the gun going.)
            const auto from = sim.at(sim.viewpoint());
            int best = -1, nearest = 1 << 30;
            for (int i = 2; i < sim.count(); ++i) {
                const auto o = sim.at(i);
                if (o.category != 5 || o.owner < 2 || o.owner >= 0x80)
                    continue;
                const int d =
                    std::abs(o.x - from.x) + std::abs(o.y - from.y) + std::abs(o.z - from.z);
                if (d < nearest)
                    best = i, nearest = d;
            }
            for (const char* code : {"key:left", "key:right", "key:up", "key:down"})
                hold(code, false);
            if (best >= 0) {
                const auto a = sim.aim(sim.viewpoint(), best);
                if (std::abs(a.yaw_error) > 0x0300)
                    hold(a.yaw_error > 0 ? "key:right" : "key:left", true);
                else if (std::abs(a.pitch_error) > 0x0300)
                    hold(a.pitch_error > 0 ? "key:up" : "key:down", true);
            }
            if (frame == 210) {
                hold("key:+", true);
                hold("key:return", true);
            }
        }
        test::pin_ticks(run, test::pin_ticks_a_frame, after);
    }
    for (const char* code : {"key:left", "key:right", "key:up", "key:down", "key:return", "key:+"})
        hold(code, false);
}

/// Nothing pressed for `frames` frames, or until the fight's screen is gone (and some ticks
/// after, so that the screen that follows it is in the pictures too).
void sit_still(games::headless_run& run, int frames, const test::after_each_tick& after) {
    const std::string fighting = run.screen_name();
    int after_end = -1;
    for (int frame = 0; frame < frames && after_end != 0; ++frame) {
        if (after_end < 0 && run.screen_name() != fighting)
            after_end = 20;
        if (after_end > 0)
            --after_end;
        test::pin_ticks(run, test::pin_ticks_a_frame, after);
    }
}

/// `f` flown on a game of its own, with the picture hashed after every tick.
/// @return false if its species has no fight.
bool flown(vfs::vfs& files, const fight& f, pictures& out) {
    test::started_game game;
    if (!test::start_game(game, files, f.hyperspeed,
                          test_files::temp_root() /
                              (f.hyperspeed ? "starspeed_pictures_2" : "starspeed_pictures_1")))
        return false;
    auto screen = game.engine->make_combat(f.species, f.level);
    auto* const cockpit = dynamic_cast<games::screens::combat_screen*>(screen.get());
    if (!cockpit)
        return false;
    const auto watching = cockpit->watch();
    game.session->screens().push(std::move(screen));
    games::headless_run run(*game.session);
    out.add(run.picture_hash());
    const auto each = [&] {
        out.add(run.picture_hash());
        out.last_screen = run.screen_name();
    };
    switch (f.keys) {
    case script::pins:
        test::fly_pinned_fight(run, watching, f.frames, {}, false, each);
        break;
    case script::views:
        fly_views(run, watching, f.frames, each);
        break;
    case script::still:
        sit_still(run, f.frames, each);
        break;
    }
    return true;
}

/// The fights of one game flown and their hashes compared with the recorded ones.
void compared(const char* marker, bool hyperspeed) {
    const auto dir = starspeed::test::find_game_dir(marker);
    if (dir.empty())
        GTEST_SKIP() << "STARSPEED_DATA has no directory with " << marker;
    vfs::vfs files;
    auto source = vfs::directory_source::open(dir);
    ASSERT_TRUE(source);
    files.mount("game", std::move(*source));
    const auto lines = test::pins_of(recorded());
    std::set<std::string> flown_names;
    for (const auto& f : fights) {
        if (f.hyperspeed != hyperspeed)
            continue;
        pictures got;
        ASSERT_TRUE(flown(files, f, got)) << f.name << " has no fight";
        flown_names.insert(f.name);
        const auto line = got.line(f.name);
        if (test::recording_pins()) {
            std::fprintf(stderr, "%s\n# %s ends on %s\n", line.c_str(), f.name,
                         got.last_screen.c_str());
            continue;
        }
        const auto at = lines.find(f.name);
        ASSERT_NE(at, lines.end()) << "no hashes are recorded for " << f.name << ":\n" << line;
        if (line == at->second)
            continue;
        // (Which second of ticks first shows another picture.)
        std::istringstream want(at->second), have(line);
        std::string a, b;
        int field = 0;
        while ((want >> a) && (have >> b) && a == b)
            ++field;
        if (field < 2)
            ADD_FAILURE() << f.name << " no longer runs as many ticks:\nrecorded: " << at->second
                          << "\nnow:      " << line;
        else
            ADD_FAILURE() << "the pictures of " << f.name
                          << " are no longer what they were, first after tick "
                          << (field - 2) * ticks_a_part << " to " << (field - 1) * ticks_a_part - 1
                          << "\nrecorded: " << at->second << "\nnow:      " << line;
    }
    if (test::recording_pins())
        return;
    const std::string prefix = hyperspeed ? "second_" : "first_";
    for (const auto& [name, line] : lines)
        if (name.rfind(prefix, 0) == 0) {
            EXPECT_TRUE(flown_names.count(name)) << name << " is recorded but not flown";
        }
}

} // namespace

TEST(fight_pictures, the_first_games_fights_show_what_they_did_at_every_tick) {
    compared("lightspd.exe", false);
}
TEST(fight_pictures, the_second_games_fights_show_what_they_did_at_every_tick) {
    compared("HYPER.EXE", true);
}
