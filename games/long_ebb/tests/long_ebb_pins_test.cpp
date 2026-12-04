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
hammers 934b20690a739089 ed4acab0a46e4fd0 5afaa7b995be74a7 5db90c1e39ece6f5 259caf7cf97fa041 167a04ce4b8bb950 eadd3d97aeee87c9 97385b59c2fd3189 1e5d6b4736a6f9e8 ba3837b7cbe7790c a2320202bb4ff214 cbdec70bc7b75cb0 320ebc9130d1c6d1 fb0f18e0e414d2c0 ae58805d201fd7c4 3400f71e75fdb144 df911dd81c30137d 82b447f09868b725 577c7e5c161c265d 4e0f5572fa2b3508 5f372cb8a78d01d3 b61582292afe5a4f 81cf909bbb491a28 db42f64ca1af34f0 24ed8c093463bdec 1b64f55fa80fce9d 1ae64864a7a84ca7 993e4948a1d3d782 5e735dcdd89b4bc6 e39156fa469e90d3 | 34ef29b423a01902 bfd558e005c0de69 da826339cf855463 11b61da70cc79577 abd2ec0e9ceacdb bd985fc337c48db5
skiffs 9e55a1d12781a166 cbc3eeee6c0003b4 8cdd55fd47aabf 2bac986c2763989e 33d2b23df3a569ba dcd8b32f0c38f209 12fbe8e5e1b0915a 3fed7b6ccef6db89 a237905e44b691b9 8d7482d5e4a171fb 8304b20fc3a1b7ae 64f7c0a383d3cddd 5b1f5ea4a0db3c89 2f5568ffe978bb69 c6b9fc2925c6a5d0 f17fe50343937d14 fc061b4d59bca54 e2a55a8aa34c5773 1c203af6b20d39b8 d26a8f65a257f65d 21024f5a2f8b8458 4ca627e364732272 ad6de47ab82bde72 d424cc522f306b2d 37f95ff40a436fab 3ad204511ce7135a abf61d77a94bc7b6 c85c53a41b951f4b 73a37450c9ddda85 69e9c9d9925d336f | 3b8d732fe502cfa5 c857dd97dbcc0e95 fa3919e0a9b21d6a 9ab4011c98e66919 83c33a779996f320 1d7a388a4e090c06
kites 3ed7c77003ab36c3 4f26fe1a578f3c00 70dcf34a9802dac0 c1ea72fcdbf48eb7 7fa400ee060982b9 8a275d4a9ee07596 a9fa21fc83ddca07 5a879827d2152dec 411cfa9e8cd7ab37 c4177a2a91701127 75fc5d9bd8c755f7 1093c2418ea0c453 631f0de15f55a974 2072465dc08b665d c26b51468656f0cb c090b53f9135f85e 870f7fee88a06f38 a3cd36d180eec4a4 1dcedd2a093c6bd6 93cbec20b18676d8 4bd1b03e0107f0e7 530842dc4b4f5a27 0 0 0 0 0 0 0 0 | 1523c7f4effe040 d3351776aeeec913 c766172a9e5c103f fdb432cde392ef98 23cb20f74df66eb8 0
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
