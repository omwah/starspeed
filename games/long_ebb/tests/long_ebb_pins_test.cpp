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
hammers d31d7d66f9d9206 d2a0313f9ab85307 f94eda247ffa7ec8 e6286dd2d975cf8c a1186f349e8ac2e4 b0eaf00a2a911060 cafcc199c5a9990b 479066be1cf6dcf2 ef92f7c6a8f232d6 bd3311c0161c0409 c997fe2a72934c41 eafa3a72d37b0fae a7e7f47eae8c5b29 d846af5b22291b61 a422a945ade17a53 8b1f6a7572dfc7ab 3df1a775723fc261 f232f3ec45f8eda3 ea95173527796de5 594f23c0f3fa2fad 102b939fed28b34c f04b76283f136640 af70b39891867c9f 53a4f3f39a74f68b 41543f4caf0ba03c b921b3d37189b445 c1126a14f42aa826 b659bde28f06c82b 7cc954fd6c2e978d 44d95142bb98fa9d | 173cbd380239ae8a b06b4acf7845ef1c 1608b70b1f7caa61 452fa2062dad0547 3905a2d3205e499b bedcf2fd088dab56
skiffs 46f8fc2dc46f77a 934ba86a3efd0c37 5e9d0967f4d38a39 f1eb285e0af84d91 7fea6dd2adc9b40b b05a59134921742f 7ee60c023ff4eaa9 e652028d5634053d b468816a50f3c3a4 2715d09979770536 549b75be735be87d 9c86281dd703945 778d38ef5d033dca fc3a6c5b027106 c1751153db6e7b85 916d35c63a794a73 263e8076ffd71d71 f67ea6d5b1b5165 5c8b3f90a1962730 52cddc9c684eeda3 87637cac01680f1b 691ba15ad085a4c9 e1e9a0e2624bc3f3 bc5f0ebb66efc13a fe1df250f251a2e9 2207ee3bf3d7d28c 1a8f75404986fb1f 182f97fb6bf0869d d9df8363621ca5cf e6b107cd676318a8 | 13dc98aa6cf3893 21e7edf18d451870 8d922ff3cab29dfd 44a8fac21a505778 d85c77f7143ccea4 b47de5c8d7b0a51c
kites b517d4551e57762f 828373a4fa7b8366 29c2d557cf50fb44 ffe0dc8202aae1bc 1ebb0e48d364f072 aabdef2867efd0ec 7aa6c5e8506a34e4 2390c2480f76c9ab f807944c6f1dd67a 7b7a440fde43ec1b 2f7b5c480ce07 63918fde00ab81d9 30aba627e46740f4 ae312e35def3ef93 8767de2cd59b71c4 7d7d2f9c1dba9e7e cc3ff6b120b186cb 84ada6fbed897d81 d437b94a0df477a9 ad16fb1cd4c6162c 2b5fc229d95d5174 af3095e7378dea7 888870e48f829210 472eb2f96bfb660f 8fe6205a5da05de2 68d4a1611a89517b c173846d7cebe6ab f769d4e4a7a90936 c363eb15baedcdfa 64acec65f5a8ccbd | c6345eb081215410 931fd9350bcbaf10 147f7c16c5eca94b c6dbc6ad5bb61b50 146e61dff4fe12c1 89a007e98f933510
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
