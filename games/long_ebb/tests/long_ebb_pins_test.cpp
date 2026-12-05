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
hammers d31d7d66f9d9206 d2a0313f9ab85307 a839c9c13824d4c4 d15972b5f910c1db 7551dd45d6522ae3 85fa2402bc591e24 93060517269b15a5 41cd4db14fb87e2b 17523f8f66787fb3 f6c4d42454ca1ca7 6c7e0d322aabe874 40f89051eb160625 b120f6659f86efc9 446700669514f89c e029f4ca848209e5 6c0574a2be865a a64ae32bbcf5f7bf eaeeea73d6e923f5 a3c4c77a2d33fb2d 1dfc3180bc7b521d 3e169dcfebbd9346 4b46bfc8513757aa 6e9cf8346acd6935 72b48439c0e0a098 32d0fa47676f2826 c952d6880a6903a5 61e4711759632557 8cde9dc1ceee113c dec36b5de920ddff 784bc3bf55085a7f | 173cbd380239ae8a 161d2646a9102c29 38f5847750dad141 a25a90b082e627c0 35c1a468988187bb acba58cda9813b86
skiffs 46f8fc2dc46f77a 934ba86a3efd0c37 214fd64ab878a693 fe5f2aafa67b7851 6b07ec8e74db2c12 60393c3d009131e9 34f5660e28eac81c 672e4b6cd615d099 21fa517c98819d0d 793372dbc021045b 14ad63a90ada4bcb 820e92b5587f88ae eb5d621609ccc686 bfb78972a3257f73 ea98df10917f00df 89bb5c6d6f5a86ec e9568c77e8398978 fd56ee2c7b99571e de45b267c467a5d7 12bf30dc68285094 8525ef876f0b242e 794b5cd2e6116096 693c13332bba46e7 2ee5859952228f34 8ecf03cfe15e1963 db752ab156677d49 713bdd0c523a5eed cc723e0a89c4f754 f6cc50169efc1606 bfd51aad8a751eaa | 13dc98aa6cf3893 a620456bfb7cf702 b49cc419ccf5c0cd 1c8f6cb6d8b28b82 2ebe526653e6b019 3d42d18e127503dc
kites b517d4551e57762f 828373a4fa7b8366 2f699fcaf463e1d5 bc88a045cd47a17 960a409f2c5de8b3 9fd53625053a01d9 3891e995c2f565dd 81b94d384112f1b4 2fdeb0a314b486ef 552e470f9e28271a dd9462b581d2eb92 55e03e2807dcc195 95471f6fb96da18a aac093db0df1e141 3d4b40e32f6e4755 bc8eed5cb4011290 1db6c8beea49d1a1 9e156632ea658e16 cc6fbadcea055687 208ce79e39ecdd12 877798786dcf8828 2bfddfbfa46294f2 2f19045ea41156bd c2977b2590334ee7 de31eb038c4db93c 9925c8e8d0242938 870c23082bda1bb5 cb4d25057cf48a0d 86e517a7bee82716 6b09a83c19555c5e | c6345eb081215410 5b9433ee7ab6a280 b1118b661d13157f 90dd59d9516e03fb d9d6ca2adf2e26f0 248521c96772975e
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
