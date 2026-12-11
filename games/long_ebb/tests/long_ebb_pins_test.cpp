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
hammers 48093ad2e0ca6cb9 8e6075ce6e2305c2 6f9e3d69b99c4e7a 56510486d54f36db 29d291c200aa16fb 953a702ef63c9f07 193b74c3d12ed475 6e42559a178c309e e5eefcf13d15d9e1 cb7629f473d34508 4560c02dbbf503e5 b7d2fdf8e3268cbd 437eecd583fca84a ef2b6e4f7d752721 3c45dca7aeaa04c1 b8afea17f2c0c82c 3ab9f5dd72c560f 5252f3ec127604ac ea6ab9d6e67f62cd b4fb88cf1aadb795 1a84984b7e3a126e 10fb863040b79f82 bc1d978d8bedc375 906199d6c98d3de1 9766ab4f3a0e1880 7a050ea29010ff83 1ea5d2fad0530b4c 840b5b9f5350609e 9f2403fa14bb065b 6ad2afb453096a83 | 8e40e547f1f97fe6 2b196cdc88d58be9 a40a853bd3205158 ab7e696ad8c287ef cb29d89b9fa5d5da f3c3343be2b5fa3c
skiffs 70c7da3de4311c0e e120dea402649a3c d1479b4bebdf8dcd 6ca40a073932f40e f5adc7cce156ee50 18cb0505996e9888 f4cd85427b751b6c 77480f5e900bc506 700203f2b240f786 b17aec1ef2f88d05 61f4cdc0ff3222fb c06dd42b85b4b1a6 62d4b0bc3d74eafa 83984082a9342109 a088cf852fb15a8 85f40d8c059ce96e b1575546aeee918b ad8d364f6128fa5 754f12b27d81b6de 7ea976f85830c9de cf61e471b74f83ff d39bdb5dcd33d0b b5b20f6ac02f380f cf74b829b712a65b 35ef9c55bc5840d3 893bf20d7c046242 c3edad7317000397 81da1a9d65dd86cb 82d984ae07cb6eb3 fe9ad1a40ac3ece3 | 7bef03e167b57de3 714d083d34d444ab 28499cb5bcac4afc ba1ddd66b068cc3c 247a7d965e48aada c6ef08b864a20b6f
kites 157262f97cfd24e3 77a3c183a10093fa e412223109d1ebf8 efa2960b1ec4c580 d08de1736180c468 76fa4997cab43e23 5078f37017d6ee35 2dc919dec34cb2c6 37010ddbc3155cf1 9814864a11d8e73f 133af9fd182ecd4b 3df91af4f32134f0 a49090361720ce9b 7b8cf39d6bb3fda2 3ce19443d8da68e0 a2eb9df021e011b2 5f1f08bb5d11df0b e2e35523f91b82e7 8c09ee79d612d87d 7db333b5e5ef516d 89133e1c47ce1dc8 5da3a7b469ca46c9 e2a17ec80cdf0b25 698fc0d73f5e3d6a 8c592a14cc0c9298 fdeb1a3bca1df60a ee01c7c673bacedb 1b89c1208197cabe 34e46af9e4aad3fb c05e5375c0a9c0b | 620c76ed0727b57c e85a33edc6a69b58 8bc50b93bbd998d4 fa76c4976c52a3ea 8f34a4c3563b6495 1e2cde701a72267b
)PINS";

/// Frames of the script.
constexpr int frames = 900;

/// A new game's fight against `species` at `level`, flown with the script on a run of its own.
/// @return false, with the reason in `why`, if the game or the fight does not start.
bool flown(const std::string& saves, int species, int level, test::pinned_fight& out,
           std::string& why, int field_of_view = 0, bool at_the_old_speed = false) {
    long_ebb_run run(fresh_dir(saves.c_str()));
    // (The recorded pins are those of the fights at the ships' old speed: `ship_speed_percent` 100.
    // They are taken again when the fast setting is rebalanced. The pictures' hashes were taken
    // again once, for the speed meter's reading to the nearest instead of cut, which moves one picture
    // in each; the objects' hashes did not move.)
    if (at_the_old_speed)
        at_a_ship_speed_of_100(run);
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
    ASSERT_TRUE(flown(std::string("starspeed_long_ebb_pins_") + name + "_a", species, level, first,
                      why, 0, true))
        << why;
    ASSERT_TRUE(flown(std::string("starspeed_long_ebb_pins_") + name + "_b", species, level, second,
                      why, 0, true))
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
