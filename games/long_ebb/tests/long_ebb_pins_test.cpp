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
hammers 9a1ef40b09d99cb4 33611d113d89d3d5 6bbf9a9efb51915e 446d6f2e016a7fc2 eed871aa83b5249e c0fe32325af77c61 12bdcdfac3cf7c04 8976492d1c3e5a1b dbe326902487477 dd36b2b5bfd76f 1ef187d7d3f757b7 74f3d6376d689b01 d8a6c598dfa8ea63 dad59787c5a8ad14 84b85601f37d9b4d b851801c8385b7cd c9dd8a12333af57c 9d16dd1a0e353a73 4dd60a83b6bd5db8 dc583864070db0bb 43edf6b055aabf99 1ba8904790cdab1 cc57b23f6bd6783b 951880376876a6d9 1038c89ea2b390dd 332b021223f56f3 833ad84d04dc5850 d84cb75154b3af08 a78a4f24ec9382df 3494394950af2368 | 96a21bc745b226b1 f15aad9f65506792 c9a519f5981e1fbb f2f555425a8041f3 58c28531628d2ef6 e7f926d4c9b853c9
skiffs c6d257e0af31a474 9f378c165af387e1 619b79420e94d8a a937b110a949b48a 3b946cb4515195c0 1a4db91988737afc b3221702b6166aa8 dbf68c3d1d5aec8a 599a8c4a307b2d22 b7660dca1991fb47 f0e267164fe432e0 477f253f0ffb059c ca2f204f7fa5f0bf a6f7c6306a6f80de 89a4f662cb370f91 276ca1abd3c06d82 8b339580800d790d 9aef12e83f2104cb 5f226145fe6d83ef 2b4930cf3da7ec77 63a97af6f7615350 7b28188e7a807e8d d59c3e57cecdbd76 78d5c36ce6790751 611341abcbb4a927 213523ee8d73bbf5 287e1614c86ad23f fb9d3a08d6da3fbe f6d50e8948754740 ca20281513d0a0bc | 33bb4191b9138bcd d0640a1835beb911 19a914279b20f12 119b31c1036d5d30 ab14c42552d3265c 80ee907fd7bf79b6
kites a78a160c6682adf5 ce7a52b1d9c10780 9b60d0add04740ee 289f011eb315b55 6b72e25511ee4b2 244243a88adaf45d 3db9e6064c6e5f30 375616a01e5d68f5 8cb573de8ceb5c67 617828d0d67609d4 466f9d8b1339050f 2811e893f80005d9 255e13f3142d5e48 e335f0abb5cd8f36 d08a69a021c99ce4 a0fa71756c67c15b 332136f562cd4c59 70f9741402a03c f66b4360182c2f5f a80df51cd9b7aaa0 9275463984a2b33a 8be657c3bb32b96c d7e4eeaa858a8ec0 cb0eccf3eced134a 1ac805d20ed1404c d3bb2e360cf4b7 8bcde0707b98421a e877d97458ef8357 3a14a939353366e2 d77858fc63ea216a | 1d3c398bceebf747 38c74f92e1b407a8 18f596717c025b8c 84f07aa5fd460654 55389017942f8ba7 ee907b299fdd4be5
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
