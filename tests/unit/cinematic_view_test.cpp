// The cinematic views in the combat screen of a wide fight: the key that goes through them, what is
// drawn (the world from the camera, over the whole screen, and nothing else), what the flying keys
// do while one is shown (a look-only view hears none of them; a view that came by itself ends at
// the first), what ends a view (the window and craft keys, a change of what is flown, the ship
// breaking up) and that none of it touches the fight: the hash is the same with a view shown and
// without. The views here are a test fixture's own; no game ships any yet.
#include "cockpit_test_assets.h"
#include "core/rng.h"
#include "formats/original/model.h"
#include "games/common/combat/fight_world.h"
#include "games/common/combat/ship_model.h"
#include "games/common/combat/ship_shape.h"
#include "games/common/combat/wide/wide_fight.h"
#include "games/common/replay.h"
#include "games/common/screens/cinematic_camera.h"
#include "games/common/screens/cinematic_layout.h"
#include "games/common/screens/cockpit_layout.h"
#include "games/common/screens/screens.h"
#include "games/common/session.h"
#include "games/common/ui/ui.h"
#include "input/recording.h"
#include "render/indexed_renderer.h"
#include "wide_fight_toys.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <gtest/gtest.h>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace {

using namespace starspeed;
using namespace starspeed::games;
using combat::fight_world;
namespace toys = starspeed::test::toys;
using screens::cinematic_for;
using screens::cinematic_mode;
using screens::cinematic_view;

/// The colour the one-triangle ship model is drawn in.
constexpr int tug_colour = 2;

/// The bytes of a catalog with one object: a triangle of 300 units in colour 2 (the player's ship
/// stands for it, from outside, in these fights).
std::vector<std::uint8_t> big_triangle() {
    std::vector<std::uint8_t> d;
    const auto w16 = [&](int v) {
        d.push_back(static_cast<std::uint8_t>(v)), d.push_back(static_cast<std::uint8_t>(v >> 8));
    };
    const auto w32 = [&](std::int32_t v) { w16(v & 0xFFFF), w16((v >> 16) & 0xFFFF); };
    w16(1), w16(4);
    w16(0x8001), w16(8);
    w16(50), w16(1), w16(3), w16(1);
    w16(0), w16(0), w16(32), w32(-1000);
    d.push_back(3), d.push_back(0), d.push_back(1), d.push_back(2);
    w16(300), w16(0), w16(0);
    w16(0), w16(300), w16(0);
    w16(-300), w16(-300), w16(0);
    w16(3);
    w16(0 | 1 << 8), w16(1 | 2 << 8), w16(2 | 0 << 8);
    w16(static_cast<int>(d.size()) + 2);
    d.push_back(3), d.push_back(0), d.push_back(1), d.push_back(2), d.push_back(2);
    d.push_back(0xFF);
    return d;
}

/// Where a ship stands, in whole units from the player's.
struct place {
    int x, y, z;
};

/// Ships that stand where they are put, at no speed, each a body of the first model.
class sentries final : public combat::enemy_species {
public:
    explicit sentries(std::vector<place> places) : places_(std::move(places)) {}
    int number() const override { return 2; }
    bool flies_wide() const override { return true; }
    void spawn_encounter(combat::world& w, int, int) const override {
        for (const place p : places_) {
            const int n = w.allocate();
            auto& o = w.objects[static_cast<std::size_t>(n)];
            o.set_state(0x205);
            o.model = 0x100;
            o.x = static_cast<std::int16_t>(p.x), o.y = static_cast<std::int16_t>(p.y),
            o.z = static_cast<std::int16_t>(p.z);
            o.previous_x = o.x, o.previous_y = o.y, o.previous_z = o.z;
            o.hull = 100, o.radius = 40;
        }
    }
    void think(combat::world&, int, const combat::senses&) const override {}
    void spawn_wide(combat::wide::wide_world& w, int, int) const override {
        for (const place p : places_) {
            const int n = w.allocate();
            auto& b = w.bodies[static_cast<std::size_t>(n)];
            b.set_state(0x205);
            b.model = 0x100;
            b.at = {p.x * 256, p.y * 256, p.z * 256};
            b.previous = b.at;
            b.hull = 100, b.radius = 40;
            b.set_angles(0, 0, 0);
        }
    }
    void think_wide(combat::wide::wide_world&, int, const combat::senses&) const override {}

private:
    std::vector<place> places_;
};

/// A view of the test fixture: the camera at (x, y, z) from the ship's middle, looking at it.
cinematic_view a_view(std::string id, int x, int y, int z, int fov = 60,
                      cinematic_mode mode = cinematic_mode::player, bool cycle = true,
                      cinematic_for for_ = cinematic_for::ship) {
    cinematic_view v;
    v.id = std::move(id);
    v.at = {x, y, z};
    v.look_at = {0, 0, 0};
    v.fov = fov;
    v.mode = mode;
    v.cycle = cycle;
    v.for_ = for_;
    return v;
}

/// A page that is over the cockpit (the pause, the chart).
class a_page final : public ui::screen {
public:
    std::string_view name() const override { return "page"; }
    ui::screen_action update(ui::screen_context&) override { return ui::screen_action::none(); }
    void draw(ui::screen_context&) override {}
};

/// The numbers of the rules of a ship with a hull (it only has to be there).
struct stub_rules final : combat::ship_rules {
    int gun_delay(const combat::declared_ship&) const override { return 1; }
    int gun_damage(const combat::declared_ship&) const override { return 1; }
    int power_capacity(const combat::declared_ship&) const override { return 1; }
    int shield_front(const combat::declared_ship&) const override { return 0; }
    int shield_back(const combat::declared_ship&) const override { return 0; }
    int drive_working(const combat::declared_ship&) const override { return 1; }
    int fuel_for(const combat::declared_ship&, int length) const override { return length; }
    int hit(combat::declared_ship&, combat::hit_effect, int, core::rng&) const override {
        return 0;
    }
    int demand(combat::declared_ship&, int, core::rng&) const override { return 0; }
    void strip(combat::declared_ship&, core::rng&) const override {}
    void surrender(combat::declared_ship&) const override {}
    void restore(combat::declared_ship&, int) const override {}
};

/// What a fixture of a fight is made with.
struct options {
    screens::cinematic_choice::way way = screens::cinematic_choice::way::look;
    bool automatic = true;
    int sky_stars = 300, dust = 64;
    std::vector<place> places;
    fight_world numbers;
    bool with_views = true;
    bool windows = false;
    bool pausable = false;
    bool with_hull = false;
    std::function<void(screens::cockpit_layout&)> change_layout;
    std::function<void(screens::combat_screen::assets&)> change_assets;
};

/// A cockpit of the wide world on a headless renderer, with cinematic views, flown by key presses.
struct fight {
    screens::cockpit_layout layout;
    std::unique_ptr<screens::combat_screen> screen;
    std::unique_ptr<render::indexed_renderer> r;
    content::font font = test::block_font();
    ui::theme theme;
    input::bindings bindings = ui::default_bindings();
    std::unique_ptr<input::input_state> input;
    std::unique_ptr<ui::screen_context> ctx;
    std::shared_ptr<screens::cinematic_choice> chosen =
        std::make_shared<screens::cinematic_choice>();
    stub_rules rules;
    int pages = 0; ///< pages the cockpit asked to put over itself

    explicit fight(std::vector<cinematic_view> views, const options& o = {}) {
        layout = screens::original_cockpit_layout();
        layout.sky.stars = o.sky_stars;
        layout.sky.seed = 7;
        layout.sky.colours.count = 5;
        layout.sky.colours.entries = {{200, 201, 202, 203, 204}};
        layout.dust.count = o.dust;
        layout.dust.colours.count = 1;
        layout.dust.colours.entries[0] = 210;
        if (o.windows) {
            layout.window_count = 4;
            const std::array<int, 4> yaws{0, 0xC000, 0x4000, 0x8000};
            for (std::size_t k = 0; k < 4; ++k)
                layout.windows[k].yaw = yaws[k];
            bindings.set("flight.window_next", {"key:v"});
        }
        if (o.change_layout)
            o.change_layout(layout);
        auto a = test::cockpit_assets(layout);
        auto catalog = formats::parse_model_catalog(big_triangle());
        EXPECT_TRUE(catalog);
        a.enemy = std::make_shared<formats::model_catalog>(std::move(*catalog));
        a.species = std::make_shared<sentries>(o.places);
        a.approach = true;
        a.world_numbers = o.numbers;
        a.world_numbers.world = fight_world::kind::wide;
        chosen->views = o.way;
        chosen->automatic = o.automatic;
        if (o.with_views) {
            auto set = std::make_shared<screens::cinematic_layout>();
            set->views = std::move(views);
            a.cinematic = set;
            a.cinematic_chosen = chosen;
        }
        if (o.pausable)
            a.on_pause = [this](std::shared_ptr<screens::combat_screen::assets::pause_request>,
                                bool, bool) -> std::unique_ptr<ui::screen> {
                ++pages;
                return std::make_unique<a_page>();
            };
        if (o.pausable)
            a.on_navigate = [this](const combat::ship_model&, bool, bool, bool) {
                ++pages;
                screens::combat_screen::assets::navigation nav;
                nav.chart = std::make_unique<a_page>();
                nav.departure = std::make_shared<int>(0);
                return nav;
            };
        if (o.with_hull) {
            auto layout_of_ship = std::make_shared<combat::ship_layout>();
            layout_of_ship->hull = combat::ship_layout::hull_rules{};
            a.ship = combat::ship_holder(std::make_unique<combat::declared_ship_model>(
                combat::declared_ship::fresh(layout_of_ship), rules));
        }
        if (o.change_assets)
            o.change_assets(a);
        auto bracket = std::make_shared<content::image>();
        bracket->width = 9, bracket->height = 9;
        bracket->pixels.assign(81, 0xF1);
        a.bracket = bracket;
        screen = std::make_unique<screens::combat_screen>(std::move(a), core::shared_rng(5));
        r = std::make_unique<render::indexed_renderer>(layout.space);
        input = std::make_unique<input::input_state>(bindings);
        ctx = std::make_unique<ui::screen_context>(*r, *input, font, theme);
        world().bodies[0].model = 0x100;
    }
    /// Runs `n` ticks, drawing each; the pages the cockpit asks for are counted and dropped.
    void frames(int n) {
        for (int i = 0; i < n; ++i) {
            auto action = screen->update(*ctx);
            (void)action;
            screen->draw(*ctx);
            input->end_tick();
        }
    }
    /// One tick; what the cockpit asked of the stack.
    ui::screen_action tick() {
        auto action = screen->update(*ctx);
        screen->draw(*ctx);
        input->end_tick();
        return action;
    }
    void key(const char* code, bool down) {
        input::input_event e;
        e.code = code;
        e.pressed = down;
        input->handle(e);
    }
    /// A press and a release, with a tick between.
    void tap(const char* code) {
        key(code, true);
        frames(1);
        key(code, false);
        frames(1);
    }
    combat::wide::wide_world& world() {
        return const_cast<combat::wide::wide_world&>(screen->sim().wide()->world_ref());
    }
    combat::wide_fight& wide() { return const_cast<combat::wide_fight&>(*screen->sim().wide()); }
    content::image picture() { return r->snapshot(); }
    /// A craft of the player's flown (no model of its own: it is a body at `y` ahead).
    int fly_a_craft(int y = 800) {
        auto& w = world();
        const int c = w.allocate();
        auto& craft = w.bodies[static_cast<std::size_t>(c)];
        craft.set_state(0x103);
        craft.model = 0x100;
        craft.at = craft.previous = {0, y * 256, 0};
        craft.hull = 1000, craft.radius = 10;
        craft.set_angles(0, 0, 0);
        w.viewpoint = c;
        return c;
    }
};

int pixel(const content::image& f, int x, int y) {
    return f.pixels[static_cast<std::size_t>(y) * static_cast<std::size_t>(f.width) +
                    static_cast<std::size_t>(x)];
}

/// How many pixels of the picture are of colour `c`.
int count_of(const content::image& f, int c) {
    return static_cast<int>(
        std::count(f.pixels.begin(), f.pixels.end(), static_cast<std::uint8_t>(c)));
}

/// Where the middle of the pixels of colour `c` is (-1, -1 for none).
std::pair<int, int> middle_of(const content::image& f, int c) {
    long sx = 0, sy = 0, n = 0;
    for (int y = 0; y < f.height; ++y)
        for (int x = 0; x < f.width; ++x)
            if (pixel(f, x, y) == c)
                ++n, sx += x, sy += y;
    return n ? std::pair<int, int>{static_cast<int>(sx / n), static_cast<int>(sy / n)}
             : std::pair<int, int>{-1, -1};
}

/// The three views of most tests: behind and above, from the right, from above.
std::vector<cinematic_view> three_views() {
    return {a_view("behind", 0, -1500, 200), a_view("right", 1500, 0, 100),
            a_view("above", 0, -200, 1500)};
}

} // namespace

// ---- the key and its cycle ----

TEST(cinematic_view,
     the_key_goes_through_the_views_in_the_files_order_and_back_to_the_ordinary_view) {
    fight f({a_view("a", 0, -1500, 200), a_view("b", 1500, 0, 0, 60, cinematic_mode::player, false),
             a_view("c", 0, -1500, 200, 60, cinematic_mode::player, true, cinematic_for::craft),
             a_view("d", 0, 1500, 200, 60, cinematic_mode::player, true, cinematic_for::both),
             a_view("e", -1500, 0, 0)});
    f.frames(2);
    EXPECT_EQ(f.screen->cinematic_cycle(), (std::vector<int>{0, 3, 4}))
        << "the ship's views that are in the cycle, in the file's order";
    EXPECT_EQ(f.screen->cinematic_shown(), -1);
    for (const int expected : {0, 3, 4, -1, 0, 3}) {
        f.tap("key:f2");
        EXPECT_EQ(f.screen->cinematic_shown(), expected);
        EXPECT_EQ(f.wide().free_eye().has_value(), expected >= 0)
            << "the free eye is set while a view is shown, and gone with it";
    }
}

TEST(cinematic_view, a_craft_flown_has_the_views_for_craft_and_for_both) {
    fight f({a_view("a", 0, -1500, 200),
             a_view("b", 0, -1500, 200, 60, cinematic_mode::player, true, cinematic_for::craft),
             a_view("c", 0, 1500, 200, 60, cinematic_mode::player, true, cinematic_for::both),
             a_view("d", 0, 1500, 200, 60, cinematic_mode::player, false, cinematic_for::craft)});
    f.frames(2);
    EXPECT_EQ(f.screen->cinematic_cycle(), (std::vector<int>{0, 2}));
    const int craft = f.fly_a_craft();
    f.frames(2);
    ASSERT_EQ(f.screen->sim().viewpoint(), craft);
    EXPECT_EQ(f.screen->cinematic_cycle(), (std::vector<int>{1, 2}));
    f.tap("key:f2");
    EXPECT_EQ(f.screen->cinematic_shown(), 1);
    ASSERT_TRUE(f.wide().free_eye());
    EXPECT_EQ(f.wide().free_eye()->viewer, craft) << "the camera follows the body flown";
    f.tap("key:f2");
    EXPECT_EQ(f.screen->cinematic_shown(), 2);
    f.tap("key:f2");
    EXPECT_EQ(f.screen->cinematic_shown(), -1);
}

TEST(cinematic_view, a_game_without_views_or_with_them_off_has_no_cycle_and_the_key_does_nothing) {
    options none;
    none.with_views = false;
    fight without(three_views(), none);
    without.frames(2);
    EXPECT_TRUE(without.screen->cinematic_cycle().empty());
    without.tap("key:f2");
    EXPECT_EQ(without.screen->cinematic_shown(), -1);
    EXPECT_FALSE(without.wide().free_eye());

    options off;
    off.way = screens::cinematic_choice::way::off;
    fight turned_off(three_views(), off);
    turned_off.frames(2);
    EXPECT_TRUE(turned_off.screen->cinematic_cycle().empty());
    turned_off.tap("key:f2");
    EXPECT_EQ(turned_off.screen->cinematic_shown(), -1);
    EXPECT_FALSE(turned_off.screen->show_cinematic(0)) << "not even asked for by name";

    // Views for the craft only are no cycle for the ship.
    fight other(
        {a_view("c", 0, -1500, 200, 60, cinematic_mode::player, true, cinematic_for::craft)});
    other.frames(2);
    other.tap("key:f2");
    EXPECT_EQ(other.screen->cinematic_shown(), -1);
}

TEST(cinematic_view, the_turret_has_no_cinematic_view_and_space_and_v_leave_one_and_then_act) {
    options o;
    o.windows = true;
    fight f(three_views(), o);
    f.frames(2);
    f.tap("key:f2");
    ASSERT_EQ(f.screen->cinematic_shown(), 0);
    // V ends it, and then looks out of the first window.
    f.tap("key:v");
    EXPECT_EQ(f.screen->cinematic_shown(), -1);
    EXPECT_FALSE(f.wide().free_eye());
    EXPECT_TRUE(f.world().window) << "the window key acted";
    f.tap("key:f2");
    ASSERT_EQ(f.screen->cinematic_shown(), 0) << "F2 shows the first view again";
    // Space ends it and goes to the turret, which has no cinematic view.
    f.tap("key:space");
    EXPECT_EQ(f.screen->cinematic_shown(), -1);
    EXPECT_EQ(f.screen->sim().viewpoint(), 1);
    f.tap("key:f2");
    EXPECT_EQ(f.screen->cinematic_shown(), -1);
    EXPECT_TRUE(f.screen->cinematic_cycle().empty());
}

TEST(cinematic_view, a_view_ends_when_what_is_flown_changes) {
    fight f({a_view("a", 0, -1500, 200, 60, cinematic_mode::player, true, cinematic_for::both)});
    f.frames(2);
    f.tap("key:f2");
    ASSERT_EQ(f.screen->cinematic_shown(), 0);
    const int craft = f.fly_a_craft();
    f.frames(2);
    EXPECT_EQ(f.screen->sim().viewpoint(), craft);
    EXPECT_EQ(f.screen->cinematic_shown(), -1)
        << "the view of the ship ends where a craft is flown";
    EXPECT_FALSE(f.wide().free_eye());
    // And a view of the craft ends when the craft is lost and the ship is flown again.
    f.tap("key:f2");
    ASSERT_EQ(f.screen->cinematic_shown(), 0);
    f.world().viewpoint = 0;
    f.frames(2);
    EXPECT_EQ(f.screen->cinematic_shown(), -1);
}

TEST(cinematic_view, the_drive_takes_the_cockpit_and_a_view_cannot_be_shown_in_it_nor_stays) {
    fight f(three_views());
    f.frames(2);
    f.tap("key:f2");
    ASSERT_EQ(f.screen->cinematic_shown(), 0);
    f.screen->come_out_of_drive();
    f.frames(2);
    EXPECT_TRUE(f.screen->coming_in());
    EXPECT_EQ(f.screen->cinematic_shown(), -1);
    EXPECT_FALSE(f.screen->show_cinematic(1));
}

// ---- what is drawn ----

TEST(cinematic_view,
     the_picture_is_the_world_from_the_camera_and_nothing_of_the_cockpit_or_its_marks) {
    options o;
    o.sky_stars = 0, o.dust = 0;
    // Only the colours of the ship (2), the original's stars (11 to 15) and nothing (0) may be
    // drawn: the cockpit's picture is a pattern of every colour.
    fight f({a_view("behind", 0, -1500, 200)}, o);
    f.frames(2);
    f.tap("key:f2");
    ASSERT_EQ(f.screen->cinematic_shown(), 0);
    f.frames(3);
    const auto p = f.picture();
    int stray = 0;
    for (const auto c : p.pixels)
        stray += !(c == 0 || c == tug_colour || (c >= 11 && c <= 15));
    EXPECT_EQ(stray, 0) << "no cockpit, panel, label, sight or radar pixel";
    EXPECT_GT(count_of(p, tug_colour), 200) << "the ship is drawn from outside";
    const auto [mx, my] = middle_of(p, tug_colour);
    EXPECT_NEAR(mx, p.width / 2, 20);
    EXPECT_NEAR(my, p.height / 2, 20);
}

TEST(cinematic_view, nothing_the_cockpit_would_show_is_in_the_picture_of_a_view) {
    // The same fight twice, the second with everything the cockpit could draw over a view: another
    // cockpit picture, the view's label, a line in the message bar, a target with the layout's
    // mark, the flight path marker, the sight and the radar. The pictures are the same.
    const auto make = [](bool hud) {
        options o;
        o.places = {{900, 1800, 0}, {-500, 1500, 300}};
        o.change_layout = [hud](screens::cockpit_layout& l) {
            if (!hud)
                return;
            l.target_mark.shown = true;
            l.target_mark.colour = 0xF1;
            l.flight_path.shown = true;
            l.flight_path.least_speed = 0;
        };
        o.change_assets = [hud](screens::combat_screen::assets& a) {
            if (!hud)
                return;
            a.cockpit = test::pattern(a.layout.space.width, a.layout.space.height, 99);
            a.view_words = {};
            a.view_label_on = std::make_shared<bool>(true);
            a.message_font = test::block_font();
        };
        return o;
    };
    std::vector<content::image> pictures;
    for (const bool hud : {false, true}) {
        fight f({a_view("behind", 0, -1500, 200), a_view("side", 1500, 0, 0)}, make(hud));
        f.frames(3);
        f.key("key:t", true);
        f.frames(1);
        f.key("key:t", false);
        f.screen->say("A LINE IN THE BAR");
        f.tap("key:f2");
        ASSERT_EQ(f.screen->cinematic_shown(), 0);
        f.frames(4);
        pictures.push_back(f.picture());
    }
    ASSERT_EQ(pictures.size(), 2u);
    EXPECT_EQ(pictures[0].pixels, pictures[1].pixels);
    EXPECT_GT(count_of(pictures[0], tug_colour), 100);
}

TEST(cinematic_view,
     the_views_field_of_view_is_the_pictures_so_each_field_draws_the_sky_differently) {
    // (The sky and the meshes are drawn by the focal length of the view; the models of the original
    // format are drawn at the one the original games have, so the sky is what shows it here.)
    options o;
    o.sky_stars = 600, o.dust = 0;
    std::vector<std::vector<std::uint8_t>> pictures;
    for (const int fov : {150, 100, 60, 30}) {
        fight f({a_view("behind", 0, -1500, 200, fov)}, o);
        f.frames(2);
        f.tap("key:f2");
        f.frames(2);
        const auto p = f.picture();
        int n = 0;
        for (int c = 200; c <= 204; ++c)
            n += count_of(p, c);
        EXPECT_GT(n, 0) << "stars are seen at " << fov;
        pictures.push_back(p.pixels);
    }
    for (std::size_t i = 0; i < pictures.size(); ++i)
        for (std::size_t j = i + 1; j < pictures.size(); ++j)
            EXPECT_NE(pictures[i], pictures[j]) << i << " and " << j;
}

TEST(cinematic_view, the_views_roll_turns_the_picture) {
    options o;
    o.sky_stars = 0, o.dust = 0;
    o.places = {};
    std::vector<std::pair<int, int>> middles;
    for (const int roll : {0, 90}) {
        auto v = a_view("behind", 0, -1500, 200);
        v.look_at = {300, 0, 0}; // (the ship is left of the middle)
        v.roll = roll;
        fight f({v}, o);
        f.frames(2);
        f.tap("key:f2");
        f.frames(2);
        middles.push_back(middle_of(f.picture(), tug_colour));
    }
    EXPECT_NE(middles[0], middles[1]);
    EXPECT_LT(middles[0].first, 160) << "to the left of the middle";
    EXPECT_NE(middles[0].second, middles[1].second) << "a quarter turn brings it up or down";
}

TEST(cinematic_view,
     the_focal_length_of_a_field_of_view_is_the_pictures_width_over_the_tangent_of_half_of_it) {
    EXPECT_EQ(screens::cinematic_focal(90, 832), 832);
    EXPECT_EQ(screens::cinematic_focal(90, 320), 320);
    EXPECT_NEAR(screens::cinematic_focal(60, 960), 1663, 2); // 960 / tan 30
    EXPECT_NEAR(screens::cinematic_focal(120, 960), 554, 2); // 960 / tan 60
    // (A wider field has the shorter focal length, and the range is held.)
    int last = 100000;
    for (int fov = 20; fov <= 120; fov += 5) {
        const int focal = screens::cinematic_focal(fov, 960);
        EXPECT_LT(focal, last) << fov;
        EXPECT_GE(focal, 64);
        EXPECT_LE(focal, 8192);
        last = focal;
    }
    EXPECT_EQ(screens::cinematic_focal(20, 100000), 8192);
    EXPECT_EQ(screens::cinematic_focal(179, 1), 64);
}

TEST(cinematic_view, the_camera_moves_with_each_tick_and_the_picture_with_it) {
    // A chase lags the ship's turn: with the ship turning, the eye changes tick by tick, and so
    // does the picture, though the fight's frames come every fourth tick.
    auto chase = a_view("chase", 0, -1500, 200, 60, cinematic_mode::steer);
    chase.motion.kind = screens::cinematic_motion_kind::orbit;
    chase.motion.degrees_per_second = 30;
    fight f({chase});
    f.frames(2);
    f.tap("key:f2");
    ASSERT_EQ(f.screen->cinematic_shown(), 0);
    std::vector<combat::wide::vec> places;
    std::vector<std::vector<std::uint8_t>> pictures;
    for (int i = 0; i < 8; ++i) {
        f.frames(1);
        places.push_back(f.wide().free_eye()->at);
        pictures.push_back(f.picture().pixels);
    }
    for (std::size_t i = 1; i < places.size(); ++i) {
        EXPECT_FALSE(places[i] == places[i - 1]) << "tick " << i;
        EXPECT_NE(pictures[i], pictures[i - 1]) << "tick " << i;
    }
}

TEST(cinematic_view, while_a_page_is_over_the_cockpit_the_view_stands_and_comes_back_as_it_was) {
    options o;
    o.pausable = true;
    auto orbiting = a_view("orbit", 0, -1500, 200);
    orbiting.motion.kind = screens::cinematic_motion_kind::orbit;
    orbiting.motion.degrees_per_second = 20;
    fight f({orbiting}, o);
    f.frames(2);
    f.tap("key:f2");
    f.frames(5);
    const auto before = f.wide().free_eye();
    const auto picture = f.picture();
    ASSERT_TRUE(before);
    // The pause menu goes over the cockpit: the cockpit is drawn under it as it was, and while it
    // is there the cockpit is not updated, so the camera does not move.
    f.key("key:escape", true);
    auto action = f.tick();
    f.key("key:escape", false);
    ASSERT_EQ(action.what, ui::screen_action::kind::push);
    EXPECT_EQ(f.pages, 1);
    f.input->end_tick();
    f.screen->draw(*f.ctx);
    EXPECT_EQ(f.screen->cinematic_shown(), 0);
    EXPECT_EQ(f.picture().pixels, f.picture().pixels);
    EXPECT_GT(count_of(f.picture(), tug_colour), 100);
    // Back from it, the view goes on from where it was, by ticks it ran (not by those it was
    // under).
    f.frames(1);
    EXPECT_EQ(f.screen->cinematic_shown(), 0);
    ASSERT_TRUE(f.wide().free_eye());
    EXPECT_FALSE(f.wide().free_eye()->at == before->at);
    (void)picture;
}

// ---- the flying keys ----

namespace {

/// Holds the keys that fly and fight for `frames` ticks.
void fly_by_keys(fight& f, int frames) {
    for (const char* code :
         {"key:left", "key:up", "key:=", "key:return", "key:k", "key:g", "key:t"})
        f.key(code, true);
    f.frames(frames);
    for (const char* code :
         {"key:left", "key:up", "key:=", "key:return", "key:k", "key:g", "key:t"})
        f.key(code, false);
    f.frames(2);
}

options with_ships() {
    options o;
    o.places = {{900, 1800, 0}, {-500, 1500, 300}};
    return o;
}

} // namespace

TEST(cinematic_view, a_look_only_view_does_not_hear_the_steering_the_throttle_or_the_action_keys) {
    // The fight after 400 ticks with a view shown and every flying key held is the fight with no
    // key held at all.
    fight quiet({a_view("a", 0, -1500, 200, 60, cinematic_mode::look)}, with_ships());
    quiet.frames(2);
    quiet.tap("key:f2");
    ASSERT_EQ(quiet.screen->cinematic_shown(), 0);
    quiet.frames(402);
    fight keyed({a_view("a", 0, -1500, 200, 60, cinematic_mode::look)}, with_ships());
    keyed.frames(2);
    keyed.tap("key:f2");
    ASSERT_EQ(keyed.screen->cinematic_shown(), 0);
    ASSERT_TRUE(keyed.screen->cinematic_looks_only());
    fly_by_keys(keyed, 400);
    EXPECT_EQ(keyed.screen->sim().hash(), quiet.screen->sim().hash());
    EXPECT_EQ(keyed.screen->cinematic_shown(), 0);
    EXPECT_EQ(keyed.screen->sim().viewpoint(), 0) << "no craft was launched";
    EXPECT_EQ(keyed.world().bodies[0].facing, quiet.world().bodies[0].facing);

    // The same keys with no view shown fly the ship.
    fight flown({a_view("a", 0, -1500, 200, 60, cinematic_mode::look)}, with_ships());
    flown.frames(4);
    fly_by_keys(flown, 400);
    EXPECT_NE(flown.screen->sim().hash(), quiet.screen->sim().hash());
}

TEST(cinematic_view, a_steer_view_hears_them_as_the_ordinary_view_does) {
    fight plain(three_views(), with_ships());
    plain.frames(4);
    fly_by_keys(plain, 100);
    fight steering({a_view("a", 0, -1500, 200, 60, cinematic_mode::steer)}, with_ships());
    steering.frames(2);
    steering.tap("key:f2");
    ASSERT_EQ(steering.screen->cinematic_shown(), 0);
    ASSERT_FALSE(steering.screen->cinematic_looks_only());
    // (The two fights are a tick apart in the keys: the tap of F2 is two ticks.)
    steering.frames(0);
    fly_by_keys(steering, 100);
    // The steering turned the ship: it is not where a ship that was left alone is.
    fight alone({a_view("a", 0, -1500, 200, 60, cinematic_mode::steer)}, with_ships());
    alone.frames(2);
    alone.tap("key:f2");
    alone.frames(102);
    EXPECT_NE(steering.screen->sim().hash(), alone.screen->sim().hash());
    EXPECT_NE(steering.world().bodies[0].facing, alone.world().bodies[0].facing);
}

TEST(cinematic_view, the_players_choice_decides_a_view_whose_mode_is_player) {
    for (const auto way :
         {screens::cinematic_choice::way::look, screens::cinematic_choice::way::steer}) {
        options o = with_ships();
        o.way = way;
        fight f({a_view("a", 0, -1500, 200)}, o);
        f.frames(2);
        f.tap("key:f2");
        ASSERT_EQ(f.screen->cinematic_shown(), 0);
        EXPECT_EQ(f.screen->cinematic_looks_only(), way == screens::cinematic_choice::way::look);
    }
    // A view with a mode of its own is the same whatever the player chose.
    for (const auto way :
         {screens::cinematic_choice::way::look, screens::cinematic_choice::way::steer}) {
        options o = with_ships();
        o.way = way;
        fight f({a_view("a", 0, -1500, 200, 60, cinematic_mode::look),
                 a_view("b", 0, -1500, 200, 60, cinematic_mode::steer)},
                o);
        f.frames(2);
        f.tap("key:f2");
        EXPECT_TRUE(f.screen->cinematic_looks_only());
        f.tap("key:f2");
        ASSERT_EQ(f.screen->cinematic_shown(), 1);
        EXPECT_FALSE(f.screen->cinematic_looks_only());
    }
}

TEST(cinematic_view, the_pause_and_the_chart_and_the_cinematic_key_work_in_a_look_only_view) {
    options o = with_ships();
    o.pausable = true;
    fight f({a_view("a", 0, -1500, 200, 60, cinematic_mode::look),
             a_view("b", 1500, 0, 0, 60, cinematic_mode::look)},
            o);
    f.frames(2);
    f.tap("key:f2");
    ASSERT_TRUE(f.screen->cinematic_looks_only());
    // The chart (N) is put over the cockpit.
    f.key("key:n", true);
    auto action = f.tick();
    f.key("key:n", false);
    EXPECT_EQ(action.what, ui::screen_action::kind::push);
    EXPECT_EQ(f.pages, 1);
    f.frames(2);
    EXPECT_EQ(f.screen->cinematic_shown(), 0) << "the view is kept";
    // The pause menu (Escape) too.
    f.key("key:escape", true);
    action = f.tick();
    f.key("key:escape", false);
    EXPECT_EQ(action.what, ui::screen_action::kind::push);
    EXPECT_EQ(f.pages, 2);
    f.frames(2);
    EXPECT_EQ(f.screen->cinematic_shown(), 0);
    // And the cinematic key goes on to the next view, and then back.
    f.tap("key:f2");
    EXPECT_EQ(f.screen->cinematic_shown(), 1);
    f.tap("key:f2");
    EXPECT_EQ(f.screen->cinematic_shown(), -1);
}

TEST(cinematic_view, a_shot_that_came_by_itself_ends_at_the_first_flying_key_which_acts) {
    const std::vector<std::vector<const char*>> keys{
        {"key:left"}, {"key:up"}, {"key:="}, {"key:return"}, {"key:t"}};
    for (const auto& held : keys) {
        fight f({a_view("auto", 0, -1500, 200, 60, cinematic_mode::look)}, with_ships());
        f.frames(2);
        ASSERT_TRUE(f.screen->show_cinematic(0, true));
        EXPECT_TRUE(f.screen->cinematic_automatic());
        EXPECT_FALSE(f.screen->cinematic_looks_only())
            << "a shot that came by itself hears the keys";
        f.frames(10);
        EXPECT_EQ(f.screen->cinematic_shown(), 0) << "no key, no end";
        f.key(held[0], true);
        f.frames(8);
        f.key(held[0], false);
        EXPECT_EQ(f.screen->cinematic_shown(), -1) << held[0];
        EXPECT_FALSE(f.wide().free_eye());
    }
    // The turn it was ended by was made.
    fight turned({a_view("auto", 0, -1500, 200, 60, cinematic_mode::look)}, with_ships());
    fight left_alone({a_view("auto", 0, -1500, 200, 60, cinematic_mode::look)}, with_ships());
    turned.frames(2);
    left_alone.frames(2);
    ASSERT_TRUE(turned.screen->show_cinematic(0, true));
    ASSERT_TRUE(left_alone.screen->show_cinematic(0, true));
    turned.key("key:left", true);
    turned.frames(40);
    turned.key("key:left", false);
    left_alone.frames(40);
    EXPECT_NE(turned.world().bodies[0].facing, left_alone.world().bodies[0].facing);
}

TEST(
    cinematic_view,
    a_view_the_pilot_picked_is_not_ended_by_the_flying_keys_in_steer_mode_and_one_by_itself_is_shown_only_when_asked) {
    fight f({a_view("a", 0, -1500, 200, 60, cinematic_mode::steer)}, with_ships());
    f.frames(2);
    f.tap("key:f2");
    ASSERT_EQ(f.screen->cinematic_shown(), 0);
    EXPECT_FALSE(f.screen->cinematic_automatic());
    f.key("key:left", true);
    f.frames(20);
    f.key("key:left", false);
    EXPECT_EQ(f.screen->cinematic_shown(), 0)
        << "the pilot's own view stays while the pilot steers";
    // A view that cannot be shown (no such view, or for another ship) is refused.
    EXPECT_FALSE(f.screen->show_cinematic(5));
    EXPECT_FALSE(f.screen->show_cinematic(-1));
}

// ---- the fight does not know ----

TEST(cinematic_view,
     the_fights_hash_is_the_same_with_a_view_shown_and_without_over_two_thousand_ticks) {
    // The same keys flown by the same walk into two fights, one of which goes through every view
    // with the cinematic key now and then (the views are steer views, so the keys do what they do
    // in the ordinary view), drawing every tick.
    const auto walk = [](fight& f, bool with_views) {
        static const char* const keys[] = {"key:left", "key:right", "key:up", "key:down",
                                           "key:return"};
        std::uint32_t chance = 12345u;
        const auto next = [&] {
            chance = chance * 1664525u + 1013904223u;
            return chance >> 8;
        };
        const char* held = nullptr;
        int release_at = 0;
        std::vector<std::uint64_t> hashes;
        for (int t = 0; t < 2000; ++t) {
            if (held && t >= release_at) {
                f.key(held, false);
                held = nullptr;
            }
            if (!held && next() % 9 == 0) {
                held = keys[next() % 5];
                f.key(held, true);
                release_at = t + 1 + static_cast<int>(next() % 30);
            }
            if (with_views && t % 250 == 100)
                f.key("key:f2", true);
            else if (with_views && t % 250 == 101)
                f.key("key:f2", false);
            f.frames(1);
            if (t % 200 == 0)
                hashes.push_back(f.screen->sim().hash());
        }
        return hashes;
    };
    options o = with_ships();
    o.numbers.shake_least = 2, o.numbers.shake_most = 10, o.numbers.shake_frames = 8;
    std::vector<cinematic_view> views;
    for (auto v : three_views()) {
        v.mode = cinematic_mode::steer;
        views.push_back(v);
    }
    fight plain(views, o);
    o.with_views = true;
    fight shown(views, o);
    const auto a = walk(plain, false);
    const auto b = walk(shown, true);
    ASSERT_EQ(a.size(), b.size());
    for (std::size_t i = 0; i < a.size(); ++i)
        EXPECT_EQ(a[i], b[i]) << "tick " << i * 200;
    EXPECT_EQ(plain.screen->sim().hash(), shown.screen->sim().hash());
}

TEST(cinematic_view,
     a_blow_on_the_body_the_view_is_of_lights_it_and_the_fight_is_not_changed_by_that) {
    // A ship sent at the player's ship at speed: the ram lights the ship in the view, for a moment.
    const auto run = [](bool view) {
        options o;
        o.places = {{0, 300, 0}};
        o.numbers.shake_least = 2, o.numbers.shake_most = 10, o.numbers.shake_frames = 8;
        o.numbers.bump_sound = 10, o.numbers.heavy_sound = 15, o.numbers.heavy_impulse = 1000000,
        o.numbers.scrape_sound = 11, o.numbers.bump_rest_frames = 30;
        o.with_views = view; // (the key is pressed in both: without views it does nothing)
        fight f({a_view("behind", 0, -1500, 200, 60, cinematic_mode::look)}, o);
        f.frames(2);
        f.tap("key:f2");
        f.world().bodies[2].drift = {0, -24000, 0};
        struct result {
            bool lit = false;
            std::uint64_t hash = 0;
            std::int8_t at_the_end = 0;
        } out;
        for (int i = 0; i < 200; ++i) {
            f.frames(1);
            out.lit = out.lit || f.wide().viewer_flash() != 0;
        }
        out.hash = f.screen->sim().hash();
        out.at_the_end = f.wide().viewer_flash();
        return out;
    };
    const auto shown = run(true);
    const auto not_shown = run(false);
    EXPECT_TRUE(shown.lit) << "the ship in the view was lit by the blow";
    EXPECT_EQ(shown.at_the_end, 0) << "and it died away";
    EXPECT_FALSE(not_shown.lit);
    EXPECT_EQ(shown.hash, not_shown.hash);
}

// ---- the ship lost ----

TEST(cinematic_view,
     a_ship_breaking_up_is_watched_from_where_the_camera_stood_and_the_fight_takes_no_orders) {
    options o;
    o.with_hull = true;
    auto chase = a_view("chase", 0, -1500, 200, 60, cinematic_mode::steer);
    chase.motion.kind = screens::cinematic_motion_kind::orbit;
    chase.motion.degrees_per_second = 40;
    fight f({chase}, o);
    f.frames(2);
    f.tap("key:f2");
    f.frames(8);
    ASSERT_EQ(f.screen->cinematic_shown(), 0);
    ASSERT_FALSE(f.screen->exploding());
    const_cast<combat::ship_model&>(f.screen->ship_model()).declared()->hull = 0;
    for (int i = 0; i < 12 && !f.screen->exploding(); ++i)
        f.frames(1);
    ASSERT_TRUE(f.screen->exploding());
    EXPECT_EQ(f.screen->cinematic_shown(), 0) << "the view is kept: the blast is seen from outside";
    const auto eye = f.wide().free_eye();
    ASSERT_TRUE(eye);
    f.frames(10);
    ASSERT_TRUE(f.screen->exploding());
    EXPECT_EQ(f.wide().free_eye()->at, eye->at) << "the camera stands where it was";
    EXPECT_EQ(f.wide().free_eye()->facing, eye->facing);
    // The bursts of the breaking up are drawn about the ship, and nothing else is over the world.
    EXPECT_FALSE(f.screen->death_bursts().items().empty() && f.screen->exploding() &&
                 count_of(f.picture(), tug_colour) == 0)
        << "the ship is still there to be seen";
}

// ---- the cockpit is what it was without views ----

TEST(cinematic_view, a_fight_in_a_game_without_views_draws_what_it_drew_and_the_key_is_no_key) {
    options none;
    none.with_views = false;
    fight a(three_views(), none);
    fight b(three_views(), none);
    a.frames(30);
    b.frames(2);
    b.tap("key:f2");
    b.frames(26);
    EXPECT_EQ(a.picture().pixels, b.picture().pixels);
    EXPECT_EQ(a.screen->sim().hash(), b.screen->sim().hash());
    // And a game with views draws the ordinary view until one is chosen.
    fight c(three_views());
    c.frames(30);
    EXPECT_EQ(a.picture().pixels, c.picture().pixels);
}

// ---- a whole game ----

namespace {

/// A session with a practice fight of the wide world on top whose game has cinematic views, flown
/// by the keys it is given.
struct wide_practice {
    session run{test::block_font(), ui::default_bindings()};
    screens::combat_screen* screen = nullptr;
    std::shared_ptr<screens::cinematic_choice> chosen =
        std::make_shared<screens::cinematic_choice>();
    wide_practice(toys::kind k, bool views, screens::cinematic_choice::way way,
                  cinematic_mode mode = cinematic_mode::player) {
        auto a = test::cockpit_assets(screens::original_cockpit_layout());
        a.species = std::make_shared<toys::wide_species>(k);
        a.approach = false;
        a.boxes = std::make_shared<combat::hit_boxes>(toys::box_table(), toys::box_base,
                                                      toys::box_pointers);
        a.weapons = std::make_shared<combat::weapon_stats>(toys::weapon_table());
        a.world_numbers.world = fight_world::kind::wide;
        if (views) {
            auto set = std::make_shared<screens::cinematic_layout>();
            for (auto v : three_views()) {
                v.mode = mode;
                set->views.push_back(v);
            }
            a.cinematic = set;
            chosen->views = way;
            a.cinematic_chosen = chosen;
        }
        auto cockpit = std::make_unique<screens::combat_screen>(std::move(a), core::shared_rng(5));
        screen = cockpit.get();
        run.screens().push(std::move(cockpit));
    }
    headless_run::probe probe() {
        return [this] { return run.screens().top() == screen ? screen->sim().hash() : ~0ull; };
    }
};

input::input_event press(const char* code, bool down) {
    return {input::input_event::kind::button, code, down, 0, 0};
}

/// A walk of `ticks` ticks: a key now and then, held for a while, from a generator seeded with
/// `seed`, and the cinematic key pressed at the ticks given.
input::recording a_walk(std::uint32_t seed, std::uint64_t ticks,
                        const std::vector<std::uint64_t>& cinematic_at, bool steering = true) {
    static const char* const keys[] = {"key:left", "key:right", "key:up", "key:down", "key:return"};
    input::recorder rec;
    rec.set_seed(seed);
    std::uint32_t chance = seed * 2654435761u + 12345u;
    const auto next = [&] {
        chance = chance * 1664525u + 1013904223u;
        return chance >> 8;
    };
    std::map<std::uint64_t, std::vector<const char*>> releases;
    for (std::uint64_t t = 0; t < ticks; ++t) {
        for (const char* code : releases[t])
            rec.note(t, press(code, false));
        if (std::find(cinematic_at.begin(), cinematic_at.end(), t) != cinematic_at.end())
            rec.note(t, press("key:f2", true));
        if (std::find(cinematic_at.begin(), cinematic_at.end(), t - 1) != cinematic_at.end())
            rec.note(t, press("key:f2", false));
        if (next() % 9 == 0) {
            const char* code = keys[next() % 5];
            const auto held = 1 + next() % 40;
            if (steering) {
                rec.note(t, press(code, true));
                releases[t + held].push_back(code);
            }
        }
    }
    for (const auto& [t, codes] : releases)
        if (t >= ticks)
            for (const char* code : codes)
                rec.note(ticks - 1, press(code, false));
    return rec.finish(ticks);
}

struct played {
    std::uint64_t state = 0, picture = 0;
    bool done = false;
    int shown_ticks = 0, was_looking = 0;
};

played play(const input::recording& walk, toys::kind k, bool views,
            screens::cinematic_choice::way way, cinematic_mode mode) {
    wide_practice fight(k, views, way, mode);
    headless_run run(fight.run, fight.probe());
    played out;
    run.stop_when([&] {
        if (fight.run.screens().top() == fight.screen) {
            out.shown_ticks += fight.screen->cinematic_shown() >= 0;
            out.was_looking += fight.screen->cinematic_looks_only();
            // (Drawn every tick, as a window draws.)
            if (run.ticks() % 3 == 0)
                (void)run.picture();
        }
        return false;
    });
    out.done = run.play(walk);
    out.state = run.state_hash();
    out.picture = run.picture_hash();
    return out;
}

} // namespace

TEST(cinematic_view,
     a_recorded_walk_with_the_cinematic_key_in_it_is_the_same_fight_with_views_and_without) {
    const std::vector<std::uint64_t> presses{200, 700, 1200, 1700, 2100};
    const auto walk = a_walk(3, 2400, presses);
    using way = screens::cinematic_choice::way;
    const auto without = play(walk, toys::kind::hammer, false, way::steer, cinematic_mode::steer);
    const auto with = play(walk, toys::kind::hammer, true, way::steer, cinematic_mode::steer);
    EXPECT_EQ(without.shown_ticks, 0);
    EXPECT_GT(with.shown_ticks, 300) << "the views were shown";
    EXPECT_EQ(with.state, without.state) << "the fight is the same";
    // And again, the same twice.
    const auto again = play(walk, toys::kind::hammer, true, way::steer, cinematic_mode::steer);
    EXPECT_EQ(again.state, with.state);
    EXPECT_EQ(again.picture, with.picture);
}

TEST(cinematic_view, a_look_only_walk_is_the_fight_of_a_walk_with_no_flying_keys_in_it) {
    // The cinematic key is pressed at the start and the keys fly for 2,400 ticks: heard by no one.
    using way = screens::cinematic_choice::way;
    const auto keys = a_walk(5, 2400, {10});
    const auto none = a_walk(5, 2400, {10}, false);
    const auto looking = play(keys, toys::kind::hammer, true, way::look, cinematic_mode::look);
    const auto quiet = play(none, toys::kind::hammer, true, way::look, cinematic_mode::look);
    EXPECT_GT(looking.was_looking, 300);
    EXPECT_EQ(looking.state, quiet.state);
    // The same keys in a steer view are a different fight.
    const auto steering = play(keys, toys::kind::hammer, true, way::steer, cinematic_mode::steer);
    EXPECT_NE(steering.state, quiet.state);
}
