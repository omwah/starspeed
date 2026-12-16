// The model a launched craft is drawn as and tested with: a kind of craft that names its model has
// it (and so its hit boxes); one that does not has the fight's own choice, as before.
#include "games/common/combat/wide/contact.h"
#include "games/common/combat/wide/wide_world.h"

#include <array>
#include <cstdint>
#include <gtest/gtest.h>
#include <vector>

using namespace starspeed;
using namespace starspeed::games;
using namespace starspeed::games::combat;
namespace wide = starspeed::games::combat::wide;

namespace {

/// A maul (type 0, unguided, damage), a gnat (type 1, homing, damage) and a hornet (type 2, no
/// damage).
std::vector<std::uint8_t> weapon_table() {
    return {0x90,          0x01, 100, 0, 0, 0, /*parts*/ 0, 0, 2, 0, /*guidance*/ 0, 1, 0, 0,
            /*speed*/ 250, 255,  150, 0};
}

hit_box box_of(int x, int y, int z, int dx, int dy, int dz) {
    hit_box b;
    b.x = static_cast<std::int16_t>(x), b.y = static_cast<std::int16_t>(y),
    b.z = static_cast<std::int16_t>(z);
    b.dx = static_cast<std::int16_t>(dx), b.dy = static_cast<std::int16_t>(dy),
    b.dz = static_cast<std::int16_t>(dz);
    return b;
}

/// The player's side's models: 2 a small missile, 14 a maul that reaches much further, 15 a gnat of
/// another size.
hit_boxes::lists lists_for_the_test() {
    hit_boxes::lists lists;
    lists.player.assign(17, {});
    lists.player[0] = {box_of(-10, -30, -10, 20, 60, 20)};
    lists.player[2] = {box_of(-10, -10, -10, 20, 20, 20)};
    lists.player[14] = {box_of(-30, -60, -30, 60, 120, 60)};
    lists.player[15] = {box_of(-20, -30, -20, 40, 60, 40)};
    lists.species.assign(3, {});
    return lists;
}

struct rig {
    weapon_stats weapons{weapon_table()};
    hit_boxes boxes;
    core::msc_lcg rng{1};
    environment env;
    rig()
        : boxes(lists_for_the_test()),
          env{nullptr, nullptr, &boxes, &rng, 2, 4, 4, &weapons, false, {}, {}, {}} {
        env.shape.objects = 64;
    }
    rig(const rig&) = delete;
    rig& operator=(const rig&) = delete;
};

struct arena {
    rig r;
    wide::wide_world w;
    arena() : w(r.env, fight_world{}) {
        wide::spawn_player(w);
        w.bodies[0].at = {0, 0, 0};
    }
    wide::body& at(int i) { return w.bodies[static_cast<std::size_t>(i)]; }
};

} // namespace

TEST(wide_launch_model, a_kind_that_names_a_model_is_launched_as_it) {
    arena a;
    a.r.weapons.model = {14, 15, -1};
    const int maul = a.w.launch_missile(0, -1);
    const int gnat = a.w.launch_missile(1, -1);
    const int hornet = a.w.launch_missile(2, -1);
    ASSERT_GE(maul, 2);
    ASSERT_GE(gnat, 2);
    ASSERT_GE(hornet, 2);
    EXPECT_EQ(a.at(maul).model, 14);
    EXPECT_EQ(a.at(gnat).model, 15);
    EXPECT_EQ(a.at(hornet).model, 0) << "a kind without a model has the fight's choice";
    // Only the model changes: the craft is the armed missile it was.
    EXPECT_EQ(a.at(maul).state(), 0x102);
    EXPECT_EQ(a.at(gnat).state(), 0x102);
    EXPECT_EQ(a.at(hornet).state(), 0x103);
}

TEST(wide_launch_model, a_pack_without_the_key_launches_the_models_it_did) {
    arena a;
    const int maul = a.w.launch_missile(0, -1);
    const int gnat = a.w.launch_missile(1, -1);
    const int hornet = a.w.launch_missile(2, -1);
    ASSERT_GE(hornet, 2);
    EXPECT_EQ(a.at(maul).model, 2);
    EXPECT_EQ(a.at(gnat).model, 2);
    EXPECT_EQ(a.at(hornet).model, 0);
    // The same as a table that says -1 outright, to the hash.
    arena b;
    b.r.weapons.model = {-1, -1, -1};
    b.w.launch_missile(0, -1), b.w.launch_missile(1, -1), b.w.launch_missile(2, -1);
    EXPECT_EQ(a.w.hash(), b.w.hash());
}

TEST(wide_launch_model, a_launched_craft_is_tested_with_the_boxes_of_its_model) {
    arena named, plain;
    named.r.weapons.model = {14, 15, -1};
    const int maul = named.w.launch_missile(0, -1);
    const int missile = plain.w.launch_missile(0, -1);
    ASSERT_GE(maul, 2);
    ASSERT_GE(missile, 2);
    // (The same radius, so that only the model's boxes tell them apart.)
    ASSERT_EQ(named.at(maul).radius, plain.at(missile).radius);
    const auto& big = named.w.shape_of_body(maul);
    const auto& small = plain.w.shape_of_body(missile);
    EXPECT_GT(big.bound, small.bound) << "the maul's boxes are the ones in contact";
}
