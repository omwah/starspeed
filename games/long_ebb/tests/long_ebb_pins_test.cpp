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
hammers d31d7d66f9d9206 d2a0313f9ab85307 5132739780879a9b 2de1d79131e15b67 ceac47778c6f53ab 46909d1ab6d8bea a254e6b24bb41324 1f0da4d3cfec82aa 23806e1cb2905adb 2d35e70e89db34d6 53ab56cf0621b143 b1b9c206b9a0b703 c631923fb496f1e4 c65f795073ff67c6 6ade0bb0d9cd8faf bf8b63688b3c1e5b 3d2dc10a228def34 e87e6a1b84e73cc2 bec2cb8424c12bec d53947d48a7c96e9 176edf88f1044d6d e157acfb8b58df94 69d211bf5ab6091 36eafeb4d08f4f9f ab8915f41cbfda08 ba26e7de52f573d3 8a4d671f67cd7de2 fbf8b748ff5b5c93 32b8efdccf5b15af cafc0ccf3ea7a5e | 5255ad5bf525f172 a57a6c1157a3335a 50d39da0b230aef2 c2ae29a11a6f4545 2412148d8c577b29 877268ac489ef830
skiffs 46f8fc2dc46f77a 934ba86a3efd0c37 b4fcb08896cfcf32 ce172e10906e0227 38e7828b44bd6fbe a53e90f63242a3f8 fa9db6e7b048786c 6a5e402a263018c4 91eaf929c322fc5f ceaf82190f20c605 806ed8aec2882163 e8e41c2003bf748a df2141d4f4469cb5 d68ba357b0408cea eb6f910d14293b6c c30b99c251e45826 bf68625f741881a1 2591372afc5712ef 730ed46a682f8e8f 8511be51ba5c56b6 113873dff3a9811b ef1be82f505baeb6 cf05430f0bef3450 cb1e8a72aa501095 af27ca782f57f998 eb4b29a070e2e699 43569ce30c9e4ed9 369db97697c449de 5a9066d27690c70c 3979687351f26112 | ae4a72eb8a266232 d33cc58959185f36 943d4ddf7cbc9000 2b5d4fd527482739 95c31255497faf14 8d9feadc94b1ee6e
kites b517d4551e57762f 828373a4fa7b8366 492eee3bfbc131b0 4d381bbd52325b80 3bc4c556a1efa53f e5d3661003a34822 2daf8a12f21ebb5a b4b4fc165b19c228 71d28a6a7b7fceab 42a23a8bbf0fd9f8 33f0f0fe45737d15 e49e622132e73d79 db3a572377a0065 99daec42d1a00f5e a06dd67cfcaac161 64dba5a61083c7f 8d67e58c750df2a1 b4593acbbc0a9c1f 797866e33632384f 8d4e557a9decfc89 ae5dcc0de65b954a 9e112281b5248d8a e5ac3040ae135d94 100484fd8248a780 431ba52205ade9d6 111ca124a07292ce c7dc0bed61360773 343d7b58d6fa03a 284c4afcb3542e1e 9117484aba5189ac | 54dc348b354545e4 e4711e6ecd2ad74d fb3dcb0783a5b9d4 8f0e2ff119cafd10 ee8478206bdeef52 c626379016693447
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
