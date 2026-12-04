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
hammers 140c2b2576fcbd05 e3b965c70d090d4e 3211c6a5b971bf87 35f5c3f9036220bb 3c148cc60497a83d df565a1863f8633c ec7049726ae9246b fee5ddcceb5c4203 f483d90703890269 a70b8fc8d8a72c58 c5e05362af59e9e7 92e6c98187a4c5e6 162b1731dfd5e4eb b49e25ee1d2658ea dddfc7acf80b338b ca12bf86d6a331c7 c7eca8cbeca296fd 7f0d62ccc76ff18d e5ed003c0de67285 fc0ad8e9a148e7e0 c1109b6245f6e64c 9f1be2ae64797764 c198875968985914 f775a1220bee2cd 7a806bbfc5d6778a 9c10486982427077 5740995da64d2ede 86c60f516889de20 94743e1d8714ce74 610cda802d6b37b2 | c4b73e7ce1644640 a5bd66082814cf63 4a7111e7bd5f5d58 620a5844d82667bf 2eb6763079e8f658 881cd57093d72b38
skiffs e3700449528dd55 20d583c79ed5f659 346596babeb70763 ed1547d873490911 ee0effd45d0eb1db d3b95a2cf9a18f93 eded24b86c5d455e e402dbb9f950c4bd 6b6651e9b6d45213 be5c1b51954a36d8 6863af2a3654ae59 338928d27f278e73 308edebbb0826480 3376b163a5fdc743 46fdb9723de3235f 2231f76d05aec724 c7db8038aa637dda 3c325154e60a9368 5a0cab512414bb1 b6f78740a7f274fc 2d7f22e9806be631 ae9eb834c05866e 73c8746f17567d04 862c20bdb7cce4cf 1fb466e5c51eb6d5 7cace1324f9f5987 df3822c9bd66380c 27897222fe9173 44ffb48777f8cbd9 71bcfee6c3ba5117 | 3ef5026888f7c108 1100d7ee7537d3b2 d04b42d0c6ab2f7a f8833d3d64b45c9d 5bba08c1cea87f70 2f992b700c5cd9a2
kites 62902427b9f48d8f afe437f3376a6c7b f49d0e7ff1673e23 b71337aae5554ca4 bcf4776060c89e0 66c92a1b35a48d8b 865bf7be077ed36 21f0e8468524b171 41f576805f2fb0fa ed7b55a20c7f7b18 95432396c2e69ee7 19e129ddffecb29e 99f6efaf70bfcd4d fa8b8e1c64730aa2 f57cef995654c409 4f18b9c821eef672 4b151de6ffb4cdee 89b88cf9a0e7aaff f50f2df8e16d072 b1d97a458a8aa6f3 ea026a1a2ed186fc 1c173d90f80741d4 2eaf21359822cc22 2413aa38717b4a77 2bad72fcf2529b2f 7b909ff215abdcda f3c59574601438e6 5eba70ff555d891d f4a5facaccc658e5 6a80fb8e327d014b | 3359ce3ee47bc782 6e9b1f06eaf2fb05 89c679e92d3f7b7f e341d4ff74f6b7fb 5670ef383ff988a3 779b858e36d0d8b9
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
