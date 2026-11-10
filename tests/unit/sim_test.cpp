#include "sim/schedule.h"
#include "sim/simulation.h"
#include "sim/world.h"

#include <chrono>
#include <gtest/gtest.h>
#include <string>

using namespace starspeed::sim;
using namespace std::chrono_literals;

namespace {
struct counter {
    int n = 0;
};
} // namespace

TEST(schedule, runs_in_order_and_supports_anchors) {
    schedule s;
    std::string log;
    s.add("a", [&](world&) { log += 'a'; });
    s.add("c", [&](world&) { log += 'c'; });
    s.insert_after("a", "b", [&](world&) { log += 'b'; });
    s.insert_before("a", "z", [&](world&) { log += 'z'; });
    EXPECT_EQ(s.names(), (std::vector<std::string>{"z", "a", "b", "c"}));
    world w;
    s.run(w);
    EXPECT_EQ(log, "zabc");
}

TEST(schedule, replace_wrap_remove) {
    schedule s;
    std::string log;
    s.add("a", [&](world&) { log += 'a'; });
    s.add("b", [&](world&) { log += 'b'; });
    s.wrap("a", [&](system_fn inner) {
        return [&, inner](world& w) {
            log += '<';
            inner(w);
            log += '>';
        };
    });
    s.replace("b", [&](world&) { log += 'B'; });
    world w;
    s.run(w);
    EXPECT_EQ(log, "<a>B");
    s.remove("a");
    EXPECT_FALSE(s.contains("a"));
    EXPECT_EQ(s.names(), std::vector<std::string>{"b"});
}

TEST(schedule, rejects_bad_names) {
    schedule s;
    s.add("a", [](world&) {});
    EXPECT_THROW(s.add("a", [](world&) {}), std::invalid_argument);
    EXPECT_THROW(s.insert_after("nope", "x", [](world&) {}), std::invalid_argument);
    EXPECT_THROW(s.replace("nope", [](world&) {}), std::invalid_argument);
    EXPECT_THROW(s.remove("nope"), std::invalid_argument);
}

TEST(world, holds_entities_and_components) {
    world w;
    const auto e = w.ecs.create();
    w.ecs.emplace<counter>(e, counter{5});
    EXPECT_EQ(w.ecs.get<counter>(e).n, 5);
}

TEST(simulation, step_runs_systems_and_publishes_events) {
    world w;
    schedule s;
    starspeed::ext::event_bus bus;
    std::string log;
    bus.subscribe<tick_begin>([&](tick_begin& e) { log += "B" + std::to_string(e.tick); });
    bus.subscribe<tick_end>([&](tick_end& e) { log += "E" + std::to_string(e.tick); });
    s.add("sys", [&](world& wd) { log += "S" + std::to_string(wd.tick()); });
    simulation sim(w, s, bus);
    sim.step();
    sim.step();
    EXPECT_EQ(log, "B0S0E0B1S1E1");
    EXPECT_EQ(w.tick(), 2u);
}

TEST(simulation, accumulates_slices_exactly) {
    world w;
    schedule s;
    starspeed::ext::event_bus bus;
    simulation sim(w, s, bus);
    // Feed time in 7 ms slices that do not divide a tick evenly.
    int total = 0;
    std::chrono::nanoseconds fed{0};
    while (fed < 10s) {
        total += sim.advance(7ms, 1000);
        fed += 7ms;
    }
    // 1429 slices = 10.003 s = 700.21 ticks: no tick lost or gained to rounding.
    EXPECT_EQ(total, 700);
    EXPECT_EQ(w.tick(), 700u);
}

TEST(simulation, advance_with_whole_seconds) {
    world w;
    schedule s;
    starspeed::ext::event_bus bus;
    simulation sim(w, s, bus);
    EXPECT_EQ(sim.advance(1s, 1000), 70);
    EXPECT_NEAR(sim.fraction(), 0.0, 1e-12);
}

TEST(simulation, honours_the_configured_rate) {
    world w{starspeed::core::sim_clock{35}};
    schedule s;
    starspeed::ext::event_bus bus;
    simulation sim(w, s, bus);
    EXPECT_EQ(sim.advance(1s, 1000), 35);
}

TEST(simulation, caps_catch_up_after_a_stall) {
    world w;
    schedule s;
    starspeed::ext::event_bus bus;
    simulation sim(w, s, bus);
    EXPECT_EQ(sim.advance(10s, 8), 8);
    EXPECT_EQ(sim.advance(0ns, 8), 0); // backlog was dropped
}

TEST(simulation, reports_fractional_progress) {
    world w;
    schedule s;
    starspeed::ext::event_bus bus;
    simulation sim(w, s, bus);
    // Half a tick: 1/140 s.
    sim.advance(std::chrono::nanoseconds{7'142'857});
    EXPECT_NEAR(sim.fraction(), 0.5, 1e-6);
}
