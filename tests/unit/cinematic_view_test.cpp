// The cinematic views in the combat screen of a wide fight: the key that goes through them, what is
// drawn (the world from the camera, over the whole screen, and nothing else), what the flying keys
// do while one is shown (a look-only view hears none of them; a view that came by itself ends at
// the first), what ends a view (the window and craft keys, a change of what is flown, the ship
// breaking up) and that none of it touches the fight: the hash is the same with a view shown and
// without. The views here are a test fixture's own; no game ships any yet.
#include "cockpit_test_assets.h"
#include "core/rng.h"
#include "formats/original/model.h"
#include "games/common/combat/fight_effects.h"
#include "games/common/combat/fight_world.h"
#include "games/common/combat/ship_model.h"
#include "games/common/combat/ship_shape.h"
#include "games/common/replay.h"
#include "games/common/screens/cinematic_layout.h"
#include "games/common/screens/cockpit_layout.h"
#include "games/common/screens/screens.h"
#include "games/common/session.h"
#include "games/common/ui/ui.h"
#include "games/wide/combat/wide_fight.h"
#include "games/wide/combat/wide_math.h"
#include "games/wide/screens/cinematic_camera.h"
#include "games/wide/screens/wide_combat_screen.h"
#include "input/recording.h"
#include "render/indexed_renderer.h"
#include "render/two_plane_renderer.h"
#include "wide_fight_toys.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <gtest/gtest.h>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <tuple>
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
std::vector<std::uint8_t> big_triangle(int colour = tug_colour) {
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
    d.push_back(3), d.push_back(0), d.push_back(1), d.push_back(2),
        d.push_back(static_cast<std::uint8_t>(colour));
    d.push_back(0xFF);
    return d;
}

/// Where a ship stands, in whole units from the player's.
struct place {
    int x, y, z;
};

/// Ships that stand where they are put, at no speed, each a body of the first model.
class sentries final : public combat::enemy_species,
                       public combat::dos_species,
                       public combat::wide_species {
public:
    explicit sentries(std::vector<place> places, bool ray = false)
        : places_(std::move(places)), ray_(ray) {}
    int number() const override { return 2; }
    const combat::dos_species* dos() const override { return this; }
    const combat::wide_species* wide() const override { return this; }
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
    /// Makes the ships' thinking a script's: it has a memory outside the fight, draws from the
    /// fight's random numbers and moves its ships by both.
    void remember_in(std::shared_ptr<int> memory) { memory_ = std::move(memory); }
    void think_wide(combat::wide::wide_world& w, int index, const combat::senses&) const override {
        if (memory_)
            w.bodies[static_cast<std::size_t>(index)].at.x +=
                256 * (++*memory_ % 32 + w.env().rng->next15() % 32);
        // (A ray on the ship from this one, each frame it thinks: the first sentry's.)
        if (ray_ && index == 2)
            w.ray = index;
    }

private:
    std::vector<place> places_;
    bool ray_;
    std::shared_ptr<int> memory_;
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
    bool ray = false; ///< the first of the places has a ray on the ship at every frame
    fight_world numbers;
    bool with_views = true;
    bool windows = false;
    bool pausable = false;
    bool with_hull = false;
    std::shared_ptr<int> thoughts; ///< given: the ships' thinking is a script's (see `sentries`)
    std::optional<screens::cinematic_banner> banner; ///< the layout's banner record, if not the default
    std::function<void(screens::cockpit_layout&)> change_layout;
    std::function<void(screens::wide_combat_screen::assets&)> change_assets;
};

/// A cockpit of the wide world on a headless renderer, with cinematic views, flown by key presses.
struct fight {
    screens::cockpit_layout layout;
    std::unique_ptr<screens::wide_combat_screen> screen;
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
    std::shared_ptr<screens::wide_combat_screen::assets::pause_request> asked; ///< the last pause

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
        auto species = std::make_shared<sentries>(o.places, o.ray);
        species->remember_in(o.thoughts);
        a.species = std::move(species);
        a.approach = true;
        a.world_numbers = o.numbers;
        a.world_numbers.world = fight_world::kind::wide;
        chosen->views = o.way;
        chosen->automatic = o.automatic;
        if (o.with_views) {
            auto set = std::make_shared<screens::cinematic_layout>();
            set->views = std::move(views);
            if (o.banner)
                set->banner = *o.banner;
            a.cinematic = set;
            a.cinematic_chosen = chosen;
        }
        if (o.pausable)
            a.on_pause = [this](
                             std::shared_ptr<screens::wide_combat_screen::assets::pause_request> r,
                             bool, bool) -> std::unique_ptr<ui::screen> {
                ++pages;
                asked = std::move(r);
                return std::make_unique<a_page>();
            };
        if (o.pausable)
            a.on_navigate = [this](const combat::ship_model&, bool, bool, bool) {
                ++pages;
                screens::wide_combat_screen::assets::navigation nav;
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
        screen = std::make_unique<screens::wide_combat_screen>(std::move(a), core::shared_rng(5));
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
    // (The name of the view is the one thing drawn over it, and has its own tests.)
    o.banner = screens::cinematic_banner{};
    o.banner->show = false;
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
        o.change_assets = [hud](screens::wide_combat_screen::assets& a) {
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

TEST(cinematic_view, the_keys_of_the_weapons_a_game_leaves_out_do_nothing_in_its_cockpit) {
    // Each of them pressed, one after another: the fight's state after, by what the game has.
    const auto flown = [](bool keys, bool armed) {
        auto o = with_ships();
        o.change_assets = [armed](screens::wide_combat_screen::assets& a) {
            if (!armed)
                a.shape.without = {true, true, true, true, true};
        };
        fight f({}, o);
        f.frames(2);
        for (const char* action : {"flight.fire", "flight.view_next", "flight.kamikaze",
                                   "flight.guided_missile", "flight.fighter"}) {
            const auto code = f.bindings.codes(action).front();
            if (keys)
                f.tap(code.c_str());
            f.frames(keys ? 10 : 12);
        }
        return f.screen->sim().hash();
    };
    EXPECT_NE(flown(true, true), flown(false, true)) << "the keys do something in a game armed";
    EXPECT_EQ(flown(true, false), flown(false, false));
}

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

TEST(cinematic_view, a_choice_made_in_the_settings_holds_for_the_view_shown_at_once) {
    using way = screens::cinematic_choice::way;
    fight f({a_view("a", 0, -1500, 200), a_view("b", 1500, 0, 100)}, with_ships());
    f.frames(2);
    f.tap("key:f2");
    ASSERT_EQ(f.screen->cinematic_shown(), 0);
    EXPECT_TRUE(f.screen->cinematic_looks_only());
    // Look only to steer: the keys are heard now, and the view stays.
    f.chosen->views = way::steer;
    f.frames(2);
    EXPECT_EQ(f.screen->cinematic_shown(), 0);
    EXPECT_FALSE(f.screen->cinematic_looks_only());
    f.chosen->views = way::look;
    f.frames(2);
    EXPECT_TRUE(f.screen->cinematic_looks_only());
    // Off: the view ends (the free eye with it), the cycle is empty and F2 does nothing.
    f.chosen->views = way::off;
    f.frames(2);
    EXPECT_EQ(f.screen->cinematic_shown(), -1);
    EXPECT_FALSE(f.wide().free_eye());
    EXPECT_TRUE(f.screen->cinematic_cycle().empty());
    f.tap("key:f2");
    EXPECT_EQ(f.screen->cinematic_shown(), -1);
    // And on again: F2 shows the first view.
    f.chosen->views = way::look;
    f.tap("key:f2");
    EXPECT_EQ(f.screen->cinematic_shown(), 0);
}

TEST(cinematic_view, the_automatic_shots_choice_stops_the_shots_that_come_by_themselves_only) {
    fight f({a_view("a", 0, -1500, 200, 60, cinematic_mode::look)}, with_ships());
    f.frames(2);
    f.chosen->automatic = false;
    EXPECT_FALSE(f.screen->show_cinematic(0, true)) << "a shot by itself is not shown";
    EXPECT_EQ(f.screen->cinematic_shown(), -1);
    f.tap("key:f2");
    EXPECT_EQ(f.screen->cinematic_shown(), 0) << "the pilot's own key still shows the view";
    f.tap("key:f2");
    ASSERT_EQ(f.screen->cinematic_shown(), -1);
    f.chosen->automatic = true;
    EXPECT_TRUE(f.screen->show_cinematic(0, true));
    EXPECT_TRUE(f.screen->cinematic_automatic());
    // Turned off while one is shown: it is not cut short.
    f.chosen->automatic = false;
    f.frames(4);
    EXPECT_EQ(f.screen->cinematic_shown(), 0);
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
    screens::wide_combat_screen* screen = nullptr;
    std::shared_ptr<screens::cinematic_choice> chosen =
        std::make_shared<screens::cinematic_choice>();
    /// `given` (if any) are the views, and `quiet` leaves no enemy ship in the fight.
    wide_practice(toys::kind k, bool views, screens::cinematic_choice::way way,
                  cinematic_mode mode = cinematic_mode::player,
                  std::vector<cinematic_view> given = {}, bool quiet = false) {
        auto a = test::cockpit_assets(screens::original_cockpit_layout());
        if (quiet)
            a.species = std::make_shared<sentries>(std::vector<place>{});
        else
            a.species = std::make_shared<toys::wide_species>(k);
        a.approach = false;
        a.boxes = std::make_shared<combat::hit_boxes>(toys::box_table(), toys::box_base,
                                                      toys::box_pointers);
        a.weapons = std::make_shared<combat::weapon_stats>(toys::weapon_table());
        a.world_numbers.world = fight_world::kind::wide;
        if (views) {
            auto set = std::make_shared<screens::cinematic_layout>();
            for (auto v : given.empty() ? three_views() : given) {
                if (given.empty())
                    v.mode = mode;
                set->views.push_back(v);
            }
            a.cinematic = set;
            chosen->views = way;
            a.cinematic_chosen = chosen;
        }
        auto cockpit =
            std::make_unique<screens::wide_combat_screen>(std::move(a), core::shared_rng(5));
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

// ---- the shots that come by themselves ----

namespace {

using screens::cinematic_event;
using screens::cinematic_trigger;

/// A view that is only for an event (not in the cycle): the camera at (x, y, z), `autos` its events.
cinematic_view a_shot(std::string id, cinematic_for for_, std::vector<cinematic_trigger> autos,
                      int x = 0, int y = -1500, int z = 200) {
    auto v = a_view(std::move(id), x, y, z, 60, cinematic_mode::look, false, for_);
    v.autos = std::move(autos);
    return v;
}

/// A fight whose ship can launch craft (the weapons of the toys), with no enemy unless `places`.
options armed(std::vector<place> places = {}) {
    options o;
    o.places = std::move(places);
    o.change_assets = [](screens::wide_combat_screen::assets& a) {
        a.weapons = std::make_shared<combat::weapon_stats>(toys::weapon_table());
        a.boxes = std::make_shared<combat::hit_boxes>(toys::box_table(), toys::box_base,
                                                      toys::box_pointers);
    };
    return o;
}

/// The seconds of the tests are ten ticks long.
constexpr int tick_rate = 10;

/// A fight with `views` flown at ten ticks a second.
std::unique_ptr<fight> a_fight(std::vector<cinematic_view> views, const options& o = armed()) {
    auto f = std::make_unique<fight>(std::move(views), o);
    f->chosen->ticks_per_second = tick_rate;
    f->frames(2);
    return f;
}

/// Runs ticks until the shot is gone; how many ticks it was shown for counting the one it began in
/// (so a shot of 2 seconds is shown 20 ticks), or -1 when it was still shown after `most`.
int shown_ticks(fight& f, int most = 2000) {
    for (int n = 1; n <= most; ++n) {
        if (f.screen->cinematic_shown() < 0)
            return n - 1;
        f.frames(1);
    }
    return -1;
}

} // namespace

TEST(cinematic_auto,
     a_launch_shows_the_view_that_names_it_for_its_seconds_and_then_the_ordinary_view) {
    auto f = a_fight({a_shot("drop", cinematic_for::craft, {{cinematic_event::launch, 2}})});
    EXPECT_EQ(f->screen->cinematic_shown(), -1);
    // The craft key launches a craft, which the pilot flies: the view for the craft shows.
    f->key("key:k", true);
    f->frames(1);
    f->key("key:k", false);
    ASSERT_GE(f->screen->sim().viewpoint(), 2) << "the craft is flown";
    ASSERT_EQ(f->screen->cinematic_shown(), 0);
    EXPECT_TRUE(f->screen->cinematic_automatic());
    EXPECT_EQ(f->screen->cinematic_shot_event(), cinematic_event::launch);
    EXPECT_TRUE(f->wide().free_eye());
    // Two seconds are twenty ticks: it was shown by the tick it began in and nineteen after it.
    EXPECT_EQ(shown_ticks(*f), 2 * tick_rate);
    EXPECT_FALSE(f->wide().free_eye());
    EXPECT_FALSE(f->screen->cinematic_shot_event());
}

TEST(cinematic_auto, the_view_must_be_for_what_is_flown_when_the_event_comes) {
    auto f = a_fight({a_shot("for_craft", cinematic_for::craft, {{cinematic_event::launch, 2}}),
                      a_shot("for_ship", cinematic_for::ship, {{cinematic_event::launch, 3}})});
    f->screen->note_cinematic_event(cinematic_event::launch);
    f->frames(1);
    ASSERT_EQ(f->screen->cinematic_shown(), 1) << "the ship is flown: the view for the ship";
    EXPECT_EQ(shown_ticks(*f), 3 * tick_rate);
    // A craft flown: the view for the craft.
    const int craft = f->fly_a_craft();
    f->frames(2);
    ASSERT_EQ(f->screen->sim().viewpoint(), craft);
    f->screen->note_cinematic_event(cinematic_event::launch);
    f->frames(1);
    EXPECT_EQ(f->screen->cinematic_shown(), 0);
    // A view for both is for either.
    auto both = a_fight({a_shot("both", cinematic_for::both, {{cinematic_event::launch, 1}})});
    both->screen->note_cinematic_event(cinematic_event::launch);
    both->frames(1);
    EXPECT_EQ(both->screen->cinematic_shown(), 0);
    // And a game with no view for the event shows none.
    auto none = a_fight({a_shot("other", cinematic_for::ship, {{cinematic_event::arrive, 1}})});
    none->screen->note_cinematic_event(cinematic_event::launch);
    none->frames(3);
    EXPECT_EQ(none->screen->cinematic_shown(), -1);
}

TEST(cinematic_auto, the_first_view_of_the_file_that_names_the_event_is_the_one_shown) {
    auto f = a_fight({a_shot("a", cinematic_for::ship, {{cinematic_event::arrive, 1}}),
                      a_shot("b", cinematic_for::ship,
                             {{cinematic_event::recall_home, 5}, {cinematic_event::launch, 2}}),
                      a_shot("c", cinematic_for::ship, {{cinematic_event::launch, 1}})});
    f->screen->note_cinematic_event(cinematic_event::launch);
    f->frames(1);
    EXPECT_EQ(f->screen->cinematic_shown(), 1);
    EXPECT_EQ(shown_ticks(*f), 2 * tick_rate) << "the seconds of the entry for the event";
}

TEST(cinematic_auto, a_craft_taken_back_in_shows_the_recall_view_through_the_fights_own_event) {
    auto f = a_fight({a_shot("home", cinematic_for::ship, {{cinematic_event::recall_home, 1}})});
    // The fight says a craft is in its bay.
    combat::event said;
    said.what = combat::event::kind::craft_docked;
    said.value = 2;
    f->world().events.push_back(said);
    // (The fight's events are read in the ticks that run a frame of it.)
    int waited = 0;
    while (f->screen->cinematic_shown() < 0 && waited++ < 20)
        f->frames(1);
    EXPECT_EQ(f->screen->cinematic_shown(), 0);
    EXPECT_EQ(f->screen->cinematic_shot_event(), cinematic_event::recall_home);
    EXPECT_EQ(shown_ticks(*f), tick_rate);
}

TEST(cinematic_auto, arriving_out_of_the_drive_shows_the_arrival_view_when_the_ship_stands) {
    auto f = a_fight({a_shot("in", cinematic_for::ship, {{cinematic_event::arrive, 2}})});
    f->screen->come_out_of_drive();
    int ticks = 0;
    while (f->screen->coming_in() && ticks++ < 4000) {
        EXPECT_EQ(f->screen->cinematic_shown(), -1) << "none in the drive's way in";
        f->frames(1);
    }
    ASSERT_FALSE(f->screen->coming_in());
    ASSERT_EQ(f->screen->cinematic_shown(), 0) << "shown in the tick the ship stands";
    EXPECT_EQ(f->screen->cinematic_shot_event(), cinematic_event::arrive);
    EXPECT_EQ(shown_ticks(*f), 2 * tick_rate);
    // The drive's rush itself is not shown from outside (nothing of the tug is drawn there).
    auto g = a_fight({a_shot("in", cinematic_for::ship, {{cinematic_event::arrive, 2}})});
    g->screen->come_out_of_drive();
    g->frames(2);
    EXPECT_FALSE(g->screen->show_cinematic(0, true)) << "no camera in the way in";
}

namespace {

/// A docking place on a body 300 units ahead of the ship, which docks it at once (a body that is
/// no obstacle).
int a_dock(fight& f) {
    combat::wide::scenery_spec spec;
    spec.at = {0, 300 * 256, 0};
    spec.radius = 50;
    spec.model = 4;
    spec.solid = false;
    combat::wide::dock_spec dock;
    dock.at = {0, -300, 0};
    dock.tolerance = 20, dock.approach = 60, dock.speed = 2, dock.lined = 2048, dock.hold = 3;
    spec.ports = {dock};
    return f.world().add_scenery(spec);
}

} // namespace

TEST(cinematic_auto, docking_shows_its_view_for_as_long_as_the_ship_stays_docked) {
    auto o = armed();
    o.numbers.scenery_bodies = 2;
    auto f = a_fight({a_shot("moored", cinematic_for::ship, {{cinematic_event::docked, 0}})}, o);
    const int ark = a_dock(*f);
    ASSERT_GE(ark, 2);
    for (int i = 0; i < 40 && !f->world().is_docked(ark); ++i)
        f->frames(1);
    ASSERT_TRUE(f->world().is_docked(ark));
    f->frames(1);
    ASSERT_EQ(f->screen->cinematic_shown(), 0);
    EXPECT_EQ(f->screen->cinematic_shot_event(), cinematic_event::docked);
    // Far longer than any time the file could give: it stays.
    f->frames(500);
    EXPECT_EQ(f->screen->cinematic_shown(), 0);
    EXPECT_TRUE(f->world().is_docked(ark));
    // The ship leaves the dock, and the shot is over.
    f->world().bodies[0].at = {0, -200 * 256, 0};
    f->frames(3);
    EXPECT_FALSE(f->world().is_docked(ark));
    EXPECT_EQ(f->screen->cinematic_shown(), -1);
}

namespace {

/// A fight with a port whose mark is `ahead` units in front of the ship as it starts, on a body
/// that is no obstacle: it guides from 200 units and docks within 20.
std::unique_ptr<fight> a_port_fight(std::vector<cinematic_view> views, options o, int ahead = 1000,
                                    bool clamp = false, std::string camera = {}) {
    o.numbers.scenery_bodies = 1;
    o.change_assets = [=](screens::wide_combat_screen::assets& a) {
        screens::wide_scenery_bodies::item body;
        body.id = "sys.second";
        body.radius = 50;
        body.solid = false;
        body.at = {0, ahead * 256, 0};
        body.facing = {1 << 30, 0, 0, 0, 1 << 30, 0, 0, 0, 1 << 30};
        screens::wide_scenery_bodies::item::port_item port;
        port.tolerance = 20, port.approach = 60, port.guide = 200, port.hold = 3;
        port.clamp = clamp;
        port.camera = camera;
        body.ports = {port};
        a.scenery_bodies.items = {body};
    };
    auto f = a_fight(std::move(views), o);
    f->frames(3);
    return f;
}

/// Sets the ship down `units` ahead of where it started.
void put_ship(fight& f, int units) {
    auto& ship = f.world().bodies[0];
    ship.at = ship.previous = {0, units * 256, 0};
}

cinematic_view a_near_shot(std::string id = "near") {
    return a_shot(std::move(id), cinematic_for::ship, {{cinematic_event::dock_approach, 0}});
}

} // namespace

TEST(cinematic_auto, coming_in_to_a_port_shows_nothing_until_the_pilot_picks_the_approach) {
    auto f = a_port_fight({a_view("behind", 0, -1500, 200), a_near_shot()}, armed());
    put_ship(*f, 850);
    f->frames(5);
    EXPECT_EQ(f->screen->cinematic_shown(), -1) << "the cockpit stays";
    f->screen->note_cinematic_event(cinematic_event::dock_approach);
    f->frames(3);
    EXPECT_EQ(f->screen->cinematic_shown(), -1) << "nor by the event";
    // Near a port the cinematic key goes to the approach first, flown though the player's choice
    // is to look only.
    f->tap("key:f2");
    ASSERT_EQ(f->screen->cinematic_shown(), 1);
    EXPECT_FALSE(f->screen->cinematic_automatic());
    EXPECT_FALSE(f->screen->cinematic_looks_only());
    const auto facing = f->world().bodies[0].facing;
    f->key("key:left", true);
    f->frames(10);
    f->key("key:left", false);
    EXPECT_NE(f->world().bodies[0].facing, facing) << "the key turned the ship";
    EXPECT_EQ(f->screen->cinematic_shown(), 1);
    // Then the other views, and the cockpit.
    f->tap("key:f2");
    EXPECT_EQ(f->screen->cinematic_shown(), 0);
    EXPECT_TRUE(f->screen->cinematic_looks_only());
    f->tap("key:f2");
    EXPECT_EQ(f->screen->cinematic_shown(), -1);
    // Going off ends it; far from the port the key goes through the views as ever.
    f->tap("key:f2");
    ASSERT_EQ(f->screen->cinematic_shown(), 1);
    put_ship(*f, 500);
    f->frames(2);
    EXPECT_EQ(f->screen->cinematic_shown(), -1);
    f->tap("key:f2");
    EXPECT_EQ(f->screen->cinematic_shown(), 0);
}

TEST(cinematic_auto, a_hostile_ends_the_approach_the_pilot_picked) {
    auto f = a_port_fight({a_near_shot()}, armed({{0, 30000, 0}}));
    put_ship(*f, 850);
    f->frames(2);
    f->tap("key:f2");
    ASSERT_EQ(f->screen->cinematic_shown(), 0);
    f->world().bodies[2].at = f->world().bodies[2].previous = {900 * 256, 1800 * 256, 0};
    f->frames(2);
    EXPECT_EQ(f->screen->cinematic_shown(), -1) << "the pilot needs the cockpit";
}

TEST(cinematic_auto, the_docking_takes_over_from_a_picked_approach_and_gives_the_cockpit_back) {
    for (const bool one_view : {false, true}) {
        auto f = a_port_fight(
            one_view ? std::vector<cinematic_view>{a_shot(
                           "both", cinematic_for::ship,
                           {{cinematic_event::dock_approach, 0}, {cinematic_event::docked, 0}})}
                     : std::vector<cinematic_view>{a_near_shot(),
                                                   a_shot("moored", cinematic_for::ship,
                                                          {{cinematic_event::docked, 0}})},
            armed(), 1000, true);
        put_ship(*f, 850);
        f->frames(2);
        f->tap("key:f2");
        ASSERT_EQ(f->screen->cinematic_shown(), 0);
        put_ship(*f, 1000);
        f->frames(20);
        ASSERT_TRUE(f->world().clamped_to());
        ASSERT_EQ(f->screen->cinematic_shown(), one_view ? 0 : 1);
        EXPECT_EQ(f->screen->cinematic_shot_event(), cinematic_event::docked);
        f->frames(5 * tick_rate);
        EXPECT_EQ(f->screen->cinematic_shown(), -1) << "a clamp's shot is timed";
    }
}

TEST(cinematic_auto, a_ports_own_camera_shows_its_approach) {
    auto berth = a_view("berth", 0, -900, 400, 60, cinematic_mode::player, false);
    auto f = a_port_fight({a_near_shot(), berth}, armed(), 1000, false, "berth");
    put_ship(*f, 850);
    f->frames(2);
    EXPECT_EQ(f->screen->cinematic_shown(), -1);
    f->tap("key:f2");
    EXPECT_EQ(f->screen->cinematic_shown(), 1);
}

TEST(cinematic_auto, no_shot_begins_while_a_hostile_ship_is_within_the_radars_longest_range) {
    const auto views = std::vector<cinematic_view>{
        a_shot("drop", cinematic_for::ship, {{cinematic_event::launch, 2}})};
    // A ship 2,000 units off.
    auto near = a_fight(views, armed({{900, 1800, 0}}));
    EXPECT_TRUE(near->screen->hostile_near());
    near->screen->note_cinematic_event(cinematic_event::launch);
    near->frames(3);
    EXPECT_EQ(near->screen->cinematic_shown(), -1);
    // Past the longest range (16,384 units, whatever the radar is zoomed to) it is not near; one
    // that only the longest range sees is: the player's zoom does not decide.
    auto far = a_fight(views, armed({{0, 10000, 0}}));
    EXPECT_TRUE(far->screen->hostile_near()) << "seen by the longest range, not by the middle one";
    far->screen->note_cinematic_event(cinematic_event::launch);
    far->frames(3);
    EXPECT_EQ(far->screen->cinematic_shown(), -1);
    far->world().bodies[2].at = {0, 30000 * 256, 0};
    far->frames(1);
    EXPECT_FALSE(far->screen->hostile_near());
    far->screen->note_cinematic_event(cinematic_event::launch);
    far->frames(1);
    EXPECT_EQ(far->screen->cinematic_shown(), 0);
    // A ship that has gone from the fight is no hostile.
    auto gone = a_fight(views, armed({{900, 1800, 0}}));
    gone->world().bodies[2].set_state(0);
    gone->frames(1);
    EXPECT_FALSE(gone->screen->hostile_near());
    gone->screen->note_cinematic_event(cinematic_event::launch);
    gone->frames(1);
    EXPECT_EQ(gone->screen->cinematic_shown(), 0);
}

TEST(cinematic_auto, a_hostile_that_comes_while_a_shot_is_shown_does_not_end_it) {
    auto f = a_fight({a_shot("drop", cinematic_for::ship, {{cinematic_event::launch, 2}})},
                     armed({{0, 30000, 0}}));
    f->screen->note_cinematic_event(cinematic_event::launch);
    f->frames(1);
    ASSERT_EQ(f->screen->cinematic_shown(), 0);
    f->world().bodies[2].at = {0, 1800 * 256, 0};
    f->frames(3);
    EXPECT_TRUE(f->screen->hostile_near());
    EXPECT_EQ(f->screen->cinematic_shown(), 0) << "it is only kept from beginning";
}

TEST(cinematic_auto, the_players_choice_and_the_views_being_off_keep_the_shots_away) {
    const auto views = std::vector<cinematic_view>{
        a_shot("drop", cinematic_for::ship, {{cinematic_event::launch, 2}})};
    auto off = a_fight(views);
    off->chosen->automatic = false;
    off->screen->note_cinematic_event(cinematic_event::launch);
    off->frames(3);
    EXPECT_EQ(off->screen->cinematic_shown(), -1) << "automatic shots off";
    // And on again, it is the next event that shows one (the one that was not shown is gone).
    off->chosen->automatic = true;
    off->frames(3);
    EXPECT_EQ(off->screen->cinematic_shown(), -1);
    off->screen->note_cinematic_event(cinematic_event::launch);
    off->frames(1);
    EXPECT_EQ(off->screen->cinematic_shown(), 0);

    options views_off = armed();
    views_off.way = screens::cinematic_choice::way::off;
    auto none = a_fight(views, views_off);
    none->screen->note_cinematic_event(cinematic_event::launch);
    none->frames(3);
    EXPECT_EQ(none->screen->cinematic_shown(), -1) << "the views are off";

    // Steer or look only does not matter to a shot.
    for (const auto way :
         {screens::cinematic_choice::way::steer, screens::cinematic_choice::way::look}) {
        options o = armed();
        o.way = way;
        auto f = a_fight(views, o);
        f->screen->note_cinematic_event(cinematic_event::launch);
        f->frames(1);
        EXPECT_EQ(f->screen->cinematic_shown(), 0);
    }

    // A game without views has nothing to show and nothing is kept.
    options no_views = armed();
    no_views.with_views = false;
    auto plain = a_fight(views, no_views);
    plain->screen->note_cinematic_event(cinematic_event::launch);
    plain->frames(3);
    EXPECT_EQ(plain->screen->cinematic_shown(), -1);
}

TEST(cinematic_auto, a_flying_key_ends_a_shot_and_acts_and_the_view_the_pilot_had_comes_back) {
    // The pilot's own view (steer), and a shot over it.
    const std::vector<cinematic_view> views{
        a_view("mine", 0, -1500, 200, 60, cinematic_mode::steer),
        a_shot("drop", cinematic_for::ship, {{cinematic_event::launch, 5}})};
    auto f = a_fight(views);
    auto left_alone = a_fight(views);
    for (auto* g : {f.get(), left_alone.get()}) {
        g->tap("key:f2");
        ASSERT_EQ(g->screen->cinematic_shown(), 0);
        g->screen->note_cinematic_event(cinematic_event::launch);
        g->frames(1);
        ASSERT_EQ(g->screen->cinematic_shown(), 1) << "the shot is over the pilot's view";
        EXPECT_TRUE(g->screen->cinematic_automatic());
    }
    f->key("key:left", true);
    f->frames(10);
    f->key("key:left", false);
    left_alone->frames(10);
    EXPECT_EQ(f->screen->cinematic_shown(), 0) << "the pilot's view is back";
    EXPECT_FALSE(f->screen->cinematic_automatic());
    EXPECT_NE(f->world().bodies[0].facing, left_alone->world().bodies[0].facing)
        << "the key turned the ship";
    EXPECT_EQ(left_alone->screen->cinematic_shown(), 1) << "no key, no end";
}

TEST(cinematic_auto, a_shot_over_the_pilots_view_gives_it_back_at_its_time) {
    const std::vector<cinematic_view> views{
        a_view("mine", 0, -1500, 200, 60, cinematic_mode::look),
        a_shot("drop", cinematic_for::ship, {{cinematic_event::launch, 2}})};
    auto f = a_fight(views);
    f->tap("key:f2");
    ASSERT_EQ(f->screen->cinematic_shown(), 0);
    f->screen->note_cinematic_event(cinematic_event::launch);
    f->frames(1);
    ASSERT_EQ(f->screen->cinematic_shown(), 1);
    f->frames(2 * tick_rate - 1);
    EXPECT_EQ(f->screen->cinematic_shown(), 1);
    f->frames(1);
    EXPECT_EQ(f->screen->cinematic_shown(), 0);
    EXPECT_FALSE(f->screen->cinematic_automatic());
    EXPECT_TRUE(f->screen->cinematic_looks_only()) << "the pilot's view is the pilot's again";
}

TEST(cinematic_auto, the_cycle_key_ends_a_shot_and_goes_on_from_the_view_the_pilot_had) {
    const std::vector<cinematic_view> views{
        a_view("one", 0, -1500, 200, 60, cinematic_mode::look),
        a_view("two", 1500, 0, 0, 60, cinematic_mode::look),
        a_shot("drop", cinematic_for::ship, {{cinematic_event::launch, 9}})};
    auto f = a_fight(views);
    f->tap("key:f2");
    ASSERT_EQ(f->screen->cinematic_shown(), 0);
    f->screen->note_cinematic_event(cinematic_event::launch);
    f->frames(1);
    ASSERT_EQ(f->screen->cinematic_shown(), 2);
    f->tap("key:f2");
    EXPECT_EQ(f->screen->cinematic_shown(), 1) << "on to the next view of the cycle after 'one'";
    // The window key ends a shot and then acts.
    options with_windows = armed();
    with_windows.windows = true;
    auto g = a_fight(views, with_windows);
    g->screen->note_cinematic_event(cinematic_event::launch);
    g->frames(1);
    ASSERT_EQ(g->screen->cinematic_shown(), 2);
    g->tap("key:v");
    EXPECT_EQ(g->screen->cinematic_shown(), -1);
    EXPECT_TRUE(g->world().window);
}

TEST(cinematic_auto, one_shot_at_a_time_and_each_event_once) {
    auto f = a_fight({a_shot("drop", cinematic_for::ship, {{cinematic_event::launch, 2}}),
                      a_shot("home", cinematic_for::ship, {{cinematic_event::recall_home, 5}})});
    f->screen->note_cinematic_event(cinematic_event::launch);
    f->frames(1);
    f->frames(4);
    ASSERT_EQ(f->screen->cinematic_shown(), 0);
    // Another event (and the same again) does not replace the shot or begin it afresh.
    f->screen->note_cinematic_event(cinematic_event::recall_home);
    f->screen->note_cinematic_event(cinematic_event::launch);
    f->frames(1);
    EXPECT_EQ(f->screen->cinematic_shown(), 0);
    EXPECT_EQ(f->screen->cinematic_shot_event(), cinematic_event::launch);
    // It ended at its own time: it was shown for five ticks, and has the other 15 to go.
    EXPECT_EQ(shown_ticks(*f), 2 * tick_rate - 5);
    // The events were not kept: nothing shows now.
    f->frames(3);
    EXPECT_EQ(f->screen->cinematic_shown(), -1);
    // A new launch shows it again.
    f->screen->note_cinematic_event(cinematic_event::launch);
    f->frames(1);
    EXPECT_EQ(f->screen->cinematic_shown(), 0);
    // Two events in one tick: the one that came first, if it has a view.
    auto g = a_fight({a_shot("home", cinematic_for::ship, {{cinematic_event::recall_home, 5}}),
                      a_shot("drop", cinematic_for::ship, {{cinematic_event::launch, 2}})});
    g->screen->note_cinematic_event(cinematic_event::launch);
    g->screen->note_cinematic_event(cinematic_event::recall_home);
    g->frames(1);
    EXPECT_EQ(g->screen->cinematic_shown(), 1) << "the event that came first";
}

TEST(cinematic_auto, a_page_over_the_cockpit_stops_the_shots_time_and_it_goes_on_after) {
    auto o = armed();
    o.pausable = true;
    auto f = a_fight({a_shot("drop", cinematic_for::ship, {{cinematic_event::launch, 2}})}, o);
    f->screen->note_cinematic_event(cinematic_event::launch);
    f->frames(1);
    f->frames(4);
    ASSERT_EQ(f->screen->cinematic_shown(), 0);
    // The pause menu opens; the cockpit is not updated while it is over it (only drawn).
    f->key("key:escape", true);
    const auto action = f->tick();
    f->key("key:escape", false);
    ASSERT_EQ(action.what, ui::screen_action::kind::push);
    for (int i = 0; i < 200; ++i)
        f->screen->draw(*f->ctx);
    EXPECT_EQ(f->screen->cinematic_shown(), 0);
    // Back from it: the rest of the time (the tick of the pause did not count).
    f->frames(1);
    EXPECT_EQ(shown_ticks(*f), 2 * tick_rate - 5);
}

TEST(cinematic_auto, a_shot_is_drawing_only_the_fight_is_the_same_over_two_thousand_ticks) {
    // A walk with the keys of the pilot and craft launched now and then, a way in from the drive and
    // a recall; once with the shots and once without (the views are the same in both).
    const auto walk = [](bool automatic) {
        options o = armed({{0, 30000, 0}});
        o.automatic = automatic;
        std::vector<cinematic_view> views{
            a_shot("drop", cinematic_for::craft, {{cinematic_event::launch, 3}}),
            a_shot("home", cinematic_for::ship,
                   {{cinematic_event::recall_home, 3}, {cinematic_event::arrive, 3}}),
            a_shot("ship_drop", cinematic_for::ship, {{cinematic_event::launch, 2}})};
        auto f = a_fight(views, o);
        static const char* const keys[] = {"key:left", "key:right", "key:up",
                                           "key:down", "key:return", "key:k"};
        std::uint32_t chance = 4242u;
        const auto next = [&] {
            chance = chance * 1664525u + 1013904223u;
            return chance >> 8;
        };
        const char* held = nullptr;
        int release_at = 0, shown = 0;
        std::vector<std::uint64_t> hashes;
        for (int t = 0; t < 2000; ++t) {
            if (held && t >= release_at) {
                f->key(held, false);
                held = nullptr;
            }
            if (!held && next() % 9 == 0) {
                held = keys[next() % 6];
                f->key(held, true);
                release_at = t + 1 + static_cast<int>(next() % 30);
            }
            if (t == 700)
                f->screen->come_out_of_drive();
            if (t % 400 == 399)
                f->screen->note_cinematic_event(cinematic_event::recall_home);
            f->frames(1);
            shown += f->screen->cinematic_automatic();
            if (t % 100 == 0)
                hashes.push_back(f->screen->sim().hash());
        }
        hashes.push_back(f->screen->sim().hash());
        return std::pair{hashes, shown};
    };
    const auto with = walk(true);
    const auto without = walk(false);
    EXPECT_GE(with.second, 20) << "shots were shown";
    EXPECT_EQ(without.second, 0);
    ASSERT_EQ(with.first.size(), without.first.size());
    for (std::size_t i = 0; i < with.first.size(); ++i)
        EXPECT_EQ(with.first[i], without.first[i]) << "sample " << i;
}

namespace {

/// A walk of a headless game of `ticks` ticks: keys held for a while, the craft key among them.
input::recording a_launching_walk(std::uint32_t seed, std::uint64_t ticks) {
    static const char* const keys[] = {"key:left", "key:right", "key:up", "key:down", "key:k"};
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
        if (next() % 9 == 0) {
            const char* code = keys[next() % 5];
            rec.note(t, press(code, true));
            releases[t + 1 + next() % 40].push_back(code);
        }
    }
    for (const auto& [t, codes] : releases)
        if (t >= ticks)
            for (const char* code : codes)
                rec.note(ticks - 1, press(code, false));
    return rec.finish(ticks);
}

} // namespace

TEST(cinematic_auto, a_recorded_walk_is_the_same_fight_with_automatic_shots_and_without) {
    const std::vector<cinematic_view> views{
        a_shot("drop", cinematic_for::craft, {{cinematic_event::launch, 2}}),
        a_shot("ship_drop", cinematic_for::ship, {{cinematic_event::launch, 2}})};
    const auto walk = a_launching_walk(11, 2400);
    const auto played_with = [&](bool automatic) {
        wide_practice fight(toys::kind::plain, true, screens::cinematic_choice::way::look,
                            cinematic_mode::look, views, true);
        fight.chosen->automatic = automatic;
        fight.chosen->ticks_per_second = 20;
        headless_run run(fight.run, fight.probe());
        int shots = 0;
        run.stop_when([&] {
            if (fight.run.screens().top() == fight.screen) {
                shots += fight.screen->cinematic_automatic();
                if (run.ticks() % 3 == 0)
                    (void)run.picture();
            }
            return false;
        });
        const bool done = run.play(walk);
        return std::tuple{done, run.state_hash(), shots};
    };
    const auto with = played_with(true);
    const auto without = played_with(false);
    EXPECT_GE(std::get<2>(with), 20) << "the launches were shown";
    EXPECT_EQ(std::get<2>(without), 0);
    EXPECT_EQ(std::get<1>(with), std::get<1>(without));
    EXPECT_EQ(std::get<0>(with), std::get<0>(without));
}

// ---- the loss of the ship ----

TEST(cinematic_auto, the_loss_is_shown_from_outside_for_its_seconds_and_the_cockpit_is_left_after) {
    const auto lost = [](bool automatic, bool hostile) {
        options o = armed(hostile ? std::vector<place>{{900, 1800, 0}} : std::vector<place>{});
        o.with_hull = true;
        o.automatic = automatic;
        auto orbiting = a_shot("lost", cinematic_for::ship, {{cinematic_event::destroyed, 10}});
        orbiting.motion.kind = screens::cinematic_motion_kind::orbit;
        orbiting.motion.degrees_per_second = 40;
        auto f = a_fight({orbiting}, o);
        f->chosen->ticks_per_second = 70;
        struct result {
            int shown_in_the_loss = 0, ticks_to_leave = 0, moved = 0;
            std::uint64_t hash = 0;
            ui::screen_action::kind left = ui::screen_action::kind::none;
        } out;
        const_cast<combat::ship_model&>(f->screen->ship_model()).declared()->hull = 0;
        std::optional<combat::wide::free_eye> last;
        for (int i = 0; i < 6000; ++i) {
            const auto action = f->tick();
            if (action.what != ui::screen_action::kind::none) {
                out.left = action.what;
                break;
            }
            if (f->screen->exploding()) {
                ++out.ticks_to_leave;
                out.shown_in_the_loss += f->screen->cinematic_automatic();
                const auto eye = f->wide().free_eye();
                if (last && eye && !(eye->at == last->at && eye->facing == last->facing))
                    ++out.moved;
                last = eye;
            }
        }
        out.hash = f->screen->sim().hash();
        return out;
    };
    const auto with = lost(true, false);
    const auto without = lost(false, false);
    ASSERT_NE(with.left, ui::screen_action::kind::none);
    EXPECT_EQ(with.left, without.left) << "the same way on";
    EXPECT_EQ(with.hash, without.hash) << "the fight is as it was";
    EXPECT_EQ(without.shown_in_the_loss, 0);
    // Ten seconds of seventy ticks are held through: seven hundred ticks, far past the breaking up.
    EXPECT_GE(with.shown_in_the_loss, 690);
    EXPECT_LE(with.shown_in_the_loss, 701);
    EXPECT_GT(with.ticks_to_leave, without.ticks_to_leave);
    EXPECT_GT(with.moved, 100) << "the camera goes on by its motion while the ship breaks up";
    // A hostile in range does not keep the loss from being shown.
    const auto fighting = lost(true, true);
    EXPECT_GE(fighting.shown_in_the_loss, 690);
    EXPECT_EQ(fighting.left, without.left);
}

TEST(cinematic_auto, a_loss_that_names_no_view_leaves_the_breaking_up_as_it_was) {
    options o = armed();
    o.with_hull = true;
    auto f = a_fight({a_shot("lost", cinematic_for::ship, {{cinematic_event::launch, 4}})}, o);
    const_cast<combat::ship_model&>(f->screen->ship_model()).declared()->hull = 0;
    for (int i = 0; i < 12 && !f->screen->exploding(); ++i)
        f->frames(1);
    ASSERT_TRUE(f->screen->exploding());
    EXPECT_EQ(f->screen->cinematic_shown(), -1);
    bool left = false;
    for (int i = 0; i < 2000 && !left; ++i)
        left = f->tick().what != ui::screen_action::kind::none;
    EXPECT_TRUE(left) << "the cockpit is left when the breaking up is over";
}

TEST(cinematic_auto, the_loss_goes_over_a_view_the_pilot_picked_and_over_another_shot) {
    options o = armed();
    o.with_hull = true;
    auto f = a_fight({a_view("mine", 0, -1500, 200, 60, cinematic_mode::steer),
                      a_shot("drop", cinematic_for::ship, {{cinematic_event::launch, 30}}),
                      a_shot("lost", cinematic_for::ship, {{cinematic_event::destroyed, 4}})},
                     o);
    f->tap("key:f2");
    ASSERT_EQ(f->screen->cinematic_shown(), 0);
    f->screen->note_cinematic_event(cinematic_event::launch);
    f->frames(1);
    ASSERT_EQ(f->screen->cinematic_shown(), 1);
    const_cast<combat::ship_model&>(f->screen->ship_model()).declared()->hull = 0;
    for (int i = 0; i < 12 && !f->screen->exploding(); ++i)
        f->frames(1);
    ASSERT_TRUE(f->screen->exploding());
    EXPECT_EQ(f->screen->cinematic_shown(), 2);
    EXPECT_EQ(f->screen->cinematic_shot_event(), cinematic_event::destroyed);
}

TEST(cinematic_auto, the_loss_is_not_shown_with_the_automatic_choice_off) {
    options o = armed();
    o.with_hull = true;
    o.automatic = false;
    auto f = a_fight({a_shot("lost", cinematic_for::ship, {{cinematic_event::destroyed, 4}})}, o);
    const_cast<combat::ship_model&>(f->screen->ship_model()).declared()->hull = 0;
    for (int i = 0; i < 12 && !f->screen->exploding(); ++i)
        f->frames(1);
    ASSERT_TRUE(f->screen->exploding());
    EXPECT_EQ(f->screen->cinematic_shown(), -1);
}

// ---- a view begun or ended between frames leaves the fight's state alone ----

namespace {

/// One thing done to a fight at a tick.
struct deed {
    int tick;
    std::string what; ///< "down:key:x", "up:key:x" or "note:recall_home"
};

/// What a run of a fight gave: the hash after each tick.
struct tick_hashes {
    std::vector<std::uint64_t> hashes;
    int shown = 0;         ///< ticks a view was shown
    int banner_ticks = 0;  ///< ticks a view's name was up
    bool blast_went_on = false;
};

/// A fight with a flash lit on one ship, kept lit at the start of every tick, and a blast that
/// goes on all through: the things whose count a stray look at the fight would move. Runs `ticks`
/// ticks doing `deeds` and gives the fight's hash after each.
tick_hashes hashes_of(std::vector<cinematic_view> views, options o, const std::vector<deed>& deeds,
                      int ticks) {
    o.places.push_back({0, 30000, 0});
    o.places.push_back({500, 30000, 0});
    auto f = a_fight(std::move(views), o);
    auto& w = f->world();
    const int blast = w.allocate();
    auto& e = w.bodies[static_cast<std::size_t>(blast)];
    e.set_state(0x8000);
    e.timer = 30000;
    e.cooldown = 0;
    e.owner = 0x80;
    e.model = 0x100;
    e.at = e.previous = {600 * 256, 900 * 256, 100 * 256};
    e.radius = 40;
    e.set_angles(0, 0, 0);
    tick_hashes out;
    for (int t = 0; t < ticks; ++t) {
        for (const auto& d : deeds) {
            if (d.tick != t)
                continue;
            if (d.what.rfind("down:", 0) == 0)
                f->key(d.what.c_str() + 5, true);
            else if (d.what.rfind("up:", 0) == 0)
                f->key(d.what.c_str() + 3, false);
            else if (d.what == "note:recall_home")
                f->screen->note_cinematic_event(cinematic_event::recall_home);
        }
        f->world().bodies[2].flash = 3;
        f->frames(1);
        out.shown += f->screen->cinematic_shown() >= 0;
        out.banner_ticks += f->screen->view_name_banner().visible();
        out.hashes.push_back(f->screen->sim().hash());
    }
    out.blast_went_on = f->world().bodies[static_cast<std::size_t>(blast)].state() == 0x8000;
    return out;
}

/// The same fight with the views and without, and every tick's hash the same.
void expect_same_fight(const std::vector<cinematic_view>& views, const options& with_views,
                       const options& without, const std::vector<deed>& deeds, int ticks,
                       const std::string& what) {
    const auto with = hashes_of(views, with_views, deeds, ticks);
    const auto none = hashes_of(views, without, deeds, ticks);
    EXPECT_GT(with.shown, 0) << what << ": a view was shown";
    EXPECT_EQ(none.shown, 0) << what;
    EXPECT_TRUE(with.blast_went_on && none.blast_went_on) << what << ": the blast was live";
    ASSERT_EQ(with.hashes.size(), none.hashes.size());
    for (std::size_t i = 0; i < with.hashes.size(); ++i)
        ASSERT_EQ(with.hashes[i], none.hashes[i]) << what << ", after tick " << i;
}

std::vector<cinematic_view> views_and_a_shot() {
    return {a_view("a", 0, -1500, 200, 60, cinematic_mode::look),
            a_shot("home", cinematic_for::ship, {{cinematic_event::recall_home, 1}})};
}

} // namespace

TEST(cinematic_view, the_cinematic_key_begins_and_ends_a_view_at_every_tick_of_a_frame_unseen) {
    // The fight is run a frame in four ticks: a view that begins or ends between two frames must
    // not count the flashes and the blasts down once more.
    for (int begin = 0; begin < 4; ++begin)
        for (int end = 0; end < 4; ++end) {
            options with = armed(), without = armed();
            without.with_views = false;
            expect_same_fight(
                views_and_a_shot(), with, without,
                {{20 + begin, "down:key:f2"},
                 {21 + begin, "up:key:f2"},
                 {60 + end, "down:key:f2"},
                 {61 + end, "up:key:f2"}},
                90, "begin at " + std::to_string(begin) + ", end at " + std::to_string(end));
        }
}

TEST(cinematic_view, the_window_key_and_the_turret_key_end_a_view_at_every_tick_of_a_frame_unseen) {
    for (int at = 0; at < 4; ++at)
        for (const char* key : {"key:v", "key:space"}) {
            options with = armed(), without = armed();
            with.windows = without.windows = true;
            without.with_views = false;
            expect_same_fight(views_and_a_shot(), with, without,
                              {{20, "down:key:f2"},
                               {21, "up:key:f2"},
                               {40 + at, std::string("down:") + key},
                               {41 + at, std::string("up:") + key}},
                              70, std::string(key) + " at " + std::to_string(at));
        }
}

TEST(cinematic_auto, a_shot_that_begins_or_ends_at_any_tick_leaves_the_fight_unseen) {
    // The note comes at every tick of a frame in turn; the shot is a second (ten ticks) long and
    // ends by itself or at a flying key at every tick of a frame in turn.
    for (int begin = 0; begin < 4; ++begin)
        for (int ending = 0; ending < 5; ++ending) {
            options with = armed(), without = armed();
            without.automatic = false;
            std::vector<deed> deeds{{20 + begin, "note:recall_home"}};
            if (ending < 4) {
                deeds.push_back({24 + ending, "down:key:left"});
                deeds.push_back({27 + ending, "up:key:left"});
            }
            expect_same_fight(views_and_a_shot(), with, without, deeds, 60,
                              "note at " + std::to_string(begin) + ", end " +
                                  std::to_string(ending));
        }
}

TEST(cinematic_view, the_window_key_acts_on_the_frames_only_like_the_fight_without_it) {
    // (The key acts at the tick it is pressed in; the fight's flashes and blasts are counted at
    // the frames and nowhere else.)
    for (int at = 0; at < 4; ++at) {
        options o = armed();
        o.windows = true;
        o.with_views = false;
        const auto pressed =
            hashes_of(views_and_a_shot(), o, {{20 + at, "down:key:v"}, {21 + at, "up:key:v"}}, 50);
        const auto left = hashes_of(views_and_a_shot(), o, {}, 50);
        ASSERT_EQ(pressed.hashes.size(), left.hashes.size());
        for (std::size_t i = 0; i < left.hashes.size(); ++i)
            ASSERT_EQ(pressed.hashes[i], left.hashes[i]) << "at " << at << ", after tick " << i;
    }
}

TEST(cinematic_auto, a_recorded_walk_is_the_same_fight_at_every_tick_with_shots_and_without) {
    // As the walk above, but with a flash and a blast live all through, and the fight's hash
    // taken after every tick, not only at the end.
    const std::vector<cinematic_view> views{
        a_shot("drop", cinematic_for::craft, {{cinematic_event::launch, 2}}),
        a_shot("ship_drop", cinematic_for::ship, {{cinematic_event::launch, 2}})};
    const auto walk = a_launching_walk(11, 1200);
    const auto played_with = [&](bool automatic) {
        wide_practice fight(toys::kind::plain, true, screens::cinematic_choice::way::look,
                            cinematic_mode::look, views, true);
        fight.chosen->automatic = automatic;
        fight.chosen->ticks_per_second = 15; // (a shot of 30 ticks: it ends between frames)
        auto& w = const_cast<combat::wide::wide_world&>(fight.screen->sim().wide()->world_ref());
        int lit = -1;
        // (The fight is set up at the first tick: the flash and the blast are put in then.)
        const auto set_up = [&] {
            const int blast = w.allocate();
            auto& e = w.bodies[static_cast<std::size_t>(blast)];
            e.set_state(0x8000);
            e.timer = 30000;
            e.owner = 0x80;
            e.model = 0x100;
            e.at = e.previous = {600 * 256, 900 * 256, 100 * 256};
            e.radius = 40;
            e.set_angles(0, 0, 0);
            lit = w.allocate();
            auto& ship = w.bodies[static_cast<std::size_t>(lit)];
            ship.set_state(0x205);
            ship.model = 0x100;
            ship.at = ship.previous = {0, 30000 * 256, 0};
            ship.hull = 100, ship.radius = 40;
            ship.set_angles(0, 0, 0);
        };
        headless_run run(fight.run, fight.probe());
        std::vector<std::uint64_t> hashes;
        int shots = 0;
        run.stop_when([&] {
            if (fight.run.screens().top() == fight.screen) {
                shots += fight.screen->cinematic_automatic();
                if (lit < 0)
                    set_up();
                hashes.push_back(fight.screen->sim().hash());
                // (After the hash is taken, so that the flash is there at the start of the next
                // tick.)
                w.bodies[static_cast<std::size_t>(lit)].flash = 3;
                if (run.ticks() % 3 == 0)
                    (void)run.picture();
            }
            return false;
        });
        const bool done = run.play(walk);
        return std::tuple{done, hashes, shots};
    };
    const auto with = played_with(true);
    const auto without = played_with(false);
    EXPECT_GE(std::get<2>(with), 20) << "the launches were shown";
    EXPECT_EQ(std::get<2>(without), 0);
    EXPECT_EQ(std::get<0>(with), std::get<0>(without));
    const auto& a = std::get<1>(with);
    const auto& b = std::get<1>(without);
    ASSERT_EQ(a.size(), b.size());
    for (std::size_t i = 0; i < a.size(); ++i)
        ASSERT_EQ(a[i], b[i]) << "after tick " << i;
}

// ---- what a view shows between the fight's frames ----

namespace {

/// The ticks, of `ticks` after a ship's flash was lit, at which the picture has a lit ship in it
/// (the lit hull is drawn in colour 0x10). `view`: shown from outside, else the cockpit's own.
std::vector<int> lit_ticks(bool view, int ticks) {
    options o = armed({{600, 900, 0}});
    o.with_views = true;
    fight f({a_view("a", 0, -1500, 300, 60, cinematic_mode::look)}, o);
    f.frames(6);
    if (view)
        f.tap("key:f2");
    // (Up to the tick before a frame, so that the flash is lit just after one.)
    f.frames(3);
    // (The other things drawn in that colour are there all the same.)
    const int without = count_of(f.picture(), 0x10);
    std::vector<int> lit;
    f.world().bodies[2].flash = 1;
    for (int t = 0; t < ticks; ++t) {
        f.frames(1);
        if (count_of(f.picture(), 0x10) > without)
            lit.push_back(t);
    }
    return lit;
}

} // namespace

TEST(cinematic_view, a_ship_that_is_struck_is_lit_in_a_view_for_as_long_as_in_the_cockpit) {
    const auto inside = lit_ticks(false, 24);
    const auto outside = lit_ticks(true, 24);
    ASSERT_FALSE(inside.empty()) << "the ship is lit in the cockpit";
    EXPECT_EQ(outside.size(), inside.size())
        << "a frame's worth of ticks, not the one tick the frame counted it down in";
    // (And in one run of ticks.)
    for (std::size_t i = 1; i < outside.size(); ++i)
        EXPECT_EQ(outside[i], outside[i - 1] + 1);
}

namespace {

/// The ticks, of `ticks` after a ship's shields were struck, at which the picture has the boxes of
/// its shields in it (drawn here in colour 9; the hull is in colour 2). `view`: shown from
/// outside, else the cockpit's own.
std::vector<int> shield_ticks(bool view, int ticks) {
    options o = armed({{250, 900, -100}});
    const auto armed_assets = o.change_assets;
    o.change_assets = [armed_assets](screens::wide_combat_screen::assets& a) {
        armed_assets(a);
        auto boxes = formats::parse_model_catalog(big_triangle(9));
        EXPECT_TRUE(boxes);
        a.shield_box = std::make_shared<formats::model_catalog>(std::move(*boxes));
    };
    fight f({a_view("a", 0, -1500, 900, 60, cinematic_mode::look)}, o);
    f.frames(6);
    if (view)
        f.tap("key:f2");
    f.frames(3);
    const int without = count_of(f.picture(), 9);
    std::vector<int> shown;
    // (A shield hit is -2: two frames of the boxes, counted up to nothing.)
    f.world().bodies[2].flash = static_cast<std::uint8_t>(-2);
    for (int t = 0; t < ticks; ++t) {
        f.frames(1);
        if (count_of(f.picture(), 9) > without)
            shown.push_back(t);
    }
    return shown;
}

} // namespace

TEST(cinematic_view, shields_that_are_struck_show_as_long_in_a_view_as_in_the_cockpit) {
    const auto inside = shield_ticks(false, 24);
    const auto outside = shield_ticks(true, 24);
    ASSERT_FALSE(inside.empty()) << "the boxes of the shields are drawn in the cockpit";
    EXPECT_EQ(outside.size(), inside.size())
        << "both frames' worth of ticks, not the last frame's one tick";
    for (std::size_t i = 1; i < outside.size(); ++i)
        EXPECT_EQ(outside[i], outside[i - 1] + 1);
}

TEST(cinematic_view, a_view_begun_between_frames_has_no_ray_shaped_for_the_cockpit_over_it) {
    // An enemy ray is on the ship (the ray is drawn in colour 0x10) when the pilot asks for a
    // view at each tick of the frame in turn. The ray the cockpit's last frame shaped was for the
    // cockpit's window: where the frame has not run, the view shows no ray.
    int between = 0;
    for (int phase = 0; phase < 4; ++phase) {
        const auto begun = [&](bool ray, bool& frame) {
            // (A ship far behind, out of every view, whose flash is counted down by the frames.)
            options o = armed({{600, 900, 0}, {0, -30000, 0}});
            o.ray = ray;
            fight f({a_view("a", 0, -1500, 300, 60, cinematic_mode::look)}, o);
            const auto settle = [&] {
                f.world().bodies[3].flash = 3;
                f.frames(1);
                frame = f.world().bodies[3].flash != 3;
            };
            for (int t = 0; t < 8 + phase; ++t)
                settle();
            f.key("key:f2", true);
            settle();
            f.key("key:f2", false);
            EXPECT_EQ(f.screen->cinematic_shown(), 0);
            return count_of(f.picture(), 0x10);
        };
        bool frame = false, unused = false;
        const int with = begun(true, frame);
        const int without = begun(false, unused);
        if (frame)
            continue;
        ++between;
        EXPECT_EQ(with, without) << "begun " << phase << " ticks into the frames";
    }
    EXPECT_GE(between, 3) << "the key was pressed between frames";
}

TEST(cinematic_view, drawing_a_view_never_counts_anything_down_in_the_fight) {
    // Every tick drawn, at every tick of the frame: the fight's flashes, blasts and shots are the
    // fight's alone.
    options o = armed({{600, 900, 0}, {0, 30000, 0}});
    fight f({a_view("a", 0, -1500, 300, 60, cinematic_mode::look)}, o);
    f.frames(3);
    f.tap("key:f2");
    ASSERT_EQ(f.screen->cinematic_shown(), 0);
    f.world().bodies[2].flash = 3;
    const auto before = f.screen->sim().hash();
    for (int i = 0; i < 12; ++i)
        f.screen->draw(*f.ctx);
    EXPECT_EQ(f.screen->sim().hash(), before);
    EXPECT_EQ(f.world().bodies[2].flash, 3);
}

// ---- the camera and the ships that are gone ----

TEST(cinematic_view, the_camera_is_not_kept_out_of_a_ship_that_has_gone) {
    // A ship stands where the camera is to be (behind the ship, 1,500 units back). Alive, the
    // camera is taken out of it; destroyed, the place is empty (the slot is cleared, its category
    // with it, and keeps only its place and size until it is used again) and the camera is where
    // the view puts it.
    const auto camera_at = [](bool gone) {
        options o = armed({{0, -1500, 200}});
        fight f({a_view("behind", 0, -1500, 200, 60, cinematic_mode::look)}, o);
        f.frames(2);
        if (gone)
            f.world().remove(2);
        f.tap("key:f2");
        EXPECT_EQ(f.screen->cinematic_shown(), 0);
        const auto eye = f.wide().free_eye();
        EXPECT_TRUE(eye.has_value());
        return eye ? eye->at : combat::wide::vec{};
    };
    const auto alive = camera_at(false);
    const auto gone = camera_at(true);
    EXPECT_NE(alive, gone) << "the camera avoids a ship that is there";
    EXPECT_EQ(gone.y / 256, -1500) << "and takes the view's place where none is";
}

namespace {

/// The camera of a view whose place a ship stands in, while the view is shown; the ship is made
/// `gone` (removed, or blown up) after the view has begun, and the camera taken `after` ticks
/// later.
combat::wide::vec camera_after_the_ship_in_its_way_is_gone(bool gone, bool explodes, int after) {
    // (Another ship is made after it, so that the slot that goes is not the last, and is looked at.)
    options o = armed({{0, -1500, 200}, {0, 30000, 0}});
    fight f({a_view("behind", 0, -1500, 200, 60, cinematic_mode::look)}, o);
    f.frames(2);
    f.tap("key:f2");
    EXPECT_EQ(f.screen->cinematic_shown(), 0);
    f.frames(12);
    if (gone) {
        if (explodes)
            f.world().explode(2); // (and the ship is removed, as the fight does: the blast stands)
        f.world().remove(2);
    }
    f.frames(after);
    const auto eye = f.wide().free_eye();
    EXPECT_TRUE(eye.has_value());
    return eye ? eye->at : combat::wide::vec{};
}

} // namespace

TEST(cinematic_view, the_camera_comes_back_to_where_a_ship_in_its_way_was_when_it_has_gone) {
    // The camera was taken out of the ship that stood at its place; once that ship is gone (its
    // slot keeps its place and its size, and so does a blast) the camera goes to the view's place.
    const auto kept = camera_after_the_ship_in_its_way_is_gone(false, false, 40);
    EXPECT_NE(kept.y / 256, -1500) << "the ship is in the camera's way";
    for (const bool explodes : {false, true}) {
        const auto after = camera_after_the_ship_in_its_way_is_gone(true, explodes, 40);
        EXPECT_EQ(after.y / 256, -1500) << (explodes ? "blown up" : "removed");
        EXPECT_NE(after, kept);
    }
}

// ---- the ship breaking up, seen from outside ----

TEST(cinematic_view, the_bursts_of_a_ship_breaking_up_are_about_the_wreck_in_a_view_from_outside) {
    // From the cockpit the bursts are laid out before the eye (2.6 to 4.2 radii ahead); from
    // outside they are about the wreck itself, whichever way the ship faces.
    const auto farthest = [](bool view) {
        options o;
        o.with_hull = true;
        o.change_assets = [](screens::wide_combat_screen::assets& a) {
            auto effects = std::make_shared<combat::fight_effects>();
            effects->given = true;
            combat::burst_look look;
            look.life = 40;
            look.flash_colours = {0x20};
            look.flash_size = 800, look.flash_frames = 2, look.flash_least = 2;
            effects->destroyed = {look};
            a.effects = effects;
        };
        fight f({a_view("behind", 0, -1500, 200, 60, cinematic_mode::look)}, o);
        f.frames(2);
        f.world().bodies[0].set_angles(0x40000000u, 0, 0);
        f.world().bodies[0].radius = 60;
        if (view)
            f.tap("key:f2");
        const_cast<combat::ship_model&>(f.screen->ship_model()).declared()->hull = 0;
        for (int i = 0; i < 12 && !f.screen->exploding(); ++i)
            f.frames(1);
        EXPECT_TRUE(f.screen->exploding());
        std::int64_t most = 0;
        for (int i = 0; i < 70; ++i) {
            f.frames(1);
            for (const auto& item : f.screen->death_bursts().items())
                for (const auto v : item.where)
                    most = std::max<std::int64_t>(most, v < 0 ? -v : v);
        }
        EXPECT_FALSE(f.screen->death_bursts().items().empty());
        return most / 256; // (units)
    };
    EXPECT_GT(farthest(false), 2 * 60) << "before the eye in the cockpit";
    EXPECT_LE(farthest(true), 60) << "about the wreck from outside";
}

namespace {

/// Where the middle of the flashes of the bursts (colour 0x20) of a ship breaking up, seen from
/// outside, is in the picture, over all the frames of its breaking up, with the ship turned to
/// `heading` (the camera does not move). The count of the pixels is `n`.
struct flashes {
    double x = 0, y = 0;
    long n = 0;
};

flashes flashes_of_a_ship_turned(std::uint32_t heading) {
    options o;
    o.with_hull = true;
    o.change_assets = [](screens::wide_combat_screen::assets& a) {
        auto effects = std::make_shared<combat::fight_effects>();
        effects->given = true;
        combat::burst_look look;
        look.life = 40;
        look.flash_colours = {0x20};
        look.flash_size = 800, look.flash_frames = 2, look.flash_least = 2;
        effects->destroyed = {look};
        a.effects = effects;
    };
    fight f({a_view("behind", 0, -1500, 200, 60, cinematic_mode::look)}, o);
    f.frames(2);
    f.world().bodies[0].set_angles(heading, 0, 0);
    f.world().bodies[0].radius = 60;
    f.tap("key:f2");
    const_cast<combat::ship_model&>(f.screen->ship_model()).declared()->hull = 0;
    for (int i = 0; i < 12 && !f.screen->exploding(); ++i)
        f.frames(1);
    EXPECT_TRUE(f.screen->exploding());
    flashes sum;
    double sx = 0, sy = 0;
    for (int i = 0; i < 70; ++i) {
        f.frames(1);
        const auto picture = f.picture();
        for (int y = 0; y < picture.height; ++y)
            for (int x = 0; x < picture.width; ++x)
                if (pixel(picture, x, y) == 0x20)
                    ++sum.n, sx += x, sy += y;
    }
    if (sum.n > 0)
        sum.x = sx / static_cast<double>(sum.n), sum.y = sy / static_cast<double>(sum.n);
    return sum;
}

} // namespace

TEST(cinematic_view, the_bursts_of_a_ship_breaking_up_turn_with_the_ship_in_a_view_from_outside) {
    // The bursts are laid out in the ship's own axes, some to one side of the wreck and some to
    // the other. The camera of this view is fixed to the ship (it turns with it), so a ship turned
    // a quarter of a turn, or half, is seen with its bursts in the same places on the screen; had
    // they stayed in the world's axes they would be elsewhere.
    const auto ahead = flashes_of_a_ship_turned(0);
    const auto quarter = flashes_of_a_ship_turned(0x40000000u);
    const auto half = flashes_of_a_ship_turned(0x80000000u);
    ASSERT_GT(ahead.n, 0);
    EXPECT_EQ(quarter.n, ahead.n);
    EXPECT_EQ(half.n, ahead.n);
    EXPECT_NEAR(quarter.x, ahead.x, 0.5);
    EXPECT_NEAR(quarter.y, ahead.y, 0.5);
    EXPECT_NEAR(half.x, ahead.x, 0.5);
    EXPECT_NEAR(half.y, ahead.y, 0.5);
}

// ---- events and pages ----

TEST(cinematic_auto, an_event_noted_in_the_tick_a_page_opens_is_not_kept_for_after_it) {
    auto o = armed();
    o.pausable = true;
    auto f = a_fight({a_shot("drop", cinematic_for::ship, {{cinematic_event::launch, 2}})}, o);
    f->screen->note_cinematic_event(cinematic_event::launch);
    f->key("key:escape", true);
    const auto action = f->tick();
    f->key("key:escape", false);
    ASSERT_EQ(action.what, ui::screen_action::kind::push);
    // The page closes: the cockpit goes on, and the launch that was told while the page was
    // being opened is not shown now.
    f->frames(3);
    EXPECT_EQ(f->screen->cinematic_shown(), -1);
}

// ---- a shot and the mouse ----

TEST(cinematic_auto, a_mouse_that_jitters_does_not_end_a_shot_and_one_that_is_moved_does) {
    const auto shot = [] {
        auto f = a_fight({a_shot("drop", cinematic_for::ship, {{cinematic_event::launch, 30}})});
        f->screen->note_cinematic_event(cinematic_event::launch);
        f->frames(1);
        EXPECT_EQ(f->screen->cinematic_shown(), 0);
        return f;
    };
    const auto move = [](fight& f, int x, int y) {
        f.input->handle({input::input_event::kind::pointer, "", false, x, y});
    };
    auto jittering = shot();
    move(*jittering, 100, 100);
    jittering->frames(1);
    for (int i = 0; i < 40; ++i) {
        move(*jittering, 100 + (i % 2), 100);
        jittering->frames(1);
    }
    EXPECT_EQ(jittering->screen->cinematic_shown(), 0) << "a pixel back and forth is not steering";
    auto steering = shot();
    move(*steering, 100, 100);
    steering->frames(1);
    for (int i = 1; i <= 10; ++i) {
        move(*steering, 100 + 2 * i, 100);
        steering->frames(1);
    }
    EXPECT_EQ(steering->screen->cinematic_shown(), -1) << "a hand that moves the mouse ends it";
}

// ---- the views from outside draw the bodies between the frames ----

namespace {

/// A fight with one view, begun at once: a ship of `places[0]` (body 2) that goes `drift` fine
/// units a frame in a straight line, the player's ship going `own` a frame, and two frames run.
std::unique_ptr<fight> a_fight_in_motion(const cinematic_view& view, combat::wide::vec drift,
                                         combat::wide::vec own = {}) {
    options o;
    o.places = {{900, 1800, 0}};
    auto f = std::make_unique<fight>(std::vector<cinematic_view>{view}, o);
    f->frames(2);
    f->world().bodies[2].drift = drift;
    f->world().bodies[0].drift = own;
    f->tap("key:f2");
    return f;
}

/// Where a body stood, and where it was drawn, after each tick of a run, and whether a frame of
/// the fight ran in it.
struct trace {
    std::vector<combat::wide::vec> standing, drawn;
    std::vector<bool> frame;
};

trace trace_of(fight& f, int body, int ticks) {
    trace out;
    for (int t = 0; t < ticks; ++t) {
        f.frames(1);
        const auto at = f.world().bodies[static_cast<std::size_t>(body)].at;
        out.frame.push_back(out.standing.empty() || !(at == out.standing.back()));
        out.standing.push_back(at);
        out.drawn.push_back(*f.screen->drawn_at(body));
    }
    return out;
}

/// Runs ticks until a frame of the fight has run in one, and one tick more.
void run_past_a_frame(fight& f, int body) {
    const auto start = f.world().bodies[static_cast<std::size_t>(body)].at;
    for (int i = 0; i < 12 && f.world().bodies[static_cast<std::size_t>(body)].at == start; ++i)
        f.frames(1);
    f.frames(1);
}

} // namespace

TEST(cinematic_view, a_body_going_in_a_straight_line_is_seen_at_evenly_spaced_places_in_a_view) {
    // The fight runs a frame every four ticks of the clock, five where the clock skips one, and the
    // body goes by the same way in each frame: in a view it is drawn on a steady clock a frame
    // behind, so it goes by the same step in every tick whatever the length of the frame (on the
    // old blend by the ticks into the frame, a step a quarter longer in a frame of 4 ticks than in
    // one of 5), and as evenly at the parts of a tick between.
    auto f =
        a_fight_in_motion(a_view("behind", 0, -1500, 200, 60, cinematic_mode::look), {4800, 0, 0});
    ASSERT_EQ(f->screen->cinematic_shown(), 0);
    f->frames(30);
    const auto t = trace_of(*f, 2, 140);
    int spans_of_four = 0, spans_of_five = 0;
    std::size_t begin = 0;
    for (std::size_t i = 1; i < t.drawn.size(); ++i) {
        if (!t.frame[i])
            continue;
        EXPECT_EQ(t.standing[i].x - t.standing[i - 1].x, 4800) << "a frame moves it by its drift";
        if (begin > 0)
            (i - begin == 4 ? spans_of_four : spans_of_five) += 1;
        begin = i;
    }
    EXPECT_GT(spans_of_four, 0);
    EXPECT_GT(spans_of_five, 0) << "the tick the clock skips is in some frames";
    // 3 frames in 14 ticks: 4800 * 3 / 14 = 1028.6 a tick, in every tick.
    int least = 1 << 30, most = 0;
    for (std::size_t i = 1; i < t.drawn.size(); ++i) {
        const int step = t.drawn[i].x - t.drawn[i - 1].x;
        least = std::min(least, step), most = std::max(most, step);
        EXPECT_LE(t.drawn[i].x, t.standing[i].x) << "never ahead of the fight: tick " << i;
    }
    EXPECT_LE(static_cast<double>(most) / least, 1.05) << least << " to " << most;
    EXPECT_NEAR((least + most) / 2.0, 4800.0 * 3 / 14, 15);
    for (const auto& at : t.drawn) {
        EXPECT_EQ(at.y, t.standing[0].y);
        EXPECT_EQ(at.z, t.standing[0].z);
    }
    // Between the ticks: pictures a quarter of a tick apart go by a quarter of the step.
    least = 1 << 30, most = 0;
    std::optional<int> last;
    for (int tick = 0; tick < 40; ++tick) {
        f->frames(1);
        for (const std::int32_t part : {0, 16384, 32768, 49152}) {
            const int x = f->screen->drawn_at(2, part)->x;
            if (last)
                least = std::min(least, x - *last), most = std::max(most, x - *last);
            last = x;
        }
    }
    EXPECT_LE(static_cast<double>(most) / least, 1.05) << least << " to " << most;
    EXPECT_NEAR((least + most) / 2.0, 4800.0 * 3 / 14 / 4, 5);
}

TEST(cinematic_view, a_body_set_down_elsewhere_is_never_drawn_between_its_two_places) {
    // The body goes by in a straight line and is then set down far ahead, its `previous` left
    // where the frame began (as a move would leave it): only its count of set-downs says it was
    // put there. Before the clock reaches the frame it was put there in it is drawn on its old
    // way; from then on at its new place and on from there; never in between, at any part of a
    // tick.
    auto f =
        a_fight_in_motion(a_view("behind", 0, -1500, 200, 60, cinematic_mode::look), {4800, 0, 0});
    f->frames(30);
    run_past_a_frame(*f, 2);
    auto& w = f->world();
    const auto old_x = w.bodies[2].at.x;
    const std::int32_t far_x = old_x + 3000 * 256;
    w.bodies[2].at.x = far_x;
    ++w.bodies[2].set_downs;
    int at_the_new_place = 0;
    for (int tick = 0; tick < 30; ++tick) {
        f->frames(1);
        for (const std::int32_t part : {0, 21845, 43690, 65536}) {
            const int x = f->screen->drawn_at(2, part)->x;
            EXPECT_TRUE(x <= old_x || x >= far_x)
                << "drawn between its two places at tick " << tick << ", part " << part;
            at_the_new_place += x >= far_x;
        }
    }
    EXPECT_GT(at_the_new_place, 0);
    // (The same done without the count raised is a move of 3000 units, blended: the heuristic of
    // the place it began the frame from cannot tell it from one.)
    auto g =
        a_fight_in_motion(a_view("behind", 0, -1500, 200, 60, cinematic_mode::look), {4800, 0, 0});
    g->frames(30);
    run_past_a_frame(*g, 2);
    auto& v = g->world();
    const auto was_g = v.bodies[2].at;
    v.bodies[2].at.x = was_g.x + 3000 * 256;
    bool between = false;
    for (int tick = 0; tick < 30; ++tick) {
        g->frames(1);
        const int x = g->screen->drawn_at(2, 32768)->x;
        between = between || (x > was_g.x + 4800 && x < was_g.x + 3000 * 256);
    }
    EXPECT_TRUE(between) << "a move of that size is blended where nothing says it was a set-down";
}

TEST(cinematic_view, a_body_sent_to_the_origin_is_set_down_and_never_blended_there) {
    auto f =
        a_fight_in_motion(a_view("behind", 0, -1500, 200, 60, cinematic_mode::look), {4800, 0, 0});
    f->frames(30);
    run_past_a_frame(*f, 2);
    auto& w = f->world();
    const auto counted = w.bodies[2].set_downs;
    const auto old_x = w.bodies[2].at.x;
    w.to_origin(2);
    EXPECT_EQ(w.bodies[2].set_downs, counted + 1);
    for (int tick = 0; tick < 20; ++tick) {
        f->frames(1);
        for (const std::int32_t part : {0, 32768, 65536}) {
            const int x = f->screen->drawn_at(2, part)->x;
            EXPECT_TRUE(x >= old_x - 3 * 4800 || std::abs(x - w.bodies[2].at.x) < 256)
                << "tick " << tick << ", part " << part << ": " << x;
        }
    }
    // A new body in a slot counts on from the last one's.
    const auto before = w.bodies[2].set_downs;
    w.remove(2);
    const int again = w.allocate();
    ASSERT_EQ(again, 2);
    EXPECT_EQ(w.bodies[2].set_downs, before + 1);
}

TEST(cinematic_view, after_a_page_the_view_draws_the_bodies_on_from_where_they_were_never_back) {
    // The ticks the game counts go on under a page (the pause) that covers the cockpit: the view's
    // clock stands while it is covered, draws the fight as it stands when it is back, and goes on
    // evenly from there, a frame behind again; no picture goes back.
    auto f =
        a_fight_in_motion(a_view("behind", 0, -1500, 200, 60, cinematic_mode::look), {4800, 0, 0});
    std::uint64_t game_tick = 1;
    const auto run_ticks = [&](int n, std::vector<int>& xs) {
        for (int i = 0; i < n; ++i) {
            f->ctx->tick = ++game_tick;
            f->frames(1);
            for (const std::int32_t part : {0, 32768})
                xs.push_back(f->screen->drawn_at(2, part)->x);
        }
    };
    std::vector<int> xs;
    run_ticks(60, xs);
    const auto standing = f->world().bodies[2].at.x;
    // Five seconds under the pause: the cockpit is not updated.
    game_tick += 350;
    std::vector<int> after;
    run_ticks(60, after);
    EXPECT_GE(after.front(), xs.back()) << "the first picture after the page is not drawn back";
    EXPECT_LE(after.front(), standing + 2 * 4800) << "nor ahead of the fight";
    for (std::size_t i = 1; i < after.size(); ++i)
        EXPECT_GE(after[i], after[i - 1]) << "picture " << i;
    // From a few frames on, evenly again.
    int least = 1 << 30, most = 0;
    for (std::size_t i = 40; i < after.size(); ++i)
        least = std::min(least, after[i] - after[i - 1]), most = std::max(most, after[i] - after[i - 1]);
    EXPECT_LE(static_cast<double>(most) / least, 1.1) << least << " to " << most;
}

TEST(cinematic_view, the_camera_is_drawn_between_its_last_two_steps_and_left_at_the_last) {
    auto orbit = a_view("round", 0, -1500, 200, 60, cinematic_mode::look);
    orbit.motion.kind = screens::cinematic_motion_kind::orbit;
    orbit.motion.degrees_per_second = 30;
    auto f = a_fight_in_motion(orbit, {}, {3000, 2400, 0});
    f->frames(10);
    EXPECT_TRUE(f->screen->moves_between_ticks()) << "a view is drawn at the display's rate";
    const auto last = *f->wide().free_eye();
    std::vector<content::image> pictures;
    for (const std::int32_t part : {0, 32768, 65535}) {
        f->ctx->sub_tick = part;
        f->screen->draw(*f->ctx);
        pictures.push_back(f->picture());
        EXPECT_TRUE(*f->wide().free_eye() == last) << "the eye is put back after the picture";
    }
    f->ctx->sub_tick = 65536;
    f->screen->draw(*f->ctx);
    EXPECT_NE(pictures[0].pixels, pictures[1].pixels) << "the camera moved between the steps";
    // Under a page (the game's ticks went on, and the cockpit was not updated in the last) the
    // view is drawn as it stands, whatever the part of the tick.
    f->ctx->tick = 1000;
    f->frames(1);
    f->ctx->tick = 1003;
    f->ctx->sub_tick = 0;
    f->screen->draw(*f->ctx);
    const auto covered = f->picture().pixels;
    f->ctx->sub_tick = 65536;
    f->screen->draw(*f->ctx);
    EXPECT_EQ(covered, f->picture().pixels);
    // The camera's own blend: on the straight line between its steps.
    screens::cinematic_camera camera;
    camera.reset(orbit, 0);
    screens::camera_snapshot now;
    now.at = {0, 0, 0};
    camera.step(now);
    EXPECT_TRUE(camera.eye_between(0) == camera.eye()) << "after the first step, nothing before";
    now.tick = 1;
    camera.step(now);
    const auto from = camera.eye_before(), to = camera.eye();
    ASSERT_FALSE(from.at == to.at);
    const auto half = camera.eye_between(32768);
    EXPECT_NEAR(half.at.x, (from.at.x + to.at.x) / 2.0, 1);
    EXPECT_NEAR(half.at.y, (from.at.y + to.at.y) / 2.0, 1);
    EXPECT_TRUE(camera.eye_between(0) == from);
    EXPECT_TRUE(camera.eye_between(65536) == to);
    // The ship's own cockpit of a wide fight is drawn between the ticks too, on the same clock (see
    // the tests of the cockpit's view below).
    auto g = a_fight_in_motion(orbit, {}, {3000, 2400, 0});
    g->tap("key:f2");
    ASSERT_EQ(g->screen->cinematic_shown(), -1);
    EXPECT_TRUE(g->screen->moves_between_ticks());
}

TEST(cinematic_view, pictures_drawn_between_the_ticks_change_nothing_of_the_fight) {
    // The same fight run twice, a view shown and the ship steered: once drawn once a tick, once
    // drawn four times a tick at parts of it as a fast display would. The fight's hash is the same
    // at every tick, and the picture at the end of each tick too.
    const auto run = [](bool between) {
        options o = with_ships();
        fight f({a_view("behind", 0, -1500, 200, 60, cinematic_mode::steer)}, o);
        f.frames(2);
        f.world().bodies[0].drift = {1200, 2400, 0};
        f.world().bodies[2].drift = {-4800, 0, 0};
        std::vector<std::uint64_t> hashes;
        std::vector<std::vector<std::uint8_t>> pictures;
        for (int t = 0; t < 200; ++t) {
            if (t == 20)
                f.key("key:f2", true);
            if (t == 21)
                f.key("key:f2", false);
            if (t == 60)
                f.key("key:left", true);
            if (t == 150)
                f.key("key:left", false);
            f.frames(1);
            if (between)
                for (const std::int32_t part : {0, 16384, 32768, 49152}) {
                    f.ctx->sub_tick = part;
                    f.screen->draw(*f.ctx);
                }
            f.ctx->sub_tick = 65536;
            f.screen->draw(*f.ctx);
            hashes.push_back(f.screen->sim().hash());
            pictures.push_back(f.picture().pixels);
        }
        EXPECT_EQ(f.screen->cinematic_shown(), 0);
        return std::pair{hashes, pictures};
    };
    const auto plain = run(false), drawn = run(true);
    ASSERT_EQ(plain.first.size(), drawn.first.size());
    for (std::size_t i = 0; i < plain.first.size(); ++i) {
        ASSERT_EQ(plain.first[i], drawn.first[i]) << "after tick " << i;
        ASSERT_EQ(plain.second[i], drawn.second[i]) << "the picture after tick " << i;
    }
}

TEST(cinematic_view, without_a_view_every_body_is_where_it_stands) {
    // At a tick the cockpit is the original's pace: nothing is blended.
    options o;
    o.places = {{900, 1800, 0}};
    fight f({a_view("behind", 0, -1500, 200)}, o);
    f.frames(2);
    f.world().bodies[2].drift = {4800, 0, 0};
    const auto t = trace_of(f, 2, 60);
    for (std::size_t i = 0; i < t.drawn.size(); ++i)
        EXPECT_TRUE(t.drawn[i] == t.standing[i]) << "tick " << i;
    EXPECT_FALSE(f.screen->drawn_at(-1));
    EXPECT_FALSE(f.screen->drawn_at(1000));
}

namespace {

/// A wide fight seen from the cockpit (no view from outside in its layout), the ship and the sentry
/// at (900, 1800, 0) drifting as given, run long enough for the clock to have its pace.
std::unique_ptr<fight> a_cockpit_in_motion(combat::wide::vec drift, combat::wide::vec own = {},
                                           int dust = 64) {
    options o;
    o.places = {{900, 1800, 0}};
    o.with_views = false;
    o.dust = dust;
    auto f = std::make_unique<fight>(std::vector<cinematic_view>{}, o);
    f->frames(2);
    f->world().bodies[2].drift = drift;
    f->world().bodies[0].drift = own;
    f->frames(30);
    return f;
}

/// The picture of the cockpit drawn `part` 65536ths into the tick after the last.
std::vector<std::uint8_t> cockpit_at(fight& f, std::int32_t part) {
    f.ctx->sub_tick = part;
    f.screen->draw(*f.ctx);
    f.ctx->sub_tick = 65536;
    return f.picture().pixels;
}

} // namespace

TEST(cinematic_view,
     the_cockpits_view_between_the_ticks_is_drawn_on_the_clock_and_at_a_tick_as_it_stands) {
    // A pack's cockpit with no views from outside: drawn between the ticks (a window on the
    // display's clock), a body at a steady speed goes on by the same step at every quarter of a
    // tick, across frames of 4 and 5 ticks; at the tick itself it is where it stands, as the
    // original draws it.
    auto f = a_cockpit_in_motion({4800, 0, 0});
    EXPECT_EQ(f->screen->cinematic_shown(), -1);
    EXPECT_TRUE(f->screen->moves_between_ticks()) << "drawn at the display's rate";
    int least = 1 << 30, most = 0;
    std::optional<int> last;
    for (int tick = 0; tick < 40; ++tick) {
        f->frames(1);
        EXPECT_TRUE(*f->screen->drawn_at(2) == f->world().bodies[2].at)
            << "at the tick: as it stands";
        for (const std::int32_t part : {0, 16384, 32768, 49152}) {
            const int x = f->screen->drawn_at(2, part)->x;
            EXPECT_LE(x, f->world().bodies[2].at.x) << "never ahead of the fight";
            if (last)
                least = std::min(least, x - *last), most = std::max(most, x - *last);
            last = x;
        }
    }
    EXPECT_LE(static_cast<double>(most) / least, 1.05) << least << " to " << most;
    EXPECT_NEAR((least + most) / 2.0, 4800.0 * 3 / 14 / 4, 5);
    // Drawn between the ticks, the picture moves; nothing of the fight does.
    const auto hash = f->screen->sim().hash();
    const auto at_tick = cockpit_at(*f, 65536);
    EXPECT_NE(cockpit_at(*f, 0), at_tick);
    EXPECT_EQ(cockpit_at(*f, 65536), at_tick) << "the bodies are put back after the picture";
    EXPECT_EQ(f->screen->sim().hash(), hash);
}

TEST(cinematic_view, the_cockpits_eye_and_what_it_sees_are_drawn_on_the_same_clock) {
    // The ship and the sentry drift together: whatever part of a tick the cockpit is drawn at, the
    // eye (the ship's own body, on the clock) and the sentry (on the same clock) are as far apart
    // as at the tick, to the part of a unit, so every picture is the one at the tick, though the
    // ship itself is drawn somewhere else at each.
    const combat::wide::vec drift{4800, 2400, 0};
    auto f = a_cockpit_in_motion(drift, drift, 0);
    for (int tick = 0; tick < 12; ++tick) {
        f->frames(1);
        const auto at_tick = cockpit_at(*f, 65536);
        std::set<std::int32_t> ship_x;
        for (const std::int32_t part : {0, 21845, 43690, 65535}) {
            ship_x.insert(f->screen->drawn_at(0, part)->x);
            EXPECT_EQ(cockpit_at(*f, part), at_tick) << "tick " << tick << ", part " << part;
        }
        EXPECT_GT(ship_x.size(), 1u) << "the eye was drawn between its places";
    }
    // The sentry alone drifting: the pictures between the ticks differ from the one at it.
    auto g = a_cockpit_in_motion(drift, {}, 0);
    g->frames(1);
    EXPECT_NE(cockpit_at(*g, 0), cockpit_at(*g, 65536));
}

TEST(cinematic_view, the_cockpit_never_draws_a_body_between_two_places_it_was_set_down_at) {
    auto f = a_cockpit_in_motion({4800, 0, 0});
    run_past_a_frame(*f, 2);
    auto& w = f->world();
    const auto old_x = w.bodies[2].at.x;
    const std::int32_t far_x = old_x + 3000 * 256;
    w.bodies[2].at.x = far_x;
    ++w.bodies[2].set_downs;
    int at_the_new_place = 0;
    for (int tick = 0; tick < 30; ++tick) {
        f->frames(1);
        for (const std::int32_t part : {0, 21845, 43690, 65535}) {
            const int x = f->screen->drawn_at(2, part)->x;
            EXPECT_TRUE(x <= old_x || x >= far_x)
                << "drawn between its two places at tick " << tick << ", part " << part;
            at_the_new_place += x >= far_x;
        }
    }
    EXPECT_GT(at_the_new_place, 0);
}

TEST(cinematic_view, the_cockpits_view_never_steps_back_at_a_fights_start_or_across_a_page) {
    // The ship and a sentry go steadily along x from the fight's first tick. Pictures are drawn
    // between the ticks at every tick; then a page is over the cockpit for 50 of the game's ticks
    // (the cockpit is not updated; it is drawn under the page as a page that keeps the layout draws
    // it), then the page closes and it flies on. Neither the eye (the ship's body) nor the sentry
    // is ever drawn behind where it was drawn in a picture before: not when the clock gets its
    // first reading, not under the page, not when the page closes.
    options o;
    o.places = {{900, 1800, 0}};
    o.with_views = false;
    o.dust = 0;
    fight f(std::vector<cinematic_view>{}, o);
    const combat::wide::vec drift{4800, 0, 0};
    std::uint64_t game_tick = 0;
    std::array<int, 2> last{-(1 << 30), -(1 << 30)};
    std::array<int, 2> forward{0, 0};
    int pictures = 0, under_the_page = 0;
    const auto picture = [&](const char* when) {
        for (const std::int32_t part : {0, 21845, 43690, 65535}) {
            f.ctx->sub_tick = part;
            f.screen->draw(*f.ctx);
            for (std::size_t k = 0; k < 2; ++k) {
                const int x = f.screen->drawn_in_picture(k == 0 ? 0 : 2, *f.ctx)->x;
                EXPECT_GE(x, last[k])
                    << when << ", tick " << game_tick << ", part " << part
                    << (k == 0 ? ": the eye" : ": the sentry") << " drawn back by " << last[k] - x;
                forward[k] += x > last[k];
                last[k] = std::max(last[k], x);
            }
            ++pictures;
        }
        f.ctx->sub_tick = 65536;
    };
    const auto flown = [&](int ticks, const char* when) {
        for (int i = 0; i < ticks; ++i) {
            f.ctx->tick = ++game_tick;
            (void)f.screen->update(*f.ctx);
            f.input->end_tick();
            if (game_tick == 1) {
                f.world().bodies[0].drift = drift;
                f.world().bodies[2].drift = drift;
            }
            picture(when);
        }
    };
    flown(60, "from the start");
    for (int i = 0; i < 50; ++i) {
        f.ctx->tick = ++game_tick; // (the page's ticks: the cockpit is not updated)
        picture("under the page");
        ++under_the_page;
    }
    flown(60, "after the page");
    EXPECT_EQ(under_the_page, 50);
    EXPECT_EQ(pictures, 4 * 170);
    EXPECT_GT(forward[0], 100) << "the eye went on";
    EXPECT_GT(forward[1], 100) << "the sentry went on";
}

TEST(cinematic_view, cockpit_pictures_drawn_between_the_ticks_change_nothing_of_the_fight) {
    // As for the views from outside: the fight flown from the cockpit, steered, once drawn once a
    // tick, once also drawn four times a tick between the ticks. The fight's hash is the same at
    // every tick, and so is the picture at the end of each tick.
    const auto run = [](bool between) {
        options o = with_ships();
        o.with_views = false;
        fight f({}, o);
        f.frames(2);
        f.world().bodies[0].drift = {1200, 2400, 0};
        f.world().bodies[2].drift = {-4800, 0, 0};
        std::vector<std::uint64_t> hashes;
        std::vector<std::vector<std::uint8_t>> pictures;
        for (int t = 0; t < 200; ++t) {
            if (t == 60)
                f.key("key:left", true);
            if (t == 150)
                f.key("key:left", false);
            f.frames(1);
            if (between)
                for (const std::int32_t part : {0, 16384, 32768, 49152}) {
                    f.ctx->sub_tick = part;
                    f.screen->draw(*f.ctx);
                }
            f.ctx->sub_tick = 65536;
            f.screen->draw(*f.ctx);
            hashes.push_back(f.screen->sim().hash());
            pictures.push_back(f.picture().pixels);
        }
        return std::pair{hashes, pictures};
    };
    const auto plain = run(false), drawn = run(true);
    ASSERT_EQ(plain.first.size(), drawn.first.size());
    for (std::size_t i = 0; i < plain.first.size(); ++i) {
        ASSERT_EQ(plain.first[i], drawn.first[i]) << "after tick " << i;
        ASSERT_EQ(plain.second[i], drawn.second[i]) << "the picture after tick " << i;
    }
}

TEST(cinematic_view, the_stars_and_the_dust_go_with_their_finer_places_as_the_view_turns) {
    // A pack game's fight flown from the cockpit, turning steadily and drifting, drawn on the
    // software painter at four parts of every tick (and at the tick itself), and its twin drawn
    // on a renderer that keeps the world's brushes, as the GPU executor's does (its stars and
    // specks are told as strokes at their finer places). On the software painter every star and
    // every speck is plotted within half a unit of its finer place, at the ticks too; from one
    // picture to the next it moves as far as its finer place does to within a unit (it does not
    // stand and then hop); and its finer place is the twin's, so it is never more than half a
    // unit from where the executor draws it.
    options o;
    o.with_views = false;
    // (The Long Ebb's cockpit's focal length, at which the original's whole-number projection
    // moves a star by some three units at a time.)
    o.change_layout = [](screens::cockpit_layout& l) { l.focal = 832; };
    fight soft({}, o), kept({}, o);
    render::two_plane_renderer brushes(1, kept.layout.space);
    brushes.set_layers_kept(true);
    ui::screen_context kept_ctx(brushes, *kept.input, kept.font, kept.theme);
    ASSERT_TRUE(brushes.keeps_brushes());
    soft.key("key:left", true);
    kept.key("key:left", true);
    using places = std::map<int, std::array<std::int64_t, 4>>; // drawn x, y and finer x, y
    const auto of = [](const auto& things) {
        places out;
        for (const auto& t : things)
            out[t.index] = {t.x, t.y, std::int64_t{t.x} * 256 + t.fx,
                            std::int64_t{t.y} * 256 + t.fy};
        return out;
    };
    std::array<places, 2> last; // the stars and the dust of the last picture between the ticks
    std::array<int, 2> moved{}, stepped{}, seen{};
    std::uint64_t game_tick = 0;
    for (int t = 0; t < 90; ++t) {
        ++game_tick;
        for (auto* f : {&soft, &kept}) {
            auto& c = f == &soft ? *soft.ctx : kept_ctx;
            c.tick = game_tick;
            (void)f->screen->update(c);
            f->input->end_tick();
            if (t == 1)
                f->world().bodies[0].drift = {1300, 2900, 170};
        }
        ASSERT_EQ(soft.screen->sim().hash(), kept.screen->sim().hash()) << "tick " << t;
        for (const std::int32_t part : {0, 16384, 32768, 49152, 65536}) {
            soft.ctx->sub_tick = kept_ctx.sub_tick = part;
            soft.screen->draw(*soft.ctx);
            kept.screen->draw(kept_ctx);
            const std::array<places, 2> now{of(soft.screen->drawn_stars()),
                                            of(soft.screen->drawn_dust())};
            const std::array<places, 2> twin{of(kept.screen->drawn_stars()),
                                             of(kept.screen->drawn_dust())};
            for (std::size_t k = 0; k < 2; ++k) {
                const char* what = k == 0 ? "star " : "speck ";
                ASSERT_EQ(now[k].size(), twin[k].size()) << what << "tick " << t << " " << part;
                for (const auto& [index, p] : now[k]) {
                    ++seen[k];
                    for (std::size_t a = 0; a < 2; ++a)
                        ASSERT_LE(std::abs(p[a] * 256 - p[a + 2]), 128)
                            << what << index << ", tick " << t << ", part " << part;
                    const auto it = twin[k].find(index);
                    ASSERT_NE(it, twin[k].end()) << what << index;
                    for (std::size_t a = 0; a < 2; ++a) {
                        EXPECT_EQ(p[a + 2], it->second[a + 2])
                            << what << index << ": the executor's finer place";
                        EXPECT_LE(std::abs(p[a] * 256 - it->second[a + 2]), 256) << what << index;
                    }
                }
                if (part == 65536)
                    continue; // (at the tick: not on the render clock the others are drawn on)
                if (!last[k].empty())
                    for (const auto& [index, p] : now[k]) {
                        const auto was = last[k].find(index);
                        if (was == last[k].end())
                            continue;
                        const auto& w = was->second;
                        for (std::size_t a = 0; a < 2; ++a) {
                            const double truly = static_cast<double>(p[a + 2] - w[a + 2]) / 256.0;
                            EXPECT_LT(std::abs(static_cast<double>(p[a] - w[a]) - truly), 1.0)
                                << what << index << ", tick " << t << ", part " << part;
                            moved[k] += std::abs(truly) > 0.3;
                            stepped[k] += p[a] != w[a];
                        }
                    }
                last[k] = now[k];
            }
        }
        soft.ctx->sub_tick = kept_ctx.sub_tick = 65536;
    }
    EXPECT_GT(seen[0], 10000);
    EXPECT_GT(seen[1], 500);
    EXPECT_GT(moved[0], 1000) << "the view turned";
    EXPECT_GT(stepped[0], 500);
    EXPECT_GT(moved[1], 1000) << "the dust went by";
}

TEST(cinematic_view, a_body_that_is_new_removed_or_set_down_elsewhere_is_drawn_where_it_stands) {
    auto f =
        a_fight_in_motion(a_view("behind", 0, -1500, 200, 60, cinematic_mode::look), {4800, 0, 0});
    f->frames(9);
    run_past_a_frame(*f, 2);
    auto& w = f->world();
    // A body that was not there at the frame's start has no place before: it is drawn where it is.
    const int fresh = w.allocate();
    auto& b = w.bodies[static_cast<std::size_t>(fresh)];
    b.set_state(0x205);
    b.model = 0x100;
    b.at = b.previous = {-300 * 256, 900 * 256, 0};
    b.hull = 100, b.radius = 40;
    b.drift = {4800, 0, 0};
    b.set_angles(0, 0, 0);
    EXPECT_TRUE(*f->screen->drawn_at(fresh) == b.at) << "new";
    // One that is set down elsewhere (its `previous` with it) is where it stands, and is moved on
    // from there at the next frame, to be seen a share of the way from there to where it goes.
    const combat::wide::vec far{5000 * 256, 5000 * 256, 0};
    w.bodies[2].at = w.bodies[2].previous = far;
    EXPECT_TRUE(*f->screen->drawn_at(2) == far) << "set down";
    for (int i = 0; i < 12; ++i) {
        f->frames(1);
        const auto at = *f->screen->drawn_at(2);
        EXPECT_GE(at.x, far.x) << "tick " << i;
        EXPECT_LE(at.x, w.bodies[2].at.x) << "tick " << i;
        if (i < 3) { // (no frame has gone on from there yet but one)
            EXPECT_LE(at.x, far.x + 4800) << "it is not drawn back where it was: tick " << i;
        }
    }
    // One that has gone is not drawn from where it was (here a body that was in the frame's
    // record: it has moved in the frame, and is blended until it is gone).
    w.bodies[2].at = w.bodies[2].previous = {900 * 256, 1800 * 256, 0};
    f->frames(12);
    run_past_a_frame(*f, 2);
    EXPECT_FALSE(*f->screen->drawn_at(2) == w.bodies[2].at) << "it is blended while it is there";
    w.bodies[2].set_state(0);
    EXPECT_TRUE(*f->screen->drawn_at(2) == w.bodies[2].at) << "and not when it has gone";
}

TEST(cinematic_view, a_slot_taken_by_another_body_in_a_frame_is_drawn_where_the_new_body_stands) {
    // A body that is gone and another that is made in its place (the same kind of body: the same
    // state and model) within a frame is not slid from the place the old one stood at.
    auto f =
        a_fight_in_motion(a_view("behind", 0, -1500, 200, 60, cinematic_mode::look), {4800, 0, 0});
    f->frames(9);
    run_past_a_frame(*f, 2);
    auto& w = f->world();
    const auto old_at = w.bodies[2].at;
    const combat::wide::vec made{-2000 * 256, 3000 * 256, 400 * 256};
    auto& b = w.bodies[2];
    b = combat::wide::body{};
    b.set_state(0x205);
    b.model = 0x100;
    b.at = b.previous = made;
    b.hull = 100, b.radius = 40;
    b.drift = {4800, 0, 0};
    b.set_angles(0, 0, 0);
    EXPECT_TRUE(*f->screen->drawn_at(2) == made);
    for (int i = 0; i < 14; ++i) {
        f->frames(1);
        const auto at = *f->screen->drawn_at(2);
        EXPECT_GE(at.x, made.x) << "tick " << i;
        EXPECT_LE(at.x, made.x + 4800 * 3) << "it is not slid from " << old_at.x << ": tick " << i;
        EXPECT_EQ(at.y, made.y);
    }
}

TEST(cinematic_view, a_mark_where_a_ship_was_struck_goes_by_with_the_hull_drawn_in_a_view) {
    // The hull goes by quickly and is drawn between the frames, a step in every tick; the flash of
    // the blow goes by in the same steps (it is drawn where the hull is drawn), and not by a
    // frame's move at the frame and standing still in the ticks between.
    constexpr int flash_colour = 0xE0;
    options o;
    o.places = {{-900, 1800, 0}};
    o.numbers.hit_effects = 1;
    o.change_assets = [](screens::wide_combat_screen::assets& a) {
        auto effects = std::make_shared<combat::fight_effects>();
        combat::hit_look look;
        look.colours = {flash_colour};
        look.size = 150, look.life = 20, look.sparks = 0, look.reach = 0;
        for (int w = 0; w < combat::fight_effects::weapons; ++w)
            for (int r = 0; r < combat::fight_effects::results; ++r)
                effects->dealt[static_cast<std::size_t>(w)][static_cast<std::size_t>(r)] = look;
        effects->given = true;
        a.effects = effects;
    };
    fight f({a_view("behind", 0, -1500, 200, 60, cinematic_mode::look)}, o);
    f.frames(2);
    f.world().bodies[2].drift = {40000, 0, 0}; // (13 pixels a frame)
    f.tap("key:f2");
    ASSERT_EQ(f.screen->cinematic_shown(), 0);
    f.frames(6);
    combat::strike blow;
    blow.how = combat::strike::weapon::bolt, blow.what = combat::strike::result::hull;
    blow.victim = 2, blow.ours = false, blow.damage = 40;
    f.world().strikes.push_back(blow);
    int seen = 0, last = -1;
    for (int i = 0; i < 40; ++i) {
        f.frames(1);
        const auto picture = f.picture();
        if (count_of(picture, flash_colour) < 20) {
            last = -1;
            continue;
        }
        const int at = middle_of(picture, flash_colour).first;
        if (last >= 0) {
            ++seen;
            EXPECT_GE(at - last, 1) << "tick " << i;
            EXPECT_LE(at - last, 5) << "tick " << i;
        }
        last = at;
    }
    EXPECT_GT(seen, 12) << "the flash was drawn in the ticks that followed";
}

TEST(cinematic_view, a_turn_of_a_body_is_seen_a_share_of_the_way_and_is_still_a_rotation) {
    auto f = a_fight_in_motion(a_view("behind", 0, -1500, 200, 60, cinematic_mode::look), {});
    f->world().bodies[2].spin = {0, 0, 1 << 24}; // (about its own up: a 256th of a turn a frame)
    f->frames(8);
    std::vector<std::int32_t> ahead_x;
    for (int i = 0; i < 40; ++i) {
        f->frames(1);
        const auto shown = f->screen->drawn_attitude(2);
        ASSERT_TRUE(shown);
        // Each column of a rotation is a unit vector (a blend that was not made a rotation again
        // would be shorter the further it is from the ends of the frame).
        for (const std::size_t column : {0u, 1u, 2u}) {
            const double x = (*shown)[column], y = (*shown)[3 + column], z = (*shown)[6 + column];
            EXPECT_NEAR(std::sqrt(x * x + y * y + z * z) / (1 << 30), 1.0, 1e-6)
                << "tick " << i << ", column " << column;
        }
        ahead_x.push_back((*shown)[1]);
    }
    int distinct = 0;
    for (std::size_t i = 1; i < ahead_x.size(); ++i)
        distinct += ahead_x[i] != ahead_x[i - 1];
    EXPECT_GE(distinct, 38) << "the body turns in every tick, not only in the frames'";
}

TEST(cinematic_view, the_ship_stays_where_it_is_in_the_picture_as_the_camera_follows_it_in_flight) {
    // The ship goes by a fixed distance a frame and turns (a key is held in a steer view), and the
    // camera is fixed to it: the ship is the same in every tick's picture, and the camera is as
    // far from it, as long as the two are drawn at the same place between the frames.
    auto f = a_fight_in_motion(a_view("behind", 0, -1500, 200, 60, cinematic_mode::steer), {},
                               {3000, 2400, 0});
    ASSERT_EQ(f->screen->cinematic_shown(), 0);
    f->key("key:left", true);
    f->frames(6);
    ASSERT_GT(count_of(f->picture(), tug_colour), 0);
    const auto first = middle_of(f->picture(), tug_colour);
    const auto turned_first = *f->screen->drawn_attitude(0);
    const auto distance = [&] {
        const auto at = *f->screen->drawn_at(0);
        const auto eye = f->wide().free_eye()->at;
        const double dx = eye.x - at.x, dy = eye.y - at.y, dz = eye.z - at.z;
        return std::sqrt(dx * dx + dy * dy + dz * dz);
    };
    const double kept = distance();
    std::optional<combat::wide::vec> before;
    for (int i = 0; i < 80; ++i) {
        f->frames(1);
        const auto at = *f->screen->drawn_at(0);
        if (before) {
            EXPECT_FALSE(at == *before) << "the ship goes by in tick " << i;
        }
        before = at;
        EXPECT_NEAR(distance(), kept, 8) << "tick " << i;
        const auto m = middle_of(f->picture(), tug_colour);
        EXPECT_LE(std::abs(m.first - first.first), 1) << "tick " << i;
        EXPECT_LE(std::abs(m.second - first.second), 1) << "tick " << i;
    }
    EXPECT_NE(*f->screen->drawn_attitude(0), turned_first) << "the ship turned";
}

TEST(cinematic_view, an_orbiting_camera_keeps_its_distance_from_the_ship_it_goes_round_in_flight) {
    auto orbit = a_view("round", 0, -1500, 200, 60, cinematic_mode::steer);
    orbit.motion.kind = screens::cinematic_motion_kind::orbit;
    orbit.motion.degrees_per_second = 30;
    auto f = a_fight_in_motion(orbit, {}, {3000, 2400, 0});
    f->key("key:left", true);
    f->frames(6);
    const auto turned_first = *f->screen->drawn_attitude(0);
    std::vector<std::int64_t> distances;
    for (int i = 0; i < 80; ++i) {
        f->frames(1);
        const auto at = *f->screen->drawn_at(0);
        const auto eye = f->wide().free_eye()->at;
        const double dx = eye.x - at.x, dy = eye.y - at.y, dz = eye.z - at.z;
        distances.push_back(static_cast<std::int64_t>(std::sqrt(dx * dx + dy * dy + dz * dz)));
    }
    const auto [least, most] = std::minmax_element(distances.begin(), distances.end());
    EXPECT_GT(*least, 1400 * 256);
    EXPECT_LE(*most - *least, 8) << "the camera is as far from the ship drawn in every tick";
    EXPECT_NE(*f->screen->drawn_attitude(0), turned_first) << "the ship turned";
}

TEST(cinematic_view,
     the_fights_hash_is_the_same_at_every_tick_with_the_views_smoothing_a_flying_ship) {
    // The ship goes by and turns (a key held), another goes by too, and a view is shown from the
    // 40th tick: what is blended is drawn only, and the fight's hash after each tick is the
    // fight's without the view.
    const auto run = [](bool with_views) {
        options o = with_ships();
        o.with_views = with_views;
        fight f({a_view("behind", 0, -1500, 200, 60, cinematic_mode::steer)}, o);
        f.frames(2);
        f.world().bodies[0].drift = {1200, 2400, 0};
        f.world().bodies[2].drift = {-4800, 0, 0};
        std::vector<std::uint64_t> hashes;
        int blended = 0;
        for (int t = 0; t < 400; ++t) {
            if (t == 40)
                f.key("key:f2", true);
            if (t == 41)
                f.key("key:f2", false);
            if (t == 60)
                f.key("key:left", true);
            if (t == 150)
                f.key("key:left", false), f.key("key:up", true);
            if (t == 250)
                f.key("key:up", false), f.key("key:right", true);
            f.frames(1);
            if (with_views && t == 100) {
                EXPECT_EQ(f.screen->cinematic_shown(), 0);
            }
            // (Something was drawn at a place other than where it stands, or the test is empty.)
            if (with_views && t > 100 &&
                (!(*f.screen->drawn_at(0) == f.world().bodies[0].at) ||
                 !(*f.screen->drawn_at(2) == f.world().bodies[2].at)))
                ++blended;
            hashes.push_back(f.screen->sim().hash());
        }
        EXPECT_EQ(blended > 150, with_views) << "ticks with a blended body: " << blended;
        return hashes;
    };
    const auto shown = run(true), plain = run(false);
    ASSERT_EQ(shown.size(), plain.size());
    for (std::size_t i = 0; i < shown.size(); ++i)
        ASSERT_EQ(shown[i], plain[i]) << "after tick " << i;
}

TEST(cinematic_view, drawing_a_view_leaves_every_body_where_it_stands_and_as_it_turned) {
    auto f = a_fight_in_motion(a_view("behind", 0, -1500, 200, 60, cinematic_mode::look),
                               {4800, 0, 0}, {1200, 2400, 0});
    f->world().bodies[2].spin = {0, 0, 1 << 24};
    for (int i = 0; i < 40; ++i) {
        f->frames(1);
        const auto& w = f->world();
        const auto before = w.bodies;
        f->screen->draw(*f->ctx);
        for (int b = 0; b < w.count; ++b) {
            const auto& was = before[static_cast<std::size_t>(b)];
            const auto& now = w.bodies[static_cast<std::size_t>(b)];
            ASSERT_TRUE(was.at == now.at && was.previous == now.previous &&
                        was.facing == now.facing)
                << "body " << b << " at tick " << i;
        }
    }
}

TEST(cinematic_view, the_cockpit_is_held_still_between_the_frames_as_it_always_was) {
    // The cockpit draws the fight as the frame left it: where the fight has not run the picture is
    // the one before (nothing is blended); and so again after a view was shown and ended.
    options o = with_ships();
    fight f({a_view("behind", 0, -1500, 200, 60, cinematic_mode::look)}, o);
    f.frames(2);
    f.world().bodies[2].drift = {-4800, 0, 0};
    f.world().bodies[3].drift = {2400, -2400, 0};
    const auto held_between_frames = [&f](int ticks) {
        int held = 0, ran = 0;
        auto at = f.world().bodies[2].at;
        auto last = f.picture().pixels;
        for (int t = 0; t < ticks; ++t) {
            f.frames(1);
            const auto now = f.world().bodies[2].at;
            const auto pixels = f.picture().pixels;
            EXPECT_TRUE(*f.screen->drawn_at(2) == now) << "tick " << t;
            if (now == at) {
                ++held;
                EXPECT_EQ(pixels, last) << "tick " << t;
            } else {
                ++ran;
                EXPECT_NE(pixels, last) << "tick " << t;
            }
            at = now, last = pixels;
        }
        return std::pair{held, ran};
    };
    auto [held, ran] = held_between_frames(60);
    EXPECT_GT(held, 10);
    EXPECT_GT(ran, 10);
    f.tap("key:f2");
    ASSERT_EQ(f.screen->cinematic_shown(), 0);
    f.frames(10);
    f.tap("key:f2");
    f.tap("key:f2");
    f.tap("key:f2");
    ASSERT_EQ(f.screen->cinematic_shown(), -1);
    f.frames(8);
    std::tie(held, ran) = held_between_frames(60);
    EXPECT_GT(held, 10);
    EXPECT_GT(ran, 10);
}

// ---- the name banner ----

namespace {

/// A fight of the three views (and any `more`) at ten ticks a second with the banner `banner`;
/// pages are offered when `pausable`.
std::unique_ptr<fight> banner_fight(const screens::cinematic_banner& banner,
                                    std::vector<cinematic_view> views = three_views(),
                                    bool pausable = false) {
    options o = armed();
    o.banner = banner;
    o.pausable = pausable;
    return a_fight(std::move(views), o);
}

/// The key that goes to the next view, pressed and released over two ticks.
void next_view(fight& f) {
    f.key("key:f2", true);
    f.frames(1);
    f.key("key:f2", false);
}

/// Where the pixels that differ between two pictures of one size are: left, top, right, bottom,
/// and how many; (-1, -1, -1, -1, 0) for none.
std::array<int, 5> differing(const content::image& a, const content::image& b) {
    std::array<int, 5> box{1 << 20, 1 << 20, -1, -1, 0};
    for (int y = 0; y < a.height; ++y)
        for (int x = 0; x < a.width; ++x)
            if (pixel(a, x, y) != pixel(b, x, y)) {
                box = {std::min(box[0], x), std::min(box[1], y), std::max(box[2], x),
                       std::max(box[3], y), box[4] + 1};
            }
    return box[4] == 0 ? std::array<int, 5>{-1, -1, -1, -1, 0} : box;
}

} // namespace

TEST(cinematic_banner, a_view_flashes_its_name_when_the_cinematic_key_brings_it_up) {
    auto f = banner_fight({});
    EXPECT_FALSE(f->screen->view_name_banner().visible());
    // (The name is the id in capitals: behind, right, above.)
    next_view(*f);
    ASSERT_EQ(f->screen->cinematic_shown(), 0);
    EXPECT_TRUE(f->screen->view_name_banner().visible());
    EXPECT_EQ(f->screen->view_name_banner().label(), "BEHIND");
    f->frames(1);
    next_view(*f);
    ASSERT_EQ(f->screen->cinematic_shown(), 1);
    EXPECT_EQ(f->screen->view_name_banner().label(), "RIGHT");
    f->frames(1);
    next_view(*f);
    EXPECT_EQ(f->screen->view_name_banner().label(), "ABOVE");
    f->frames(1);
    // After the last the ordinary view comes back, and with it no banner.
    next_view(*f);
    f->frames(1);
    ASSERT_EQ(f->screen->cinematic_shown(), -1);
    EXPECT_FALSE(f->screen->view_name_banner().visible());
}

TEST(cinematic_banner, the_name_is_the_views_label_where_it_has_one_and_underscores_are_spaces) {
    auto views = three_views();
    views[0].id = "craft_chase";
    views[1].label = "Over the top!";
    auto f = banner_fight({}, views);
    next_view(*f);
    EXPECT_EQ(f->screen->view_name_banner().label(), "CRAFT CHASE");
    f->frames(1);
    next_view(*f);
    EXPECT_EQ(f->screen->view_name_banner().label(), "Over the top!");
}

TEST(cinematic_banner, it_stays_for_the_seconds_the_file_gives_at_the_ticks_the_cockpit_runs) {
    screens::cinematic_banner banner;
    banner.seconds = 2;
    auto f = banner_fight(banner);
    next_view(*f);
    // Two seconds at ten ticks a second: twenty ticks, the one it began in the first of them.
    EXPECT_EQ(f->screen->view_name_banner().duration(), 20);
    EXPECT_EQ(f->screen->view_name_banner().ticks_left(), 19);
    int ticks = 1;
    while (f->screen->view_name_banner().visible() && ticks < 100) {
        f->frames(1);
        ++ticks;
    }
    EXPECT_EQ(ticks, 20);
    // (The view itself stays; only its name goes.)
    EXPECT_EQ(f->screen->cinematic_shown(), 0);
    // And a longer time is a longer banner.
    banner.seconds = 7;
    auto longer = banner_fight(banner);
    next_view(*longer);
    EXPECT_EQ(longer->screen->view_name_banner().duration(), 70);
}

TEST(cinematic_banner, it_is_drawn_in_the_top_right_corner_and_nowhere_else) {
    screens::cinematic_banner on, off;
    on.colour = 77;
    on.shadow = 66;
    off.show = false;
    auto a = banner_fight(on), b = banner_fight(off);
    ASSERT_EQ(a->picture().pixels, b->picture().pixels);
    next_view(*a);
    next_view(*b);
    ASSERT_EQ(a->screen->cinematic_shown(), 0);
    ASSERT_EQ(b->screen->cinematic_shown(), 0);
    const auto with = a->picture(), without = b->picture();
    ASSERT_EQ(with.width, without.width);
    const auto box = differing(with, without);
    EXPECT_GT(box[4], 10) << "the corner changed";
    // "BEHIND" is six letters of the test font (4 pixels each with the gap, 5 rows); the corner
    // is 4 pixels in from the top and the right edge, and the shadow is a pixel lower and to the
    // right.
    const int width = a->r->text_width(a->font, "BEHIND");
    EXPECT_GE(box[0], with.width - 4 - width);
    EXPECT_LE(box[2], with.width - 4 + 1);
    EXPECT_GE(box[1], 4);
    EXPECT_LE(box[3], 4 + 5);
    // The letters are in the colour asked for, the shadow in its own.
    EXPECT_GT(count_of(with, 77), 10);
    EXPECT_GT(count_of(with, 66), 0);
    EXPECT_EQ(count_of(without, 77), 0);
    EXPECT_EQ(count_of(without, 66), 0);
    // Nothing else in the picture changed: the fight under it is the same, tick for tick.
    for (int i = 0; i < 6; ++i) {
        a->frames(1);
        b->frames(1);
        const auto now = differing(a->picture(), b->picture());
        EXPECT_GT(now[4], 0) << i;
        EXPECT_GE(now[0], with.width - 4 - width) << i;
        EXPECT_LE(now[3], 4 + 5) << i;
    }
}

TEST(cinematic_banner, the_corner_is_as_it_was_when_the_name_has_gone) {
    screens::cinematic_banner on, off;
    on.seconds = 1;
    off.show = false;
    auto a = banner_fight(on), b = banner_fight(off);
    next_view(*a);
    next_view(*b);
    int ticks = 0;
    while (a->screen->view_name_banner().visible() && ++ticks < 100) {
        a->frames(1);
        b->frames(1);
    }
    ASSERT_LT(ticks, 100);
    a->frames(1);
    b->frames(1);
    EXPECT_EQ(a->picture().pixels, b->picture().pixels);
}

TEST(cinematic_banner, an_outline_is_all_round_the_letters_instead_of_a_shadow) {
    screens::cinematic_banner outlined;
    outlined.colour = 77;
    outlined.outline = 55;
    outlined.margin = 10;
    auto f = banner_fight(outlined);
    next_view(*f);
    const auto picture = f->picture();
    EXPECT_GT(count_of(picture, 77), 10);
    EXPECT_GT(count_of(picture, 55), 20);
    // (The margin is 10 pixels: the outline is a pixel round the letters.)
    const int width = f->r->text_width(f->font, "BEHIND");
    int left = picture.width, top = picture.height;
    for (int y = 0; y < picture.height; ++y)
        for (int x = 0; x < picture.width; ++x)
            if (pixel(picture, x, y) == 55)
                left = std::min(left, x), top = std::min(top, y);
    EXPECT_EQ(left, picture.width - 10 - width - 1);
    EXPECT_EQ(top, 10 - 1);
}

TEST(cinematic_banner, a_pack_can_switch_it_off) {
    screens::cinematic_banner off;
    off.show = false;
    options o = armed();
    o.banner = off;
    auto f = a_fight(
        {a_view("a", 0, -1500, 200), a_shot("drop", cinematic_for::craft,
                                            {{cinematic_event::launch, 2}})},
        o);
    next_view(*f);
    ASSERT_EQ(f->screen->cinematic_shown(), 0);
    EXPECT_FALSE(f->screen->view_name_banner().visible());
    // (Nor does a shot that comes by itself.)
    f = a_fight({a_view("a", 0, -1500, 200),
                 a_shot("drop", cinematic_for::craft, {{cinematic_event::launch, 2}})},
                o);
    f->key("key:k", true);
    f->frames(1);
    f->key("key:k", false);
    ASSERT_TRUE(f->screen->cinematic_automatic());
    EXPECT_FALSE(f->screen->view_name_banner().visible());
}

TEST(cinematic_banner, a_shot_that_comes_by_itself_flashes_its_name_and_the_name_goes_with_it) {
    options o = armed();
    auto f = a_fight({a_shot("drop", cinematic_for::craft, {{cinematic_event::launch, 1}})}, o);
    EXPECT_FALSE(f->screen->view_name_banner().visible());
    f->key("key:k", true);
    f->frames(1);
    f->key("key:k", false);
    ASSERT_TRUE(f->screen->cinematic_automatic());
    EXPECT_TRUE(f->screen->view_name_banner().visible());
    EXPECT_EQ(f->screen->view_name_banner().label(), "DROP");
    // The shot is a second (ten ticks) and the name five: the name goes with the shot.
    for (int i = 0; i < 40 && f->screen->cinematic_shown() >= 0; ++i)
        f->frames(1);
    ASSERT_EQ(f->screen->cinematic_shown(), -1);
    EXPECT_FALSE(f->screen->view_name_banner().visible());
}

TEST(cinematic_banner, a_page_over_the_cockpit_stops_its_time_and_is_no_new_entry_to_the_view) {
    auto f = banner_fight({}, three_views(), true);
    next_view(*f);
    f->frames(1);
    ASSERT_TRUE(f->screen->view_name_banner().visible());
    const int left = f->screen->view_name_banner().ticks_left();
    // The pause opens: the cockpit is drawn under it again and again, and is not run.
    f->key("key:escape", true);
    const auto action = f->tick();
    f->key("key:escape", false);
    ASSERT_EQ(action.what, ui::screen_action::kind::push);
    const int held = f->screen->view_name_banner().ticks_left();
    EXPECT_EQ(held, left);
    for (int i = 0; i < 50; ++i) {
        f->screen->draw(*f->ctx);
        f->input->end_tick();
    }
    EXPECT_EQ(f->screen->view_name_banner().ticks_left(), held);
    EXPECT_TRUE(f->screen->view_name_banner().visible());
    // Back from it, the time goes on from where it was.
    f->frames(1);
    EXPECT_EQ(f->screen->view_name_banner().ticks_left(), held - 1);
    EXPECT_EQ(f->screen->view_name_banner().label(), "BEHIND");

    // A banner that has run out is not put up again by a page closing back onto the view.
    while (f->screen->view_name_banner().visible())
        f->frames(1);
    f->key("key:escape", true);
    const auto again = f->tick();
    f->key("key:escape", false);
    ASSERT_EQ(again.what, ui::screen_action::kind::push);
    f->frames(3);
    EXPECT_EQ(f->screen->cinematic_shown(), 0);
    EXPECT_FALSE(f->screen->view_name_banner().visible());
}

TEST(cinematic_banner, the_loss_of_the_ship_flashes_the_name_of_its_shot) {
    options o = armed();
    o.with_hull = true;
    auto f = a_fight({a_shot("lost", cinematic_for::ship, {{cinematic_event::destroyed, 4}})}, o);
    const_cast<combat::ship_model&>(f->screen->ship_model()).declared()->hull = 0;
    bool named = false;
    for (int i = 0; i < 400 && !named; ++i) {
        f->tick();
        named = f->screen->exploding() && f->screen->view_name_banner().visible() &&
                f->screen->view_name_banner().label() == "LOST";
    }
    EXPECT_TRUE(named);
}

TEST(cinematic_banner, the_fight_is_the_same_with_the_banner_and_without_it_at_every_tick) {
    screens::cinematic_banner on, off;
    off.show = false;
    const std::vector<deed> deeds{{5, "down:key:f2"},  {6, "up:key:f2"},  {40, "down:key:f2"},
                                  {41, "up:key:f2"},   {70, "note:recall_home"},
                                  {150, "down:key:f2"}, {151, "up:key:f2"}, {200, "down:key:f2"},
                                  {201, "up:key:f2"}};
    options with, without;
    with.banner = on;
    without.banner = off;
    const auto a = hashes_of(views_and_a_shot(), with, deeds, 320);
    const auto b = hashes_of(views_and_a_shot(), without, deeds, 320);
    EXPECT_GT(a.shown, 50);
    EXPECT_EQ(a.shown, b.shown);
    EXPECT_GT(a.banner_ticks, 40) << "names were flashed";
    EXPECT_EQ(b.banner_ticks, 0);
    ASSERT_EQ(a.hashes.size(), b.hashes.size());
    for (std::size_t i = 0; i < a.hashes.size(); ++i)
        ASSERT_EQ(a.hashes[i], b.hashes[i]) << "after tick " << i;
}

// ---- the free camera and photo mode ----

namespace {

/// A fight with the free camera offered, the thrusters on their keys.
std::unique_ptr<fight> free_fight(const options& o = {}) {
    auto f = std::make_unique<fight>(three_views(), o);
    f->chosen->free_camera = true;
    f->bindings.set("flight.sway_left", {"key:a"});
    f->bindings.set("flight.sway_right", {"key:d"});
    f->bindings.set("flight.heave_up", {"key:w"});
    f->bindings.set("flight.heave_down", {"key:s"});
    f->bindings.set("flight.surge_forward", {"key:r"});
    f->bindings.set("flight.surge_back", {"key:f"});
    f->bindings.set("flight.roll_left", {"key:q"});
    f->bindings.set("flight.roll_right", {"key:e"});
    return f;
}

/// Holds `code` for `n` ticks.
void hold(fight& f, const char* code, int n) {
    f.key(code, true);
    f.frames(n);
    f.key(code, false);
    f.frames(1);
}

/// Pauses, chooses "Photo mode" and lets the cockpit come back to it.
void enter_photo(fight& f) {
    f.key("key:escape", true);
    f.frames(1);
    f.key("key:escape", false);
    ASSERT_TRUE(f.asked);
    ASSERT_TRUE(f.asked->may_photo);
    f.asked->what = screens::wide_combat_screen::assets::pause_request::choice::photo;
    f.frames(1);
    ASSERT_TRUE(f.screen->photo_mode());
}

options busy_fight() {
    options o;
    o.places = {{300, 900, 0}, {-400, 1200, 100}};
    o.pausable = true;
    return o;
}

} // namespace

TEST(free_camera_view, it_is_the_last_stop_of_the_cinematic_key) {
    const auto f = free_fight();
    f->frames(2);
    for (const int expected : {0, 1, 2}) {
        f->tap("key:f2");
        EXPECT_EQ(f->screen->cinematic_shown(), expected);
        EXPECT_FALSE(f->screen->free_camera_on());
    }
    const auto from = f->wide().free_eye();
    f->tap("key:f2");
    EXPECT_EQ(f->screen->cinematic_shown(), -1);
    ASSERT_TRUE(f->screen->free_camera_on());
    ASSERT_TRUE(f->wide().free_eye());
    EXPECT_EQ(f->wide().free_eye()->at.x, from->at.x) << "it starts where the last view stood";
    EXPECT_EQ(f->wide().free_eye()->at.z, from->at.z);
    EXPECT_EQ(f->screen->view_name_banner().label(), "FREE CAMERA");
    f->tap("key:f2");
    EXPECT_FALSE(f->screen->free_camera_on());
    EXPECT_FALSE(f->wide().free_eye());
}

TEST(free_camera_view, with_the_views_off_the_key_goes_straight_to_it_and_without_it_is_off) {
    options o;
    o.way = screens::cinematic_choice::way::off;
    const auto f = free_fight(o);
    f->frames(2);
    f->tap("key:f2");
    EXPECT_TRUE(f->screen->free_camera_on());
    f->chosen->free_camera = false;
    f->frames(1);
    EXPECT_FALSE(f->screen->free_camera_on());
    f->tap("key:f2");
    EXPECT_FALSE(f->screen->free_camera_on());
}

TEST(free_camera_view, looking_and_moving_leave_the_fight_as_it_is) {
    const auto f = free_fight(busy_fight());
    const auto plain = free_fight(busy_fight());
    f->frames(2), plain->frames(2);
    for (int i = 0; i < 4; ++i)
        f->tap("key:f2"), plain->frames(2);
    ASSERT_TRUE(f->screen->free_camera_on());
    const auto start = f->screen->camera_shown().now();
    for (const char* code : {"key:a", "key:w", "key:r", "key:e", "key:left", "key:up"}) {
        hold(*f, code, 40);
        plain->frames(41);
        EXPECT_EQ(f->screen->sim().hash(), plain->screen->sim().hash()) << code;
    }
    EXPECT_NE(f->screen->camera_shown().now(), start);
}

TEST(free_camera_view, photo_mode_stands_still_and_leaves_the_fight_as_it_found_it) {
    const auto f = free_fight(busy_fight());
    const auto plain = free_fight(busy_fight());
    f->frames(20), plain->frames(20);
    enter_photo(*f);
    const auto paused = f->screen->sim().hash();
    const auto start = f->screen->camera_shown().now();
    hold(*f, "key:r", 30);
    hold(*f, "key:left", 30);
    EXPECT_NE(f->screen->camera_shown().now(), start);
    EXPECT_EQ(f->screen->sim().hash(), paused) << "nothing runs as the camera moves";
    f->tap("key:.");
    f->tap("key:.");
    EXPECT_NE(f->screen->sim().hash(), paused) << "a step moves the moment on";
    f->tap("key:escape");
    EXPECT_FALSE(f->screen->photo_mode());
    EXPECT_EQ(f->screen->sim().hash(), paused) << "and leaving goes back to it";
    EXPECT_EQ(f->pages, 2) << "back at the Pause menu";
    // (The menu closed with Resume, the fight goes on as one never photographed does: the plain
    // one is paused and resumed once too.)
    plain->tap("key:escape");
    f->frames(100), plain->frames(100);
    EXPECT_EQ(f->screen->sim().hash(), plain->screen->sim().hash());
}

TEST(free_camera_view, stepping_in_photo_mode_leaves_no_mark_on_a_scripted_species) {
    auto stepped_with = busy_fight(), plain_with = busy_fight();
    stepped_with.thoughts = std::make_shared<int>(0);
    plain_with.thoughts = std::make_shared<int>(0);
    const auto f = free_fight(stepped_with);
    const auto plain = free_fight(plain_with);
    f->frames(20), plain->frames(20);
    ASSERT_GT(*stepped_with.thoughts, 0) << "the ships do think in this fight";
    enter_photo(*f);
    const int thought = *stepped_with.thoughts;
    hold(*f, "key:.", 60);
    EXPECT_EQ(*stepped_with.thoughts, thought) << "the steps run none of the species' thinking";
    f->tap("key:escape"); // (leave photo mode, to the Pause menu)
    f->tap("key:escape"); // (nothing chosen: resume)
    plain->tap("key:escape");
    plain->tap("key:escape");
    for (int i = 0; i < 300; ++i) {
        f->frames(1), plain->frames(1);
        ASSERT_EQ(f->screen->sim().hash(), plain->screen->sim().hash()) << i;
    }
    EXPECT_EQ(*stepped_with.thoughts, *plain_with.thoughts);
}

TEST(free_camera_view, the_probe_key_does_nothing_in_the_free_camera) {
    const auto f = free_fight(busy_fight());
    const auto plain = free_fight(busy_fight());
    f->frames(2), plain->frames(2);
    for (int i = 0; i < 4; ++i)
        f->tap("key:f2"), plain->frames(2);
    ASSERT_TRUE(f->screen->free_camera_on());
    f->tap("key:p"), plain->frames(2);
    f->frames(20), plain->frames(20);
    EXPECT_EQ(f->screen->sim().hash(), plain->screen->sim().hash());
    // (The key does launch one from the cockpit.)
    f->tap("key:f2"), plain->frames(2);
    ASSERT_FALSE(f->screen->free_camera_on());
    f->tap("key:p"), plain->frames(2);
    EXPECT_NE(f->screen->sim().hash(), plain->screen->sim().hash());
}

TEST(free_camera_view, a_ringing_call_is_shown_and_answered_by_hail_but_not_by_the_lens_shoulder) {
    auto answered = std::make_shared<int>(0);
    auto rings = std::make_shared<bool>(false);
    auto o = busy_fight();
    o.change_assets = [answered, rings](screens::wide_combat_screen::assets& a) {
        a.ring = [rings](bool) -> std::optional<screens::wide_combat_screen::assets::ringing> {
            if (!*rings)
                return std::nullopt;
            return screens::wide_combat_screen::assets::ringing{"Caller", "A call.", "CALL", 210};
        };
        a.answer_offer = [answered](screens::combat_screen&) {
            ++*answered;
            return std::unique_ptr<screens::live_call>();
        };
    };
    const auto f = free_fight(o);
    f->bindings.set("flight.hail", {"key:o", "pad:right_shoulder"});
    f->bindings.set("camera.zoom_in", {"mouse:wheel_up", "pad:right_shoulder"});
    f->frames(2);
    for (int i = 0; i < 4; ++i)
        f->tap("key:f2");
    ASSERT_TRUE(f->screen->free_camera_on());
    f->frames(400); // (the view's name has gone)
    // The light blinks at the top left: some of the frames of a ring differ there.
    const auto corner = [&] {
        const auto all = f->picture();
        std::vector<std::uint8_t> part;
        for (int y = 0; y < 30; ++y)
            part.insert(part.end(), all.pixels.begin() + y * all.width * 4,
                        all.pixels.begin() + (y * all.width + 60) * 4);
        return part;
    };
    const auto before = corner();
    *rings = true;
    int lit = 0;
    for (int i = 0; i < 70; ++i) {
        f->frames(1);
        lit += corner() != before;
    }
    EXPECT_GT(lit, 10);
    f->tap("pad:right_shoulder");
    EXPECT_EQ(*answered, 0);
    EXPECT_TRUE(f->screen->free_camera_on());
    f->tap("key:o");
    EXPECT_EQ(*answered, 1);
}

TEST(free_camera_view, photo_mode_chosen_after_the_free_camera_is_turned_off_just_resumes) {
    const auto f = free_fight(busy_fight());
    f->frames(5);
    f->tap("key:escape");
    ASSERT_TRUE(f->asked);
    f->chosen->free_camera = false; // (turned off in the pause's Settings)
    f->asked->what = screens::wide_combat_screen::assets::pause_request::choice::photo;
    const auto before = f->screen->sim().hash();
    f->frames(20);
    EXPECT_FALSE(f->screen->photo_mode());
    EXPECT_NE(f->screen->sim().hash(), before) << "the fight goes on";
}

TEST(free_camera_view, photo_mode_saves_a_picture_larger_than_the_screen) {
    const auto f = free_fight(busy_fight());
    std::vector<content::image> kept;
    f->chosen->keep_picture = [&](const content::image& picture) -> core::result<std::string> {
        kept.push_back(picture);
        return std::string("photo-0001.png");
    };
    f->frames(10);
    enter_photo(*f);
    f->tap("key:p");
    ASSERT_EQ(kept.size(), 1u);
    EXPECT_EQ(kept[0].width, f->layout.space.width * 2);
    EXPECT_EQ(kept[0].height, f->layout.space.height * 2);
    EXPECT_EQ(f->screen->view_name_banner().label(), "PICTURE SAVED");
}

TEST(free_camera_view, beside_a_ship_it_stands_behind_and_above_and_looks_at_it) {
    namespace wide = combat::wide;
    for (const int heading : {0, 0x3000, 0x8000, 0xD000}) {
        const auto facing = wide::from_angles(static_cast<wide::angle>(heading) << 16, 1u << 27, 0);
        screens::free_camera camera;
        camera.start_beside(facing, 100);
        const auto eye = camera.eye({0, 0, 0}, 0);
        const auto back = wide::unrotate(facing, {eye.at.x, eye.at.y, eye.at.z});
        EXPECT_LT(back.y, 0) << "behind";
        EXPECT_GT(back.z, 0) << "above";
        // The way it looks (its own forward) points at the ship's middle.
        const auto ahead = wide::rotate(eye.facing, {0, 1 << 20, 0});
        const auto to = wide::length({eye.at.x, eye.at.y, eye.at.z});
        const double along = -(static_cast<double>(ahead.x) * eye.at.x +
                               static_cast<double>(ahead.y) * eye.at.y +
                               static_cast<double>(ahead.z) * eye.at.z) /
                             (static_cast<double>(to) * (1 << 20));
        EXPECT_GT(along, 0.999) << heading;
    }
}

TEST(filmed_recording, a_film_camera_changes_the_picture_and_nothing_else) {
    const auto f = free_fight(busy_fight());
    const auto plain = free_fight(busy_fight());
    f->frames(20), plain->frames(20);
    ASSERT_TRUE(f->screen->film_possible());
    screens::free_camera camera;
    f->screen->film_start(camera);
    const auto start = camera.now();
    screens::free_camera_input in;
    in.ahead = -1, in.yaw = 300;
    for (int i = 0; i < 80; ++i) {
        const auto before = camera.now();
        f->screen->update(*f->ctx);
        f->screen->film_step(camera, in);
        f->screen->film_show(screens::film_shot{before, camera.now()});
        f->ctx->sub_tick = 32768;
        f->screen->draw(*f->ctx);
        f->ctx->sub_tick = 65536;
        const auto filmed = f->picture();
        f->screen->film_show(std::nullopt);
        f->screen->draw(*f->ctx);
        f->input->end_tick();
        plain->frames(1);
        ASSERT_EQ(f->screen->sim().hash(), plain->screen->sim().hash()) << "after tick " << i;
        EXPECT_NE(filmed.pixels, f->picture().pixels) << i;
        ASSERT_EQ(f->picture().pixels, plain->picture().pixels) << "the own view after it, " << i;
        ASSERT_FALSE(f->wide().free_eye()) << "the fight's eye is as it was";
    }
    EXPECT_NE(camera.now(), start);
}
