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
hammers d31d7d66f9d9206 d2a0313f9ab85307 130e7ebe7d253f19 e5b6639e697482ec febab84afac451ba c98e28e3a29241e8 c24b0f0d08903430 b051ede6b41ad3d1 bb636147d161da0 a6f383f928f0392a 421ee4d79331433e 83358b636f2c78f0 584d8342037a576f 5fee420c0bbb9d9e ce1b61e9f35dfdbb f9f7a795ced441 a5f3374583c89d0 a61a214b8b3652fe c90072c2e6fe820b b958d7d0a48441b1 b0752a652ed17e60 ebc25f9a1ced8880 2273e2560106a20a 1705e07c5a9418fc 957cbc116a4c17ac c1c2ab411c9a5ebf bcbfc1e292621010 3da2da34ed4e03f5 ea217b0865b9e48f 9209d8bc8e7579f8 | 173cbd380239ae8a 51ce1d382a34f370 33f8d59b008f9141 43cdf410f512d159 79675852de32378b 1c9924412dff4d70
skiffs 46f8fc2dc46f77a 934ba86a3efd0c37 d1f7cbbd3aee208 9be045aa3efe738f 612be70adc9c40c3 f60670828710d198 3c2dee586d9e4c26 d60a8676c9400d3e db6325fd0d684c67 7bcde10cee5c4d6e b6ceef9889266423 11965be71448a430 a367bf1e68431e4e 4b885b1f6d6fff9e 31e6c7a4ec39ffa6 bda976db92ade34 94c292bd53d00ad7 7200b94da511131d ce8e051894345304 cb60899efc57155 40aac1d3d6abdee3 875519dc4cd8d43a b25855362ad68544 5648f1113842d375 976d0b330eab8567 1b1a35145fa5b236 25e7cb3e0a6416d8 be3fc1d6c90fecf1 c27be0f88b4d8fde 1e3d64e09dde9bfb | 13dc98aa6cf3893 a4bb7772823bc310 8d922ff3cab29dfd 63b0ded94e1db644 b88958aa14ba9825 5b354f039761d208
kites b517d4551e57762f 828373a4fa7b8366 a93c12c2ffb28ccd 2e234841b2baeae6 bb83e64eb285ecd8 2710fa0c3f140ee6 6de3cea281c6b704 eb213a2adfe3554f ef9f4848af26815a 824ff4d77ddd5e37 265ac8d581c56fd3 4a8f2c8718f9bf05 e30228c882270e68 9843f77ae3704ec3 4371d006d3cab3a7 5e33ea98a5c0361b b749a16fadfb3c47 1932cb851b8c6217 5cb43d8e52092083 4701ba665d3fe2d8 3fbdec9c79c59e5e 325572713da47747 5e9cd8f3ebea98fc b087758d6117562e 93488ea92bc63eda 658b673b358d2bf3 1869f42e7bc25d80 c37893bed73088a7 2f3ba5143292b730 2f43fb4aa1bb49f5 | c6345eb081215410 931fd9350bcbaf10 147f7c16c5eca94b c6dbc6ad5bb61b50 146e61dff4fe12c1 89a007e98f933510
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
