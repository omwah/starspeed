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

TEST(input_state, several_notches_of_the_wheel_in_a_tick_are_counted) {
    bindings b;
    input_state in(b);
    for (int i = 0; i < 3; ++i)
        in.handle(key("mouse:wheel_down", true)), in.handle(key("mouse:wheel_down", false));
    EXPECT_EQ(in.times_pressed("mouse:wheel_down"), 3);
    EXPECT_EQ(in.times_pressed("mouse:wheel_up"), 0);
    in.end_tick();
    EXPECT_EQ(in.times_pressed("mouse:wheel_down"), 0);
    // A key held down, told again as going down, is one press.
    in.handle(key("key:a", true)), in.handle(key("key:a", true));
    EXPECT_EQ(in.times_pressed("key:a"), 1);
    in.swallow_presses();
    EXPECT_EQ(in.times_pressed("key:a"), 0);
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

/// A modifier by itself is no key press, so it does not end what any key ends (an opening, say),
/// and it goes on being held when the screen changes under it.
TEST(input_state, a_modifier_by_itself_is_no_key_press) {
    bindings b;
    input_state in(b);
    for (const auto* code : {"key:left_alt", "key:right_alt", "key:left_shift", "key:right_shift",
                             "key:left_ctrl", "key:right_ctrl", "key:left_gui"}) {
        in.handle(key(code, true));
        EXPECT_FALSE(in.any_pressed()) << code;
        EXPECT_TRUE(in.code_pressed(code)) << code;
        EXPECT_TRUE(in.code_down(code)) << code;
        in.ignore_held();
        EXPECT_TRUE(in.code_down(code)) << code;
        in.handle(key(code, false));
        in.end_tick();
    }
    in.handle(key("key:q", true));
    EXPECT_TRUE(in.any_pressed());
    in.ignore_held();
    EXPECT_FALSE(in.code_down("key:q"));
}

/// A notch of the mouse's wheel goes down and up at once: it is seen as pressed for the tick, but
/// it is no key press, as the mouse's buttons are not.
TEST(input_state, a_wheel_notch_is_pressed_for_a_tick_and_is_no_key_press) {
    bindings b;
    b.set("scroll", {"mouse:wheel_down"});
    input_state in(b);
    in.handle(key("mouse:wheel_down", true));
    in.handle(key("mouse:wheel_down", false));
    EXPECT_TRUE(in.code_pressed("mouse:wheel_down"));
    EXPECT_TRUE(in.pressed("scroll"));
    EXPECT_FALSE(in.code_down("mouse:wheel_down"));
    EXPECT_FALSE(in.any_pressed());
    in.end_tick();
    EXPECT_FALSE(in.code_pressed("mouse:wheel_down"));
    in.handle(key("mouse:wheel_up", true));
    in.handle(key("mouse:wheel_up", false));
    EXPECT_FALSE(in.any_pressed());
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

TEST(input_space, tells_the_pointer_in_units_of_a_space_of_another_size) {
    using namespace starspeed::input;
    bindings b;
    input_state in(b);
    in.set_space({640, 360, 2}); // a picture of 1280 by 720
    in.handle({input_event::kind::pointer, {}, false, 601, 401});
    EXPECT_EQ(in.pointer_x(), 300);
    EXPECT_EQ(in.pointer_y(), 200);
    in.handle({input_event::kind::pointer, {}, false, 5000, 5000});
    EXPECT_EQ(in.pointer_x(), 639); // (kept inside the space)
    EXPECT_EQ(in.pointer_y(), 359);
}

TEST(input_space, counts_parts_of_a_unit_in_later_ticks) {
    using namespace starspeed::input;
    bindings b;
    input_state in(b);
    in.set_space({640, 360, 4});
    in.handle({input_event::kind::pointer, {}, false, 100, 100});
    in.end_tick();
    int units = 0, steered = 0;
    // Eighty pixels of the picture to the right and back, three at a time: twenty units, steering
    // as ten.
    for (int x = 103; x <= 181; x += 3) {
        in.handle({input_event::kind::pointer, {}, false, std::min(x, 180), 100});
        units += in.pointer_dx();
        steered += in.mouse_steer_dx();
        in.end_tick();
    }
    EXPECT_EQ(units, 20);
    EXPECT_EQ(steered, 10);
    for (int x = 177; x >= 99; x -= 3) {
        in.handle({input_event::kind::pointer, {}, false, std::max(x, 100), 100});
        units += in.pointer_dx();
        steered += in.mouse_steer_dx();
        in.end_tick();
    }
    EXPECT_EQ(units, 0);
    EXPECT_EQ(steered, 0);
}

TEST(input_space, scales_a_sticks_steps_and_steers_alike_in_any_space) {
    using namespace starspeed::input;
    bindings b;
    input_state in(b);
    in.set_space({640, 400, 2});
    in.handle({input_event::kind::stick, {}, false, 50, -50}); // four units of the default space
    in.end_tick();
    EXPECT_EQ(in.pointer_dx(), 8);
    EXPECT_EQ(in.pointer_dy(), -0); // (at the top edge already)
    EXPECT_EQ(in.stick_steer_dx(), 4);
    EXPECT_EQ(in.steer_dx(), 4);
    EXPECT_EQ(in.mouse_steer_dx(), 0);
    // In a small space a step is never lost.
    in.set_space({160, 100, 1});
    in.handle({input_event::kind::stick, {}, false, 20, 0});
    in.end_tick();
    EXPECT_EQ(in.stick_pointer_dx(), 1);
}

TEST(input_space,
     keeps_the_pointers_place_in_the_picture_and_drops_movement_when_the_space_changes) {
    using namespace starspeed::input;
    bindings b;
    input_state in(b);
    in.handle({input_event::kind::pointer, {}, false, 300, 150});
    in.handle({input_event::kind::pointer, {}, false, 310, 160});
    in.set_space({640, 360, 2}); // a picture of 1280 by 720
    EXPECT_EQ(in.pointer_x(), 620);
    EXPECT_EQ(in.pointer_y(), 288);
    EXPECT_EQ(in.pointer_dx(), 0);
    in.handle({input_event::kind::pointer, {}, false, 0, 0});
    EXPECT_EQ(in.pointer_dx(), 0) << "the first position in a new space is not a move";
    in.set_space({});
    EXPECT_EQ(in.pointer_x(), 0);
}

TEST(input_space, tells_movement_whenever_the_pointer_passes_to_another_unit) {
    using namespace starspeed::input;
    bindings b;
    input_state in(b);
    in.set_space({320, 200, 2});
    in.handle({input_event::kind::pointer, {}, false, 1, 10});
    in.end_tick();
    for (const int x : {2, 3, 4, 3, 2, 1, 0, 3, 5}) {
        const int before = in.pointer_x();
        in.handle({input_event::kind::pointer, {}, false, x, 10});
        EXPECT_EQ(in.pointer_dx(), in.pointer_x() - before) << x;
        in.end_tick();
    }
}

TEST(input_space, steers_a_stick_alike_either_way_in_a_space_of_any_width) {
    using namespace starspeed::input;
    bindings b;
    for (const int width : {160, 330, 500, 640}) {
        input_state in(b);
        in.set_space({width, 200, 1});
        in.handle({input_event::kind::pointer, {}, false, width / 2, 100});
        in.end_tick();
        for (const int push : {20, -20}) {
            in.handle({input_event::kind::stick, {}, false, push, 0});
            int steered = 0;
            for (int i = 0; i < 10; ++i) {
                in.end_tick();
                steered += in.steer_dx();
            }
            EXPECT_EQ(steered, push > 0 ? 10 : -10) << width;
            in.handle({input_event::kind::stick, {}, false, 0, 0});
            in.end_tick();
        }
    }
}

TEST(input_state, a_key_the_game_takes_for_itself_goes_no_further) {
    bindings b;
    b.set("fire", {"key:space"});
    input_state in(b);
    in.handle(key("key:left_alt", true));
    in.handle(key("key:v", true));
    in.handle(key("key:space", true));
    EXPECT_TRUE(in.any_pressed());
    in.swallow_presses();
    EXPECT_FALSE(in.any_pressed());
    EXPECT_FALSE(in.code_pressed("key:v"));
    EXPECT_FALSE(in.pressed("fire"));
    EXPECT_TRUE(in.code_down("key:left_alt")); // (what is held stays held)
    EXPECT_TRUE(in.down("fire"));
}
