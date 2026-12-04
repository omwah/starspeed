// The pins of The Long Ebb's fights: a fixed script of keys flown in a practice fight of each of
// three fleets, with the hash of the fight's objects every thirty frames and of the picture every
// hundred and fifty. They freeze how its fights go and look, so that a change meant for other
// code that moves them is found at once. They need the game's own files and none of the original
// games'. To take them anew (only when a change to the fights is approved), see
// docs/contributing/fight_pins.md.
#include "games/common/screens/screens.h"
#include "games/long_ebb/tests/long_ebb_run.h"
#include "tests/fight_pin_script.h"

#include <cstdint>
#include <gtest/gtest.h>
#include <memory>
#include <string>
#include <tuple>
#include <utility>

namespace {

using namespace starspeed;
using namespace long_ebb_tests;

/// The pins as recorded, one line to a fight.
constexpr const char* recorded = R"PINS(
hammers 28f818f70d8960ba a12c5093a304eb13 c3fe939265804c2f 3b92311b07e93d8c ae31542a22d4aa85 7860103c03d969aa b3373acd0bcd601b ee2909ace73cea4b 5b69aad811d3772a d1e667daefc8951a 6ef7992effc7d654 ceac83210e563003 32fcce9fc8bc1b46 3ac4c3e24bd4f637 ae78bd3da9aa996c 5f39e96f057a7628 fd1b8d502e7fabf7 2b117a13ec4007a8 531b205215a2bd12 423e697177494ec6 c7e8be02f8d0b12 ac9e5a39b622465f 4504a7fb58d558b2 65e76e83e9fd4544 6962ffbb1afb1c4e 7ec29704c3ead49d 3fc17a6414ac5bf4 f54a6e044e302f7f 18621e4d787b9a4 f2ef9e4ed1a9189 | f899287c323ffe07 33e677f2f04ca83b 2847bbf61957033 6c7a3bdb398a2a db05b83552e9606f 2b04d085e1614ef7
skiffs 39d07f1ce33af87 78477be4cc6dcf23 1db0e098ac5a6b40 32d284c1b38f9f18 237a1a7d4bd598ea 7a7ecba79afffead 3beb06d3b528ff83 8e6a451161b84894 af25e94863983b5e a9f9c05a250843b2 bc74f0cadb0511b6 338ccb6d2627c996 7682f8a17f087445 fd715505abd43bc8 a021e43d51741cc3 a0ca45d24954ba6e 32d10f466f43c527 fcf75a613d68b76b 757a433da78d17ae ac3999bea436c7f a3489cda4345a41d 418995f73bf68f1b 704f04d483fed95c d3e88607fd055c3c d8d4f960fe1c988b e82a8e10baeca858 3602f066c4c21ac4 b5d234547d44924c 7296107c3b994baf 8abb2127c8b7575a | fcbb68b38aae922f b9dba580d0ee0433 6617e63b02314f02 f8f9637f6861e7eb 73a7b628525ed190 e41c62c4bc6baaf
kites 48eeb770aa29217b 224c2404da5c1bb2 d588813d71b4ce84 ed3c43646ea9d409 581a2b06465b6f9e 19c679d30652c329 3c0db96e0fc77e03 13f09d7c9828bec3 ddc7a7a32eabfc52 359782797783fe99 78aad6681e6e3f5f e051a27e485e81ec dad84dacb7c5a76d 1a86f26a8c718e17 8c76c74c8d9b9002 a94f22bbf0fa97ac 9e605bb9aacd442d fb8ea975eba65f07 c81701a29c2a2daa e1ecdd6dda2e5144 e82c665ef6c92d35 e47441e8b55519cc af4c7e9d8e891119 8cf6f85b1eaef17c 379124077d649183 8c721c3189e283ba eedc0041632dbdd8 ae445d4a0a47c0fc cffac87a60b8d363 b642d38312922d94 | 3359ce3ee47bc782 7e7f122745026474 618a724d37f9a061 2f57ab13f3b43a6a 3ce1bb74120db15d 8f924c83ee959496
)PINS";

/// Frames of the script.
constexpr int frames = 900;

/// A new game's fight against `species` at `level`, flown with the script on a run of its own.
/// @return false, with the reason in `why`, if the game or the fight does not start.
bool flown(const std::string& saves, int species, int level, test::pinned_fight& out,
           std::string& why) {
    long_ebb_run run(fresh_dir(saves.c_str()));
    if (auto ok = run.start(); !ok) {
        why = ok.message();
        return false;
    }
    games::headless_run walk(*run.session);
    if (!through_the_title(walk) || !press(walk, "key:return") || walk.screen_name() != "talk" ||
        !leave_the_talk(walk, *run.session) || walk.screen_name() != "chart") {
        why = "a new game does not open the chart";
        return false;
    }
    auto screen = run.game->make_combat(species, level, false);
    auto* const cockpit = dynamic_cast<games::screens::combat_screen*>(screen.get());
    if (!cockpit) {
        why = "the fight is not a cockpit";
        return false;
    }
    const auto watching = cockpit->watch();
    run.session->screens().push(std::move(screen));
    walk.run_ticks(4);
    out = test::fly_pinned_fight(walk, watching, frames);
    return true;
}

/// The fight flown twice (the two must agree) and its pin compared with the recorded one.
void pinned(const char* name, int species, int level) {
    SKIP_WITHOUT_LARGE_FILES();
    test::pinned_fight first, second;
    std::string why;
    ASSERT_TRUE(
        flown(std::string("starspeed_long_ebb_pins_") + name + "_a", species, level, first, why))
        << why;
    ASSERT_TRUE(
        flown(std::string("starspeed_long_ebb_pins_") + name + "_b", species, level, second, why))
        << why;
    ASSERT_EQ(test::pin_line(name, first), test::pin_line(name, second))
        << "the same script gives two fights";
    ASSERT_FALSE(first.worlds.empty());
    // (A fight may be won before the script ends, but not before its last stage has begun.)
    ASSERT_GT(first.worlds.size(), 20u);
    EXPECT_NE(first.worlds[20], 0u) << "the fight ends before the script's last stage";
    const auto line = test::pin_line(name, first);
    if (test::recording_pins()) {
        std::fprintf(stderr, "%s\n", line.c_str());
        return;
    }
    const auto pins = test::pins_of(recorded);
    const auto at = pins.find(name);
    ASSERT_NE(at, pins.end()) << "no pin is recorded for " << name << ":\n" << line;
    EXPECT_EQ(line, at->second) << "the fight of " << name << " no longer goes as it did";
}

} // namespace

TEST(long_ebb_pins, the_hammers_fight_goes_as_it_did) {
    pinned("hammers", 3, 1);
}
TEST(long_ebb_pins, the_skiffs_fight_goes_as_it_did) {
    pinned("skiffs", 4, 1);
}
TEST(long_ebb_pins, the_kites_fight_goes_as_it_did) {
    pinned("kites", 2, 1);
}
