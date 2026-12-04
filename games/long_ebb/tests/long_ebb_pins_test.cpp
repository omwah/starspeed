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
hammers c869e650edda924e 6e0c24f7e496322f f5f0d50a6f1a1af3 f68bdca500074fc8 2100f56f1af75482 e6ed4d889bfa550f d3e079e6611685a5 9bef2489b7ea5758 be88c3b2696cfe24 e7ed2bf859a22ba5 6e7a029d19ef1364 b5c5455bd7074bd3 8113564f8d9ebad0 6814f271d40b5db3 58f2e28d8fbb3038 6a17058230db845c 9ff3f9fc286cec0c 7bec5c8cbdc96515 49c6f3a2b1e65394 327245c4aebad1e4 a7ebee29da7b9e92 f3815de5c42c2e89 e7ac2a35c897bec4 19ff2a49e86fd99b 8b33c28e12f4a9c3 450a6c4aa2d4697f c23852007afa4afd d5c8a3440859bf0 9c877cc7686298c0 28d14cb0b1c4d74e | f899287c323ffe07 d0036a5e9c7ea4a6 f90ddfade409197 1e385a783a8d1349 4b6402f26040cedc 85c512220d29c3dd
skiffs b7951155324a92bb acb62c594f7e081c bbd4dbd6f90a78b5 45b840e5cbcc7a99 99b1429949feb3a3 2d1d28cbfe3e358b e60a9068bb791fbd 5bf90320d3f07042 aeb6d00e77496937 32e5776b1df1dffc a25340aa27d163f0 82d1dac247533c0d 2c0951aa29419605 529fa1092bffe6a6 495c40cb7b21f8c7 41416a88438328df ad82c2742ec3cef3 e6b0fc7bee66452f 67b50cbd0d7f4ca8 3074b8fd535cf2e2 19a80e5b4a6a04b9 1132844bc5edbbe8 d170ae2e44c33c9e b20c56a0675b4741 e110b4e775d10cc4 e4134099e3934dfd dd554658a895f9b8 c02fa808c9924693 402ecbbef0a03b3a f86a2d006eccab80 | 64e84a447524716e 82fe48b35d76deaf d08c9f32c18c8c52 fe5edae978b38dcf 1a01ec49fa461d18 7da8a1fc450ecaee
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
