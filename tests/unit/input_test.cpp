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
