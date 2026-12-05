// The far-off body of a system in the cockpit's view: a fixed disc as it always was, and the
// optional parts a pack may add (a direction in the world, a size from the distance, a fade).
#include "cockpit_test_assets.h"
#include "core/rng.h"
#include "games/common/combat/fight_world.h"
#include "games/common/combat/wide/wide_fight.h"
#include "games/common/screens/cockpit_compositor.h"
#include "games/common/screens/cockpit_layout.h"
#include "games/common/screens/scenery_sun.h"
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
constexpr std::uint8_t sun_colour = 200;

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

/// A sun to give a rig: where it stands and how big it is (its picture is of its own colour).
struct sun_setup {
    screens::combat_screen::assets::sun_placing view;
};

/// A cockpit with a body, and the same cockpit without one, run side by side so that the body's
/// pixels are those that differ.
class rig {
public:
    rig(const scenery_placing& view, bool wide, int drive_frames = 0, int dx = 0, int dy = 0,
        const sun_setup* sun = nullptr) {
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
                if (sun) {
                    auto picture = solid_body();
                    std::ranges::fill(picture->pixels, sun_colour);
                    a.scenery_sun = picture;
                    a.scenery_sun_view = sun->view;
                }
            }
            screen_[with] =
                std::make_unique<screens::combat_screen>(std::move(a), core::shared_rng(5));
        }
    }
    screens::combat_screen& body() { return *screen_[1]; }
    /// Holds shift (or lets it go) in the frames that follow, for the keys that want it.
    void hold_shift(bool down) { press("key:left_shift", down); }

    /// Runs one frame of both (with `key` held, if any) and gives the places the body is drawn.
    places_t frame(const char* key = nullptr, std::uint8_t colour = body_colour) {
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
            if (shown[0][i] != shown[1][i] && shown[1][i] == colour)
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

// A world and its sun: the second, smaller body beside the first, drawn first so that the world is
// over it.

namespace {

/// A world and its sun, as a view and a sun to give a rig.
struct pair_view {
    scenery_placing world;
    sun_setup sun;
};

/// A world at `d` (radius `world_r` at `distance`, in world units) and its sun `degrees` off on the
/// side `light` says, `sun_r` in radius at the same distance; both with a direction.
pair_view pair_at(std::array<int, 3> d, std::array<int, 2> light, int degrees,
                  std::int64_t world_r = 20, std::int64_t sun_r = 20,
                  std::int64_t distance = 1000) {
    pair_view p;
    p.world = looking(d[0], d[1], d[2]);
    p.world.body_radius = world_r,
    p.world.distance = p.world.arrival = p.world.departure = distance;
    p.sun.view.body_radius = sun_r;
    p.sun.view.light = light;
    p.sun.view.offset_degrees = degrees;
    p.sun.view.has_direction = true;
    const auto s = screens::sun_direction(d, light, degrees);
    p.sun.view.direction = s;
    return p;
}

/// How far in pixels an angle is from the middle of the window: half the layout's focal length
/// times the tangent.
double reach(int degrees) {
    return screens::original_cockpit_layout().focal / 2.0 *
           std::tan(degrees * 3.14159265358979323846 / 180.0);
}

} // namespace

TEST(scenery_pair, the_sun_stands_its_offset_from_the_world_on_the_lit_side) {
    struct way {
        std::array<int, 2> light;
        double across, down; ///< the step on the screen (the engine's pixels are taller: 3/4)
    };
    for (const way& w : {way{{-1, 0}, -1, 0}, way{{1, 0}, 1, 0}, way{{0, -1}, 0, -0.75}}) {
        for (const int degrees : {10, 25, 40}) {
            if (w.light[1] != 0 && degrees > 25)
                continue; // (over the window's top)
            const auto p = pair_at({0, 1, 0}, w.light, degrees);
            rig r(p.world, false, 0, 0, 0, &p.sun);
            const auto world = middle(r.frame());
            const auto sun = middle(r.frame(nullptr, sun_colour));
            EXPECT_NEAR(sun.first - world.first, w.across * reach(degrees), 1.5)
                << w.light[0] << " " << w.light[1] << " " << degrees;
            EXPECT_NEAR(sun.second - world.second, w.down * reach(degrees), 1.5)
                << w.light[0] << " " << w.light[1] << " " << degrees;
        }
    }
}

TEST(scenery_pair, a_world_with_no_direction_has_its_sun_the_offset_along_the_light) {
    const auto& l = screens::original_cockpit_layout();
    for (const auto& light : {std::array<int, 2>{-1, 0}, std::array<int, 2>{0, 1}}) {
        const int degrees = light[0] ? 25 : 10; // (the window is not as high as it is wide)
        sun_setup sun;
        sun.view.offset_degrees = degrees, sun.view.light = light, sun.view.body_radius = 100;
        scenery_placing view;
        view.body_radius = 100, view.distance = view.arrival = view.departure = 4000;
        rig r(view, false, 0, 20, 5, &sun);
        const auto world = middle(r.frame());
        const auto at = middle(r.frame(nullptr, sun_colour));
        EXPECT_NEAR(at.first - world.first, light[0] * reach(degrees), 1.5);
        EXPECT_NEAR(at.second - world.second, light[1] * reach(degrees), 1.5);
        EXPECT_NEAR(world.first, l.window.x + (l.window.w - 1) / 2.0 + 20, 1.5);
    }
}

TEST(scenery_pair, the_pair_turns_with_the_stars_and_each_is_dropped_while_behind) {
    // Turned one way, both slide the same way and stay about as far apart.
    const auto p = pair_at({0, 1, 0}, {-1, 0}, 25);
    rig turning(p.world, false, 0, 0, 0, &p.sun);
    const auto world0 = middle(turning.frame()), sun0 = middle(turning.frame(nullptr, sun_colour));
    for (int i = 0; i < 20; ++i)
        (void)turning.frame("key:right");
    const auto world1 = middle(turning.frame()), sun1 = middle(turning.frame(nullptr, sun_colour));
    EXPECT_GT(std::abs(world1.first - world0.first), 8);
    EXPECT_GT(std::abs(sun1.first - sun0.first), 8);
    EXPECT_GT((world1.first - world0.first) * (sun1.first - sun0.first), 0);
    EXPECT_NEAR(sun1.first - world1.first, sun0.first - world0.first, 12);

    // A world well off to the side and its sun far round it: as the ship turns, the world is in
    // the view with the sun not, and the sun with the world not, each dropped on its own.
    bool world_only = false, sun_only = false;
    for (const bool left : {false, true}) {
        const auto q = pair_at({-1000, 200, 0}, {-1, 0}, 60);
        rig r(q.world, false, 0, 0, 0, &q.sun);
        for (int i = 0; i < 700; ++i) {
            const bool world = !r.frame(left ? "key:left" : "key:right").empty();
            const bool sun = !r.frame(nullptr, sun_colour).empty();
            world_only = world_only || (world && !sun);
            sun_only = sun_only || (sun && !world);
        }
    }
    EXPECT_TRUE(world_only);
    EXPECT_TRUE(sun_only);
}

TEST(scenery_pair, the_sun_is_drawn_first_and_the_world_is_over_it) {
    // A sun larger than the world and one degree from it, so that the world covers its middle.
    const auto p = pair_at({0, 1, 0}, {-1, 0}, 1, 20, 40);
    rig both(p.world, false, 0, 0, 0, &p.sun);
    const auto world = both.frame();
    const auto sun = both.frame(nullptr, sun_colour);
    rig alone(p.world, false);
    EXPECT_EQ(world, alone.frame()); // (the world is whole)
    ASSERT_FALSE(sun.empty());
    for (const auto& at : sun)
        EXPECT_EQ(world.count(at), 0u);
    // The sun shows round the world, and under it there is only the world.
    EXPECT_GT(sun.size(), world.size());
    const auto [wx, wy] = middle(world);
    EXPECT_EQ(sun.count({static_cast<int>(std::lround(wx)), static_cast<int>(std::lround(wy))}),
              0u);
}

TEST(scenery_pair, both_open_and_close_by_the_same_fade) {
    // The same radius for both, so that only the fade changes what is drawn.
    auto p = pair_at({0, 1, 0}, {-1, 0}, 25);
    p.world.fade = true;
    std::size_t full_world = 0, full_sun = 0;
    {
        auto whole = p;
        whole.world.fade = false;
        rig r(whole.world, false, 0, 0, 0, &whole.sun);
        full_world = r.frame().size();
        full_sun = r.frame(nullptr, sun_colour).size();
    }
    ASSERT_GT(full_world, 20u);
    ASSERT_GT(full_sun, 20u);
    rig arriving(p.world, false, 0, 0, 0, &p.sun);
    arriving.body().come_out_of_drive();
    places_t last_world, last_sun;
    int frames = 0;
    while (arriving.body().coming_in() && frames++ < 2000) {
        const auto world = arriving.frame();
        const auto sun = arriving.frame(nullptr, sun_colour);
        EXPECT_TRUE(
            std::includes(world.begin(), world.end(), last_world.begin(), last_world.end()));
        EXPECT_TRUE(std::includes(sun.begin(), sun.end(), last_sun.begin(), last_sun.end()));
        // (Each shows the part of its disc that the mask lets through: the same part of both.)
        EXPECT_NEAR(static_cast<double>(world.size()) / static_cast<double>(full_world),
                    static_cast<double>(sun.size()) / static_cast<double>(full_sun), 0.15)
            << frames;
        last_world = world, last_sun = sun;
    }
    EXPECT_GT(frames, 4);
    EXPECT_EQ(arriving.frame().size(), full_world);
    EXPECT_EQ(arriving.frame(nullptr, sun_colour).size(), full_sun);
}

TEST(scenery_pair, the_radii_keep_their_ratio_at_every_distance) {
    for (const std::int64_t distance : {2000, 4000, 8000}) {
        // (The world's radius is 5 times the sun's in world units, so its area is 25 times.)
        const auto p = pair_at({0, 1, 0}, {-1, 0}, 25, 500, 100, distance);
        rig r(p.world, false, 0, 0, 0, &p.sun);
        const auto world = static_cast<double>(r.frame().size());
        const auto sun = static_cast<double>(r.frame(nullptr, sun_colour).size());
        ASSERT_GT(sun, 20.0) << distance;
        EXPECT_NEAR(world / sun, 25.0, 25.0 * 0.25) << distance;
    }
    // On arrival both come in from the arrival's distance: neither falls in size.
    auto p = pair_at({0, 1, 0}, {-1, 0}, 25, 500, 100, 2000);
    p.world.arrival = 20000, p.world.departure = 20000;
    rig r(p.world, false, 0, 0, 0, &p.sun);
    r.body().come_out_of_drive();
    std::size_t last_world = 0, last_sun = 0;
    for (int i = 0; r.body().coming_in() && i < 2000; ++i) {
        const auto world = r.frame().size();
        const auto sun = r.frame(nullptr, sun_colour).size();
        EXPECT_GE(world, last_world);
        EXPECT_GE(sun, last_sun);
        last_world = world, last_sun = sun;
    }
    EXPECT_GT(last_sun, 20u);
}

TEST(scenery_pair, a_flown_craft_sees_both_bodies) {
    const auto& l = screens::original_cockpit_layout();
    for (const bool wide : {false, true}) {
        const auto p = pair_at({0, 1, 0}, {-1, 0}, 25);
        rig flown(p.world, wide, 0, 0, 0, &p.sun);
        launch_craft(flown, "key:k");
        ASSERT_GT(flown.body().sim().viewpoint(), 1) << wide;
        const auto world = flown.frame();
        const auto sun = flown.frame(nullptr, sun_colour);
        ASSERT_GT(world.size(), 20u) << wide;
        ASSERT_GT(sun.size(), 20u) << wide;
        // (The sun to the left of the world and level with it, in the craft's view.)
        EXPECT_LT(middle(sun).first, middle(world).first - 20) << wide;
        EXPECT_NEAR(middle(sun).second, middle(world).second, 3) << wide;
        for (const auto& at : sun) {
            EXPECT_LT(at.first, l.space.width) << wide;
            EXPECT_LT(at.second, l.missile.view_h) << wide;
        }
    }
}

TEST(scenery_pair, a_sun_over_the_edge_is_drawn_in_part_and_only_in_the_window) {
    const auto& w = screens::original_cockpit_layout().window;
    const auto p = pair_at({-1, 3, 0}, {-1, 0}, 25, 20, 100);
    rig r(p.world, false, 0, 0, 0, &p.sun);
    const auto sun = r.frame(nullptr, sun_colour);
    ASSERT_FALSE(sun.empty());
    for (const auto& at : sun) {
        EXPECT_GE(at.first, w.x);
        EXPECT_LT(at.first, w.x + w.w);
        EXPECT_GE(at.second, w.y);
        EXPECT_LT(at.second, w.y + w.h);
    }
}

TEST(scenery_pair, a_pack_without_a_sun_is_drawn_as_before) {
    // A view that names a sun's size and place but has no picture of one draws what the one body
    // alone draws: the frames are the same, pixel for pixel, through an arrival.
    std::vector<std::vector<std::uint8_t>> shown[2];
    for (int with = 0; with < 2; ++with) {
        auto a = test::cockpit_assets(screens::original_cockpit_layout());
        a.approach = true;
        a.species = std::make_shared<wide_empty>();
        a.weapons = std::make_shared<combat::weapon_stats>(weapon_table());
        a.scenery = solid_body();
        a.scenery_radius = 30;
        a.scenery_view = looking(1, 5, 0);
        a.scenery_view.body_radius = 100, a.scenery_view.distance = 1000;
        a.scenery_view.arrival = 4000, a.scenery_view.departure = 4000, a.scenery_view.fade = true;
        if (with)
            a.scenery_sun_view = pair_at({1, 5, 0}, {-1, 0}, 25).sun.view;
        screens::combat_screen screen(std::move(a), core::shared_rng(5));
        screen.come_out_of_drive();
        content::font font = test::block_font();
        ui::theme theme;
        input::bindings bindings = ui::default_bindings();
        input::input_state input{bindings};
        render::indexed_renderer r{screens::original_cockpit_layout().space};
        ui::screen_context ctx{r, input, font, theme};
        for (int i = 0; i < 60; ++i) {
            (void)screen.update(ctx);
            screen.draw(ctx);
            shown[with].push_back(r.snapshot().pixels);
            input.end_tick();
        }
    }
    EXPECT_EQ(shown[0], shown[1]);
}

TEST(scenery_pair, the_pack_file_reads_the_world_and_the_sun) {
    const auto read = supply::read_cockpit_content_json(
        R"({"scenery": {"folder": "bodies",
            "world": {"folder": "worlds", "body_radius": 5000, "light": [-3, 4]},
            "sun": {"folder": "suns", "body_radius": 1700, "offset_degrees": 25,
                    "offsets": {"anvil": 21}, "turn_seconds": 900}}})",
        "content/cockpit.json");
    ASSERT_TRUE(read) << read.error().message;
    const auto& s = read->scenery;
    EXPECT_EQ(s.world_folder, "worlds");
    EXPECT_EQ(s.view.body_radius, 5000);
    EXPECT_EQ(s.light, (std::array<int, 2>{-3, 4}));
    EXPECT_TRUE(s.sun.present);
    EXPECT_EQ(s.sun.folder, "suns");
    EXPECT_EQ(s.sun.body_radius, 1700);
    EXPECT_EQ(s.sun.offset_degrees, 25);
    EXPECT_EQ(s.sun.offsets.at("anvil"), 21);
    EXPECT_EQ(s.sun.turn_seconds, 900);
    // Absent: no sun, the light from the left, the world as the keys of 'scenery' say.
    const auto plain =
        supply::read_cockpit_content_json(R"({"scenery": {"folder": "s"}})", "c.json");
    ASSERT_TRUE(plain);
    EXPECT_FALSE(plain->scenery.sun.present);
    EXPECT_TRUE(plain->scenery.world_folder.empty());
    EXPECT_EQ(plain->scenery.light, (std::array<int, 2>{-1, 0}));
}

TEST(scenery_pair, the_pack_file_refuses_a_bad_world_or_sun) {
    const auto fails = [](const std::string& body, const std::string& expect) {
        const auto r = supply::read_cockpit_content_json(
            R"({"scenery": {"folder": "s", )" + body + "}}", "content/cockpit.json");
        ASSERT_FALSE(r) << body;
        EXPECT_NE(r.error().message.find(expect), std::string::npos) << r.error().message;
    };
    const std::string sun = R"("sun": {"folder": "suns", "body_radius": 9, "offset_degrees": 25)";
    fails(R"("world": 1)", "'scenery' 'world': must be an object");
    fails(R"("world": {"colour": 1})", "'scenery' 'world': 'colour' is not a key here");
    fails(R"("world": {"folder": "a/b"})", "'scenery' 'world' 'folder': must be a plain name");
    fails(R"("world": {"body_radius": 0})", "'scenery' 'world' 'body_radius': must be a whole");
    fails(R"("world": {"light": [0, 0]})", "'scenery' 'world' 'light': must not be both zero");
    fails(R"("world": {"light": [1]})", "'scenery' 'world' 'light': must be a list of 2");
    fails(R"("world": {"light": [1, 40000]})", "'scenery' 'world' 'light' 1: must be a whole");
    fails(R"("sun": 3)", "'scenery' 'sun': must be an object");
    fails(R"("sun": {"folder": "suns"})", "'scenery' 'sun': 'body_radius' is needed");
    fails(R"("sun": {"body_radius": 9, "offset_degrees": 5})",
          "'scenery' 'sun': 'folder' is needed");
    fails(R"("sun": {"folder": "suns", "body_radius": 9})",
          "'scenery' 'sun': 'offset_degrees' is needed");
    fails(R"("sun": {"folder": "s", "body_radius": 0, "offset_degrees": 5})",
          "'scenery' 'sun' 'body_radius': must be a whole");
    fails(R"("sun": {"folder": "s", "body_radius": 99999999, "offset_degrees": 5})",
          "'scenery' 'sun' 'body_radius': must be a whole");
    fails(R"("sun": {"folder": "s", "body_radius": 9, "offset_degrees": 0})",
          "'scenery' 'sun' 'offset_degrees': must be a whole number from 1 to 89");
    fails(R"("sun": {"folder": "s", "body_radius": 9, "offset_degrees": 90})",
          "'scenery' 'sun' 'offset_degrees': must be a whole number from 1 to 89");
    fails(sun + R"(, "offsets": 1})", "'scenery' 'sun' 'offsets': must be an object");
    fails(sun + R"(, "offsets": {"anvil": 0}})",
          "'scenery' 'sun' 'offsets' 'anvil': must be a whole");
    fails(sun + R"(, "offsets": {"an vil": 5}})",
          "'scenery' 'sun' 'offsets' 'an vil': must be a plain");
    fails(sun + R"(, "turn_seconds": 86401})", "'scenery' 'sun' 'turn_seconds': must be a whole");
    fails(sun + R"(, "colour": 1})", "'scenery' 'sun': 'colour' is not a key here");
}

// The sun's direction is worked out in whole numbers: the same on every machine.

namespace {

/// The reference: the rule in long double, the world's direction `d` and the light `light`.
std::array<long double, 3> reference_sun(std::array<int, 3> d, std::array<int, 2> light,
                                         int degrees) {
    using ld = long double;
    const ld pi = 3.14159265358979323846264338327950288L;
    const auto unit = [](std::array<ld, 3> v) {
        const ld n = std::sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
        return std::array<ld, 3>{v[0] / n, v[1] / n, v[2] / n};
    };
    const auto cross = [](std::array<ld, 3> a, std::array<ld, 3> b) {
        return std::array<ld, 3>{a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2],
                                 a[0] * b[1] - a[1] * b[0]};
    };
    const auto dh = unit({static_cast<ld>(d[0]), static_cast<ld>(d[1]), static_cast<ld>(d[2])});
    auto right = cross(dh, {0, 0, 1});
    right = (right[0] == 0 && right[1] == 0) ? std::array<ld, 3>{1, 0, 0} : unit(right);
    const auto above = unit(cross(right, dh));
    const ld ln =
        std::sqrt(static_cast<ld>(light[0]) * light[0] + static_cast<ld>(light[1]) * light[1]);
    std::array<ld, 3> s{};
    for (std::size_t i = 0; i < 3; ++i) {
        const ld side = (light[0] * right[i] - light[1] * above[i]) / ln;
        s[i] = std::cos(degrees * pi / 180) * dh[i] + std::sin(degrees * pi / 180) * side;
    }
    const ld most = std::max({std::abs(s[0]), std::abs(s[1]), std::abs(s[2])});
    return {s[0] * 30000 / most, s[1] * 30000 / most, s[2] * 30000 / most};
}

/// How far in pixels (of a 832 wide window: focal 832) two directions' projections are apart, at
/// most: both scaled by their depth, in front of the ship.
double pixels_apart(const std::array<std::int32_t, 3>& a, const std::array<long double, 3>& b) {
    const auto at = [](double x, double y, double z) {
        return std::array<double, 2>{416.0 * x / y, 416.0 * z / y};
    };
    const auto p = at(a[0], a[1], a[2]);
    const auto q =
        at(static_cast<double>(b[0]), static_cast<double>(b[1]), static_cast<double>(b[2]));
    return std::max(std::abs(p[0] - q[0]), std::abs(p[1] - q[1]));
}

} // namespace

TEST(scenery_pair, the_suns_direction_is_the_same_on_every_run) {
    // The pack's eight directions with the light from the left, 25 degrees (21 at the fifth):
    // the whole numbers are fixed here.
    struct row {
        std::array<int, 3> world;
        int degrees;
        std::array<std::int32_t, 3> sun;
    };
    for (const row& r : {row{{300, 1000, -40}, 25, {-4385, 30000, -1053}},
                         row{{-60, 1000, -80}, 25, {-16291, 30000, -2469}},
                         row{{-340, 1000, -30}, 21, {-24982, 30000, -1035}},
                         row{{120, 1000, 100}, 25, {-9901, 30000, 2840}},
                         row{{380, 1000, 60}, 25, {-2217, 30000, 1529}}}) {
        const auto got = screens::sun_direction(r.world, {-1, 0}, r.degrees);
        EXPECT_EQ(got, r.sun) << r.world[0];
        // (And the real numbers' answer is within a unit of 30000.)
        const auto want = reference_sun(r.world, {-1, 0}, r.degrees);
        for (std::size_t i = 0; i < 3; ++i)
            EXPECT_NEAR(got[i], static_cast<double>(want[i]), 1.0) << r.world[0] << " " << i;
    }
    // (Whole numbers for one, so that a change of the rule is seen.)
    EXPECT_EQ(screens::sun_direction({0, 1, 0}, {-1, 0}, 30),
              (std::array<std::int32_t, 3>{-17320, 30000, 0}));
    EXPECT_EQ(screens::sun_direction({0, 1, 0}, {0, -1}, 45),
              (std::array<std::int32_t, 3>{0, 30000, 30000}));
}

TEST(scenery_pair, the_integer_rule_agrees_with_the_reference_over_a_sweep) {
    // Every offset and a sweep of directions in front of the ship (and the four lights); the error
    // is counted in pixels of a 832 wide window, and must stay under a tenth of one.
    double worst = 0;
    int n = 0;
    for (const auto& light : {std::array<int, 2>{-1, 0}, std::array<int, 2>{1, 0},
                              std::array<int, 2>{0, -1}, std::array<int, 2>{-7, 3}})
        for (int degrees = 1; degrees <= 30; degrees += 1)
            for (int yaw = -60; yaw <= 60; yaw += 6)
                for (int lift = -30; lift <= 30; lift += 6) {
                    const std::array<int, 3> d{
                        static_cast<int>(std::lround(1000 * std::tan(yaw * 0.0174533))), 1000,
                        static_cast<int>(std::lround(1000 * std::tan(lift * 0.0174533)))};
                    const auto got = screens::sun_direction(d, light, degrees);
                    const auto want = reference_sun(d, light, degrees);
                    if (got[1] < std::abs(got[0]) || 4 * got[1] < 3 * std::abs(got[2]))
                        continue; // (outside the 90 by 67 degrees of the window: not seen)
                    worst = std::max(worst, pixels_apart(got, want));
                    ++n;
                }
    EXPECT_GT(n, 1000);
    RecordProperty("worst_pixels", std::to_string(worst));
    EXPECT_LT(worst, 0.1);
    // Straight up and down, and a direction of the largest size.
    for (const auto& d : {std::array<int, 3>{0, 0, 1}, std::array<int, 3>{0, 0, -32768},
                          std::array<int, 3>{32767, 32767, 32767}}) {
        const auto got = screens::sun_direction(d, {-1, 0}, 25);
        const auto want = reference_sun(d, {-1, 0}, 25);
        for (std::size_t i = 0; i < 3; ++i)
            EXPECT_NEAR(got[i], static_cast<double>(want[i]), 2.0) << i;
    }
}

TEST(scenery_pair, the_sine_and_cosine_tables_are_the_angles_to_a_32768th) {
    for (int degrees = 0; degrees <= 90; ++degrees) {
        EXPECT_NEAR(screens::sun_sine(degrees),
                    std::sin(degrees * 3.14159265358979323846 / 180) * 32768, 0.5);
        EXPECT_EQ(screens::sun_cosine(degrees), screens::sun_sine(90 - degrees));
    }
    EXPECT_EQ(screens::sun_sine(-5), 0);
    EXPECT_EQ(screens::sun_sine(200), 32768);
}
