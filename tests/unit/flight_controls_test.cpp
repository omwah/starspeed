#include "games/common/controls/catalog.h"
#include "games/common/controls/original_flight_controls.h"
#include "games/common/ui/ui.h"

#include <gtest/gtest.h>

#include <string>

namespace controls = starspeed::games::controls;
namespace input = starspeed::input;
namespace flight = starspeed::games::flight;

namespace {

struct bench {
    input::bindings keys = starspeed::games::ui::default_bindings();
    input::input_state in{keys};
    controls::original_flight_controls layer;
    void key(const char* code, bool down = true, bool repeat = false) {
        in.handle({input::input_event::kind::button, code, down, 0, 0, repeat});
    }
    void pointer(int x, int y) { in.handle({input::input_event::kind::pointer, {}, false, x, y}); }
};

} // namespace

TEST(flight_controls, shift_and_alt_make_different_orders_of_a_key) {
    const auto with = [](const char* modifier, const char* code) {
        bench b;
        if (modifier)
            b.key(modifier);
        b.key(code);
        return b.layer.orders(b.in, {});
    };
    EXPECT_TRUE(with(nullptr, "key:escape").leave_practice);
    EXPECT_FALSE(with(nullptr, "key:escape").escape_pod);
    EXPECT_TRUE(with("key:left_shift", "key:escape").escape_pod);
    EXPECT_TRUE(with(nullptr, "key:s").spindrive);
    EXPECT_FALSE(with(nullptr, "key:s").emergency_spindrive);
    EXPECT_TRUE(with("key:left_alt", "key:s").emergency_spindrive);
    EXPECT_FALSE(with("key:left_alt", "key:s").spindrive);
    EXPECT_TRUE(with(nullptr, "key:g").guided_missile);
    EXPECT_TRUE(with("key:left_alt", "key:g").save_game);
    EXPECT_FALSE(with("key:left_alt", "key:g").guided_missile);
    EXPECT_TRUE(with("key:left_alt", "key:l").load_game);
    EXPECT_FALSE(with(nullptr, "key:l").load_game);
    EXPECT_TRUE(with("key:left_alt", "key:d").lower_detail);
    EXPECT_FALSE(with(nullptr, "key:d").lower_detail);
    EXPECT_TRUE(with("key:left_alt", "key:a").toggle_airplane);
    EXPECT_TRUE(with(nullptr, "key:z").radar_in);
    EXPECT_TRUE(with("key:left_alt", "key:z").show_frame_rate);
    EXPECT_FALSE(with("key:left_alt", "key:z").radar_in);
    EXPECT_TRUE(with(nullptr, "key:c").status_page);
    EXPECT_TRUE(with(nullptr, "key:e").engine_room);
    EXPECT_TRUE(with(nullptr, "key:p").probe);
    EXPECT_TRUE(with(nullptr, "key:n").navigate);
    EXPECT_TRUE(with(nullptr, "key:space").next_view);
    EXPECT_TRUE(with(nullptr, "key:m").match_speed);
    EXPECT_TRUE(with(nullptr, "key:r").return_chassis);
    EXPECT_TRUE(with(nullptr, "key:home").go_to_origin);
    EXPECT_TRUE(with(nullptr, "key:return").fire);
    EXPECT_TRUE(with(nullptr, "key:j").jettison);
    EXPECT_TRUE(with(nullptr, "key:t").next_target);
    EXPECT_TRUE(with(nullptr, "key:.").radar_out);
    EXPECT_TRUE(with(nullptr, "key:k").kamikaze);
    EXPECT_TRUE(with(nullptr, "key:f").fighter);
}

TEST(flight_controls, an_order_is_given_once_and_fire_for_as_long_as_it_is_held) {
    bench b;
    b.key("key:k");
    b.key("key:return");
    b.in.end_tick();
    const auto later = b.layer.orders(b.in, {});
    EXPECT_FALSE(later.kamikaze);
    EXPECT_TRUE(later.fire);
}

TEST(flight_controls, the_throttle_keys_step_or_go_all_the_way_and_repeat) {
    using move = controls::throttle_move;
    const auto with = [](bool shift, const char* code) {
        bench b;
        if (shift)
            b.key("key:left_shift");
        b.key(code);
        return b.layer.fly(b.in, {});
    };
    EXPECT_EQ(with(false, "key:=").faster, move::step);
    EXPECT_EQ(with(true, "key:=").faster, move::all_the_way);
    EXPECT_EQ(with(false, "key:+").faster, move::all_the_way);
    EXPECT_EQ(with(false, "key:_").slower, move::step);
    EXPECT_EQ(with(true, "key:_").slower, move::all_the_way);
    bench b;
    b.key("key:=");
    (void)b.layer.fly(b.in, {});
    b.in.end_tick();
    EXPECT_EQ(b.layer.fly(b.in, {}).faster, move::none) << "held";
    b.key("key:=", true, true);
    EXPECT_EQ(b.layer.fly(b.in, {}).faster, move::step) << "its first repeat in a new frame";
    b.in.end_tick();
    b.key("key:=", true, true);
    EXPECT_EQ(b.layer.fly(b.in, {}).faster, move::none) << "the frame has had its key";
    (void)b.layer.take_turn({});
    b.in.end_tick();
    b.key("key:=", true, true);
    EXPECT_EQ(b.layer.fly(b.in, {}).faster, move::step);
}

TEST(flight_controls, a_frame_takes_the_first_steering_key_and_the_mouse_summed) {
    bench b;
    b.pointer(100, 100);
    b.in.end_tick();
    b.key("key:up");
    b.pointer(103, 100);
    (void)b.layer.fly(b.in, {});
    b.in.end_tick();
    b.key("key:left");
    b.pointer(105, 100);
    (void)b.layer.fly(b.in, {});
    const auto asked = b.layer.take_turn({});
    EXPECT_EQ(asked.pitch, flight::key_asks(flight::steering_key::up, false).pitch);
    EXPECT_EQ(asked.yaw, 5 * 0x100);
    b.in.end_tick();
    const auto next = b.layer.take_turn({});
    EXPECT_EQ(next.pitch, 0);
    EXPECT_EQ(next.yaw, 0);
}

TEST(flight_controls, the_second_button_rolls_and_airplane_control_turns_pitch_round) {
    bench b;
    b.pointer(100, 100);
    b.in.end_tick();
    b.key("mouse:right");
    b.pointer(102, 103);
    (void)b.layer.fly(b.in, {});
    const auto asked = b.layer.take_turn({0, true});
    EXPECT_EQ(asked.yaw, 0);
    EXPECT_EQ(asked.roll, -2 * 0x100);
    EXPECT_EQ(asked.pitch, 3 * 0x100);
}

TEST(flight_controls, the_originals_layer_keeps_to_what_the_craft_can_turn) {
    bench b;
    EXPECT_EQ(b.layer.turn_limit(0x1000, {}), 0x1000);
}

TEST(flight_controls, a_frame_turns_no_further_than_its_share_of_the_limit) {
    const auto rates = flight::limit_turn({1 << 30, -(1 << 30), 100}, 0x800, 4);
    EXPECT_EQ(rates.yaw, 0x200);
    EXPECT_EQ(rates.pitch, static_cast<std::uint16_t>(-0x800 / 4));
    EXPECT_EQ(rates.roll, 25);
}

TEST(flight_controls, a_frames_own_turn_is_only_held_to_the_most_a_frame_may_have) {
    const auto rates = flight::frame_turn({1 << 30, -0x1000, -(1 << 30)}, 0x2000);
    EXPECT_EQ(rates.yaw, 0x2000);
    EXPECT_EQ(rates.pitch, static_cast<std::uint16_t>(-0x1000));
    EXPECT_EQ(rates.roll, static_cast<std::uint16_t>(-0x2000));
}

TEST(flight_controls, a_layer_is_found_by_its_name) {
    ASSERT_FALSE(controls::flight_layers().empty());
    EXPECT_EQ(controls::flight_layers().front().name, "original");
    EXPECT_TRUE(controls::find_flight_layer("original"));
    EXPECT_FALSE(controls::find_flight_layer("none"));
}
