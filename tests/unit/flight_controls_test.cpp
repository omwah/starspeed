#include "games/common/controls/catalog.h"
#include "games/common/controls/original_flight_controls.h"
#include "games/common/controls/quick_flight_controls.h"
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

struct quick_bench : bench {
    std::shared_ptr<controls::flight_tuning> tuning = std::make_shared<controls::flight_tuning>();
    controls::quick_flight_controls quick{tuning};
    int at_x = 0, at_y = 0;
    quick_bench() { pointer(0, 0); } // (movement is counted from the first place seen)
    void move(int dx, int dy) { pointer(at_x += dx, at_y += dy); }
    /// One tick of steering and the game frame that follows it.
    flight::asked_turn frame(const controls::flight_situation& now) {
        quick.fly(in, now);
        const auto turned = quick.take_turn(now);
        in.end_tick();
        return turned;
    }
};

// What the ship, its turret and a flown craft can turn in a second in the original.
const controls::flight_situation ship{0, false, 0x800}, turret{1, false, 0x4000}, craft{2, false, 0x3000};

} // namespace

TEST(quick_flight_controls, a_pixel_of_the_mouse_turns_its_share_up_to_the_frames_most) {
    for (const auto& [now, most] : {std::pair{ship, 0x200}, {turret, 0x1000}, {craft, 0xC00}}) {
        quick_bench b;
        b.move(3, -2);
        auto turned = b.frame(now);
        EXPECT_EQ(turned.yaw, 3 * 0x40);
        EXPECT_EQ(turned.pitch, 2 * 0x40);
        b.move(-1000, 0);
        EXPECT_EQ(b.frame(now).yaw, -most);
    }
}

TEST(quick_flight_controls, the_mouse_speed_scales_the_mouse) {
    quick_bench b;
    b.tuning->mouse_speed = 0.25;
    b.move(4, 0);
    EXPECT_EQ(b.frame(ship).yaw, 0x40);
    b.tuning->mouse_speed = 2.0;
    b.move(2, 0);
    EXPECT_EQ(b.frame(ship).yaw, 0x100);
}

TEST(quick_flight_controls, the_turning_stops_when_the_mouse_does) {
    quick_bench b;
    b.move(1000, -1000);
    const auto turned = b.frame(ship);
    EXPECT_EQ(turned.yaw, 0x200);
    EXPECT_EQ(turned.pitch, 0x200);
    const auto after = b.frame(ship);
    EXPECT_EQ(after.yaw, 0);
    EXPECT_EQ(after.pitch, 0);
}

TEST(quick_flight_controls, a_beams_hold_loses_what_was_asked_for) {
    quick_bench b;
    b.move(10, 0);
    auto held = ship;
    held.held = true;
    EXPECT_EQ(b.frame(held).yaw, 0);
    EXPECT_EQ(b.frame(ship).yaw, 0);
}

TEST(quick_flight_controls, a_held_key_turns_as_fast_as_can_be_in_every_frame_and_a_tap_in_one) {
    quick_bench b;
    b.key("key:left");
    for (int i = 0; i < 3; ++i)
        EXPECT_EQ(b.frame(craft).yaw, -0xC00);
    b.key("key:left", false);
    EXPECT_EQ(b.frame(craft).yaw, 0);
    b.key("key:up");
    b.key("key:up", false);
    EXPECT_EQ(b.frame(turret).pitch, 0x1000);
    EXPECT_EQ(b.frame(turret).pitch, 0);
    b.key("key:left_shift");
    b.key("key:right");
    const auto rolled = b.frame(ship);
    EXPECT_EQ(rolled.roll, -0x200);
    EXPECT_EQ(rolled.yaw, 0);
}

TEST(quick_flight_controls, a_joystick_pushed_all_the_way_turns_as_fast_as_can_be) {
    for (const auto& [now, most] : {std::pair{ship, 0x200}, {turret, 0x1000}, {craft, 0xC00}}) {
        quick_bench b;
        b.in.handle({input::input_event::kind::stick, {}, false, 127, 0});
        EXPECT_EQ(b.frame(now).yaw, most);
        b.in.handle({input::input_event::kind::stick, {}, false, -128, 0});
        EXPECT_EQ(b.frame(now).yaw, -most);
        b.in.handle({input::input_event::kind::stick, {}, false, 10, 10});
        EXPECT_EQ(b.frame(now).yaw, 0);
    }
}

TEST(quick_flight_controls, the_right_button_rolls_and_airplane_control_turns_the_pitch_round) {
    quick_bench b;
    b.key("mouse:right");
    b.move(2, 2);
    auto airplane = ship;
    airplane.airplane = true;
    const auto turned = b.frame(airplane);
    EXPECT_EQ(turned.roll, -0x80);
    EXPECT_EQ(turned.yaw, 0);
    EXPECT_EQ(turned.pitch, 0x80);
}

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
    // The hail is its own key (O), by radio: it is not the probe's, and the probe is not the hail's.
    EXPECT_TRUE(with(nullptr, "key:o").hail);
    EXPECT_FALSE(with(nullptr, "key:o").probe);
    EXPECT_FALSE(with(nullptr, "key:p").hail);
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
    ASSERT_TRUE(controls::find_flight_layer("quick"));
    EXPECT_EQ(controls::find_flight_layer("quick")()->basis(), controls::turn_basis::whole_frame);
}

TEST(rebinding, a_new_code_takes_the_place_of_those_of_its_kind_only) {
    namespace ui = starspeed::games::ui;
    using codes = std::vector<std::string>;
    EXPECT_EQ(ui::rebound("flight.fire", {"key:return", "pad:south", "mouse:left"}, "key:f"),
              (codes{"key:f", "pad:south", "mouse:left"}));
    EXPECT_EQ(ui::rebound("flight.radar_out", {"key:.", "key:x"}, "key:o"), (codes{"key:o"}));
    EXPECT_EQ(ui::rebound("flight.probe", {"key:p"}, "pad:north"), (codes{"key:p", "pad:north"}));
    EXPECT_EQ(ui::rebound("flight.hail", {"key:o"}, "key:y"), (codes{"key:y"}));
    // (The pad's shoulder button stays when a key is given: one code of each kind.)
    EXPECT_EQ(ui::rebound("flight.hail", {"key:o", "pad:right_shoulder"}, "key:y"),
              (codes{"key:y", "pad:right_shoulder"}));
    EXPECT_EQ(ui::rebound("flight.hail", {"key:o", "pad:right_shoulder"}, "pad:north"),
              (codes{"key:o", "pad:north"}));
}

TEST(rebinding, the_menus_keep_the_means_to_be_worked_and_left) {
    namespace ui = starspeed::games::ui;
    using codes = std::vector<std::string>;
    const auto defaults = ui::default_bindings();
    EXPECT_EQ(ui::rebound("ui.back", defaults.codes("ui.back"), "key:q"),
              (codes{"key:escape", "pad:east", "mouse:right", "key:q"}));
    EXPECT_EQ(ui::rebound("ui.back", defaults.codes("ui.back"), "mouse:middle"),
              (codes{"key:escape", "pad:east", "mouse:right", "mouse:middle"}));
    EXPECT_EQ(ui::rebound("ui.select", defaults.codes("ui.select"), "key:f"),
              (codes{"key:f", "pad:south", "mouse:left"}));
}

TEST(rebinding, every_action_has_a_short_name_and_the_usual_keys_clash_nowhere) {
    namespace ui = starspeed::games::ui;
    for (const auto& e : ui::binding_table()) {
        EXPECT_NE(ui::binding_label(e.action), e.action);
        EXPECT_LE(ui::binding_label(e.action).size(), 20u);
        EXPECT_TRUE(ui::actions_sharing(ui::default_bindings(), e.action).empty()) << e.action;
    }
    EXPECT_EQ(ui::code_words("key:left_alt"), "Left alt");
    EXPECT_EQ(ui::code_words("mouse:left"), "Left button");
    EXPECT_EQ(ui::code_words("pad:south"), "Pad south");
}

TEST(flight_layer_catalog, keeps_the_order_and_replaces_by_name) {
    namespace controls = starspeed::games::controls;
    controls::flight_layer_catalog catalog = controls::flight_layer_catalog::shipped();
    const auto none = [](std::shared_ptr<const controls::flight_tuning>) { return controls::flight_controls_factory{}; };
    catalog.add({"original", "replaced", none});
    catalog.add({"mine", "another", none});
    ASSERT_EQ(catalog.layers().size(), 3u);
    EXPECT_EQ(catalog.layers()[0].summary, "replaced");
    EXPECT_EQ(catalog.layers()[2].name, "mine");
    EXPECT_FALSE(catalog.find("original"));
    EXPECT_TRUE(catalog.find("quick"));
    EXPECT_FALSE(catalog.find("none"));
}
