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
hammers d31d7d66f9d9206 d2a0313f9ab85307 a839c9c13824d4c4 d15972b5f910c1db 7551dd45d6522ae3 85fa2402bc591e24 93060517269b15a5 41cd4db14fb87e2b 17523f8f66787fb3 f6c4d42454ca1ca7 6c7e0d322aabe874 40f89051eb160625 b120f6659f86efc9 446700669514f89c e029f4ca848209e5 6c0574a2be865a 53c875f7dd4b2a86 3ae7979566c629d1 7497959f6ccb1b7 463274d61fcab413 913ac17feae2b274 73e1596f7e10db2a ecbb56b60819b3e9 afcb9e691a4cc827 3118d4406bb9ab48 38fc245b1bb36f71 a28bc7df8abbacda 4806a3b51e3a2552 ad7155501126eca5 d626695a994d9975 | 173cbd380239ae8a 161d2646a9102c29 38f5847750dad141 a25a90b082e627c0 2e3d356a29ba9f62 206e2ae804e2d6cc
skiffs 46f8fc2dc46f77a 934ba86a3efd0c37 214fd64ab878a693 fe5f2aafa67b7851 6b07ec8e74db2c12 399135871d8643a5 750ee032a4307b15 7304b5f52a706b88 34311072b58981ec c51ddcd1a8025b6f 740958f846061771 2114b6d5d5393b33 86402fc8fb2aac13 3577f708f192c562 1afc87389028aed5 d0fb4f39e795929c e34133fefee1ec38 8428eee20e2afd2c 1032bd621bba3f2d 8f0268f17323466c f6da6ec0995cf976 d2478115485254ce d7450ad4d4e32f8b 5a0dd8d73840c3de 8ff7a146492dc39f a49a273b12769c97 71cb3f4ba2d353f6 dd8bdfdfc2e6ecdb 90521ac87648290f 4f4750dde22fe8d8 | 13dc98aa6cf3893 897a4ff068fd1342 ee47cfd16563c0d5 3340f2d86400711f 7bb0cf7b6d4eb86c 2562f7b095c07f72
kites b517d4551e57762f 828373a4fa7b8366 2f699fcaf463e1d5 bc88a045cd47a17 960a409f2c5de8b3 9fd53625053a01d9 3891e995c2f565dd 81b94d384112f1b4 2fdeb0a314b486ef 552e470f9e28271a dd9462b581d2eb92 55e03e2807dcc195 95471f6fb96da18a aac093db0df1e141 3d4b40e32f6e4755 bc8eed5cb4011290 1db6c8beea49d1a1 9e156632ea658e16 cc6fbadcea055687 208ce79e39ecdd12 877798786dcf8828 2bfddfbfa46294f2 2f19045ea41156bd c2977b2590334ee7 de31eb038c4db93c 9925c8e8d0242938 870c23082bda1bb5 cb4d25057cf48a0d 86e517a7bee82716 444a78870e60c170 | c6345eb081215410 5b9433ee7ab6a280 b1118b661d13157f 90dd59d9516e03fb d9d6ca2adf2e26f0 248521c96772975e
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
