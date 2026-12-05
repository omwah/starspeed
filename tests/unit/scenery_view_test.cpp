// The far-off body of a system in the cockpit's view: a fixed disc as it always was, and the
// optional parts a pack may add (a direction in the world, a size from the distance, a fade).
#include "cockpit_test_assets.h"
#include "core/rng.h"
#include "games/common/combat/fight_world.h"
#include "games/common/combat/wide/wide_fight.h"
#include "games/common/screens/cockpit_compositor.h"
#include "games/common/screens/cockpit_layout.h"
#include "games/common/screens/screens.h"
#include "games/common/supply/cockpit_content_json.h"
#include "games/common/ui/ui.h"
#include "render/indexed_renderer.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <gtest/gtest.h>
#include <memory>
#include <set>
#include <string>
#include <utility>
#include <vector>

namespace {

using namespace starspeed;
using namespace starspeed::games;
using scenery_placing = screens::combat_screen::assets::scenery_placing;
using places_t = std::set<std::pair<int, int>>;

constexpr std::uint8_t body_colour = 255;

/// A species with nothing in either world (it flies the wide one if the fight does).
class wide_empty final : public combat::enemy_species {
public:
    int number() const override { return 2; }
    bool flies_wide() const override { return true; }
    void spawn_encounter(combat::world&, int, int) const override {}
    void think(combat::world&, int, const combat::senses&) const override {}
    void spawn_wide(combat::wide::wide_world&, int, int) const override {}
    void think_wide(combat::wide::wide_world&, int, const combat::senses&) const override {}
};

/// The three kinds of craft: the first flies straight (a kamikaze), the third is a fighter.
std::vector<std::uint8_t> weapon_table() {
    return {0x90, 0x01, 100, 0, 0, 0, 0, 0, 2, 0, 0, 1, 0, 0, 100, 100, 200, 0};
}

/// A picture of one colour all over.
std::shared_ptr<content::image> solid_body() {
    auto image = std::make_shared<content::image>();
    image->width = 16, image->height = 16;
    image->pixels.assign(16 * 16, body_colour);
    return image;
}

/// A cockpit with a body, and the same cockpit without one, run side by side so that the body's
/// pixels are those that differ.
class rig {
public:
    rig(const scenery_placing& view, bool wide, int drive_frames = 0, int dx = 0, int dy = 0) {
        for (int with = 0; with < 2; ++with) {
            auto a = test::cockpit_assets(screens::original_cockpit_layout());
            a.approach = true;
            // (Nothing else is in the view, so that nothing covers the body.)
            a.species = std::make_shared<wide_empty>();
            if (wide)
                a.world_numbers.world = combat::fight_world::kind::wide;
            a.drive_frames = drive_frames;
            // (A kamikaze that flies straight, and the craft to fly, for the views that are flown.)
            a.weapons = std::make_shared<combat::weapon_stats>(weapon_table());
            a.on_pod = [] {};
            if (with) {
                a.scenery = solid_body();
                a.scenery_radius = 30, a.scenery_dx = dx, a.scenery_dy = dy;
                a.scenery_view = view;
            }
            screen_[with] =
                std::make_unique<screens::combat_screen>(std::move(a), core::shared_rng(5));
        }
    }
    screens::combat_screen& body() { return *screen_[1]; }
    /// Holds shift (or lets it go) in the frames that follow, for the keys that want it.
    void hold_shift(bool down) { press("key:left_shift", down); }

    /// Runs one frame of both (with `key` held, if any) and gives the places the body is drawn.
    places_t frame(const char* key = nullptr) {
        if (key)
            press(key, true);
        std::vector<std::uint8_t> shown[2];
        int width = 1;
        for (int i = 0; i < 2; ++i) {
            ui::screen_context ctx{r_, input_, font_, theme_};
            (void)screen_[i]->update(ctx);
            screen_[i]->draw(ctx);
            const auto picture = r_.snapshot();
            shown[i] = picture.pixels;
            width = picture.width;
        }
        input_.end_tick();
        if (key)
            press(key, false);
        places_t places;
        for (std::size_t i = 0; i < shown[0].size(); ++i)
            if (shown[0][i] != shown[1][i] && shown[1][i] == body_colour)
                places.insert({static_cast<int>(i) % width, static_cast<int>(i) / width});
        return places;
    }

private:
    void press(const char* code, bool down) {
        input::input_event e;
        e.code = code;
        e.pressed = down;
        input_.handle(e);
    }

    std::unique_ptr<screens::combat_screen> screen_[2];
    content::font font_ = test::block_font();
    ui::theme theme_;
    input::bindings bindings_ = ui::default_bindings();
    input::input_state input_{bindings_};
    render::indexed_renderer r_{screens::original_cockpit_layout().space};
};

/// The middle of a set of places (x and y summed apart, over the count).
std::pair<double, double> middle(const places_t& places) {
    double x = 0, y = 0;
    for (const auto& p : places)
        x += p.first, y += p.second;
    const auto n = static_cast<double>(std::max<std::size_t>(1, places.size()));
    return {x / n, y / n};
}

scenery_placing looking(int x, int y, int z) {
    scenery_placing v;
    v.has_direction = true;
    v.direction = {x, y, z};
    return v;
}

scenery_placing sized() {
    scenery_placing v;
    v.body_radius = 100, v.distance = 1000, v.arrival = 4000, v.departure = 8000;
    return v;
}

/// Where a disc of `level` of fade is drawn, by `radius`, with the compositor alone.
places_t disc_places(int radius, int level) {
    const auto& l = screens::original_cockpit_layout();
    static const content::image body = *solid_body();
    screens::cockpit_compositor c(l);
    c.clear();
    c.disc(body, radius, 100, 50, l.window.x, l.window.y, l.window.w, l.window.h, level);
    places_t places;
    for (int y = 0; y < c.height(); ++y)
        for (int x = 0; x < c.width(); ++x)
            if (c.at(x, y) == body_colour)
                places.insert({x, y});
    return places;
}

} // namespace

TEST(scenery_view, without_the_new_keys_the_disc_is_fixed_as_it_was) {
    for (const bool wide : {false, true}) {
        rig fixed({}, wide, 0, 40, -10);
        const auto first = fixed.frame();
        EXPECT_GT(first.size(), 2000u) << wide; // (a disc of 30 pixels across)
        const auto where = middle(first);
        // Turning the ship does not move it.
        for (int i = 0; i < 30; ++i)
            (void)fixed.frame("key:left");
        const auto later = middle(fixed.frame());
        EXPECT_NEAR(later.first, where.first, 1.0) << wide;
        EXPECT_NEAR(later.second, where.second, 1.0) << wide;
    }
}

TEST(scenery_view, a_body_with_a_direction_slides_as_the_ship_turns_and_hides_behind) {
    for (const bool wide : {false, true}) {
        // Turned one way and the other, the body goes to opposite sides of where it was.
        double shift[2] = {0, 0};
        for (int way = 0; way < 2; ++way) {
            rig ahead(looking(1, 4, 0), wide);
            const auto at_first = ahead.frame();
            ASSERT_GT(at_first.size(), 100u) << wide;
            for (int i = 0; i < 40; ++i)
                (void)ahead.frame(way ? "key:left" : "key:right");
            const auto then = ahead.frame();
            ASSERT_FALSE(then.empty()) << wide << way;
            shift[way] = middle(then).first - middle(at_first).first;
        }
        EXPECT_GT(std::abs(shift[0]), 10) << wide;
        EXPECT_GT(std::abs(shift[1]), 10) << wide;
        EXPECT_LT(shift[0] * shift[1], 0) << wide;

        rig behind(looking(0, -1, 0), wide);
        EXPECT_TRUE(behind.frame().empty()) << wide;
        rig side(looking(-1, 0, 0), wide);
        EXPECT_TRUE(side.frame().empty()) << wide; // (a quarter turn off: outside the view)
    }
}

TEST(scenery_view, a_body_at_the_edge_is_drawn_in_part_and_only_in_the_window) {
    auto v = looking(1, 1, 0); // (45 degrees right: a speck of its middle lies off the edge)
    v.body_radius = 100, v.distance = 300, v.arrival = 300, v.departure = 300;
    rig edge(v, false);
    const auto places = edge.frame();
    ASSERT_FALSE(places.empty());
    const auto& w = screens::original_cockpit_layout().window;
    for (const auto& p : places) {
        EXPECT_GE(p.first, w.x);
        EXPECT_LT(p.first, w.x + w.w);
        EXPECT_GE(p.second, w.y);
        EXPECT_LT(p.second, w.y + w.h);
    }
}

TEST(scenery_view, the_apparent_size_follows_the_distance) {
    // Coming out of the drive: the body is further off at first and nears; the count of its pixels
    // never falls and ends at the resting size.
    rig arriving(sized(), false);
    arriving.body().come_out_of_drive();
    std::size_t last = 0;
    int frames = 0;
    while (arriving.body().coming_in() && frames++ < 2000) {
        const auto n = arriving.frame().size();
        EXPECT_GE(n, last) << frames;
        last = n;
    }
    const auto resting = arriving.frame().size();
    EXPECT_GE(resting, last);
    EXPECT_NEAR(static_cast<double>(resting), 3.14159 * 25 * 25, 3.14159 * 25 * 25 * 0.15);
    // The same body twice as far is half as wide, a quarter of the pixels.
    auto far = sized();
    far.distance = far.arrival = far.departure = 2000;
    rig twice(far, false);
    EXPECT_NEAR(static_cast<double>(twice.frame().size()) / static_cast<double>(resting), 0.25,
                0.04);
}

TEST(scenery_view, the_body_grows_no_larger_than_the_window_and_no_smaller_than_a_speck) {
    auto near = sized();
    near.distance = near.arrival = near.departure = 1;
    rig close(near, false);
    const auto& w = screens::original_cockpit_layout().window;
    const auto big = close.frame();
    EXPECT_LE(static_cast<int>(big.size()), w.w * w.h);
    int lowest = w.y + w.h, highest = 0;
    for (const auto& p : big)
        lowest = std::min(lowest, p.second), highest = std::max(highest, p.second);
    EXPECT_LE(highest - lowest + 1, w.h);
    auto far = sized();
    far.distance = far.arrival = far.departure = 1 << 24;
    rig speck(far, false);
    EXPECT_GE(speck.frame().size(), 5u);
}

TEST(scenery_view, in_the_drive_the_body_is_kept_and_recedes) {
    // (The fixed disc is gone at once when the drive runs; one with distances is drawn throughout.)
    rig leaving(sized(), false, 40);
    std::size_t last = 1u << 30, first = 0;
    for (int i = 0; leaving.body().driving() && i < 2000; ++i) {
        const auto n = leaving.frame().size();
        EXPECT_GT(n, 0u) << i;
        EXPECT_LE(n, last) << i;
        last = n;
        first = first ? first : n;
    }
    EXPECT_LT(last, first);
    rig old_way({}, false, 40);
    EXPECT_TRUE(old_way.frame().empty());
}

TEST(scenery_view, the_fade_mask_only_adds_pixels_as_it_rises_and_is_the_same_twice) {
    std::vector<places_t> steps;
    for (int level = 0; level <= 16; ++level)
        steps.push_back(disc_places(30, level));
    EXPECT_TRUE(steps.front().empty());
    for (std::size_t i = 1; i < steps.size(); ++i) {
        // Opening: each level's set holds the one before it (closing is the same read backwards).
        EXPECT_TRUE(std::includes(steps[i].begin(), steps[i].end(), steps[i - 1].begin(),
                                  steps[i - 1].end()))
            << i;
        EXPECT_GT(steps[i].size(), steps[i - 1].size()) << i;
        EXPECT_EQ(steps[i], disc_places(30, static_cast<int>(i))) << i;
    }
    // Complete at the end: the whole disc, as drawn with no fade; half way, about half.
    const auto whole = disc_places(30, screens::cockpit_compositor::fade_full);
    EXPECT_EQ(steps.back(), whole);
    EXPECT_NEAR(static_cast<double>(steps[8].size()), whole.size() / 2.0, whole.size() * 0.08);
}

TEST(scenery_view, the_fade_opens_over_the_arrival_and_closes_over_the_departure) {
    auto v = sized();
    v.fade = true;
    v.arrival = v.distance, v.departure = v.distance; // (the size stays: only the fade changes it)
    rig arriving(v, false);
    arriving.body().come_out_of_drive();
    places_t last;
    std::size_t opening = 0;
    for (int i = 0; arriving.body().coming_in() && i < 2000; ++i) {
        const auto now = arriving.frame();
        opening = opening ? opening : now.size();
        EXPECT_TRUE(std::includes(now.begin(), now.end(), last.begin(), last.end()));
        last = now;
    }
    const auto whole = arriving.frame();
    EXPECT_TRUE(std::includes(whole.begin(), whole.end(), last.begin(), last.end()));
    EXPECT_GT(whole.size(), 1500u);
    EXPECT_LT(opening, whole.size() / 4); // (the first frame shows a sparse sprinkle)

    rig leaving(v, false, 40);
    auto before = leaving.frame();
    EXPECT_GT(before.size(), 1500u);
    for (int i = 0; leaving.body().driving() && i < 2000; ++i) {
        const auto now = leaving.frame();
        EXPECT_TRUE(std::includes(before.begin(), before.end(), now.begin(), now.end())) << i;
        before = now;
    }
    EXPECT_LT(before.size(), 600u);

    // Twice over the same: the same places.
    rig again(v, false, 40);
    rig same(v, false, 40);
    for (int i = 0; i < 10; ++i)
        EXPECT_EQ(again.frame(), same.frame());
}

TEST(scenery_view, the_pack_file_reads_the_new_keys_and_refuses_what_does_not_fit) {
    const auto read = supply::read_cockpit_content_json(
        R"({"scenery": {"folder": "systems", "directions": [[1, 2, 3], [-4, 5, 0]],
            "distances": {"body_radius": 100, "resting": 1000, "arrival": 4000, "departure": 8000},
            "fade": true}})",
        "content/cockpit.json");
    ASSERT_TRUE(read) << read.error().message;
    EXPECT_EQ(read->scenery.directions.size(), 2u);
    EXPECT_EQ(read->scenery.directions[1], (std::array<int, 3>{-4, 5, 0}));
    EXPECT_EQ(read->scenery.view.body_radius, 100);
    EXPECT_EQ(read->scenery.view.arrival, 4000);
    EXPECT_TRUE(read->scenery.view.fade);
    // Absent: the old behaviour.
    const auto plain =
        supply::read_cockpit_content_json(R"({"scenery": {"folder": "s"}})", "c.json");
    ASSERT_TRUE(plain);
    EXPECT_TRUE(plain->scenery.directions.empty());
    EXPECT_EQ(plain->scenery.view.distance, 0);
    EXPECT_FALSE(plain->scenery.view.fade);

    const auto fails = [](const std::string& body, const std::string& expect) {
        const auto r = supply::read_cockpit_content_json(
            R"({"scenery": {"folder": "s", )" + body + "}}", "content/cockpit.json");
        ASSERT_FALSE(r) << body;
        EXPECT_NE(r.error().message.find(expect), std::string::npos) << r.error().message;
    };
    fails(R"("directions": [])", "'scenery' 'directions': must be a list of 1 to 16");
    fails(R"("directions": [[0, 0, 0]])", "'scenery' 'directions' 0: must not be all zero");
    fails(R"("directions": [[1, 2]])", "'scenery' 'directions' 0: must be a list of 3");
    fails(R"("directions": [[1, 2, 40000]])",
          "'scenery' 'directions' 0 2: must be a whole number from -32768 to 32767");
    fails(R"("distances": {"body_radius": 1})", "'scenery' 'distances': 'resting' is needed");
    fails(R"("distances": {"body_radius": 0, "resting": 1, "arrival": 1, "departure": 1})",
          "'scenery' 'distances' 'body_radius': must be a whole number");
    fails(R"("distances": {"body_radius": 1, "resting": 9, "arrival": 5, "departure": 9})",
          "'scenery' 'distances' 'arrival': must be at least 'resting'");
    fails(R"("distances": {"body_radius": 1, "resting": 9, "arrival": 9, "departure": 5})",
          "'scenery' 'distances' 'departure': must be at least 'resting'");
    fails(R"("fade": 1)", "'scenery' 'fade': must be true or false");
}

namespace {

/// Launches a craft from the screens of `r` (with `key`) and runs a few frames, so that it is
/// flown.
void launch_craft(rig& r, const char* key) {
    (void)r.frame(key);
    for (int i = 0; i < 3; ++i)
        (void)r.frame();
}

} // namespace

// The views that are flown: the craft the pilot flies from the moment it leaves, and the turret.

TEST(scenery_view, a_flown_craft_sees_the_body_where_it_faces_and_it_follows_the_craft) {
    const auto& l = screens::original_cockpit_layout();
    for (const bool wide : {false, true}) {
        rig flown(looking(0, 1, 0), wide);
        launch_craft(flown, "key:k");
        ASSERT_GT(flown.body().sim().viewpoint(), 1) << wide;
        const auto ahead = flown.frame();
        ASSERT_GT(ahead.size(), 100u) << wide;
        // (Straight ahead of the craft: the middle of its view, which is the whole width and the
        // top rows.)
        EXPECT_NEAR(middle(ahead).first, (l.space.width - 1) / 2.0, 3) << wide;
        EXPECT_NEAR(middle(ahead).second, (l.missile.view_h - 1) / 2.0, 3) << wide;
        // Turned the one way and the other the body goes to opposite sides.
        double shift[2] = {0, 0};
        for (int way = 0; way < 2; ++way) {
            rig turned(looking(1, 4, 0), wide);
            launch_craft(turned, "key:k");
            const auto before = turned.frame();
            ASSERT_GT(before.size(), 100u) << wide;
            for (int i = 0; i < 12; ++i)
                (void)turned.frame(way ? "key:left" : "key:right");
            const auto then = turned.frame();
            ASSERT_FALSE(then.empty()) << wide << way;
            shift[way] = middle(then).first - middle(before).first;
        }
        EXPECT_GT(std::abs(shift[0]), 5) << wide;
        EXPECT_GT(std::abs(shift[1]), 5) << wide;
        EXPECT_LT(shift[0] * shift[1], 0) << wide;
        // A fighter is flown in the same way.
        rig fighter(looking(0, 1, 0), wide);
        launch_craft(fighter, "key:f");
        ASSERT_GT(fighter.body().sim().viewpoint(), 1) << wide;
        EXPECT_GT(fighter.frame().size(), 100u) << wide;
    }
}

TEST(scenery_view, a_craft_that_looks_away_from_the_body_does_not_see_it) {
    for (const bool wide : {false, true}) {
        rig behind(looking(0, -1, 0), wide);
        launch_craft(behind, "key:k");
        ASSERT_GT(behind.body().sim().viewpoint(), 1) << wide;
        EXPECT_TRUE(behind.frame().empty()) << wide;
    }
}

TEST(scenery_view, the_body_is_drawn_in_the_flown_view_only_and_not_over_the_panel) {
    const auto& l = screens::original_cockpit_layout();
    auto v = looking(0, 1, 0);
    v.body_radius = 100, v.distance = v.arrival = v.departure = 1; // (as large as it gets)
    for (const bool wide : {false, true}) {
        rig flown(v, wide);
        launch_craft(flown, "key:k");
        const auto places = flown.frame();
        ASSERT_FALSE(places.empty()) << wide;
        for (const auto& p : places) {
            ASSERT_GE(p.first, 0) << wide;
            ASSERT_LT(p.first, l.space.width) << wide;
            ASSERT_GE(p.second, 0) << wide;
            ASSERT_LT(p.second, l.missile.view_h) << wide;
        }
    }
}

TEST(scenery_view, the_flown_body_has_the_size_the_distance_gives) {
    for (const bool wide : {false, true}) {
        auto near = looking(0, 1, 0);
        near.body_radius = 400, near.distance = near.arrival = near.departure = 8000;
        auto far = near;
        far.distance = far.arrival = far.departure = 16000;
        rig a(near, wide), b(far, wide);
        launch_craft(a, "key:k");
        launch_craft(b, "key:k");
        const auto big = a.frame().size(), small = b.frame().size();
        ASSERT_GT(big, 50u) << wide;
        EXPECT_NEAR(static_cast<double>(small) / static_cast<double>(big), 0.25, 0.06) << wide;
    }
}

TEST(scenery_view, the_turret_sees_the_body_over_the_whole_screen) {
    const auto& l = screens::original_cockpit_layout();
    for (const bool wide : {false, true}) {
        rig turret(looking(0, 1, 0), wide);
        (void)turret.frame("key:space");
        for (int i = 0; i < 3; ++i)
            (void)turret.frame();
        ASSERT_EQ(turret.body().sim().viewpoint(), 1) << wide;
        const auto places = turret.frame();
        ASSERT_GT(places.size(), 100u) << wide;
        EXPECT_NEAR(middle(places).first, (l.space.width - 1) / 2.0, 3) << wide;
        // (The middle of the whole screen, not of the missile's top rows.)
        EXPECT_NEAR(middle(places).second, (l.space.height - 1) / 2.0, 3) << wide;
        rig behind(looking(0, -1, 0), wide);
        (void)behind.frame("key:space");
        for (int i = 0; i < 3; ++i)
            (void)behind.frame();
        EXPECT_TRUE(behind.frame().empty()) << wide;
    }
}

TEST(scenery_view, the_escape_pod_that_makes_for_home_sees_only_stars) {
    rig pod(looking(0, 1, 0), true);
    pod.hold_shift(true);
    (void)pod.frame("key:escape");
    pod.hold_shift(false);
    ASSERT_GT(pod.body().sim().viewpoint(), 1);
    // (While it waits to go the pod is flown like any craft.)
    EXPECT_GT(pod.frame().size(), 100u);
    bool seen_leaving = false;
    for (int i = 0; i < 2000 && !seen_leaving; ++i)
        seen_leaving = pod.frame().empty();
    EXPECT_TRUE(seen_leaving);
    for (int i = 0; i < 20; ++i)
        EXPECT_TRUE(pod.frame().empty()) << i;
}

TEST(scenery_view, a_flown_view_without_a_body_picture_draws_nothing_of_one) {
    // (No picture of a body, as in the original games: whatever the view says of it, the frame is
    // the same.)
    std::vector<std::uint8_t> shown[2];
    for (int with = 0; with < 2; ++with) {
        auto a = test::cockpit_assets(screens::original_cockpit_layout());
        a.approach = true;
        a.species = std::make_shared<wide_empty>();
        a.weapons = std::make_shared<combat::weapon_stats>(weapon_table());
        if (with)
            a.scenery_view = looking(0, 1, 0), a.scenery_radius = 30;
        screens::combat_screen screen(std::move(a), core::shared_rng(5));
        content::font font = test::block_font();
        ui::theme theme;
        input::bindings bindings = ui::default_bindings();
        input::input_state input{bindings};
        render::indexed_renderer r{screens::original_cockpit_layout().space};
        ui::screen_context ctx{r, input, font, theme};
        input::input_event e;
        e.code = "key:k";
        e.pressed = true;
        input.handle(e);
        for (int i = 0; i < 6; ++i) {
            (void)screen.update(ctx);
            input.end_tick();
            e.pressed = false;
            input.handle(e);
        }
        ASSERT_GT(screen.sim().viewpoint(), 1);
        screen.draw(ctx);
        shown[with] = r.snapshot().pixels;
    }
    EXPECT_EQ(shown[0], shown[1]);
}
