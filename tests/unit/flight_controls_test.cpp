#include "games/common/controls/catalog.h"
#include "games/common/controls/original_flight_controls.h"
#include "games/common/controls/quick_flight_controls.h"
#include "games/common/ui/ui.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <gtest/gtest.h>
#include <span>
#include <string>
#include <utility>
#include <vector>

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

TEST(quick_flight_controls,
     steering_finely_keeps_to_the_frames_most_and_stops_when_the_mouse_does) {
    for (const auto& [now, most] : {std::pair{ship, 0x200}, {turret, 0x1000}, {craft, 0xC00}}) {
        quick_bench b;
        auto fine = now;
        fine.fine_mouse = true;
        b.move(3, -2);
        const auto turned = b.frame(fine);
        EXPECT_EQ(turned.yaw, 3 * 0x40); // (a pixel is a unit of steering on the default picture)
        EXPECT_EQ(turned.pitch, 2 * 0x40);
        b.move(1000, -1000);
        EXPECT_EQ(b.frame(fine).yaw, most);
        const auto after = b.frame(fine);
        EXPECT_EQ(after.yaw, 0) << "what was beyond the most is dropped";
        EXPECT_EQ(after.pitch, 0);
        auto held = fine;
        held.held = true;
        b.move(10, 0);
        EXPECT_EQ(b.frame(held).yaw, 0);
        EXPECT_EQ(b.frame(fine).yaw, 0) << "a beam's hold loses it";
    }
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

namespace {

/// The quick layer steered by the mouse over time, on the fight's clock as
/// `combat_screen::run_clock` keeps it: 70 ticks a second, the game's clock missing one tick in
/// seven and a frame on every fourth it counts (so a frame is 4 or 5 ticks), on a picture 1920
/// pixels across (a unit of steering is 6 of its pixels). `fine` is what a fight in the wide world
/// asks for; without it the layer steers as the original games' fights have it.
struct mouse_run {
    static constexpr int ticks_a_second = 70;
    std::shared_ptr<controls::flight_tuning> tuning = std::make_shared<controls::flight_tuning>();
    input::bindings keys = starspeed::games::ui::default_bindings();
    input::input_state in{keys};
    controls::quick_flight_controls quick{tuning};
    controls::flight_situation now{1, false, 0x4000}; // (the turret: a frame may turn up to 0x1000)
    int skip = 0, clock = 0, ticks_in_frame = 0, ticks = 0;
    struct frame_turn {
        int yaw = 0, ticks = 0;
        int pixels = 0; ///< how far the pointer moved in the frame's ticks
    };
    int x = 0, x_at_frame = 0;
    std::vector<frame_turn> frames;
    long long total = 0;

    mouse_run(double speed, bool fine) {
        tuning->mouse_speed = speed;
        now.fine_mouse = fine;
        in.set_space({320, 200, 6});
        in.handle(at(0));
    }
    static input::input_event at(int x) {
        return {input::input_event::kind::pointer, {}, false, x, 0};
    }
    /// A tick that sees the pointer at `places` in turn, and the frame if one comes after it.
    void tick(std::span<const int> places = {}) {
        for (const int place : places)
            in.handle(at(x = place));
        (void)quick.fly(in, now);
        ++ticks_in_frame;
        ++ticks;
        if (++skip >= 7)
            skip = 0;
        else if (++clock >= 4) {
            clock = 0;
            const int yaw = quick.take_turn(now).yaw;
            frames.push_back({yaw, ticks_in_frame, x - std::exchange(x_at_frame, x)});
            total += yaw;
            ticks_in_frame = 0;
        }
        in.end_tick();
    }
    void tick(int x) { tick(std::span<const int>(&x, 1)); }
    /// Ticks with nothing moved until the turn asked for so far is taken by a frame.
    void finish() {
        const auto had = frames.size();
        while (frames.size() == had)
            tick();
    }
    /// The pointer dragged at `pixels` a second for `seconds`, each tick seeing where it is then
    /// (as a recording replays it: every place is at a tick).
    void drag_by_ticks(double pixels, double seconds) {
        for (int t = 1; t <= static_cast<int>(seconds * ticks_a_second); ++t)
            tick(static_cast<int>(std::floor(t * pixels / ticks_a_second)));
    }
    /// The same drag as a window gives it: the pointer read once a pass of a 60 Hz loop, all of it
    /// seen by the first tick the pass runs (a pass runs one tick or two).
    void drag_by_passes(double pixels, double seconds) {
        int run = 0;
        for (int p = 1; p <= static_cast<int>(seconds * 60); ++p) {
            const int due = p * ticks_a_second / 60 - run;
            tick(static_cast<int>(std::floor(p * pixels / 60)));
            for (int extra = 1; extra < due; ++extra)
                tick();
            run += due;
        }
    }
    /// The turn a tick in each frame from the `from`th on (a frame's turn over its ticks): its
    /// spread over its mean.
    /// (`of_pointer`: the same of the pointer's own movement in whole pixels, as finely as the
    /// mouse can be told.)
    double spread(bool of_pointer = false, std::size_t from = 3) const {
        double sum = 0, squares = 0;
        int n = 0;
        for (std::size_t i = from; i < frames.size(); ++i) {
            const double rate = static_cast<double>(of_pointer ? frames[i].pixels : frames[i].yaw) /
                                frames[i].ticks;
            sum += rate;
            squares += rate * rate;
            ++n;
        }
        const double mean = sum / n;
        return std::sqrt(std::max(0.0, squares / n - mean * mean)) / mean;
    }
    /// How many frames from the `from`th on turned nothing.
    int stopped(std::size_t from = 3) const {
        int n = 0;
        for (std::size_t i = from; i < frames.size(); ++i)
            n += frames[i].yaw == 0;
        return n;
    }
};

/// The turn the mouse's movement of `pixels` asks for at `speed` on the run's picture, exactly.
double exact_turn(double pixels, double speed) {
    return pixels / 6 * speed * 0x40;
}

constexpr double mouse_speeds[] = {0.5, 1.0, 1.25, 2.0, 4.0};

} // namespace

TEST(quick_flight_controls, steering_finely_turns_as_far_in_all_as_the_whole_units_did) {
    for (const double speed : mouse_speeds) {
        // A steady drag, a slow one and back, and some shaking of the hand.
        const auto move = [](mouse_run& run) {
            run.drag_by_ticks(300, 2.0); // to 600
            int x = 600;
            for (int t = 0; t < 140; ++t)
                run.tick(x -= (t % 3 == 0 ? 1 : 0)); // (back, a pixel every third tick)
            for (int t = 0; t < 200; ++t)
                run.tick(x + (t * 7919 % 7) - 3);
            run.tick(x + 13);
            run.finish();
        };
        const double moved = 600 - 47 + 13; // (600 on, 47 back, 13 on)
        mouse_run fine(speed, true), whole(speed, false);
        move(fine);
        move(whole);
        // (Finely, within a step of turn of the movement's own; in whole units, within one unit,
        // which is the most the whole units could leave untold.)
        EXPECT_NEAR(static_cast<double>(fine.total), exact_turn(moved, speed), 1.0) << speed;
        EXPECT_NEAR(static_cast<double>(whole.total), exact_turn(moved, speed), speed * 0x40)
            << speed;
        EXPECT_NEAR(static_cast<double>(fine.total), static_cast<double>(whole.total), speed * 0x40)
            << speed;
    }
}

TEST(quick_flight_controls, steering_finely_turns_a_steady_or_slow_drag_evenly_frame_by_frame) {
    // The turn of a tick in each frame (a frame's turn over its 4 or 5 ticks), at the owner's mouse
    // speed of 1.25: its spread over its mean (cv), and how many frames turn nothing, for the
    // pointer as a recording gives it (a place at every tick) and as a 60 Hz loop gives it. The
    // pointer's own movement, in whole pixels, has a spread of its own (a frame of a slow drag
    // moves 2 pixels or 3): the fine steering is held to that, and no more.
    struct result {
        double cv, pointer_cv;
        int stopped;
    };
    const auto measure = [](bool fine, double pixels, bool by_passes) {
        mouse_run run(1.25, fine);
        if (by_passes)
            run.drag_by_passes(pixels, 6.0);
        else
            run.drag_by_ticks(pixels, 6.0);
        return result{run.spread(), run.spread(true), run.stopped()};
    };
    // A steady drag of 300 pixels a second: the whole units gave 3 or 4 of them a frame.
    const auto steady_whole = measure(false, 300, false), steady_fine = measure(true, 300, false);
    const auto steady_whole_live = measure(false, 300, true),
               steady_fine_live = measure(true, 300, true);
    EXPECT_GT(steady_whole.cv, 0.08);
    EXPECT_LT(steady_fine.cv, 0.03);
    EXPECT_LT(steady_fine.cv, steady_fine.pointer_cv + 0.005);
    EXPECT_GT(steady_whole_live.cv, 0.2);
    EXPECT_LT(steady_fine_live.cv, steady_fine_live.pointer_cv + 0.005);
    EXPECT_LT(steady_fine_live.cv, steady_whole_live.cv / 2);
    // A slow drag of 40 pixels a second: the whole units turned a frame and stopped for one or two.
    const auto slow_whole = measure(false, 40, false), slow_fine = measure(true, 40, false);
    const auto slow_whole_live = measure(false, 40, true), slow_fine_live = measure(true, 40, true);
    EXPECT_GT(slow_whole.cv, 0.8);
    EXPECT_GT(slow_whole.stopped, 30);
    EXPECT_LT(slow_fine.cv, 0.1);
    EXPECT_LT(slow_fine.cv, slow_fine.pointer_cv + 0.005);
    EXPECT_EQ(slow_fine.stopped, 0) << "a slow drag turns in every frame";
    EXPECT_GT(slow_whole_live.stopped, 30);
    EXPECT_EQ(slow_fine_live.stopped, 0);
    EXPECT_LT(slow_fine_live.cv, slow_fine_live.pointer_cv + 0.005);
    EXPECT_LT(slow_fine_live.cv, slow_whole_live.cv / 4);
    std::printf("cv of a tick's turn a frame, whole units -> fine (the pointer's own pixels): "
                "steady 300 px/s "
                "%.3f -> %.3f (%.3f), by a 60 Hz loop %.3f -> %.3f (%.3f); slow 40 px/s %.3f -> "
                "%.3f (%.3f), by a "
                "60 Hz loop %.3f -> %.3f (%.3f); frames of the slow drag that turned nothing in 6 "
                "s: %d -> %d, by "
                "a 60 Hz loop %d -> %d\n",
                steady_whole.cv, steady_fine.cv, steady_fine.pointer_cv, steady_whole_live.cv,
                steady_fine_live.cv, steady_fine_live.pointer_cv, slow_whole.cv, slow_fine.cv,
                slow_fine.pointer_cv, slow_whole_live.cv, slow_fine_live.cv,
                slow_fine_live.pointer_cv, slow_whole.stopped, slow_fine.stopped,
                slow_whole_live.stopped, slow_fine_live.stopped);
}

TEST(quick_flight_controls, steering_finely_never_loses_a_pixel) {
    for (const double speed : mouse_speeds) {
        mouse_run run(speed, true);
        for (int x = 1; x <= 1000; ++x)
            run.tick(x);
        run.finish();
        EXPECT_NEAR(static_cast<double>(run.total), exact_turn(1000, speed), 1.0) << speed;
        // A pixel a tick turns every frame, by its share and no more.
        for (std::size_t i = 1; i + 1 < run.frames.size(); ++i) {
            EXPECT_GT(run.frames[i].yaw, 0) << speed << " frame " << i;
            EXPECT_LE(run.frames[i].yaw, std::ceil(exact_turn(run.frames[i].ticks, speed)) + 1)
                << speed;
        }
        // A pixel each way, again and again, turns back and forth by a pixel's share, and comes
        // back to nothing.
        mouse_run shaken(speed, true);
        for (int t = 0; t < 1000; ++t)
            shaken.tick(t % 2);
        shaken.tick(0);
        shaken.finish();
        EXPECT_NEAR(static_cast<double>(shaken.total), 0.0, 1.0) << speed;
        for (const auto& frame : shaken.frames)
            EXPECT_LE(std::abs(frame.yaw), std::ceil(exact_turn(1, speed)) + 1) << speed;
    }
}

TEST(quick_flight_controls,
     steering_finely_depends_on_the_ticks_the_pointer_reached_and_nothing_else) {
    const auto places = [](int t) { return static_cast<int>(std::floor(t * 4.3)) + (t * 31 % 5); };
    // The same places at the same ticks turn the same, frame by frame.
    mouse_run first(1.25, true), again(1.25, true);
    for (int t = 1; t <= 300; ++t) {
        first.tick(places(t));
        again.tick(places(t));
    }
    ASSERT_EQ(first.frames.size(), again.frames.size());
    for (std::size_t i = 0; i < first.frames.size(); ++i)
        EXPECT_EQ(first.frames[i].yaw, again.frames[i].yaw) << i;
    // The places of each frame's ticks seen all by its first tick, by its last, or each by its own:
    // the same turn in every frame (a frame turns by what the pointer moved in its ticks, however
    // they were split).
    const auto grouped = [&](int at) {
        mouse_run run(1.25, true);
        std::vector<int> pending;
        int t = 1;
        // (The run's frames end at ticks 4, 9, 13, 18, ... of its clock; the places of a frame's
        // ticks are put together and given to one of its ticks.)
        mouse_run clock_only(1.25, true);
        std::vector<int> ends;
        for (int k = 1; k <= 300; ++k) {
            const auto had = clock_only.frames.size();
            clock_only.tick();
            if (clock_only.frames.size() != had)
                ends.push_back(k);
        }
        for (const int end : ends) {
            std::vector<int> frame;
            for (int k = t; k <= end; ++k)
                frame.push_back(places(k));
            for (int k = t; k <= end; ++k) {
                if (at == 0 && k == t)
                    run.tick(frame);
                else if (at == 1 && k == end)
                    run.tick(frame);
                else if (at == 2)
                    run.tick(places(k));
                else
                    run.tick();
            }
            t = end + 1;
        }
        return run;
    };
    const auto by_first = grouped(0), by_last = grouped(1), each = grouped(2);
    ASSERT_EQ(by_first.frames.size(), each.frames.size());
    ASSERT_EQ(by_last.frames.size(), each.frames.size());
    for (std::size_t i = 0; i < each.frames.size(); ++i) {
        EXPECT_EQ(by_first.frames[i].yaw, each.frames[i].yaw) << i;
        EXPECT_EQ(by_last.frames[i].yaw, each.frames[i].yaw) << i;
    }
    // Moved into another frame, the movement turns there instead: the frames differ, but not what
    // they turn in all.
    mouse_run late(1.25, true), early(1.25, true);
    for (int t = 1; t <= 300; ++t) {
        early.tick(places(t));
        late.tick(places(t - t % 3)); // (the pointer seen up to two ticks late)
    }
    late.tick(places(300));
    early.finish();
    late.finish();
    EXPECT_NEAR(static_cast<double>(late.total), static_cast<double>(early.total), 1.0);
}

TEST(quick_flight_controls, the_original_games_fights_steer_by_whole_units_as_before) {
    // Without `fine_mouse` (the original games' fights) a frame turns by its whole units of
    // steering, rounded down, the rest kept for later: five pixels on the run's picture turn
    // nothing, the sixth a unit.
    mouse_run run(1.25, false);
    for (int x = 1; x <= 5; ++x)
        run.tick(x);
    run.finish();
    EXPECT_EQ(run.total, 0);
    run.tick(6);
    run.finish();
    EXPECT_EQ(run.total, 0x40 * 5 / 4);
    mouse_run fine(1.25, true);
    for (int x = 1; x <= 5; ++x)
        fine.tick(x);
    fine.finish();
    EXPECT_EQ(fine.total, static_cast<long long>(exact_turn(5, 1.25)));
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
