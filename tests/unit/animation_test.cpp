#include "games/common/animation/animation_system.h"

#include <gtest/gtest.h>

using namespace starspeed::games::animation;
using starspeed::core::byte_vector;

namespace {

/// Tiny assembler for animation programs.
struct program {
    byte_vector b;
    program& op(control_op o) {
        b.push_back(static_cast<std::uint8_t>(o));
        return *this;
    }
    program& w(int v) {
        b.push_back(static_cast<std::uint8_t>(v));
        b.push_back(static_cast<std::uint8_t>(v >> 8));
        return *this;
    }
    program& push(int v) {
        op(control_op::push);
        b.push_back(0);
        return w(v);
    }
    program& push_var(int i) {
        op(control_op::push);
        b.push_back(1);
        return w(i);
    }
    program& pop_var(int i) {
        op(control_op::pop_variable);
        return w(i);
    }
    program& jump(control_op o, int target) {
        op(o);
        return w(target);
    }
    /// Spawns actor `n` running the script at `script`.
    program& spawn(int script, int n, int parent, int x, int y, int rate, int transparent) {
        return push(script)
            .push(n)
            .push(parent)
            .push(x)
            .push(y)
            .push(rate)
            .push(transparent)
            .op(control_op::spawn);
    }
    // actor script ops
    program& a(actor_op o) {
        b.push_back(static_cast<std::uint8_t>(o));
        return *this;
    }
    program& show(int cel) {
        a(actor_op::show);
        b.push_back(static_cast<std::uint8_t>(cel));
        return *this;
    }
    program& at(std::size_t n) {
        b.resize(n, 0);
        return *this;
    }
};

} // namespace

TEST(animation, runs_arithmetic_and_variables) {
    program p;
    p.push(6).push(7).op(control_op::multiply).pop_var(3);        // v3 = 42
    p.push_var(3).push(2).op(control_op::subtract).pop_var(4);    // v4 = 40
    p.push(7).push(2).op(control_op::divide).pop_var(5);          // v5 = 3
    p.push(3).push(5).op(control_op::less).pop_var(6);            // v6 = 1
    p.push(3).push(5).op(control_op::greater_equal).pop_var(7);   // v7 = 0
    p.push(9).op(control_op::dup).op(control_op::add).pop_var(8); // v8 = 18
    p.op(control_op::end);
    animation_system a(p.b);
    auto r = a.run_control();
    ASSERT_TRUE(r) << r.error().message;
    EXPECT_EQ(*r, control_status::finished);
    EXPECT_EQ(a.variable(3), 42);
    EXPECT_EQ(a.variable(4), 40);
    EXPECT_EQ(a.variable(5), 3);
    EXPECT_EQ(a.variable(6), 1);
    EXPECT_EQ(a.variable(7), 0);
    EXPECT_EQ(a.variable(8), 18);
    EXPECT_TRUE(a.stack().empty());
    EXPECT_TRUE(a.finished());
}

TEST(animation, jumps_calls_and_returns) {
    program p;
    p.jump(control_op::jump, 10); // 0: skip over the subroutine
    p.at(10);
    p.jump(control_op::call, 30); // 10: call
    p.push(1).pop_var(1);         // after return
    p.op(control_op::end);
    p.at(30);
    p.push(5).pop_var(0).op(control_op::ret); // 30: subroutine
    animation_system a(p.b);
    ASSERT_TRUE(a.run_control());
    EXPECT_EQ(a.variable(0), 5);
    EXPECT_EQ(a.variable(1), 1);
}

TEST(animation, conditional_jumps) {
    program p;
    p.push(1).jump(control_op::jump_if, 12); // taken
    p.push(9).pop_var(0);
    p.at(12);
    p.push(0).jump(control_op::jump_if, 100); // not taken
    p.push(7).pop_var(1).op(control_op::end);
    animation_system a(p.b);
    ASSERT_TRUE(a.run_control());
    EXPECT_EQ(a.variable(0), 0);
    EXPECT_EQ(a.variable(1), 7);
}

TEST(animation, waits_for_the_requested_number_of_calls) {
    program p;
    p.push(3).op(control_op::wait).push(1).pop_var(0).op(control_op::end);
    animation_system a(p.b);
    int waits = 0;
    for (;;) {
        auto r = a.run_control();
        ASSERT_TRUE(r);
        if (*r == control_status::finished)
            break;
        ++waits;
        ASSERT_LT(waits, 20);
    }
    EXPECT_EQ(waits, 3);
    EXPECT_EQ(a.variable(0), 1);
}

TEST(animation, halt_stays_halted) {
    program p;
    p.op(control_op::halt);
    animation_system a(p.b);
    for (int i = 0; i < 3; ++i)
        EXPECT_EQ(*a.run_control(), control_status::waiting);
    EXPECT_FALSE(a.finished());
}

TEST(animation, events_come_out_most_recent_first) {
    program p;
    p.push(10)
        .op(control_op::raise_event)
        .push(20)
        .op(control_op::raise_event)
        .push(30)
        .op(control_op::raise_event)
        .op(control_op::end);
    animation_system a(p.b);
    ASSERT_TRUE(a.run_control());
    EXPECT_EQ(a.take_events(), (std::vector<std::int16_t>{30, 20, 10}));
    EXPECT_TRUE(a.take_events().empty());
}

TEST(animation, spawned_actors_run_their_own_scripts) {
    program p;
    p.spawn(100, 1, -1, 50, 60, 255, 1).op(control_op::end);
    p.at(100);
    p.show(7).a(actor_op::move).w(3).w(-2).show(8).a(actor_op::rewind);
    animation_system a(p.b);
    ASSERT_EQ(*a.run_control(), control_status::finished);
    ASSERT_TRUE(a.actors()[0].active);
    EXPECT_EQ(a.actors()[0].x, 50);
    EXPECT_EQ(a.actors()[0].y, 60);
    EXPECT_TRUE(a.actors()[0].transparent);

    ASSERT_TRUE(a.advance_actors()); // phase 0xFF + rate 255 passes 0xFF: runs to the first show
    EXPECT_EQ(a.actors()[0].cel, 7);
    auto v = a.visible();
    ASSERT_EQ(v.size(), 1u);
    EXPECT_EQ(v[0].x, 50);
    EXPECT_EQ(v[0].y, 60);
    ASSERT_TRUE(a.advance_actors()); // move, then show 8
    EXPECT_EQ(a.actors()[0].cel, 8);
    v = a.visible();
    EXPECT_EQ(v[0].x, 53);
    EXPECT_EQ(v[0].y, 58);
    ASSERT_TRUE(a.advance_actors()); // rewind, show 7 again (position persists)
    EXPECT_EQ(a.actors()[0].cel, 7);
}

TEST(animation, slow_actors_advance_when_their_phase_wraps) {
    program p;
    p.spawn(100, 1, -1, 0, 0, 128, 0).op(control_op::end); // rate 128: every second tick
    p.at(100);
    p.show(1).show(2).a(actor_op::rewind);
    animation_system a(p.b);
    ASSERT_TRUE(a.run_control());
    std::vector<int> cels;
    for (int t = 0; t < 8; ++t) {
        ASSERT_TRUE(a.advance_actors());
        cels.push_back(a.actors()[0].cel);
    }
    // The phase starts at 0xFF and the script runs whenever it exceeds 0xFF (then loses 0xFF):
    // 0xFF + 128 on tick 1, 0x80 + 128 = 0x100 on tick 2, then every second tick.
    EXPECT_EQ(cels, (std::vector<int>{1, 2, 2, 1, 1, 2, 2, 1}));
}

TEST(animation, loops_count_down) {
    program p;
    p.spawn(100, 1, -1, 0, 0, 255, 0).op(control_op::end);
    p.at(100);
    p.a(actor_op::loop_start).w(3); // 100
    p.a(actor_op::move).w(1).w(0);  // 103
    p.show(5);                      // 108
    p.a(actor_op::loop_end).w(103); // 110
    p.a(actor_op::deactivate);      // 113
    animation_system a(p.b);
    ASSERT_TRUE(a.run_control());
    std::vector<int> xs;
    for (int t = 0; t < 5; ++t) {
        ASSERT_TRUE(a.advance_actors());
        xs.push_back(a.actors()[0].x);
    }
    EXPECT_EQ(xs, (std::vector<int>{1, 2, 3, 3, 3}));
    EXPECT_FALSE(a.actors()[0].active); // ran out of loop, then deactivated
}

TEST(animation, children_hang_from_their_parents) {
    program p;
    p.spawn(100, 1, -1, 100, 50, 255, 1);
    p.spawn(110, 2, 1, 5, 6, 255, 1); // parent 1
    p.op(control_op::end);
    p.at(100);
    p.show(1).a(actor_op::pause);
    p.at(110);
    p.show(2).a(actor_op::pause);
    animation_system a(p.b);
    ASSERT_TRUE(a.run_control());
    ASSERT_TRUE(a.advance_actors());
    const auto v = a.visible();
    ASSERT_EQ(v.size(), 2u);
    EXPECT_EQ(v[0].x, 100);
    EXPECT_EQ(v[1].x, 100 + 5); // the parent's position plus its own origin
    EXPECT_EQ(v[1].y, 50 + 6);
}

TEST(animation, release_hide_and_unhide) {
    program p;
    p.spawn(100, 1, -1, 0, 0, 255, 0).spawn(100, 2, -1, 0, 0, 255, 0);
    p.push(1).op(control_op::hide);
    p.op(control_op::end);
    p.at(100);
    p.show(3).a(actor_op::pause);
    animation_system a(p.b);
    ASSERT_TRUE(a.run_control());
    ASSERT_TRUE(a.advance_actors());
    EXPECT_EQ(a.visible().size(), 1u); // actor 1 is hidden
    a.unhide_all();
    EXPECT_EQ(a.visible().size(), 2u);

    program q;
    q.spawn(100, 1, -1, 0, 0, 255, 0).push(1).op(control_op::release).op(control_op::end);
    q.at(100);
    q.show(3).a(actor_op::pause);
    animation_system b(q.b);
    ASSERT_TRUE(b.run_control());
    EXPECT_FALSE(b.actors()[0].active);
}

TEST(animation, a_spawn_with_no_number_takes_a_free_actor) {
    program p;
    p.spawn(100, -1, -1, 0, 0, 255, 0).spawn(100, -1, -1, 0, 0, 255, 0).op(control_op::end);
    p.at(100);
    p.show(1).a(actor_op::pause);
    animation_system a(p.b);
    ASSERT_TRUE(a.run_control());
    EXPECT_TRUE(a.actors()[0].active);
    EXPECT_TRUE(a.actors()[1].active);
    EXPECT_FALSE(a.actors()[2].active);
}

TEST(animation, rate_changes_and_restart) {
    program p;
    p.spawn(100, 1, -1, 10, 20, 255, 0).op(control_op::end);
    p.at(100);
    p.a(actor_op::set_position).w(1).w(2);
    p.a(actor_op::change_rate).w(-5);
    p.show(9);
    p.a(actor_op::restart);
    animation_system a(p.b);
    ASSERT_TRUE(a.run_control());
    ASSERT_TRUE(a.advance_actors());
    EXPECT_EQ(a.actors()[0].x, 1);
    EXPECT_EQ(a.actors()[0].rate, 250);
    // The next time the script runs it executes restart: position, rate and phase reset.
    ASSERT_TRUE(a.advance_actors());
    EXPECT_EQ(a.actors()[0].x, 1); // 0xFF phase + 250 wraps: restarts, then re-runs
}

TEST(animation, errors_are_reported_not_hangs) {
    {
        animation_system a(program().op(control_op::add).b); // pops an empty stack
        EXPECT_FALSE(a.run_control());
    }
    {
        animation_system a(byte_vector{0x77}); // not an opcode
        EXPECT_FALSE(a.run_control());
    }
    {
        animation_system a(byte_vector{}); // runs off the end
        EXPECT_FALSE(a.run_control());
    }
    {
        animation_system a(program().push(5).push(0).op(control_op::divide).b);
        EXPECT_FALSE(a.run_control());
    }
    {
        program p;
        p.spawn(100, 1, -1, 0, 0, 255, 0).op(control_op::end);
        p.at(100);
        p.a(actor_op::rewind); // never yields
        animation_system a(p.b);
        ASSERT_TRUE(a.run_control());
        EXPECT_FALSE(a.advance_actors());
    }
    {
        program p;
        p.op(control_op::jump).w(0); // an endless control loop...
        animation_system a(p.b);
        (void)a; // (documented: control scripts must wait)
    }
}
