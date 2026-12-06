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
hammers d31d7d66f9d9206 d2a0313f9ab85307 5132739780879a9b 2de1d79131e15b67 ceac47778c6f53ab 46909d1ab6d8bea a254e6b24bb41324 1f0da4d3cfec82aa 23806e1cb2905adb 2d35e70e89db34d6 53ab56cf0621b143 7aadea94baf3d3e9 4aad9845b1b25cdb 39f534887e7866b0 4ffc513338948402 1be5ae85ad3165be b67026ff5eb8f661 240646c11246fc4d b8f8b9c03e5d5291 1edcb9154eca0156 b874da20161d3376 bf73387a69170b19 3af9c69d3552629 8b891a8751090b31 5032744b41054ee 55c73f3bcd651e24 6e569235196bb75b d05f77bf3841e18d 16eebbda0c171e66 616356f447ddfd9f | 5255ad5bf525f172 f768e0cc1d9ce793 50d39da0b230aef2 9fe2aee59f0a5102 af8a2092984d2a39 d046cbce79ff9120
skiffs 46f8fc2dc46f77a 934ba86a3efd0c37 b4fcb08896cfcf32 ce172e10906e0227 38e7828b44bd6fbe a53e90f63242a3f8 fa9db6e7b048786c 6a5e402a263018c4 91eaf929c322fc5f ceaf82190f20c605 806ed8aec2882163 162572b636351fd6 a324cadc6cd8d374 87232fe8adc531d8 850f6c906ba33c1a f6b292fbf796cf42 608894938bf1b81b 2b4629cca2579647 bd9dac8b9dc3e7a1 19bd19b5f95e7f07 fb0667188de5140a 5c6ba9c408278e29 e8fa14651346c869 28093d09cfe7020d 7121ac217a804d5d 155648297f216bd7 f5808182490bb8f5 d66840ac1d35e806 a27637fb7bc6dbe3 a5e2c6378f35c967 | ae4a72eb8a266232 77eef95c2b271cf9 943d4ddf7cbc9000 d46c0ba20bb15cdf 94c234c62c05254f 2b1b7cf348fb552e
kites b517d4551e57762f 828373a4fa7b8366 492eee3bfbc131b0 4d381bbd52325b80 3bc4c556a1efa53f e5d3661003a34822 2daf8a12f21ebb5a b4b4fc165b19c228 71d28a6a7b7fceab 42a23a8bbf0fd9f8 33f0f0fe45737d15 c98ba621154be29e 154ddd8a7e72c325 e6163ecfb683dbac 4f8d958e0b7d5c2c 2e0544e152b79383 be7b4901789db19a b83546d4eaffe36d 2056a792cc2e5e68 8942e78e19b5de30 a86d6ebc8175e147 fc3643b74b242c5 506380b3c4279189 7f48cc8fc5ce1bea e1fb9b5777a3102 38a5b98902143bf2 86df99f48b8ec72d fb3a680b3d4d42ec eb8cf28ba08ad2af a379b58827b7940 | 54dc348b354545e4 e4711e6ecd2ad74d fb3dcb0783a5b9d4 4f4fa5e84cbbffb6 27915429f6cc564a 752f83ed67002875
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
