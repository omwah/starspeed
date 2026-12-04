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
skiffs 2ed1b066c91411fc 6ec2d05977974f57 db2eebb853446dfb 379364aade8def97 40cef21f318ace08 33c60e26ac766305 60b86ff579b8b5f6 e66910912d03b0d1 3f452455d875e3fb f45f020b86b9e9b2 f5f4d1d22163e87b c358b3339348483b 8942972e21d7ba7e 706f7b351a523735 9db89f9575839119 dffb72196bbdc962 3e642c53ef2a6a54 55762cb7651acb4e fd7a20b93546890a a8d396dd4e901472 a45651861fbf4b85 79d3c1278bbda3b1 80a00447019229b8 4eec9ba827ca6d6b 81dd867cc18b3002 a4d3564487570fd0 6f35aa963cd2230d fbe421c37c293a3e 486966079dda0829 dddc53524e1fdbfb | 7809c98cf6de4e68 e4f37233771332b3 8ef0c7a4fdf8b53a f39ae5a2502a3c28 21baf38f30f3ad3a 43c2fc11e233693e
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
