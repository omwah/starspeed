// The hash of a fight's state: equal for equal fights, moved by any field of any live object and by
// the fight's own counters, blind to what is past the live objects.
#include "games/common/combat/fight_hash.h"
#include "games/common/combat/world.h"

#include <cstdint>
#include <gtest/gtest.h>

using namespace starspeed::games::combat;

namespace {

/// A fight of the default shape with three objects in it.
world three_objects() {
    world w{environment{}};
    w.count = 3;
    for (int i = 0; i < 3; ++i) {
        auto& o = w.objects[static_cast<std::size_t>(i)];
        o.model = static_cast<std::uint16_t>(10 + i);
        o.x = static_cast<std::int16_t>(100 * i), o.y = static_cast<std::int16_t>(-50 * i), o.z = 7;
        o.heading = static_cast<std::uint16_t>(0x1000 * i);
        o.speed = static_cast<std::int16_t>(3 * i);
        o.category = i == 0 ? 1 : 5;
        o.owner = static_cast<std::uint8_t>(i == 0 ? 1 : 2);
        o.part_offset = {1, 2, 3};
    }
    return w;
}

} // namespace

TEST(fight_hash, equal_fights_give_equal_hashes_and_the_hash_is_fixed) {
    EXPECT_EQ(hash_of(three_objects()), hash_of(three_objects()));
    // (The hash is a part of what tests pin, so it is the same on every compiler and machine.)
    EXPECT_EQ(hash_of(three_objects()), 0x296dc4f20eadb71dull);
}

TEST(fight_hash, every_field_of_a_live_object_moves_it) {
    const auto base = hash_of(three_objects());
    const auto changed = [&](auto change) {
        auto w = three_objects();
        change(w.objects[2]);
        return hash_of(w) != base;
    };
    EXPECT_TRUE(changed([](object& o) { o.model = 1; }));
    EXPECT_TRUE(changed([](object& o) { o.x = 1; }));
    EXPECT_TRUE(changed([](object& o) { o.y = 1; }));
    EXPECT_TRUE(changed([](object& o) { o.z = 1; }));
    EXPECT_TRUE(changed([](object& o) { o.previous_x = 1; }));
    EXPECT_TRUE(changed([](object& o) { o.previous_y = 1; }));
    EXPECT_TRUE(changed([](object& o) { o.previous_z = 1; }));
    EXPECT_TRUE(changed([](object& o) { o.step = 1; }));
    EXPECT_TRUE(changed([](object& o) { o.heading = 1; }));
    EXPECT_TRUE(changed([](object& o) { o.pitch = 1; }));
    EXPECT_TRUE(changed([](object& o) { o.roll = 1; }));
    EXPECT_TRUE(changed([](object& o) { o.speed = 1; }));
    EXPECT_TRUE(changed([](object& o) { o.want_yaw = 1; }));
    EXPECT_TRUE(changed([](object& o) { o.want_pitch = 1; }));
    EXPECT_TRUE(changed([](object& o) { o.turn_rate = 1; }));
    EXPECT_TRUE(changed([](object& o) { o.top_speed = 1; }));
    EXPECT_TRUE(changed([](object& o) { o.timer = 1; }));
    EXPECT_TRUE(changed([](object& o) { o.cooldown = 1; }));
    EXPECT_TRUE(changed([](object& o) { o.radius = 1; }));
    EXPECT_TRUE(changed([](object& o) { o.damage_taken = 1; }));
    EXPECT_TRUE(changed([](object& o) { o.damage_dealt = 1; }));
    EXPECT_TRUE(changed([](object& o) { o.hull = 1; }));
    EXPECT_TRUE(changed([](object& o) { o.target = 1; }));
    EXPECT_TRUE(changed([](object& o) { o.category = 2; }));
    EXPECT_TRUE(changed([](object& o) { o.owner = 3; }));
    EXPECT_TRUE(changed([](object& o) { o.flag_36 = 1; }));
    EXPECT_TRUE(changed([](object& o) { o.mode = 1; }));
    EXPECT_TRUE(changed([](object& o) { o.light = 1; }));
    EXPECT_TRUE(changed([](object& o) { o.flash = 1; }));
    EXPECT_TRUE(changed([](object& o) { o.weapons = 1; }));
    EXPECT_TRUE(changed([](object& o) { o.kind = 1; }));
    EXPECT_TRUE(changed([](object& o) { o.launch_type = 1; }));
    EXPECT_TRUE(changed([](object& o) { o.grace = 1; }));
    EXPECT_TRUE(changed([](object& o) { o.part_offset[0] = 9; }));
    EXPECT_TRUE(changed([](object& o) { o.part_offset[2] = 9; }));
}

TEST(fight_hash, the_fights_counters_move_it_and_objects_past_the_count_do_not) {
    const auto base = hash_of(three_objects());
    const auto changed = [&](auto change) {
        auto w = three_objects();
        change(w);
        return hash_of(w) != base;
    };
    EXPECT_TRUE(changed([](world& w) { w.count = 2; }));
    EXPECT_TRUE(changed([](world& w) { w.phase = 0; }));
    EXPECT_TRUE(changed([](world& w) { w.viewpoint = 2; }));
    EXPECT_TRUE(changed([](world& w) { w.score = 5; }));
    EXPECT_TRUE(changed([](world& w) { w.bumped_by = 2; }));
    EXPECT_TRUE(changed([](world& w) { w.bumped_frames = 2; }));
    EXPECT_TRUE(changed([](world& w) { w.bump_rest = 2; }));
    EXPECT_TRUE(changed([](world& w) { w.bounce.frames = 2; }));
    EXPECT_TRUE(changed([](world& w) { w.bounce.step[1] = 2; }));
    EXPECT_TRUE(changed([](world& w) { w.bounce.fall[2] = 2; }));
    EXPECT_FALSE(changed([](world& w) { w.objects[3].x = 99; })) << "a free place is not the fight";
}
