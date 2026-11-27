#include "input/input.h"

#include <gtest/gtest.h>

using namespace starspeed::input;

namespace {
input_event key(const char* code, bool down) {
    return {input_event::kind::button, code, down, 0, 0};
}
} // namespace

TEST(input_state, tracks_level_and_edges) {
    bindings b;
    b.set("fire", {"key:space", "pad:south"});
    input_state in(b);
    EXPECT_FALSE(in.down("fire"));
    in.handle(key("key:space", true));
    EXPECT_TRUE(in.down("fire"));
    EXPECT_TRUE(in.pressed("fire"));
    in.end_tick();
    EXPECT_TRUE(in.down("fire"));
    EXPECT_FALSE(in.pressed("fire"));
    in.handle(key("key:space", false));
    EXPECT_FALSE(in.down("fire"));
    EXPECT_TRUE(in.released("fire"));
    in.end_tick();
    EXPECT_FALSE(in.released("fire"));
}

TEST(input_state, action_stays_down_while_any_binding_is_held) {
    bindings b;
    b.set("fire", {"key:space", "pad:south"});
    input_state in(b);
    in.handle(key("key:space", true));
    in.handle(key("pad:south", true)); // second source: no new press
    in.end_tick();
    in.handle(key("key:space", false));
    EXPECT_TRUE(in.down("fire"));
    EXPECT_FALSE(in.released("fire"));
    in.handle(key("pad:south", false));
    EXPECT_FALSE(in.down("fire"));
    EXPECT_TRUE(in.released("fire"));
}

TEST(input_state, a_press_within_one_tick_is_not_lost) {
    bindings b;
    b.set("fire", {"key:space"});
    input_state in(b);
    in.handle(key("key:space", true));
    in.handle(key("key:space", false));
    EXPECT_TRUE(in.pressed("fire"));
    EXPECT_TRUE(in.released("fire"));
    EXPECT_FALSE(in.down("fire"));
}

TEST(input_state, a_held_keys_repeat_is_not_a_press) {
    bindings b;
    b.set("left", {"key:left"});
    input_state in(b);
    in.handle({input_event::kind::button, "key:left", true, 0, 0, true});
    EXPECT_FALSE(in.repeated("left")) << "nothing is held";
    EXPECT_FALSE(in.down("left"));
    in.handle(key("key:left", true));
    EXPECT_FALSE(in.repeated("left"));
    in.end_tick();
    in.handle({input_event::kind::button, "key:left", true, 0, 0, true});
    EXPECT_TRUE(in.repeated("left"));
    EXPECT_FALSE(in.pressed("left"));
    EXPECT_FALSE(in.code_pressed("key:left"));
    in.end_tick();
    EXPECT_FALSE(in.repeated("left"));
    EXPECT_TRUE(in.down("left"));
}

TEST(input_state, one_code_may_drive_several_actions) {
    bindings b;
    b.set("select", {"key:return"});
    b.set("confirm", {"key:return"});
    input_state in(b);
    in.handle(key("key:return", true));
    EXPECT_TRUE(in.pressed("select"));
    EXPECT_TRUE(in.pressed("confirm"));
}

TEST(input_state, measures_pointer_motion_per_tick) {
    bindings b;
    input_state in(b);
    in.handle({input_event::kind::pointer, "", false, 100, 50});
    EXPECT_EQ(in.pointer_dx(), 0) << "the first position is not a move";
    in.handle({input_event::kind::pointer, "", false, 103, 48});
    in.handle({input_event::kind::pointer, "", false, 104, 50});
    EXPECT_EQ(in.pointer_dx(), 4);
    EXPECT_EQ(in.pointer_dy(), 0);
    in.end_tick();
    EXPECT_EQ(in.pointer_dx(), 0);
}

TEST(input_state, tracks_the_pointer) {
    bindings b;
    input_state in(b);
    in.handle({input_event::kind::pointer, "", false, 100, 50});
    EXPECT_EQ(in.pointer_x(), 100);
    EXPECT_EQ(in.pointer_y(), 50);
}

TEST(bindings, add_and_override) {
    bindings b;
    b.add("fire", "key:space");
    b.add("fire", "key:space");
    b.add("fire", "pad:south");
    EXPECT_EQ(b.codes("fire").size(), 2u);
    b.set("thrust", {"key:up"});
    bindings o;
    o.set("fire", {"mouse:left"});
    b.apply_overrides(o);
    EXPECT_EQ(b.codes("fire"), std::vector<input_code>{"mouse:left"});
    EXPECT_EQ(b.codes("thrust"), std::vector<input_code>{"key:up"});
    EXPECT_TRUE(b.codes("unknown").empty());
}

TEST(input_stick, a_pushed_stick_steps_the_pointer_by_the_originals_table) {
    // inside the dead zone nothing moves; then 1, 4, 8 and 32 pixels, either way
    for (const int d : {0, 15, -15}) EXPECT_EQ(stick_step(d), 0) << d;
    for (const int d : {16, 39}) EXPECT_EQ(stick_step(d), 1) << d;
    for (const int d : {-16, -39}) EXPECT_EQ(stick_step(d), -1) << d;
    for (const int d : {40, 69}) EXPECT_EQ(stick_step(d), 4) << d;
    for (const int d : {70, 99}) EXPECT_EQ(stick_step(d), 8) << d;
    for (const int d : {100, 127}) EXPECT_EQ(stick_step(d), 32) << d;
    for (const int d : {-70, -99}) EXPECT_EQ(stick_step(d), -8) << d;
    for (const int d : {-100, -128}) EXPECT_EQ(stick_step(d), -32) << d;
}

TEST(input_stick, a_stick_moves_the_pointer_each_tick_and_keeps_it_on_the_screen) {
    bindings b;
    input_state in(b);
    in.handle({input_event::kind::pointer, {}, false, 100, 100});
    in.end_tick();
    in.handle({input_event::kind::stick, {}, false, 50, -127});   // right 4, up 32
    in.end_tick();
    EXPECT_EQ(in.pointer_x(), 104);
    EXPECT_EQ(in.pointer_y(), 68);
    EXPECT_EQ(in.pointer_dx(), 4);
    EXPECT_EQ(in.pointer_dy(), -32);
    in.end_tick();
    in.end_tick();
    in.end_tick();
    EXPECT_EQ(in.pointer_y(), 0);   // (stopped at the edge)
    in.handle({input_event::kind::stick, {}, false, 0, 0});
    in.end_tick();
    in.end_tick();
    EXPECT_EQ(in.pointer_dx(), 0);
}

TEST(input_stick, the_sticks_share_of_the_pointers_movement_is_known) {
    starspeed::input::bindings b;
    starspeed::input::input_state in(b);
    in.handle({starspeed::input::input_event::kind::stick, "", false, 127, 0});
    in.end_tick();
    EXPECT_EQ(in.stick_x(), 127);
    EXPECT_EQ(in.stick_pointer_dx(), in.pointer_dx());
    EXPECT_GT(in.pointer_dx(), 0);
    in.handle({starspeed::input::input_event::kind::stick, "", false, 0, 0});
    in.end_tick();
    in.end_tick();
    EXPECT_EQ(in.stick_pointer_dx(), 0);
}

TEST(input_state, a_key_held_when_the_screen_changes_counts_again_only_once_pressed_again) {
    using namespace starspeed::input;
    bindings b;
    b.set("fire", {"key:space"});
    input_state s(b);
    s.handle({input_event::kind::button, "key:space", true, 0, 0});
    s.end_tick();
    s.ignore_held();
    EXPECT_FALSE(s.down("fire"));
    EXPECT_FALSE(s.code_down("key:space"));
    input_event again{input_event::kind::button, "key:space", true, 0, 0};
    again.repeat = true;
    s.handle(again);
    EXPECT_FALSE(s.repeated("fire"));
    s.handle({input_event::kind::button, "key:space", false, 0, 0});
    EXPECT_FALSE(s.released("fire")) << "it did not go down here";
    s.end_tick();
    s.handle({input_event::kind::button, "key:space", true, 0, 0});
    EXPECT_TRUE(s.pressed("fire"));
    EXPECT_TRUE(s.down("fire"));
}
