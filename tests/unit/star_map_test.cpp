// The star map in three dimensions: its sums (places found again under the pointer, all of the
// cluster in the window however it is turned), how it moves, and the chart that shows it: what the
// keys, the pointer and a gamepad do, and that a drag never sends the ship anywhere.
#include "games/common/screens/star_map_view.h"
#include "render/indexed_renderer.h"
#include "render/two_plane_renderer.h"
#include "unit/chart_rig.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <gtest/gtest.h>
#include <memory>
#include <optional>
#include <string>
#include <tuple>
#include <vector>

using namespace starspeed;
using namespace starspeed::games;
using screens::chart_layout;
namespace star_map = screens::star_map;
using star_map::vec3;

namespace {

const star_map::window page{0, 0, 640, 360, 320, 180, 1};

std::vector<vec3> cluster() {
    return {star_map::place_of(60, 120, 20), star_map::place_of(150, 50, 10),
            star_map::place_of(250, 130, 90), star_map::place_of(200, 70, 60)};
}

chart_layout space_layout() {
    chart_layout l;
    l.space = {640, 360, core::layout_space::pixel_shape::square};
    l.view = {0, 0, 640, 360};
    l.centre = {320, 180};
    l.bar = {120, 304}, l.bar_width = 400;
    l.course_colour = 0x41, l.track_colour = 0x42, l.ship_box = 0x43, l.start_box = 0x44,
    l.chosen_box = 0x45, l.box_half = 6;
    auto& m = l.map.emplace();
    m.picture = "map";
    m.names = chart_layout::map_look::name_marks{{0, -24}, 0x50, 0x51};
    m.dots = chart_layout::map_look::system_dots{0x60, 4};
    l.mode = chart_layout::mode_kind::space;
    return l;
}

/// A chart in three dimensions on a session of its own, driven by input.
struct space_run {
    test::chart_rig rig;
    std::unique_ptr<session> run;
    screens::starmap_screen* chart = nullptr;
    int journeys = 0, emergencies = 0;

    explicit space_run(bool turning = true, bool over_a_fight = false,
                       const chart_layout& layout = space_layout()) {
        // (The rig's far systems would leave the rest in a heap: the map is of the nearer ones.)
        std::erase(rig.systems, rig.systems[5]);
        auto made = rig.chart(layout, true);
        chart = made.get();
        chart->set_turning(turning);
        screens::starmap_screen::map_assets map;
        auto picture = std::make_shared<content::image>();
        picture->width = 640, picture->height = 360;
        picture->pixels.assign(640 * 360, 0x10);
        map.picture = picture;
        chart->set_map(std::move(map));
        chart->set_travel([this](entt::entity, std::string& refusal) {
            ++journeys;
            refusal = "TOO FAR";
            return std::unique_ptr<ui::screen>();
        });
        if (over_a_fight)
            chart->set_emergency([this](entt::entity, std::string& refusal) {
                ++emergencies;
                refusal = "NOT NOW";
                return std::unique_ptr<ui::screen>();
            });
        run = std::make_unique<session>(test::chart_font(), ui::default_bindings());
        run->screens().push(std::move(made));
        run->tick();
    }
    void button(const std::string& code, bool down) {
        run->feed({input::input_event::kind::button, code, down, 0, 0});
    }
    void point(int x, int y) {
        test::point(*run, x, y);
        run->tick();
    }
    void ticks(int n) {
        for (int i = 0; i < n; ++i)
            run->tick();
    }
    const star_map::camera& eye() const { return chart->space_motion()->eye(); }
    chart_layout::point place(std::size_t i) const {
        const auto at = chart->shown_at(rig.systems[i]);
        return {at->x, at->y};
    }
    /// A system with no other near it in the picture, that is not the chosen one.
    std::size_t lone() const {
        for (std::size_t i = 0; i < rig.systems.size(); ++i) {
            if (rig.systems[i] == chart->selected())
                continue;
            const auto at = place(i);
            bool alone = true;
            for (std::size_t j = 0; j < rig.systems.size(); ++j)
                alone = alone && (j == i || std::hypot(place(j).x - at.x, place(j).y - at.y) > 30);
            if (alone)
                return i;
        }
        ADD_FAILURE() << "every system has another by it";
        return 0;
    }
};

} // namespace

// ------------------------------------------------------------------ the sums

TEST(star_map,
     every_system_is_in_the_window_however_the_map_is_turned_and_is_found_under_its_place) {
    const auto places = cluster();
    std::vector<star_map::system> systems;
    for (const auto& p : places)
        systems.push_back({p, "A", 15, 4, 15});
    star_map::motion m(page, places, true);
    for (int turn = 0; turn < 360; turn += 5) {
        auto eye = m.eye();
        eye.turn = turn;
        const star_map::view v(page, eye);
        for (std::size_t i = 0; i < places.size(); ++i) {
            const auto s = v.at(places[i]);
            ASSERT_TRUE(s);
            EXPECT_GE(s->x, 40) << turn;
            EXPECT_LE(s->x, 600) << turn;
            EXPECT_GE(s->y, 30) << turn;
            EXPECT_LE(s->y, 330) << turn;
            // The system found there is it, or one nearer the eye that covers the point.
            const auto found = star_map::under(v, systems, s->x, s->y, 20);
            ASSERT_TRUE(found);
            if (*found != i) {
                EXPECT_LT(v.at(places[*found])->depth, s->depth);
            }
        }
    }
}

TEST(star_map, a_map_that_fills_its_window_reaches_the_room_left_at_its_edges_and_never_goes_over) {
    const auto places = cluster();
    const star_map::margins room{50, 40, 24};
    star_map::motion::start start;
    start.fill = room;
    star_map::motion m(page, places, true, start);
    EXPECT_LT(m.eye().distance, star_map::motion(page, places, true).eye().distance * .8);
    // (Tilted as the player tilts it, and from there back.)
    for (int tip = 0; tip < 30; ++tip) {
        double left = 1e9, right = -1e9, top = 1e9, bottom = -1e9;
        for (int turn = 0; turn < 360; ++turn) {
            auto eye = m.eye();
            eye.turn = turn;
            const star_map::view v(page, eye);
            for (const auto& p : places) {
                const auto s = v.at(p);
                ASSERT_TRUE(s);
                left = std::min(left, s->x), right = std::max(right, s->x);
                top = std::min(top, s->y), bottom = std::max(bottom, s->y);
            }
        }
        const double least = std::min({left - room.sides, 640 - room.sides - right,
                                       top - room.above, 360 - room.below - bottom});
        EXPECT_GT(least, -1.5) << m.eye().tilt;
        EXPECT_LT(least, 6) << m.eye().tilt;
        m.push(0, tip < 8 ? -4 : 5);
    }
    // It goes round at the distance it has.
    const double distance = m.eye().distance;
    for (int i = 0; i < 2800; ++i) {
        m.tick();
        ASSERT_EQ(m.eye().distance, distance);
    }
}

TEST(star_map, a_map_that_fills_its_window_goes_back_from_above_little_by_little) {
    star_map::motion::start start;
    start.fill = star_map::margins{50, 40, 24};
    star_map::motion m(page, cluster(), false, start);
    const auto opened = m.eye();
    m.go_above();
    for (int i = 0; i < 60; ++i)
        m.tick();
    const auto above = m.eye();
    m.push(0, -(90 - opened.tilt));
    EXPECT_FALSE(m.above());
    for (int i = 0; i < 200; ++i) {
        const double before = m.eye().distance;
        m.tick();
        EXPECT_LT(std::abs(m.eye().distance / before - 1), .06) << i;
    }
    EXPECT_LE(above.distance, m.eye().distance * 1.5);
    EXPECT_NEAR(m.eye().distance, opened.distance, 1e-6);
    EXPECT_NEAR(orbit_view::length(m.eye().target - opened.target), 0, 1e-6);
}

TEST(star_map, pushed_on_the_way_to_the_view_from_above_or_back_it_goes_where_the_player_had_it) {
    auto level = cluster();
    for (auto& p : level)
        p.z = 10 + p.z / 10; // (as in a game saved while the systems lay nearly level)
    star_map::motion::start start;
    start.fill = star_map::margins{50, 40, 24};
    for (const auto& places : {cluster(), level})
        for (const bool moved : {false, true})
            for (const bool back : {false, true})
                for (const int ticks : {0, 1, 7, 14, 21, 27, 28, 40}) {
                    star_map::motion m(page, places, false, start);
                    const auto fitted = m.eye();
                    if (moved)
                        m.zoom(.7), m.slide(40, -25);
                    const auto had = m.eye();
                    if (back) {
                        m.go_above();
                        for (int i = 0; i < 60; ++i)
                            m.tick();
                    }
                    m.go_above();
                    for (int i = 0; i < ticks; ++i)
                        m.tick();
                    const auto left = m.eye();
                    m.push(0, 0);
                    EXPECT_NEAR(m.eye().distance, left.distance, 1e-9) << "no jump";
                    m.push(3, fitted.tilt - left.tilt);
                    for (int i = 0; i < 300; ++i)
                        m.tick();
                    const std::string when = std::string(moved ? "moved " : "") +
                                             (back ? "back " : "there ") + std::to_string(ticks);
                    EXPECT_NEAR(m.eye().tilt, fitted.tilt, 1e-6) << when;
                    EXPECT_NEAR(m.eye().distance, had.distance, 1e-6) << when;
                    EXPECT_NEAR(orbit_view::length(m.eye().target - had.target), 0, 1e-6) << when;
                }
}

TEST(star_map, the_middle_stays_where_it_is_however_the_map_is_moved) {
    star_map::motion::start start;
    start.fill = star_map::margins{50, 40, 24};
    star_map::motion m(page, cluster(), false, start);
    const auto middle = m.middle();
    EXPECT_NEAR(orbit_view::length(middle - m.eye().target), 0, 1e-9);
    EXPECT_GE(middle.z, 10);
    EXPECT_LE(middle.z, 90);
    for (const double down : {-20., 30., 40.}) {
        m.push(0, down);
        EXPECT_NEAR(orbit_view::length(m.middle() - middle), 0, 1e-9);
    }
}

TEST(star_map, one_system_alone_is_not_looked_at_from_beside_it) {
    star_map::motion::start start;
    start.fill = star_map::margins{50, 40, 24};
    const std::vector<vec3> one{{5, 6, 7}};
    const star_map::motion m(page, one, false, start);
    EXPECT_NEAR(m.eye().distance, star_map::motion(page, one, false).eye().distance, .5);
    EXPECT_GT(m.eye().distance, 12);
}

TEST(star_map, the_room_left_free_leaves_a_quarter_of_the_window_with_its_middle) {
    EXPECT_TRUE(star_map::leaves_a_map(page, {50, 40, 24}));
    EXPECT_TRUE(star_map::leaves_a_map(page, {240, 40, 24}));
    EXPECT_FALSE(star_map::leaves_a_map(page, {241, 40, 24}));
    EXPECT_FALSE(star_map::leaves_a_map(page, {50, 400, 24}));
    EXPECT_FALSE(star_map::leaves_a_map(page, {50, 200, 24})) << "the middle is not in it";
}

TEST(star_map, depth_tells_near_from_far_more_strongly) {
    star_map::camera eye{{0, 0, 0}, 0, 30, 300};
    const auto apart = [&] {
        const star_map::view v(page, eye);
        return v.at({0, -80, 0})->size / v.at({0, 80, 0})->size;
    };
    const double as_seen = apart();
    eye.depth = 2;
    EXPECT_NEAR(apart(), as_seen * as_seen, 1e-9);
}

TEST(star_map, the_lights_are_behind_every_system_and_about_as_many_however_it_is_seen) {
    const star_map::dust lights{15, star_map::dust_behind(80)};
    ASSERT_EQ(star_map::dust_behind(80).front().way.x, lights.all.front().way.x);
    auto level = cluster();
    for (auto& p : level)
        p.z = 10 + p.z / 10;
    star_map::motion::start fills;
    fills.fill = star_map::margins{50, 40, 24};
    for (const auto& places : {cluster(), level, std::vector<vec3>{{5, 6, 7}}})
        for (const auto& start : {fills, star_map::motion::start{}})
            for (const double zoom : {1.0, .2, 4.0})
                for (const bool slid : {false, true})
                    for (const double tilt : {4., 30., 60., 90.}) {
                        star_map::motion m(page, places, false, start);
                        m.push(0, tilt - m.eye().tilt);
                        m.zoom(zoom);
                        if (slid)
                            m.slide(300, 200);
                        for (int turn = 0; turn < 360; turn += 30, m.push(30, 0)) {
                            const auto v = m.seen_now();
                            star_map::picture p;
                            for (const auto& at : places)
                                p.systems.push_back({at, "A"});
                            p.reach = m.reach(), p.lights = lights;
                            double farthest = 0;
                            for (const auto& at : places)
                                if (const auto s = v.at(at))
                                    farthest = std::max(farthest, s->depth);
                            const auto seen = star_map::lights_in_sight(v, p);
                            for (const auto& light : seen)
                                ASSERT_GT(light.at.depth, farthest);
                            // (Fewer from close by, where less of the sky is in sight.)
                            EXPECT_GT(seen.size(), v.from().distance < m.reach() ? 20u : 35u)
                                << zoom << " " << slid << " " << tilt;
                            EXPECT_LT(seen.size(), 170u) << zoom << " " << slid << " " << tilt;
                        }
                    }
}

TEST(star_map, the_lights_pass_as_the_back_of_the_map_does_and_none_is_seen_through_a_system) {
    star_map::picture p;
    p.systems = {{{0, 0, 0}, "A", 15, 60}};
    p.reach = 100, p.lights = star_map::dust{15, star_map::dust_behind(80)};
    const star_map::view v(page, {{0, 0, 0}, 0, 20, 400}), later(page, {{0, 0, 0}, 1, 20, 400});
    for (const auto& light : star_map::lights_in_sight(v, p))
        EXPECT_GE(std::hypot(light.at.x - 320, light.at.y - 180), 60);
    // (The mean way of the lights that stay in sight, and that of a place at the back.)
    double way = 0;
    for (const auto& light : p.lights->all) {
        const auto a = v.at(light.way * 440), b = later.at(light.way * 440);
        if (a && b && a->depth > 500 && star_map::inside(page, a->x, a->y))
            way += b->x - a->x;
    }
    const vec3 back{0, 100, 0}, front{0, -100, 0};
    EXPECT_GT(way * (later.at(back)->x - v.at(back)->x), 0);
    EXPECT_LT(way * (later.at(front)->x - v.at(front)->x), 0);
}

TEST(star_map, of_two_systems_over_each_other_the_nearer_is_under_the_pointer) {
    const star_map::camera above{{0, 0, 0}, 0, 90, 400};
    const star_map::view v(page, above);
    const std::vector<star_map::system> systems{{{0, 0, -50}, "LOW", 15, 4, 15},
                                                {{0, 0, 50}, "HIGH", 15, 4, 15}};
    EXPECT_EQ(star_map::under(v, systems, 320, 180, 40), std::optional<std::size_t>(1));
    EXPECT_EQ(star_map::under(v, systems, 320, 260, 40), std::nullopt) << "out of reach";
}

TEST(star_map, a_system_outside_the_view_is_not_pointed_at_nor_any_from_outside_it) {
    const star_map::view v(page, {{0, 0, 0}, 0, 90, 400});
    // (One a little over the right edge, one a little inside the left.)
    const double across = 100 / (v.at({100, 0, 0})->x - 320); // (of the cluster to one of the page)
    const std::vector<star_map::system> systems{{{325 * across, 0, 0}, "OUT", 15, 4, 15},
                                                {{-315 * across, 0, 0}, "IN", 15, 4, 15}};
    const auto out = v.at(systems[0].at), in = v.at(systems[1].at);
    ASSERT_TRUE(out && in);
    ASSERT_GT(out->x, 640);
    ASSERT_LT(out->x, 660);
    ASSERT_GT(in->x, 0);
    EXPECT_EQ(star_map::under(v, systems, 639, 180, 60), std::nullopt);
    EXPECT_EQ(star_map::under(v, systems, 1, 180, 60), std::optional<std::size_t>(1));
    EXPECT_EQ(star_map::under(v, systems, -1, 180, 60), std::nullopt) << "the pointer is outside";
    EXPECT_EQ(star_map::under(v, systems, 639, 361, 60), std::nullopt);
}

TEST(star_map, a_middle_near_an_edge_still_shows_a_cluster_and_not_one_dot) {
    const auto places = cluster();
    const auto spread = [&](double x, double y, bool all_in) {
        auto in = page;
        in.centre_x = x, in.centre_y = y;
        const star_map::motion m(in, places, false);
        const auto v = m.seen_now();
        double left = 1e9, right = -1e9;
        for (const auto& p : places) {
            const auto s = v.at(p);
            EXPECT_TRUE(s);
            if (!s)
                continue;
            left = std::min(left, s->x), right = std::max(right, s->x);
            if (all_in) {
                EXPECT_TRUE(star_map::inside(in, s->x, s->y)) << x << "," << y;
            }
        }
        return right - left;
    };
    const double middle = spread(320, 180, true);
    // (The centre a layout has that gives none, in a view of 640 by 360.)
    const auto usual = screens::original_chart_layout().centre;
    EXPECT_GT(spread(usual.x, usual.y, true), middle / 4.5);
    EXPECT_GT(spread(600, 180, false), middle / 4.5);
    EXPECT_GT(spread(0, 0, false), middle / 4.5);
    EXPECT_GT(spread(639, 359, false), middle / 4.5);
}

TEST(star_map, from_above_the_page_is_the_flat_charts_x_across_and_y_down) {
    star_map::motion m(page, cluster(), true);
    m.go_above();
    for (int i = 0; i < 60; ++i)
        m.tick();
    EXPECT_TRUE(m.above());
    const auto v = m.seen_now();
    const auto a = v.at(star_map::place_of(100, 80, 40)), b = v.at(star_map::place_of(130, 80, 40)),
               c = v.at(star_map::place_of(100, 110, 40));
    ASSERT_TRUE(a && b && c);
    EXPECT_GT(b->x, a->x + 10);
    EXPECT_NEAR(b->y, a->y, 1e-6);
    EXPECT_GT(c->y, a->y + 10);
    EXPECT_NEAR(c->x, a->x, 1e-6);
}

TEST(star_map, a_line_that_goes_behind_the_eye_is_cut_and_one_wholly_behind_is_not_drawn) {
    const star_map::view v(page, {{0, 0, 0}, 0, 4, 100});
    const auto eye_side = star_map::vec3{0, -500, 0};
    const auto cut = v.line({0, 50, 0}, eye_side);
    ASSERT_TRUE(cut);
    EXPECT_TRUE(std::isfinite(cut->second.x) && std::isfinite(cut->second.y));
    EXPECT_FALSE(v.line(eye_side, {10, -600, 0}));
}

// ------------------------------------------------------------------ how it moves

TEST(star_map, it_goes_round_by_itself_in_forty_seconds_unless_it_is_stopped) {
    star_map::motion m(page, cluster(), true);
    const double from = m.eye().turn;
    for (int i = 0; i < 700; ++i)
        m.tick();
    EXPECT_NEAR(m.eye().turn, from + 90, .01);
    m.set_turning(false);
    const double stood = m.eye().turn;
    for (int i = 0; i < 700; ++i)
        m.tick();
    EXPECT_EQ(m.eye().turn, stood);
}

TEST(star_map, a_push_holds_the_turning_a_moment_and_from_above_it_stands) {
    star_map::motion m(page, cluster(), true);
    m.push(10, 5);
    const auto pushed = m.eye();
    EXPECT_NEAR(pushed.turn, 35, 1e-9);
    EXPECT_NEAR(pushed.tilt, 35, 1e-9);
    for (int i = 0; i < 60; ++i)
        m.tick();
    EXPECT_EQ(m.eye().turn, pushed.turn);
    for (int i = 0; i < 60; ++i)
        m.tick();
    EXPECT_GT(m.eye().turn, pushed.turn);
    const auto before = m.eye();
    m.go_above();
    for (int i = 0; i < 200; ++i)
        m.tick();
    EXPECT_EQ(m.eye().tilt, 90);
    EXPECT_EQ(m.eye().turn, 0);
    m.go_above(); // (and back to where it was seen from)
    for (int i = 0; i < 28; ++i)
        m.tick();
    EXPECT_NEAR(m.eye().tilt, before.tilt, 1e-9);
    EXPECT_NEAR(m.eye().turn, before.turn, 1e-9);
    EXPECT_NEAR(m.eye().distance, before.distance, 1e-9);
}

TEST(star_map, the_tilt_the_distance_and_the_slide_have_their_ends) {
    star_map::motion m(page, cluster(), false);
    const auto start = m.eye();
    m.push(0, 500);
    EXPECT_EQ(m.eye().tilt, star_map::motion::most_tilt);
    m.push(0, -500);
    EXPECT_EQ(m.eye().tilt, star_map::motion::least_tilt);
    for (int i = 0; i < 1000; ++i)
        m.zoom(.9), m.slide(50, 30);
    EXPECT_GT(m.eye().distance, start.distance * .1);
    EXPECT_LE(orbit_view::length(m.eye().target - start.target), m.reach() * 1.001);
    for (int i = 0; i < 1000; ++i)
        m.zoom(1.1);
    EXPECT_LT(m.eye().distance, start.distance * 5);
}

// ------------------------------------------------------------------ the drawing

TEST(star_map, no_name_lies_over_another_and_the_chosen_systems_is_always_there) {
    const auto font = test::chart_font();
    render::indexed_renderer r;
    r.begin_frame({640, 360, core::layout_space::pixel_shape::square});
    const star_map::view v(page, {{0, 0, 0}, 0, 90, 400});
    star_map::picture p;
    p.systems = {{{0, 0, 40}, "NEAREST", 3, 1, 31},
                 {{4, 0, 0}, "CHOSEN", 3, 1, 32},
                 {{150, 0, 0}, "APART", 3, 1, 33}};
    p.chosen = 1;
    star_map::draw(r, font, v, p);
    const auto& shown = r.screen_image().pixels;
    // (As many pixels as when each is alone: nothing lies over it.)
    for (std::size_t i = 0; i < 3; ++i) {
        render::indexed_renderer own;
        own.begin_frame({640, 360, core::layout_space::pixel_shape::square});
        star_map::picture one;
        one.systems = {p.systems[i]};
        star_map::draw(own, font, v, one);
        const auto ink = static_cast<std::uint8_t>(31 + i);
        const auto alone = std::ranges::count(own.screen_image().pixels, ink);
        EXPECT_GT(alone, 0);
        EXPECT_EQ(std::ranges::count(shown, ink), alone) << p.systems[i].name;
    }
    // Where there is no room for two, the chosen system's is there and the other left out.
    render::indexed_renderer small;
    small.begin_frame({640, 360, core::layout_space::pixel_shape::square});
    const star_map::window slit{0, 0, 60, 10, 30, 5, 1};
    p.systems.pop_back();
    star_map::draw_signs(small, font, star_map::view(slit, {{0, 0, 0}, 0, 90, 400}), p);
    EXPECT_EQ(std::ranges::count(small.screen_image().pixels, std::uint8_t{31}), 0);
    EXPECT_GT(std::ranges::count(small.screen_image().pixels, std::uint8_t{32}), 0);
}

TEST(star_map, a_name_keeps_its_place_and_goes_home_only_with_room_to_spare) {
    const auto font = test::chart_font();
    render::indexed_renderer r;
    r.begin_frame({640, 360, core::layout_space::pixel_shape::square});
    const star_map::view v(page, {{0, 0, 0}, 0, 90, 400});
    star_map::picture p;
    p.systems = {{{0, 0, 0}, "CHOSEN", 3, 1, 31}, {{0, 0, 0}, "OTHER", 3, 1, 32}};
    p.chosen = 0;
    star_map::name_places kept;
    // Drawn as far below the chosen one as `down`, whose own name's place is then free or not.
    const auto place = [&](double down) {
        p.systems[1].at = {0, -down, 0};
        star_map::draw_signs(r, font, v, p, &kept);
        EXPECT_EQ(kept.number.at(0), 0) << "the chosen one's stays where it belongs";
        return kept.number.at(1);
    };
    double leaves = 60, returns = 0;
    ASSERT_EQ(place(leaves), 0);
    while (leaves > 0 && place(leaves) == 0)
        leaves -= .25;
    ASSERT_GT(leaves, 0);
    EXPECT_GT(place(leaves), 0);
    for (returns = leaves; returns < 60 && place(returns) != 0;)
        returns += .25;
    EXPECT_LT(returns, 60);
    EXPECT_GT(returns, leaves + 2) << "a small movement does not send it to and fro";
}

TEST(smooth_line,
     a_slanted_line_has_soft_edges_in_true_colour_and_is_a_plain_line_in_palette_entries) {
    const core::layout_space space{64, 40, core::layout_space::pixel_shape::square};
    render::two_plane_renderer fine(3, space);
    const std::vector<content::rgb> colours{{0, 0, 0}, {255, 255, 255}};
    fine.set_palette(0, colours);
    fine.clear(0, 0);
    fine.smooth_line({}, 1, 5, 5, 50, 20, 1);
    std::vector<int> greys;
    const auto& image = fine.screen_image();
    for (std::size_t i = 0; i < image.pixels.size(); i += 4)
        if (image.pixels[i] > 0 && image.pixels[i] < 255)
            greys.push_back(image.pixels[i]);
    EXPECT_GT(greys.size(), 100u);
    // As much ink as a line of that length and width has, in pixels.
    double ink = 0;
    for (std::size_t i = 0; i < image.pixels.size(); i += 4)
        ink += image.pixels[i] / 255.0;
    EXPECT_NEAR(ink, std::hypot(45, 15) * 3 * 3, 20);

    render::indexed_renderer plain, line;
    plain.begin_frame(space), line.begin_frame(space);
    plain.smooth_line({}, 1, 5.2, 4.9, 50, 20.3, 1);
    line.line({}, {1, render::color_op::replace}, 5, 5, 50, 20);
    EXPECT_EQ(plain.screen_image().pixels, line.screen_image().pixels);
}

TEST(smooth_line, it_is_cut_to_the_view_and_a_place_that_is_no_number_draws_nothing) {
    const core::layout_space space{40, 40, core::layout_space::pixel_shape::square};
    render::two_plane_renderer r(2, space);
    const std::vector<content::rgb> colours{{0, 0, 0}, {255, 255, 255}};
    r.set_palette(0, colours);
    r.clear(0, 0);
    render::view v;
    v.origin_x = 10, v.origin_y = 10, v.max_x = 9, v.max_y = 9;
    r.smooth_line(v, 1, -1e7, 5, 1e7, 5, 2);
    r.smooth_dot(v, 1, 9, 9, 30);
    r.smooth_line(v, 1, std::nan(""), 0, 5, 5, 1);
    const auto& image = r.screen_image();
    for (int y = 0; y < 80; ++y)
        for (int x = 0; x < 80; ++x)
            if (x < 20 || x >= 40 || y < 20 || y >= 40) {
                ASSERT_EQ(image.pixels[static_cast<std::size_t>(y * 80 + x) * 4], 0)
                    << x << "," << y;
            }
}

// ------------------------------------------------------------------ the chart

TEST(space_chart, the_arrows_the_comma_and_the_dpad_choose_and_the_letters_turn_the_map) {
    space_run s;
    EXPECT_TRUE(s.chart->is_space());
    const auto first = s.chart->selected();
    s.run->tap("key:down");
    const auto second = s.chart->selected();
    EXPECT_NE(second, first);
    s.run->tap("key:left");
    EXPECT_EQ(s.chart->selected(), first);
    s.run->tap("key:.");
    EXPECT_EQ(s.chart->selected(), second);
    s.run->tap("pad:dpad_up");
    EXPECT_EQ(s.chart->selected(), first);
    const auto was = s.eye();
    test::hold(*s.run, "key:d", 10);
    EXPECT_NEAR(s.eye().turn, was.turn + 12, .2);
    test::hold(*s.run, "key:s", 10);
    EXPECT_NEAR(s.eye().tilt, was.tilt + 8, 1e-6);
    test::hold(*s.run, "pad:right_stick_up", 10);
    EXPECT_NEAR(s.eye().tilt, was.tilt, 1e-6);
    EXPECT_EQ(s.journeys, 0) << "S tips the map here";
    test::hold(*s.run, "key:z", 10);
    EXPECT_LT(s.eye().distance, was.distance);
    s.button("key:left_shift", true);
    const auto turn = s.eye().turn;
    test::hold(*s.run, "key:a", 10);
    EXPECT_EQ(s.eye().turn, turn);
    EXPECT_GT(orbit_view::length(s.eye().target - was.target), 1);
    s.button("key:left_shift", false);
    s.run->tap("key:return");
    EXPECT_EQ(s.journeys, 1);
    s.run->tap("pad:south");
    EXPECT_EQ(s.journeys, 2);
}

TEST(space_chart, space_and_the_sign_stop_and_start_the_turning_which_the_setting_starts) {
    space_run s;
    const auto turns = [&] {
        const double was = s.eye().turn;
        s.ticks(80);
        return s.eye().turn != was;
    };
    EXPECT_TRUE(turns());
    s.run->tap("key:space");
    EXPECT_FALSE(turns());
    s.run->tap("pad:north");
    EXPECT_TRUE(turns());
    const auto sign = s.chart->turning_sign();
    s.point(sign.x + sign.w / 2, sign.y + sign.h / 2);
    s.run->tap("mouse:left");
    EXPECT_FALSE(turns());
    s.run->tap("mouse:left");
    EXPECT_TRUE(turns());
    EXPECT_EQ(s.journeys, 0);
    space_run still(false);
    EXPECT_FALSE(still.chart->space_motion()->turning());
    still.run->tap("key:space");
    EXPECT_TRUE(still.chart->space_motion()->turning());
}

TEST(space_chart, pointing_chooses_a_click_let_go_goes_and_a_drag_never_does) {
    space_run s(false);
    s.point(1, 1);
    const auto i = s.lone();
    const auto at = s.place(i);
    s.point(at.x, at.y);
    EXPECT_EQ(s.chart->selected(), s.rig.systems[i]) << "pointing at it chooses it";
    // A drag that begins on the chosen system turns the map and goes nowhere.
    s.button("mouse:left", true);
    s.run->tick();
    EXPECT_EQ(s.journeys, 0) << "a press alone does not go";
    const auto was = s.eye();
    for (int step = 1; step <= 10; ++step)
        s.point(at.x + 8 * step, at.y);
    EXPECT_GT(s.eye().turn, was.turn + 20);
    s.point(at.x, at.y); // (and back to where it began: still a drag)
    s.button("mouse:left", false);
    s.run->tick();
    EXPECT_EQ(s.journeys, 0);
    EXPECT_EQ(s.chart->selected(), s.rig.systems[i]) << "nothing is chosen on the way";
    // A click goes as it is let go, though the pointer trembles.
    s.button("mouse:left", true);
    s.run->tick();
    s.point(at.x + 2, at.y + 1);
    EXPECT_EQ(s.journeys, 0);
    s.button("mouse:left", false);
    s.run->tick();
    EXPECT_EQ(s.journeys, 1);
    // A click on a system after a key chose another only chooses it.
    s.run->tap("key:down");
    ASSERT_NE(s.chart->selected(), s.rig.systems[i]);
    s.button("mouse:left", true);
    s.run->tick();
    s.button("mouse:left", false);
    s.run->tick();
    EXPECT_EQ(s.chart->selected(), s.rig.systems[i]);
    EXPECT_EQ(s.journeys, 1);
    // And one on nothing does nothing.
    s.point(3, 350);
    ASSERT_FALSE(s.chart->hovered());
    s.run->tap("mouse:left");
    EXPECT_EQ(s.journeys, 1);
}

TEST(space_chart, the_right_button_slides_the_map_and_the_wheel_goes_nearer) {
    space_run s(false);
    s.point(300, 200);
    const auto was = s.eye();
    s.button("mouse:right", true);
    s.point(340, 200);
    s.button("mouse:right", false);
    s.run->tick();
    EXPECT_EQ(s.eye().turn, was.turn);
    EXPECT_GT(orbit_view::length(s.eye().target - was.target), 1);
    const auto near = s.eye().distance;
    s.run->tap("mouse:wheel_up");
    EXPECT_LT(s.eye().distance, near);
    s.run->tap("mouse:wheel_down");
    EXPECT_NEAR(s.eye().distance, near, 1e-9);
    EXPECT_EQ(s.journeys, 0);
}

TEST(space_chart, a_system_moved_out_of_the_view_is_not_travelled_to) {
    // (The view is the page's left part: what is moved out of it is still on the page.)
    auto l = space_layout();
    l.view.width = 400, l.centre = {200, 180};
    space_run s(false, false, l);
    s.point(200, 350);
    std::size_t most = 0;
    for (std::size_t i = 0; i < s.rig.systems.size(); ++i)
        if (s.place(i).x > s.place(most).x)
            most = i;
    s.button("mouse:right", true);
    for (int i = 0; i < 40 && s.place(most).x < 405; ++i)
        s.point(200 + 5 * (i + 1), 350);
    s.button("mouse:right", false);
    s.run->tick();
    const auto out = s.place(most);
    ASSERT_GE(out.x, 400);
    ASSERT_LT(out.x, 640);
    const auto chosen = s.chart->selected();
    s.point(out.x + 1, out.y);
    s.point(out.x, out.y);
    EXPECT_FALSE(s.chart->hovered());
    s.run->tap("mouse:left");
    s.run->tap("mouse:left");
    EXPECT_EQ(s.journeys, 0);
    EXPECT_EQ(s.chart->selected(), chosen);
}

TEST(space_chart, the_rules_marks_stay_inside_the_view) {
    const auto marked = [](bool moved_out) {
        auto l = space_layout();
        l.view.width = 400, l.centre = {200, 180};
        space_run s(false, false, l);
        screens::chart_overlay put;
        for (const auto system : s.rig.systems)
            put.marks.push_back({system, "A LONG WORD", 0x74, 30, 0x75});
        s.chart->set_overlay([put] { return put; });
        s.point(200, 350);
        if (moved_out) {
            s.button("mouse:right", true);
            for (int i = 0; i < 40; ++i)
                s.point(200 + 10 * (i + 1), 350);
        }
        s.run->draw();
        const auto& image = s.run->renderer().screen_image();
        int in = 0, out = 0;
        for (int y = 0; y < image.height; ++y)
            for (int x = 0; x < image.width; ++x)
                if (image.pixels[static_cast<std::size_t>(y * image.width + x)] == 0x74)
                    ++(x < 400 ? in : out);
        return std::pair(in, out);
    };
    EXPECT_GT(marked(false).first, 0);
    EXPECT_EQ(marked(false).second, 0);
    EXPECT_EQ(marked(true).second, 0);
}

TEST(space_chart, a_change_of_the_setting_is_taken_by_a_map_that_is_open) {
    space_run s;
    bool setting = true;
    s.chart->follow_turning([&setting] { return setting; });
    s.ticks(2);
    EXPECT_TRUE(s.chart->space_motion()->turning());
    setting = false;
    s.ticks(1);
    EXPECT_FALSE(s.chart->space_motion()->turning());
    s.run->tap("key:space");
    s.ticks(5);
    EXPECT_TRUE(s.chart->space_motion()->turning()) << "Space still works after it";
    setting = true;
    s.ticks(1);
    EXPECT_TRUE(s.chart->space_motion()->turning());
}

TEST(space_chart, the_right_button_holds_the_map_still_moved_or_not) {
    space_run s;
    s.point(300, 200);
    s.button("mouse:right", true);
    s.ticks(1);
    const auto was = s.eye().turn;
    s.ticks(300);
    EXPECT_EQ(s.eye().turn, was);
    s.button("mouse:right", false);
    s.ticks(100);
    EXPECT_NE(s.eye().turn, was);
}

TEST(space_chart, a_system_that_drifts_under_a_pointer_at_rest_is_not_chosen) {
    space_run s;
    s.point(1, 1);
    s.point(320, 178);
    const auto chosen = s.chart->selected();
    bool passed = false;
    for (int i = 0; i < 2800; ++i) {
        s.run->tick();
        passed = passed ||
                 (s.chart->hovered() && s.rig.systems[*s.chart->hovered()] != s.chart->selected());
        ASSERT_EQ(s.chart->selected(), chosen);
    }
    EXPECT_TRUE(passed) << "no system came under it in a whole turn";
}

TEST(space_chart, over_a_fight_alt_with_s_or_return_asks_for_the_emergency_spindrive) {
    space_run s(true, true);
    const auto tilt = s.eye().tilt;
    s.button("key:left_alt", true);
    s.run->tap("key:s");
    EXPECT_EQ(s.emergencies, 1);
    EXPECT_EQ(s.eye().tilt, tilt) << "with Alt the letters do not move the map";
    s.run->tap("key:return");
    EXPECT_EQ(s.emergencies, 2);
    s.button("key:left_alt", false);
    s.run->tap("key:return");
    EXPECT_EQ(s.emergencies, 2);
    EXPECT_EQ(s.journeys, 1);
}

TEST(space_chart, the_same_input_gives_the_same_map_and_choice) {
    const auto play = [] {
        space_run s;
        for (int i = 0; i < 40; ++i)
            s.point(100 + 11 * i, 90 + 5 * i);
        s.button("mouse:left", true);
        for (int i = 0; i < 20; ++i)
            s.point(540 - 9 * i, 285 - 4 * i);
        s.button("mouse:left", false);
        s.ticks(200);
        return std::tuple(s.eye().turn, s.eye().tilt, s.chart->selected(), s.journeys);
    };
    EXPECT_EQ(play(), play());
}
