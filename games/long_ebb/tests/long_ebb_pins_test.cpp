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
hammers 140c2b2576fcbd05 e3b965c70d090d4e 3211c6a5b971bf87 7a2b99746862874c 866dce392b3541f5 19f805cb2e577cee 59f344f2e4acae89 22cd90ddfefb40f8 d39e33419fc2d356 fa40f868cc9120a9 b5969063815225b7 345590e64559bb6d 90d693b54148b72f f73d4dc3ba442882 3cb8db3d9c91326a 4389ec409cf2f55 4ca952e01e1695f0 26c866116a798834 fa883ea248f22378 58e3f20d70a0d6df 5650b18ac34e1763 6dd4419073595e8a d26f17f4ce588ee1 3a6acbe9f061949c d1660ccac182f6b5 5056b57d0c123a29 2651ce168795225f 2ca695cfcf455e82 71053173534611b0 953e29d5c5c1944 | c4b73e7ce1644640 27c6acb166f82641 5580949607c805a5 3f6a7db5cb2b07bb 748fcca7d84dc9ca 3019fb0ecff6685
skiffs 2ed1b066c91411fc 6ec2d05977974f57 db2eebb853446dfb 379364aade8def97 f7d21866eab79474 51f4ae240949ed97 fb1855abd44b8dd7 960e07002f68a58b 2d661647099c5c71 b374da8b8b273b5e 155b4b88e55108f6 ba013c5a0b024fa1 711a36fc66b11863 7a97d0d3edb7487b 8388945ef4620436 4973900a73435794 1766f77068b7d024 713ba8d7390956ef a21f27240b417397 e0472bfb55b7e474 a6784e1ed0289a8 854fb50e38d67457 ebbd9a4a3e171d28 540c76291d3bf8e6 7eac20cb65235ca9 a7ac7b9929ab0608 479ad45a81a6e850 2711902fb3efa4cc 211986424f035d4 acb205daa790a45 | 7809c98cf6de4e68 cd158e71503a0bb3 8ef0c7a4fdf8b53a 457ef496760b45b6 c48cba734b849fa3 739a280b4059930e
kites 62902427b9f48d8f afe437f3376a6c7b f49d0e7ff1673e23 b71337aae5554ca4 bcf4776060c89e0 66c92a1b35a48d8b 865bf7be077ed36 21f0e8468524b171 41f576805f2fb0fa ed7b55a20c7f7b18 95432396c2e69ee7 19e129ddffecb29e 99f6efaf70bfcd4d fa8b8e1c64730aa2 f57cef995654c409 4f18b9c821eef672 4b151de6ffb4cdee 89b88cf9a0e7aaff f50f2df8e16d072 b1d97a458a8aa6f3 ea026a1a2ed186fc 1c173d90f80741d4 2eaf21359822cc22 2413aa38717b4a77 2bad72fcf2529b2f 7b909ff215abdcda f3c59574601438e6 5eba70ff555d891d f4a5facaccc658e5 3fa3a1e76de562f9 | 3359ce3ee47bc782 6e9b1f06eaf2fb05 89c679e92d3f7b7f e341d4ff74f6b7fb 5670ef383ff988a3 779b858e36d0d8b9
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
