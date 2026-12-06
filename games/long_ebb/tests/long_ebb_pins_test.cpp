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
hammers d31d7d66f9d9206 d2a0313f9ab85307 130e7ebe7d253f19 e5b6639e697482ec febab84afac451ba c98e28e3a29241e8 c24b0f0d08903430 b051ede6b41ad3d1 bb636147d161da0 a6f383f928f0392a ee9d20d8ed986d2a cbfacbf4601ed319 93502682c98f25e4 7aa8612c730cd492 c1397a1ccafbe97 de98843171e5c932 ae4a84af65d447cc 53f1d792d33af447 a0c678cfd5cd6909 dfb36a2e4999187a 911fac90687fd5eb b64baeb9fe2d323f 11cb2e9e05a33f09 bc3c63121b00e352 1ee8fb622222c0c 87ef3651a0a509ba d48b699a214921b7 35225123512de03f dddb707ea9c780a9 760ab949cf584925 | 173cbd380239ae8a 51ce1d382a34f370 913c280ce07d29a1 517aad0827b552e5 235671abfd954593 f832128310044bd4
skiffs 46f8fc2dc46f77a 934ba86a3efd0c37 d1f7cbbd3aee208 9be045aa3efe738f 612be70adc9c40c3 c677b940edb57b4a 93688cc6af11a22e caf21a79d54cd3ab 8bddf953391542a 3e5a205790158b9 a7ce752a927647cf 5e8312aac18e3a02 a006f2f1defba36c 46be90eb2be668d6 566da8739773e9 8c9b0f7c89f364b9 2b69aef6e5cca1b7 3bb7115e7d0651ea ae9427b38fe727f 346f427a70a3079b a5527641b62ceeda 3ed51ebb0869eccf a824d065124d17ee b719087b4e040162 d84ec9b2a63f164b 145cc5633af39192 2b9bd1e40002e75b 11f690d23659297b cdbd8433d2d9a456 e5fc5ca508f35d59 | 64507c7f6b822b86 43e6112bbd41875e dc01c4979e206220 f6477aed8f599807 4dc95b76057b9f68 9980845e36b5c08a
kites b517d4551e57762f 828373a4fa7b8366 a93c12c2ffb28ccd 2e234841b2baeae6 bb83e64eb285ecd8 2710fa0c3f140ee6 6de3cea281c6b704 eb213a2adfe3554f ef9f4848af26815a 824ff4d77ddd5e37 c9d82f37becf2c24 2f9444ac0eb5ba2c c031cf78dc50f563 f189086aca3d7b93 9690cbc10f36f068 5740241256777d20 65cad2afe04d5033 6c00606b674a160d ee3033c73be10f9d 134cbf0c8ba01b08 327d2fffc4f79ba0 24c6b0420cc5da5c 6e109638629d38f6 ce6ac96740261c25 b206d0728ea397d6 1e1e3a236b35fb17 645ae965b9cca112 8549b62ff812ac7f bd2655bced6fa77 92d6bc81497100e1 | c6345eb081215410 931fd9350bcbaf10 24700b5e1cbb439c 4d6948c27b75140d 75c50a2d17cd0fd0 59ccceca44cd76f7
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
