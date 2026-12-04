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
hammers 934b20690a739089 ed4acab0a46e4fd0 e547760760e633ab bd6d279c628587f3 a8b2bc8b6700e57a 5b5d5cbc78421cf8 eadd3d97aeee87c9 97385b59c2fd3189 1e5d6b4736a6f9e8 ba3837b7cbe7790c a2320202bb4ff214 86b6ffc7d09d285a 211ccec41dc70979 bb9ca60ff4efc0c5 bd89f11cb73510a0 8400cc9804d59df1 85d875c47412e2b 9e6c315116f53c25 5eeb2b4d72c01acc c84645e24c597f21 cce003818ed1989d fa510600c7ea4006 8c5c8896e3549c68 6e6c0639674b5e18 91b423f81767736f dc23ba7b9dded66f e6e6549c7dd3a9b4 4ce6368aafd2385d 6e9784eb13a30f4f 6f5cd67f54d47cca | 9f6b75d8ec97b472 950d9fb5d6e5b89 6ffb86310ea84c23 224d77558f835094 905a9f590e1a1fe6 2860b6846b4d0e89
skiffs 9e55a1d12781a166 cbc3eeee6c0003b4 4911b106a33c1a6b d74d87a43ddea5d4 bee306f55d00cce5 47a8ff3af33e5b88 3cfeadb7e15cb052 b4e0b1e557883c4b 753aa074a330e23b c555b77f9b3513b4 8304b20fc3a1b7ae ee18cec8a617905e 594eef9d44ad3e43 a34108076f088eb a118d9d6a075a627 e965efe837ba6aeb 76ae838d5d63f7aa c1b760b7714e250d 854b3d8b90099a4e e3a23720614b1db8 b08ca8f298584884 3e3dd36878a76519 c2c15e96d5bd7431 9b4aa50992d14895 ba99f5441808d205 5e3bde4121db00fe 79ab5e40e0d47ba0 38b7b056f320a716 6ee3d5e6174afea b4bd006e800ae5a | 764b75aa2ced17fa d6646958344e34e3 b3602d67fa4c1368 721ca7e7a806a29d 2283b7a719bc9c37 c82e94c09c8ef4c9
kites 3ed7c77003ab36c3 4f26fe1a578f3c00 3e96190ba9acf7fc 42084b8263809069 b556209e20a13282 b69fbf20517c2d97 ce589bbd7635f5b9 2493fd5ee2a9ea92 b96bbf5a3a8f7629 b18c90804aac5161 75fc5d9bd8c755f7 fa5607dd1247ecc8 2a3a50e5d4bad31f 418817e3e8c12195 e2e15ee9d8afeeec 4a6c1c77315de3ac caa62783fae0ddd5 803b7b776b905aa9 da4b1434e23363c3 a9ba51364e041bc8 9dacf9c8e6868bae da054e159e1ece1f 0 0 0 0 0 0 0 0 | 56ecc4f1d9f454ff ca773a14692001c2 dd48b338666f7a98 2e5790c1364e7f6c be9589d70c7dd1da 0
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
