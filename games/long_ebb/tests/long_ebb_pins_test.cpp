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
hammers 28f818f70d8960ba a12c5093a304eb13 c3fe939265804c2f 7a899f15633b98d0 949fa42b95d487ad a9f66ee833a166c9 ddf8f3de397fbb89 24eebdf4d853676d ff307f03023b0636 9163870cd445765d ec9b4e86fefc7bdc a06df3bc3487d8e6 336c9d699e31e2f4 16908e15605048bc 393642dbc2294c02 d0cecf0b8c35c8af ba55b9ad9e402918 c64749e16b1a5773 c723285b91003244 9449065cc8b52437 872d15441852afe8 bfe93be6af9c0dd6 507576916fe42bf3 bacfbb2c27d38c82 3884bce0e05b1ce2 996a52aecc4361dd 21c585abaa016190 8b5dfc49405e77a9 891e9d293b1631fe 57465c6458cda435 | 5e59f285ccbee966 e2a32575592b0f72 d88f31d3a611637c 8c8b1fc94e1d0c4f 3d83329bac32b83a fa2e36140dd83910
skiffs 5ed352509483dabe 5d2216cabc89aceb 4776d484bd104175 ab483210933626b9 58a1709fa28ed1f9 df955cae434fbf92 594d96d36318e74 a2f4afddb6268548 3a2f97360f936fbd e852ce17364b3426 a9077ce5772edf11 65bb3d01cd302627 fd92608d1dee2087 6af970326d308d0d f96e67e3fb64acc8 bfe91b98589f9fed 3caa384df4a6931b a666de4c88b1bc46 359c47041e7e844b 7a285c5ddca57620 94b79119609fffe4 d9b53a14061f51ac 93714229cd3df236 d244a3c1f4532cf3 ae1aeb413eff7707 625795816a82d650 e0fe86194203eb67 90d88fbeaaf86917 ab4cbb03f36c150e 3706618c96e80700 | 99af161c318c0867 dce1d229273b42fd 3f335d5714549b77 53a0e230b5925a43 96f12f86e08936a6 8d93917afeb48c0a
kites 48eeb770aa29217b 224c2404da5c1bb2 d588813d71b4ce84 ed3c43646ea9d409 581a2b06465b6f9e 19c679d30652c329 8741c72efee2c1a1 6fddee6a682abdab 2fc710b6842b5dd3 502d5ab15029eea5 78aad6681e6e3f5f e051a27e485e81ec dad84dacb7c5a76d 1a86f26a8c718e17 8c76c74c8d9b9002 a94f22bbf0fa97ac 9e605bb9aacd442d fb8ea975eba65f07 c81701a29c2a2daa e1ecdd6dda2e5144 e82c665ef6c92d35 e47441e8b55519cc af4c7e9d8e891119 8cf6f85b1eaef17c 379124077d649183 8c721c3189e283ba eedc0041632dbdd8 ae445d4a0a47c0fc cffac87a60b8d363 b642d38312922d94 | b084b6fc3568fa2e 3b02aa505bd7918c f19367a650c2dda6 b20f061959b086b2 3cab11f59c2d205 abbc9c2861a07a56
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
