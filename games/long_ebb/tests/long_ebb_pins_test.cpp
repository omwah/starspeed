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
hammers d31d7d66f9d9206 d2a0313f9ab85307 86637a9ec2e63377 a058a257122ab4ed 473186c11c46ef24 12f55e02ddd6cbe f9a52fe19d2f0d4c 377837d2040530ea 8294150d17c666a0 1065c418ec1305f9 f487cbd6e117df96 478e0936ae3fb49 b4b333a045b22c21 d8b030c538bdf73c 6811d698f3b0f4d4 fa5ead73dd9e0412 532b68c7aa7f8f09 9a72bf620d7a78d f929e3e9d59f5b37 c64a7e75ae6d15db 362ebcbf24f75da8 23fdd7c8eac6bcf0 e3e268d7cb6171ce d02b407fe1e0842e 6de5ce566eb81822 5481bd070f72ce70 e797d734de04f887 15c4c0a3a946d99 7c7e05a8c5032fe1 1ce3aa0ce771601d | 173cbd380239ae8a d16601f9fd520b85 f5c8c3fdf7c8aee1 38bad02be6826609 7a6ef13309eb3445 75e95bbe89c16662
skiffs 46f8fc2dc46f77a 934ba86a3efd0c37 2fe599a3728b603b 348301e9fd85424b 8ee0ad11e24d14c9 939fe534d6d4c50c bee3b5fe36f015c2 8c830c0fdfca98d6 75de6cdfe0da8820 3f518d2c5deb3a08 c1265247c1bdd006 8a682e3da2669af5 c135e76d657d0167 e95b5856a790b6ca 773ccd8b6807aed3 8c2137736651eaa6 25afa49a8bcadba0 596b3ea436eed79b cdebfe3bc64fbbaa 10aa957da2112f1c 13f6faa0e2c02db9 39a72a5abd585bb4 215b198f7c3074df d311ab1f604a7443 3daa001d8c5a9006 2a413385b3ced316 85987e79a917f45e 6976af51be1bf80d 2fcf034705345880 f1af1e55feaf5f2c | 13dc98aa6cf3893 29728e072b343472 33162e032ecd9f95 431d16e2da58a090 c3d34f494beeb1b0 27f3e041485f3935
kites b517d4551e57762f 828373a4fa7b8366 eff6ee5210d29899 866a532eded173e7 8143a73c5d6bbdf4 9fb21449fff1334c 433198c6d50bb818 ea5890004d66de96 97779c7692b7a6f1 2a530111eb940b7e 9fc0d5b4530c555a daa8c4e3e2c51730 d471a80321a9edb3 e64e8b85444d9755 8da3d40754f47204 f49de991ea09040e 1aa51c855371983d c4959103eaa37b04 782efcb3063ed788 e07c303e75fa7e36 21533195477078e0 5afc3256bc4c284b de0f0cdc97e64007 a9fa9621d68a6648 5da1a7fee053bd83 9ad1c072c1793172 dee569167aa2d153 9139bd75209fe23e 8ddf131459bf6a54 4fbef362e7cb50dd | c6345eb081215410 bf6337a79b781f94 876dbf780867d4a5 bc4fabc1682879b9 b38c3e3a5584d072 6830f134ad2aa6be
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
