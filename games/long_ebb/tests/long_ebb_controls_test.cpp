// The fight keys of The Long Ebb: the maneuvering thrusters' keys, the throttle's second pair, and
// the actions that moved off those keys, with the modifier that tells two actions of one key apart
// (Alt or Ctrl). The original games keep every key they had.
#include "games/common/controls/original_flight_controls.h"
#include "games/common/controls/quick_flight_controls.h"
#include "games/common/ui/ui.h"
#include "games/long_ebb/long_ebb_module.h"

#include <algorithm>
#include <cstdlib>
#include <gtest/gtest.h>
#include <string>
#include <utility>
#include <vector>

namespace {

using namespace starspeed;
using namespace starspeed::games;

/// The registry of a run of The Long Ebb: the program's actions with the game's own default keys.
ui::action_registry long_ebb_actions() {
    ui::action_registry actions;
    for (const auto& [action, codes] : long_ebb::action_defaults())
        EXPECT_TRUE(actions.set_defaults("starspeed.long_ebb", action, codes)) << action;
    return actions;
}

/// What the keys held and pressed make of the fight's orders in one tick.
struct bench {
    explicit bench(const ui::action_registry& actions) : keys(actions.defaults()) {}
    input::bindings keys;
    input::input_state in{keys};
    void key(const char* code, bool down = true) {
        in.handle({input::input_event::kind::button, code, down, 0, 0, false});
    }
    controls::flight_orders orders() const { return controls::original_orders(in); }
};

} // namespace

TEST(long_ebb_controls, the_games_defaults_clash_nowhere_in_the_fight_or_anywhere) {
    const auto actions = long_ebb_actions();
    EXPECT_EQ(ui::binding_conflicts(actions.defaults(), actions.table()),
              std::vector<std::string>{});
    // (And the program's own table, which the originals use, as it was.)
    EXPECT_TRUE(ui::binding_conflicts(ui::default_bindings()).empty());
}

TEST(long_ebb_controls, the_moved_actions_have_their_new_keys_and_the_originals_their_old_ones) {
    const auto ebb = long_ebb_actions().defaults();
    const auto original = ui::default_bindings();
    const auto codes = [](const input::bindings& b, const char* action) { return b.codes(action); };
    using list = std::vector<input::input_code>;
    const std::vector<std::pair<const char*, std::pair<list, list>>> moved{
        // action, (original, The Long Ebb)
        {"flight.spindrive", {{"key:s"}, {"key:j"}}},
        {"flight.engine_room", {{"key:e"}, {"key:tab"}}},
        {"flight.fighter", {{"key:f"}, {"key:h"}}},
        {"flight.kamikaze", {{"key:k"}, {"key:m"}}},
        {"flight.missile_return", {{"key:r"}, {"key:r"}}}, // (with Ctrl)
        {"flight.detail", {{"key:d"}, {"key:d"}}},         // (with Ctrl, not Alt)
        {"flight.match_speed", {{"key:m"}, {"key:m"}}},    // (with Ctrl)
        {"flight.airplane", {{"key:a"}, {}}},              // (in the Settings)
        {"flight.jettison", {{"key:j"}, {"key:j"}}},       // (with Ctrl in The Long Ebb)
        {"flight.guided_missile", {{"key:g"}, {"key:g"}}},
        {"flight.view_next", {{"key:space"}, {"key:space"}}},
        {"flight.window_next", {{}, {"key:v"}}}, // (no windows in the originals)
        // (The cinematic views' key is the program's own in every game; the originals have no
        // views.)
        {"flight.cinematic_next", {{"key:f2", "pad:back"}, {"key:f2", "pad:back"}}},
        // (The throttle keeps its keys: R and F are the surge thrusters', not a second pair.)
        {"flight.throttle_up", {{"key:=", "key:keypad_+"}, {"key:=", "key:keypad_+"}}},
        {"flight.throttle_down", {{"key:_", "key:keypad__"}, {"key:_", "key:keypad__"}}},
    };
    for (const auto& [action, pair] : moved) {
        EXPECT_EQ(codes(original, action), pair.first) << action << " in the originals";
        EXPECT_EQ(codes(ebb, action), pair.second) << action << " in The Long Ebb";
    }
    // The thrusters have no key until a game gives one.
    for (const char* action :
         {"flight.sway_left", "flight.sway_right", "flight.heave_up", "flight.heave_down",
          "flight.roll_left", "flight.roll_right", "flight.surge_forward", "flight.surge_back"}) {
        EXPECT_TRUE(original.codes(action).empty()) << action;
        EXPECT_FALSE(ebb.codes(action).empty()) << action;
    }
    EXPECT_EQ(ebb.codes("flight.heave_up"), (list{"key:w", "pad:dpad_up"}));
    EXPECT_EQ(ebb.codes("flight.heave_down"), (list{"key:s", "pad:dpad_down"}));
    EXPECT_EQ(ebb.codes("flight.sway_left"), (list{"key:a", "pad:dpad_left"}));
    EXPECT_EQ(ebb.codes("flight.sway_right"), (list{"key:d", "pad:dpad_right"}));
    EXPECT_EQ(ebb.codes("flight.roll_left"), (list{"key:q", "pad:west"}));
    EXPECT_EQ(ebb.codes("flight.roll_right"), (list{"key:e", "pad:north"}));
    EXPECT_EQ(ebb.codes("flight.surge_forward"), (list{"key:r"}));
    EXPECT_EQ(ebb.codes("flight.surge_back"), (list{"key:f"}));
    // The Ctrl is a modifier in every game.
    EXPECT_EQ(original.codes("flight.ctrl"), (list{"key:left_ctrl", "key:right_ctrl"}));
    // A game cannot give a key to an action the program does not have, nor a bad code.
    ui::action_registry actions;
    EXPECT_FALSE(actions.set_defaults("g", "flight.nothing", {"key:x"}));
    EXPECT_FALSE(actions.set_defaults("g", "flight.spindrive", {"x"}));
    EXPECT_TRUE(actions.set_defaults("g", "flight.spindrive", {"key:x"}));
}

TEST(long_ebb_controls, the_hail_is_on_o_and_the_right_shoulder_button_and_that_button_clashes_with_nothing) {
    using list = std::vector<input::input_code>;
    const auto ebb_actions = long_ebb_actions();
    const auto ebb = ebb_actions.defaults();
    const auto original = ui::default_bindings();
    // The game does not move the hail: it has the program's two codes.
    EXPECT_EQ(ebb.codes("flight.hail"), (list{"key:o", "pad:right_shoulder"}));
    EXPECT_EQ(original.codes("flight.hail"), (list{"key:o", "pad:right_shoulder"}));
    // The button is the trading screen's list switch and a room's next thing too, which are other
    // screens, so no clash; and the free camera's longer lens, where the fight drops a hail that
    // came from a control the lens has too. Those four actions are the only ones on it.
    for (const auto& bound : {ebb, original}) {
        std::vector<std::string> on_it;
        for (const auto& [action, codes] : bound.all())
            if (std::find(codes.begin(), codes.end(), "pad:right_shoulder") != codes.end())
                on_it.push_back(action);
        std::sort(on_it.begin(), on_it.end());
        EXPECT_EQ(on_it, (std::vector<std::string>{"camera.zoom_in", "flight.hail", "room.next",
                                                  "trade.category"}));
    }
    EXPECT_EQ(ui::binding_conflicts(ebb, ebb_actions.table()), std::vector<std::string>{});
    EXPECT_TRUE(ui::binding_conflicts(original).empty());
    // A press of the button is the hail, as O is, in each game (and the left shoulder button is the roll's, not the hail's).
    for (const auto& keys : {ebb, original}) {
        for (const char* code : {"key:o", "pad:right_shoulder"}) {
            input::input_state in(keys);
            EXPECT_FALSE(controls::original_orders(in).hail);
            in.handle({input::input_event::kind::button, code, true, 0, 0, false});
            EXPECT_TRUE(controls::original_orders(in).hail) << code;
        }
        input::input_state left(keys);
        left.handle({input::input_event::kind::button, "pad:left_shoulder", true, 0, 0, false});
        EXPECT_FALSE(controls::original_orders(left).hail);
    }
}

TEST(long_ebb_controls, v_asks_for_the_next_window_and_alt_v_is_the_sound_switchs_alone) {
    const auto actions = long_ebb_actions();
    {
        bench b(actions);
        EXPECT_FALSE(b.orders().next_window);
        b.key("key:v");
        EXPECT_TRUE(b.orders().next_window);
        EXPECT_FALSE(b.orders().next_view) << "Space is still the next view";
    }
    {
        bench b(actions);
        b.key("key:left_alt");
        b.key("key:v");
        EXPECT_FALSE(b.orders().next_window) << "Alt-V is the sound's";
    }
    {
        // The original games have no key for it, so V does nothing there.
        input::bindings original = ui::default_bindings();
        input::input_state in(original);
        in.handle({input::input_event::kind::button, "key:v", true, 0, 0, false});
        EXPECT_FALSE(controls::original_orders(in).next_window);
    }
    // The Quick layer takes the same orders.
    bench b(actions);
    controls::quick_flight_controls quick;
    b.key("key:v");
    EXPECT_TRUE(quick.orders(b.in, {}).next_window);
}

TEST(long_ebb_controls, f2_and_the_back_button_ask_for_the_next_cinematic_view_and_nothing_else) {
    const auto actions = long_ebb_actions();
    for (const char* code : {"key:f2", "pad:back"}) {
        bench b(actions);
        EXPECT_FALSE(b.orders().next_cinematic);
        b.key(code);
        const auto o = b.orders();
        EXPECT_TRUE(o.next_cinematic) << code;
        EXPECT_FALSE(o.next_view);
        EXPECT_FALSE(o.next_window);
        EXPECT_FALSE(o.fire);
        EXPECT_FALSE(o.pause);
    }
    {
        bench b(actions);
        b.key("key:left_alt");
        b.key("key:f2");
        EXPECT_FALSE(b.orders().next_cinematic) << "Alt-F2 is the window system's";
    }
    // The same in the original games, whose fights have no views for it to go through.
    input::bindings original = ui::default_bindings();
    input::input_state in(original);
    in.handle({input::input_event::kind::button, "key:f2", true, 0, 0, false});
    EXPECT_TRUE(controls::original_orders(in).next_cinematic);
    // The Quick layer takes the same orders.
    bench b(actions);
    controls::quick_flight_controls quick;
    b.key("pad:back");
    EXPECT_TRUE(quick.orders(b.in, {}).next_cinematic);
}

TEST(long_ebb_controls, the_thrusters_are_held_keys_that_count_for_a_frame_and_cancel_in_pairs) {
    bench b(long_ebb_actions());
    controls::thruster_latch latch;
    b.key("key:a");
    latch.note(b.in);
    b.in.end_tick();
    b.key("key:a", false);
    b.key("key:w");
    latch.note(b.in); // (a key tapped between two frames still counts)
    b.in.end_tick();
    b.key("key:w", false);
    auto t = latch.take();
    EXPECT_EQ(t.sway, -1);
    EXPECT_EQ(t.heave, 1);
    EXPECT_EQ(t.roll, 0);
    EXPECT_EQ(latch.take().sway, 0) << "taken once";
    b.key("key:d");
    b.key("key:a");
    b.key("key:q");
    latch.note(b.in);
    t = latch.take();
    EXPECT_EQ(t.sway, 0) << "opposite keys cancel";
    EXPECT_EQ(t.roll, 1) << "Q is a roll of the way the steering's positive roll turns";
    b.in.end_tick();
    b.key("key:d", false), b.key("key:a", false), b.key("key:q", false);
    b.key("key:e");
    latch.note(b.in);
    EXPECT_EQ(latch.take().roll, -1);
    // The pad's buttons.
    b.in.end_tick();
    b.key("key:e", false);
    b.key("pad:dpad_down");
    b.key("pad:west");
    latch.note(b.in);
    t = latch.take();
    EXPECT_EQ(t.heave, -1);
    EXPECT_EQ(t.roll, 1);
}

TEST(long_ebb_controls, a_thruster_key_held_before_the_ctrl_goes_on_thrusting_in_both_layers) {
    const auto actions = long_ebb_actions();
    const controls::flight_situation ship{0, false, 0x800};
    const auto run = [&](auto& layer, const char* key,
                         int (*axis)(const controls::thruster_orders&)) {
        bench b(actions);
        b.key(key);
        layer.fly(b.in, ship);
        EXPECT_EQ(axis(layer.take_thrusters()), 1) << key;
        b.in.end_tick();
        // The Ctrl goes down with the key still held: the strafe goes on.
        b.key("key:left_ctrl");
        layer.fly(b.in, ship);
        EXPECT_EQ(axis(layer.take_thrusters()), 1) << key << " with Ctrl after";
        b.in.end_tick();
        // Let go, and press it again with the Ctrl held: that is the chord, not the thruster.
        b.key(key, false);
        layer.fly(b.in, ship);
        (void)layer.take_thrusters();
        b.in.end_tick();
        b.key(key);
        layer.fly(b.in, ship);
        EXPECT_EQ(axis(layer.take_thrusters()), 0) << key << " chorded";
    };
    for (const char* key : {"key:d", "key:r"}) {
        const auto axis = key[4] == 'd'
                              ? +[](const controls::thruster_orders& t) { return t.sway; }
                              : +[](const controls::thruster_orders& t) { return t.surge; };
        controls::original_flight_controls original;
        run(original, key, axis);
        controls::quick_flight_controls quick;
        run(quick, key, axis);
    }
}

TEST(long_ebb_controls, ctrl_chords_the_recall_the_detail_and_the_match_speed) {
    const auto actions = long_ebb_actions();
    const auto ctrl = [](bench& b) { b.key("key:left_ctrl"); };
    {
        // The engine room is Tab, which nothing else in the fight has; E is only the roll.
        bench tab(actions), e(actions);
        controls::thruster_latch a;
        tab.key("key:tab");
        EXPECT_TRUE(tab.orders().engine_room);
        bench alt_tab(actions);
        alt_tab.key("key:left_alt"), alt_tab.key("key:tab");
        EXPECT_FALSE(alt_tab.orders().engine_room) << "Alt with Tab is the window system's";
        e.key("key:e");
        a.note(e.in);
        EXPECT_FALSE(e.orders().engine_room);
        EXPECT_EQ(a.take().roll, -1);
        for (const auto& entry : actions.table())
            if (entry.action != "flight.engine_room" && (entry.where & 1) != 0) {
                for (const auto whole = actions.defaults();
                     const auto& code : whole.codes(entry.action))
                    EXPECT_NE(code, "key:tab") << entry.action;
            }
    }
    {
        // R is the surge forward and never the throttle; with Ctrl it is the recall.
        bench plain(actions), chord(actions);
        controls::thruster_latch a, c;
        plain.key("key:r");
        a.note(plain.in);
        bool key_taken = false;
        EXPECT_EQ(controls::original_throttle(plain.in, key_taken).faster,
                  controls::throttle_move::none);
        EXPECT_FALSE(plain.orders().return_chassis);
        EXPECT_EQ(a.take().surge, 1);
        ctrl(chord), chord.key("key:r");
        c.note(chord.in);
        key_taken = false;
        EXPECT_EQ(controls::original_throttle(chord.in, key_taken).faster,
                  controls::throttle_move::none);
        EXPECT_TRUE(chord.orders().return_chassis);
        EXPECT_EQ(c.take().surge, 0);
        // F is the surge astern and does not step the throttle down.
        bench back(actions);
        controls::thruster_latch d;
        back.key("key:f");
        d.note(back.in);
        key_taken = false;
        EXPECT_EQ(controls::original_throttle(back.in, key_taken).slower,
                  controls::throttle_move::none);
        EXPECT_EQ(d.take().surge, -1);
        EXPECT_FALSE(back.orders().fighter);
    }
    {
        bench plain(actions), chord(actions);
        controls::thruster_latch a, c;
        plain.key("key:d");
        a.note(plain.in);
        EXPECT_FALSE(plain.orders().lower_detail);
        EXPECT_EQ(a.take().sway, 1);
        ctrl(chord), chord.key("key:d");
        c.note(chord.in);
        EXPECT_TRUE(chord.orders().lower_detail);
        EXPECT_EQ(c.take().sway, 0);
        // (The Alt that the originals use for it does nothing here.)
        bench alt(actions);
        alt.key("key:left_alt"), alt.key("key:d");
        EXPECT_FALSE(alt.orders().lower_detail);
    }
    {
        bench plain(actions), chord(actions);
        plain.key("key:m");
        EXPECT_TRUE(plain.orders().kamikaze);
        EXPECT_FALSE(plain.orders().match_speed);
        ctrl(chord), chord.key("key:m");
        EXPECT_FALSE(chord.orders().kamikaze);
        EXPECT_TRUE(chord.orders().match_speed);
    }
}

TEST(long_ebb_controls,
     ctrl_j_is_the_jettison_and_not_the_spindrive_and_alt_h_the_hold_and_not_the_fighter) {
    const auto actions = long_ebb_actions();
    bench plain(actions), shifted(actions), alt_j(actions), hold(actions), fighter(actions);
    plain.key("key:j");
    EXPECT_TRUE(plain.orders().spindrive);
    EXPECT_FALSE(plain.orders().jettison);
    shifted.key("key:left_ctrl"), shifted.key("key:j");
    EXPECT_FALSE(shifted.orders().spindrive);
    EXPECT_TRUE(shifted.orders().jettison);
    alt_j.key("key:left_alt"), alt_j.key("key:j");
    EXPECT_TRUE(alt_j.orders().emergency_spindrive);
    EXPECT_FALSE(alt_j.orders().spindrive);
    EXPECT_FALSE(alt_j.orders().jettison);
    bench ctrl_alt(actions);
    ctrl_alt.key("key:left_ctrl"), ctrl_alt.key("key:left_alt"), ctrl_alt.key("key:j");
    EXPECT_FALSE(ctrl_alt.orders().spindrive);
    EXPECT_FALSE(ctrl_alt.orders().emergency_spindrive)
        << "Ctrl-J is the jettison's, with an Alt or not";
    fighter.key("key:h");
    EXPECT_TRUE(fighter.orders().fighter);
    EXPECT_FALSE(fighter.orders().toggle_hold);
    hold.key("key:left_alt"), hold.key("key:h");
    EXPECT_TRUE(hold.orders().toggle_hold);
    EXPECT_FALSE(hold.orders().fighter);
    // Alt-G is still the save dialog and G the guided missile.
    bench save(actions), guided(actions);
    save.key("key:left_alt"), save.key("key:g");
    EXPECT_TRUE(save.orders().save_game);
    EXPECT_FALSE(save.orders().guided_missile);
    guided.key("key:g");
    EXPECT_TRUE(guided.orders().guided_missile);
    EXPECT_FALSE(guided.orders().return_chassis);
}

TEST(long_ebb_controls, the_original_games_orders_are_as_they_were_whatever_is_held_with_them) {
    const auto keys = ui::default_bindings();
    const auto orders_of = [&](std::initializer_list<const char*> held) {
        input::input_state in(keys);
        for (const char* k : held)
            in.handle({input::input_event::kind::button, k, true, 0, 0, false});
        return controls::original_orders(in);
    };
    EXPECT_TRUE(orders_of({"key:s"}).spindrive);
    EXPECT_TRUE(orders_of({"key:left_shift", "key:s"}).spindrive)
        << "no Shift variant in the originals";
    EXPECT_TRUE(orders_of({"key:e"}).engine_room);
    EXPECT_TRUE(orders_of({"key:left_ctrl", "key:e"}).engine_room) << "no Ctrl variant";
    EXPECT_TRUE(orders_of({"key:f"}).fighter);
    EXPECT_TRUE(orders_of({"key:left_alt", "key:f"}).fighter);
    EXPECT_TRUE(orders_of({"key:k"}).kamikaze);
    EXPECT_TRUE(orders_of({"key:m"}).match_speed);
    EXPECT_TRUE(orders_of({"key:r"}).return_chassis);
    EXPECT_TRUE(orders_of({"key:left_alt", "key:d"}).lower_detail);
    EXPECT_TRUE(orders_of({"key:left_alt", "key:a"}).toggle_airplane);
    EXPECT_TRUE(orders_of({"key:j"}).jettison);
    // The thrusters ask nothing where no key is theirs.
    input::input_state in(keys);
    controls::thruster_latch latch;
    for (const char* k : {"key:w", "key:a", "key:s", "key:d", "key:q", "key:e"})
        in.handle({input::input_event::kind::button, k, true, 0, 0, false});
    latch.note(in);
    const auto t = latch.take();
    EXPECT_EQ(t.sway, 0);
    EXPECT_EQ(t.heave, 0);
    EXPECT_EQ(t.roll, 0);
    // The flight layers read the same latch: a layer without thrusters would answer none.
    controls::original_flight_controls layer;
    EXPECT_EQ(layer.take_thrusters().sway, 0);
    controls::quick_flight_controls quick;
    EXPECT_EQ(quick.take_thrusters().heave, 0);
}

TEST(long_ebb_controls,
     the_pads_dpad_and_west_and_north_buttons_are_the_thrusters_and_no_other_order) {
    const auto actions = long_ebb_actions();
    struct button {
        const char* code;
        const char* key; // the keyboard's key of the same thruster
        int controls::thruster_orders::* axis;
        int sign;
    };
    // D-pad up and down heave, left and right sway, West rolls left and North rolls right (the
    // same signs as W, S, A, D, Q and E).
    const button buttons[] = {{"pad:dpad_up", "key:w", &controls::thruster_orders::heave, 1},
                              {"pad:dpad_down", "key:s", &controls::thruster_orders::heave, -1},
                              {"pad:dpad_left", "key:a", &controls::thruster_orders::sway, -1},
                              {"pad:dpad_right", "key:d", &controls::thruster_orders::sway, 1},
                              {"pad:west", "key:q", &controls::thruster_orders::roll, 1},
                              {"pad:north", "key:e", &controls::thruster_orders::roll, -1}};
    for (const auto& b : buttons) {
        bench pad(actions);
        controls::thruster_latch latch;
        pad.key(b.code);
        latch.note(pad.in);
        const auto taken = latch.take();
        EXPECT_EQ(taken.*b.axis, b.sign) << b.code;
        EXPECT_EQ(std::abs(taken.heave) + std::abs(taken.sway) + std::abs(taken.roll) +
                      std::abs(taken.surge),
                  1)
            << b.code << " moves one axis only";
        // The button is no other order of the cockpit.
        const auto orders = pad.orders();
        EXPECT_FALSE(orders.fighter) << b.code;
        EXPECT_FALSE(orders.navigate) << b.code;
        EXPECT_FALSE(orders.pause) << b.code;
        // The key of the same thruster agrees with it.
        bench by_key(actions);
        controls::thruster_latch keyed;
        by_key.key(b.key);
        keyed.note(by_key.in);
        EXPECT_EQ(keyed.take().*b.axis, b.sign) << b.key;
    }
    // No other action of the fight has any of the six buttons: the menus and the trade page, which
    // do, are screens of their own.
    for (const auto& entry : actions.table())
        for (const auto whole = actions.defaults(); const auto& code : whole.codes(entry.action))
            for (const auto& b : buttons)
                if (code == b.code && (entry.where & 1) != 0) {
                    EXPECT_TRUE(entry.action.starts_with("flight.heave_") ||
                                entry.action.starts_with("flight.sway_") ||
                                entry.action.starts_with("flight.roll_"))
                        << entry.action << " has " << code;
                }
}
