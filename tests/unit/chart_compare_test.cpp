// TEMPORARY: the chart drawn by the code from before its layout record and by the record of the
// original games, over every state, key and step the chart has: every frame must be the same.
#include "unit/chart_rig.h"

#include <gtest/gtest.h>
#include <map>
#include <set>
#include <string>

using namespace starspeed;
using namespace starspeed::games;

namespace {

struct pair_of_charts {
    test::chart_rig rig[2];
    session s[2]{session(test::chart_font(), ui::default_bindings()),
                 session(test::chart_font(), ui::default_bindings())};
    screens::starmap_screen* map[2]{};
    std::map<std::string, std::set<bool>> seen;
    int frames = 0;

    explicit pair_of_charts(bool plain) {
        for (int i = 0; i < 2; ++i) {
            auto chart = rig[i].chart(screens::original_chart_layout(), plain);
            chart->use_old_code(i == 0);
            map[i] = chart.get();
            s[i].screens().push(std::move(chart));
        }
    }
    void note(const char* what, bool v) { seen[what].insert(v); }
    void compare() {
        const auto& a = s[0].draw();
        const auto pa = s[0].renderer().palette().colors;
        const auto& b = s[1].draw();
        const auto pb = s[1].renderer().palette().colors;
        ASSERT_EQ(a.pixels, b.pixels) << "frame " << frames;
        ASSERT_TRUE(pa == pb) << "palette of frame " << frames;
        ++frames;
        const auto& m = *map[1];
        note("informing", m.informing());
        note("waiting", m.waiting());
        note("status", !m.status().empty());
        note("flashing", m.flashing());
        note("star body", m.body() == 0);
        note("away from start", m.selected() != rig[1].here);
        note("ship between systems", rig[1].ship != std::array<std::int16_t, 3>{0, 0, 10});
        note("selected has state", m.selected() != rig[1].systems[4]);
        ASSERT_EQ(map[0]->camera().yaw, m.camera().yaw);
        ASSERT_EQ(map[0]->camera().pitch, m.camera().pitch);
        ASSERT_EQ(map[0]->camera().zoom, m.camera().zoom);
        ASSERT_EQ(map[0]->body(), m.body());
    }
    void ticks(int n) {
        for (int k = 0; k < n; ++k) {
            for (auto& one : s)
                one.tick();
            compare();
        }
    }
    void tap(const std::string& code) {
        for (auto& one : s)
            one.tap(code);
        compare();
    }
    void hold(const std::string& code, int n) {
        for (auto& one : s)
            one.feed({input::input_event::kind::button, code, true, 0, 0});
        ticks(n);
        for (auto& one : s)
            one.feed({input::input_event::kind::button, code, false, 0, 0});
        ticks(1);
    }
    void move(int x, int y) {
        for (auto& one : s)
            test::point(one, x, y);
        ticks(1);
    }
    void place_ship(std::array<std::int16_t, 3> at, int here) {
        for (auto& r : rig) {
            r.ship = at;
            r.here = r.systems[static_cast<std::size_t>(here)];
        }
    }
};

} // namespace

TEST(chart_compare, the_layout_record_draws_every_frame_as_the_code_before_it) {
    pair_of_charts p(false);
    p.ticks(75); // the wait for the data, and on
    // Turning and zooming by every key, and the slow spin.
    for (const char* key : {"key:left", "key:right", "key:up", "key:down", "key:z", "key:x"})
        p.hold(key, 9);
    p.hold("key:z", 40);
    p.hold("key:x", 80);
    // The pointer turns it.
    for (int k = 0; k < 12; ++k)
        p.move(100 + k * 13, 80 + (k % 3) * 9);
    // Every system in turn, by distance, and home.
    for (int k = 0; k < 9; ++k) {
        p.tap("key:.");
        p.ticks(4);
    }
    for (int k = 0; k < 3; ++k) {
        p.tap("key:,");
        p.ticks(4);
    }
    p.tap("key:h");
    p.ticks(4);
    // The ship between two systems: the course and the way come.
    p.place_ship({50, 20, 15}, 0);
    p.tap("key:.");
    p.ticks(10);
    p.place_ship({0, 0, 10}, 0);
    // A refusal in the bar, and its going.
    p.tap("key:s");
    p.ticks(300);
    // The information of each system: the star, then every planet, back, by keys and pointer.
    for (int system = 0; system < 9; ++system) {
        p.tap("key:i");
        p.ticks(30);
        for (int k = 0; k < 6; ++k) {
            p.tap("key:.");
            p.ticks(15);
            p.tap("key:m");
            p.ticks(5);
        }
        p.tap("key:right");
        p.ticks(5);
        p.tap("key:,");
        p.ticks(5);
        p.tap("key:left");
        p.ticks(5);
        p.move(20, 100);
        p.move(120, 100);
        p.ticks(8);
        p.move(10, 100);
        p.ticks(8);
        p.move(65, 100); // (past the original's least movement, not far past it)
        p.ticks(8);
        p.move(10, 100);
        p.ticks(8);
        p.tap("key:escape");
        p.ticks(5);
        p.tap("key:.");
        p.ticks(5);
    }
    for (const char* what : {"informing", "waiting", "status", "flashing", "star body",
                             "away from start", "ship between systems", "selected has state"})
        EXPECT_EQ(p.seen[what].size(), 2u) << what << " came out only one way";
    EXPECT_GT(p.frames, 1500);
}

TEST(chart_compare, the_plain_chart_draws_every_frame_as_the_code_before_it) {
    pair_of_charts p(true);
    p.ticks(5);
    for (int k = 0; k < 10; ++k) {
        p.tap("key:.");
        p.ticks(2);
    }
    p.tap("key:s");
    p.ticks(3);
    p.tap("key:h");
    p.ticks(3);
    EXPECT_EQ(p.seen["status"].size(), 2u);
}
