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
hammers 28f818f70d8960ba a12c5093a304eb13 c3fe939265804c2f 7a899f15633b98d0 949fa42b95d487ad a9f66ee833a166c9 ddf8f3de397fbb89 1140629cc2a28357 d3bbae847162e3d3 2ba275d524956e24 87cfc7d357c18a3e 1ddc53653edb62ff 3a051dbd326d0d75 a39ab8cab92959 d0343536386d6561 d4fb09febcb662f0 7520b4d13499f9ee 7f8730f9ae3dcdad 6bf9bd9170aa50c9 932963e267ca57b9 db069317cc10936f 6e0fbf7fc248994b 6457f443df82773f d4fe50ceab833a66 a03d02b7cbe91550 5a043b2ee2b5528e 7cf9f34c6a1a3dc3 7d4264523cc5e664 3b8f271c844934fe 76fb34695f3c76f2 | f899287c323ffe07 c37e62db6cf436b7 cc5ae29d8d3f2c9b 5e1564e264217dae ffe14a73d06900d2 4ab1546256b0936f
skiffs 5ed352509483dabe 5d2216cabc89aceb 4776d484bd104175 ab483210933626b9 58a1709fa28ed1f9 df955cae434fbf92 594d96d36318e74 a2f4afddb6268548 3a2f97360f936fbd e852ce17364b3426 a9077ce5772edf11 65bb3d01cd302627 fd92608d1dee2087 6af970326d308d0d f96e67e3fb64acc8 bfe91b98589f9fed a32dd9ac4812e4d3 dbe157f177594eef 7d003815ee4563be d6569a037b68eb1e d9e6e6bd8c821d9d dbcf7140661ac7a1 95f1e62ffee4d03d e59297cb59c24eed 1c3b62cd06d4b563 44ffb886b20c014f d2dd5fa6b6c752a1 1e488448f3152e20 10ff3c89106212b5 f8fe8fbe7b9d71ba | 5a2c56434cf6cf94 42b81a987b433dca a24ea825051df1ea 8fc64a728f387793 dd74f220e6b9e7c0 fcd22be097c7cc76
kites 48eeb770aa29217b 224c2404da5c1bb2 d588813d71b4ce84 ed3c43646ea9d409 581a2b06465b6f9e 19c679d30652c329 8741c72efee2c1a1 6fddee6a682abdab 2fc710b6842b5dd3 502d5ab15029eea5 78aad6681e6e3f5f e051a27e485e81ec dad84dacb7c5a76d 1a86f26a8c718e17 8c76c74c8d9b9002 a94f22bbf0fa97ac 9e605bb9aacd442d fb8ea975eba65f07 c81701a29c2a2daa e1ecdd6dda2e5144 e82c665ef6c92d35 e47441e8b55519cc af4c7e9d8e891119 8cf6f85b1eaef17c 379124077d649183 8c721c3189e283ba eedc0041632dbdd8 ae445d4a0a47c0fc cffac87a60b8d363 b642d38312922d94 | 3359ce3ee47bc782 7e7f122745026474 618a724d37f9a061 2f57ab13f3b43a6a 3ce1bb74120db15d 8f924c83ee959496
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
