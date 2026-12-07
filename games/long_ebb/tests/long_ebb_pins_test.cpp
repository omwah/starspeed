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
hammers 8837780dc73c23ec 642b2615f1db72dd 484183dd5d98c4e6 fe9515c33743f067 aba2a709641a7148 cd9782f41e303804 ac5df76d9c605666 890f28dd6b035645 6e437c7e22aa429a 986e2ae1b8b5f848 71dc934292ec25eb feaf453ac8d846a 205c388fe3774670 62f7cbb0d6d6ce26 b0206aef1ee972a2 9e1e5ddad49f91af 9cb50fe942183571 8ab80f0ee44a384f 5f7225c5337aaa33 44065a18b592cbb2 cae02d4ccb05c3ae f3b1b1f1ba5f0fea 17fb34b1212dbf66 9ed0b6bbe904064a 879eda5217001833 bc14708fdb3dfd55 986637c4a57ce089 72a5dd86c5ce7c63 b5ce8d79a748dd1f ea289161f91d6245 | adf7d8a599f4394a 346d80f592f68281 12f560aa7acc4a8c dbabdb51dc1a2015 3c9bf5e800cfd30f 895faf628990ab5f
skiffs 7c040bf93d60d208 ed659763e10a2c41 508998fd55aeafbf ac4e86130d9b9b80 13249b68a8663ef0 9f6fb14daec1d3e3 3da71f2e79658100 cae5cfa7320e63df ffc9a3fd09fc55e 5ebd75e55c899f86 e1682546d1a26364 2f40491dfcca6048 a10dca9d98795f75 b063087061007b8e f9ab6ceaccf2ff57 afce2ed6aee898dc 795f93e76fc9cda8 a347e6811480b90e e2991badfea7086f 81537007691e3d81 29c59e55d1d71aa6 b4aa251e79ce1284 d8e9b7dc3f782c14 7bd94d4a477f81fd 31bde10c8489181e b3f631817707df87 9d9f9f1eec84d6a9 a57e541d04881865 7099f59b1b47fac 5cc469caf0a5f5d8 | 846e53bccf0cf02a a57ac4a3574968f6 cf1117015aea4b3a 459197746245485d 5f500e844398646e c9d297e379d9126d
kites 92d83bf73d0dff0d 5a749c7034e1e6a0 472c3bc2ad83f73a 73ae4bcae47105fb 99bc4fbfa361a173 10ce52c7ab038ae9 d0fa706cadded826 7eb72692c056d257 316d701daff8b6ca 20e685cabe20a857 dcb96e78fbf9a1a0 f4b5b63f8a421092 44ebb4b33d8ce60e ddd941cc83020699 f1a43e6f0ec24e63 13314678e56e4989 af946d3b979de590 a9dda0336b6fa587 6eede194bb25dfa7 574069f3c8217657 80644b5e58a10f07 132266f9301c0b01 e33d5d8b861d7b03 b8e2a8caca75e734 c071bd1d9b4aa87d 9f6c81f7e5d63a78 7738db523ba98ac0 7e068680b43562bc fb4464b5da99f2f1 e20948c3a2a87cbe | 3ec6fcf36efb1f14 727f8a623b727f9d 90ebdc48769f94f4 fc1cdac97b388015 32e96aa2851d3dc7 5f94a2af1a40e86f
)PINS";

/// Frames of the script.
constexpr int frames = 900;

/// A new game's fight against `species` at `level`, flown with the script on a run of its own.
/// @return false, with the reason in `why`, if the game or the fight does not start.
bool flown(const std::string& saves, int species, int level, test::pinned_fight& out,
           std::string& why, int field_of_view = 0) {
    long_ebb_run run(fresh_dir(saves.c_str()));
    if (auto ok = run.start(); !ok) {
        why = ok.message();
        return false;
    }
    if (field_of_view > 0)
        run.preferences->change(
            [&](settings::settings& s) { s.video.field_of_view = field_of_view; });
    games::headless_run walk(*run.session);
    if (!through_the_title(walk) || !press(walk, "key:return") || walk.screen_name() != "talk" ||
        !leave_the_first_talk(walk, *run.session, *run.game)) {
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
    out = test::fly_pinned_fight(walk, watching, frames, {"key:h", "key:r", "key:left_ctrl"});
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

/// The field of view is a view setting: the fight's objects are the same at 60, 90 and 120
/// degrees, as the default's, and only what is drawn differs.
TEST(long_ebb_pins, the_field_of_view_is_only_a_view_setting) {
    SKIP_WITHOUT_LARGE_FILES();
    test::pinned_fight usual, narrow, ninety, wide;
    std::string why;
    ASSERT_TRUE(flown("starspeed_long_ebb_fov_usual", 3, 1, usual, why)) << why;
    ASSERT_TRUE(flown("starspeed_long_ebb_fov_60", 3, 1, narrow, why, 60)) << why;
    ASSERT_TRUE(flown("starspeed_long_ebb_fov_90", 3, 1, ninety, why, 90)) << why;
    ASSERT_TRUE(flown("starspeed_long_ebb_fov_120", 3, 1, wide, why, 120)) << why;
    ASSERT_GT(usual.worlds.size(), 20u);
    EXPECT_NE(usual.worlds[20], 0u);
    EXPECT_EQ(narrow.worlds, usual.worlds);
    EXPECT_EQ(ninety.worlds, usual.worlds);
    EXPECT_EQ(wide.worlds, usual.worlds);
    // (90 is the view the layout has: the same pictures; the others show more or less.)
    EXPECT_EQ(ninety.pictures, usual.pictures);
    EXPECT_NE(narrow.pictures, usual.pictures);
    EXPECT_NE(wide.pictures, usual.pictures);
    EXPECT_NE(narrow.pictures, wide.pictures);
}
