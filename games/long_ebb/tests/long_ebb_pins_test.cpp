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
hammers 3567e1c54f411dfd e9b17b6d276f76e0 3353d197ed31516a 1f11b5027c1cc372 c48e43bb66db96ec d2471bbdfd5fb4ef 41345d83360111c4 310715f848177b44 20c79b1701a3566f 50ca5e07396a3be0 3787f16e068ce70 1ba334dbcae399f5 2dceb66db1da95fb 520c6453b6264163 7e6901062734f23d c27ec90c7875dcdb 38fd4e45449d440f f1e724067f452414 bc0e9b53710734c3 a50eab7c365c79a1 7eee39c7391bb4e3 4d66de89fcca460 d668bb09ccea9a60 29e3bc4f70dbbe55 bb5ce2c345380457 edf01f11783f94d9 1c8593caeb88718 352618f5cb70d205 a1bcacba0ad6e23b 80dcfa5fc1391dea | 253a1a252608291a 79e20c189a3cd7ca 9de9c5edf41fbab0 5b76e3af1d485282 4fddcd1d979f48cf 63962531686edd9a
skiffs 9afce16a0ecddba4 837adedcaed9e4db 8f7c947dcac6d73f 4b4e91a3d46039d0 9e576185353c7533 1e9e12e0e5bd7b8c 94a40e109ab4565d 763462738c955c2c 880a0e42b6fde8f0 5864fe770f3e2875 7c43d13dfb61b5d1 147cdf17a8aaa02d d419df62bc95668 4ea52683e5b4058a d34b4f9e7f3e88d 3de453a073ee171b a1bc594955abd993 13efcdcbbc33ed73 ae14addb7e5e792b 8df722241415fbfa 4ef808da97c5e891 51c566120b73d08 345d57d71b28f787 48069def750eec0d a8f2fd1e16058e94 3966bb107d1d91a0 f2602899e5b2db47 6e82837954179f55 7402943ffda6337f 74de6a443ce7fc68 | 6eadf6f5ddd8105d 7e4da33342f33fc4 bfb9a789622b4220 754ed87d984fcc20 84c41ce99cf1a9c8 49748080f720e08a
kites a78a160c6682adf5 ce7a52b1d9c10780 9b60d0add04740ee 289f011eb315b55 6b72e25511ee4b2 244243a88adaf45d 3db9e6064c6e5f30 375616a01e5d68f5 8cb573de8ceb5c67 617828d0d67609d4 466f9d8b1339050f 2811e893f80005d9 255e13f3142d5e48 e335f0abb5cd8f36 d08a69a021c99ce4 a0fa71756c67c15b 332136f562cd4c59 70f9741402a03c f66b4360182c2f5f a80df51cd9b7aaa0 9275463984a2b33a 8be657c3bb32b96c d7e4eeaa858a8ec0 cb0eccf3eced134a 1ac805d20ed1404c d3bb2e360cf4b7 8bcde0707b98421a e877d97458ef8357 3a14a939353366e2 d77858fc63ea216a | c3567de2ad72d1df 58bed719b4d2d060 18f596717c025b8c 5e4f79bb5e18f6bc 29654f20e216a42f cdc5393d9fab4e85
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
