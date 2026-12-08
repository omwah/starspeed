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
hammers 9a1ef40b09d99cb4 33611d113d89d3d5 4697934d3f67dba2 8f297d245fd77e17 219de6c77073cb94 8a134438cf993fa4 d36b1f92c5a76c2d 5d67efbeb3287f11 1c22916bd6969 24b0f603166b92d1 7dfd5ab388a76bdf b4866bb7788e58c1 6802e24dc9bd348f 1d706e150b82fa66 f84395e343eb6f7f 6752ca6e58fcbbe1 1440d35b33dd22da 677f1512fc12a84e c67817c7862e0e37 3de9f19e2748c28c 6a6bd1b3240b6256 f9153a52c83c5081 991c5aead5026a3a bf144e83560d381e 791fe83f514f1125 982284125311a7ce 4b528575cf5ce346 2156eeef6722f5b8 7826869cf8d7e19a e7b50adeaa2fd6a8 | 5e22ad7097ae7726 622c9492bd2bb981 161da5b1b3a4afe4 91e5e46a0fc924c2 734e40d1c6d0208d ff23c6a69b98181c
skiffs c6d257e0af31a474 9f378c165af387e1 662b610286efb73f 56a356977b1d8fc0 6cd413e7ba1ca5cb fd905b8eac39a159 d57d33e51426a901 a189cdd3d4cdb201 8d92acfe5bef3714 149249117c177143 3adeb2c5782336ca 6f8420314c5443be 88cf5a1a41fab2ed cc05df7ee3ac6399 a485beeda72a6331 da6b57b3521447c2 44d74ce28fcaebf0 a4205b13aa5604d0 cb2656b140a6852a e25cc4298d0a5337 1c537c80ccba9f10 4c7d020c017529c5 868e54e10a77a6ad 53c1018e6b3b6ad2 8054d2f2c92dbb05 8adb05c47620592f e748857f5ab827a8 9dae3e54becdb42f 3d26386109cb5207 d1a5259e023000d2 | 76bbac9da6e1cfaa ef54a01870ae1c60 bfc916ad588efb8a 8a9e97d90b9c1ded 99e9e33f8fd9dab0 5b1da6cafa4a7346
kites a78a160c6682adf5 ce7a52b1d9c10780 2df87cb6eefd52fe eb63f17972eea6a3 76f7cc95f80e1e13 2d6174428c0240cd 525362cf699f587 dbe177d5809553ea 91b4bfc43fe81afd e8035c06578f9a1b 77e49d189bfa7662 9aff66f6eb5b2d8c 47be94d0d3e2ae20 8bd4a3e881c3e07a 8fc7ad6d158df1b d23260416d148666 d0495ca7b7787bce 89dcd1eed753d032 91e75074cce5eb05 9922028b2129e037 5917731971df6bca 7aa159527b32dade e469650cf3b6bb59 821fc8c5e2656bc2 f90a60a4f6dc4dc4 8870a7309b0b27c0 4f8fb507f61b5ae7 4684638b6ae6e2e6 338ccfce67f3c609 ef81154debeda0de | ec3a5d691a6d3340 4719eabc162041ea cb92d69f49be6464 abe1d036556d98b9 655ef777284530c0 8b11af430cbe7793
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
