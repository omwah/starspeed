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
hammers 9a1ef40b09d99cb4 33611d113d89d3d5 6bbf9a9efb51915e 446d6f2e016a7fc2 eed871aa83b5249e 454e9d217496a831 dd54ac01722d4174 d79cd3c1b6f3806b 6f173b4e8aa1d5c7 8602867dcc3ba900 27c3ed55e38ee9c0 89925b9688b5fc6e 1af76c5e43ea3c6c 497e2ed66c2fbd0f 365c4a385ac4f50e 37bda5e0bf23a204 7a73a426374e8907 15a912e7b4c383b9 2e7b62aab1cce65e a4d2b9e48c8b839c ab53ceff67a63d42 95c89043b6f44de1 cb36dfd1fcb50413 f948902a270bfca0 d9ed865ace6b17c6 af188a57d21cf5fc d8ab4082795e516 80d0bd5a2686a9e 4d87f0d40fde3b87 1093889833a70ce3 | fd954557b7a6124e 65001f83ff1d1047 e88f206d6e9e95d1 daca22080ff8accd 69a4db252dc77e36 c99837734a7b9032
skiffs c6d257e0af31a474 9f378c165af387e1 619b79420e94d8a a937b110a949b48a 3b946cb4515195c0 1a4db91988737afc b3221702b6166aa8 75fb2c2d8cffec69 a0a371278ae59195 674d14f79bc4cc94 677a6a674ce39e7f 4972338564f2e5cf 79316c900a85b738 e091a7c2df078871 f90773c969602a32 c77f36236f876ba3 f789274d0df320c9 25ed9c6153a4b9c8 f36e8de04b423bd4 814b9fc8524ba4fa 1162a2c976214474 48a6681afcf3e4e8 5ff71970b4990838 8880e25348fa1e4a f08e70c04e25dbbf 1b18b1790eb46405 4460669169e26f3 9b587e33cd39e20 2195337e301f2d9 9b5be22ac6152fb8 | 46fa5d033cb61b7a 17e02ea0baf10b20 9fc539c04257d1a8 b7f226b642043dfd a8b3d94c25429887 af73cfbadee3452c
kites a78a160c6682adf5 ce7a52b1d9c10780 9b60d0add04740ee 289f011eb315b55 6b72e25511ee4b2 244243a88adaf45d 3db9e6064c6e5f30 375616a01e5d68f5 8cb573de8ceb5c67 617828d0d67609d4 466f9d8b1339050f 2811e893f80005d9 255e13f3142d5e48 e335f0abb5cd8f36 d08a69a021c99ce4 a0fa71756c67c15b 332136f562cd4c59 70f9741402a03c f66b4360182c2f5f a80df51cd9b7aaa0 9275463984a2b33a 8be657c3bb32b96c d7e4eeaa858a8ec0 cb0eccf3eced134a 1ac805d20ed1404c d3bb2e360cf4b7 8bcde0707b98421a e877d97458ef8357 3a14a939353366e2 d77858fc63ea216a | 38da9e6300c75d10 bdac6b046bc0d36f 18f596717c025b8c 3145c04805e78eeb 5014a735d1108c40 266e097d91174a82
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
