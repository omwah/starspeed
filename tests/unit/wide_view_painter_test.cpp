// The painter of the wide world's view (`wide_view_painter`): the pictures a fight's cockpit draws
// through it are the ones it drew before the painter was taken out of the combat screen (each
// pinned by its hash: the cockpit, a cinematic view at each tick of a frame and between them, a
// craft's view, a window's view, the drive's rush and the way out of it), a window may be set for
// any body's view, and the painter draws a world that no fight runs (bodies placed by hand, a free
// eye) with no screen at all.
#include "cockpit_test_assets.h"
#include "core/rng.h"
#include "formats/original/model.h"
#include "games/common/combat/fight_world.h"
#include "games/common/combat/wide/wide_fight.h"
#include "games/common/present/presentation.h"
#include "games/common/screens/cinematic_layout.h"
#include "games/common/screens/cockpit_compositor.h"
#include "games/common/screens/cockpit_layout.h"
#include "games/common/screens/screens.h"
#include "games/common/screens/wide_view_painter.h"
#include "games/common/space3d/computed_tables.h"
#include "games/common/supply/cinematic_layout_json.h"
#include "games/common/ui/ui.h"
#include "render/indexed_renderer.h"
#include "wide_fight_toys.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <fstream>
#include <functional>
#include <gtest/gtest.h>
#include <memory>
#include <nlohmann/json.hpp>
#include <optional>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

#ifndef STARSPEED_SOURCE_DIR
#define STARSPEED_SOURCE_DIR "."
#endif

namespace {

using namespace starspeed;
using namespace starspeed::games;
using combat::fight_world;
namespace toys = starspeed::test::toys;

/// The bytes of a catalog with one object: a triangle of 300 units in `colour`.
std::vector<std::uint8_t> big_triangle(int colour = 2) {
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

std::shared_ptr<const formats::model_catalog> triangle_catalog(int colour) {
    auto catalog = formats::parse_model_catalog(big_triangle(colour));
    EXPECT_TRUE(catalog);
    return std::make_shared<formats::model_catalog>(std::move(*catalog));
}

/// Where a ship stands, in whole units from the player's.
struct place {
    int x, y, z;
};

/// Ships that stand where they are put, turned a little each, the first with a ray on the ship.
class sentries final : public combat::enemy_species {
public:
    explicit sentries(std::vector<place> places, bool ray)
        : places_(std::move(places)), ray_(ray) {}
    int number() const override { return 2; }
    bool flies_wide() const override { return true; }
    void spawn_encounter(combat::world&, int, int) const override {}
    void think(combat::world&, int, const combat::senses&) const override {}
    void spawn_wide(combat::wide::wide_world& w, int, int) const override {
        std::uint32_t turn = 0;
        for (const place p : places_) {
            const int n = w.allocate();
            auto& b = w.bodies[static_cast<std::size_t>(n)];
            b.set_state(0x205);
            b.model = 0x100;
            b.at = {p.x * 256, p.y * 256, p.z * 256};
            b.previous = b.at;
            b.hull = 100, b.radius = 40;
            b.set_angles(turn, turn / 2, 0);
            turn += 0x18000000u;
        }
    }
    void think_wide(combat::wide::wide_world& w, int index, const combat::senses&) const override {
        if (ray_ && index == 2)
            w.ray = index;
    }

private:
    std::vector<place> places_;
    bool ray_;
};

/// What a fixture is made with.
struct options {
    std::vector<place> places{{0, 700, 0}, {250, 1100, 80}, {-400, 1800, -150}};
    bool ray = false;
    bool windows = false;
    int drive_frames = 0;
    std::vector<screens::cinematic_view> views;
    bool rgb_sky = false;
};

/// A cockpit of the wide world on a headless renderer.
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

    explicit fight(const options& o) {
        layout = screens::original_cockpit_layout();
        layout.sky.stars = 300;
        layout.sky.seed = 7;
        layout.sky.colours.count = 5;
        layout.sky.colours.entries = {{200, 201, 202, 203, 204}};
        layout.dust.count = 64;
        layout.dust.colours.count = 1;
        layout.dust.colours.entries[0] = 210;
        if (o.rgb_sky) {
            layout.sky.colours.has_rgb = true;
            for (std::size_t k = 0; k < 5; ++k)
                layout.sky.colours.rgb[k] = {static_cast<std::uint8_t>(40 * k), 90, 200};
        }
        if (o.windows) {
            layout.window_count = 4;
            const std::array<int, 4> yaws{0, 0xC000, 0x4000, 0x8000};
            for (std::size_t k = 0; k < 4; ++k)
                layout.windows[k].yaw = yaws[k];
            bindings.set("flight.window_next", {"key:v"});
        }
        auto a = test::cockpit_assets(layout);
        a.enemy = triangle_catalog(2);
        a.player.models = triangle_catalog(3);
        a.species = std::make_shared<sentries>(o.places, o.ray);
        a.approach = true;
        a.world_numbers.world = fight_world::kind::wide;
        a.drive_frames = o.drive_frames;
        if (!o.views.empty()) {
            auto set = std::make_shared<screens::cinematic_layout>();
            set->views = o.views;
            a.cinematic = set;
            chosen->views = screens::cinematic_choice::way::look;
            a.cinematic_chosen = chosen;
        }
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
    void frames(int n) {
        for (int i = 0; i < n; ++i) {
            (void)screen->update(*ctx);
            screen->draw(*ctx);
            input->end_tick();
        }
    }
    void key(const char* code, bool down) {
        input::input_event e;
        e.code = code;
        e.pressed = down;
        input->handle(e);
    }
    void tap(const char* code) {
        key(code, true);
        frames(1);
        key(code, false);
        frames(1);
    }
    combat::wide::wide_world& world() {
        return const_cast<combat::wide::wide_world&>(screen->sim().wide()->world_ref());
    }
    content::image picture() { return r->snapshot(); }
};

/// FNV-1a over a picture's size, pixels and colours.
std::uint64_t hash_of(const content::image& f) {
    std::uint64_t h = 1469598103934665603ull;
    const auto add = [&](std::uint64_t v) { h = (h ^ v) * 1099511628211ull; };
    add(static_cast<std::uint64_t>(f.width)), add(static_cast<std::uint64_t>(f.height));
    for (const auto p : f.pixels)
        add(p);
    if (f.pal)
        for (const auto& c : f.pal->colors)
            add(c.r), add(c.g), add(c.b);
    return h;
}

/// The hashes of a run's pictures, and one hash of them all.
struct run_hashes {
    std::vector<std::uint64_t> each;
    std::uint64_t all() const {
        std::uint64_t h = 1469598103934665603ull;
        for (const auto v : each)
            h = (h ^ v) * 1099511628211ull;
        return h;
    }
};

/// Runs `n` ticks, keeping each tick's picture's hash.
void keep_ticks(fight& f, run_hashes& into, int n) {
    for (int i = 0; i < n; ++i) {
        f.frames(1);
        into.each.push_back(hash_of(f.picture()));
    }
}

/// Says the hashes where they are not the ones pinned (to pin them again, with the reason).
std::string told(const run_hashes& h) {
    std::ostringstream out;
    out << std::hex << "all 0x" << h.all() << "ull; each:";
    for (const auto v : h.each)
        out << " " << v;
    return out.str();
}

screens::cinematic_view a_view(std::string id, int x, int y, int z) {
    screens::cinematic_view v;
    v.id = std::move(id);
    v.at = {x, y, z};
    v.look_at = {0, 0, 0};
    v.fov = 60;
    v.mode = screens::cinematic_mode::player;
    v.cycle = true;
    v.for_ = screens::cinematic_for::ship;
    return v;
}

} // namespace

// ---- the fight's pictures are the ones drawn before the painter was taken out ----------------

TEST(wide_view_painter, the_cockpit_draws_the_pictures_it_drew_turning_under_a_ray_and_a_blast) {
    options o;
    o.ray = true;
    o.rgb_sky = true;
    fight f(o);
    run_hashes h;
    f.key("key:left", true);
    f.key("key:up", true);
    keep_ticks(f, h, 20);
    f.key("key:left", false);
    f.world().explode(3);
    keep_ticks(f, h, 16);
    EXPECT_EQ(h.all(), 0x043af96c206bae27ull) << told(h);
}

TEST(wide_view_painter, a_cinematic_view_draws_what_it_drew_at_each_tick_of_a_frame_and_between) {
    options o;
    o.views = {a_view("behind", 0, -1500, 200), a_view("right", 1500, 0, 100)};
    fight f(o);
    run_hashes h;
    f.frames(3);
    f.tap("key:f2");
    keep_ticks(f, h, 8);
    // (Between the ticks: a view from outside is drawn on the display's clock.)
    for (const std::int32_t part : {16384, 32768, 49152}) {
        f.ctx->sub_tick = part;
        f.screen->draw(*f.ctx);
        h.each.push_back(hash_of(f.picture()));
    }
    f.ctx->sub_tick = 65536;
    f.tap("key:f2");
    keep_ticks(f, h, 4);
    EXPECT_EQ(h.all(), 0x17310fde8f7f248cull) << told(h);
}

TEST(wide_view_painter, a_crafts_view_draws_what_it_drew) {
    fight f(options{});
    f.frames(2);
    auto& w = f.world();
    const int c = w.allocate();
    auto& craft = w.bodies[static_cast<std::size_t>(c)];
    craft.set_state(0x103);
    craft.model = 0x100;
    craft.at = craft.previous = {0, 300 * 256, 0};
    craft.hull = 1000, craft.radius = 10;
    craft.set_angles(0, 0, 0);
    w.viewpoint = c;
    run_hashes h;
    f.key("key:right", true);
    keep_ticks(f, h, 12);
    EXPECT_EQ(h.all(), 0xd66cef49a3762082ull) << told(h);
}

TEST(wide_view_painter, each_windows_view_draws_what_it_drew) {
    options o;
    o.windows = true;
    o.places.push_back({0, -900, 0});
    o.places.push_back({900, 0, 0});
    fight f(o);
    run_hashes h;
    f.frames(2);
    for (int k = 0; k < 4; ++k) {
        f.tap("key:v");
        keep_ticks(f, h, 3);
    }
    EXPECT_EQ(h.all(), 0x1454f81c776b5607ull) << told(h);
}

TEST(wide_view_painter, the_drives_rush_and_the_way_out_of_it_draw_what_they_drew) {
    options o;
    o.drive_frames = 24;
    fight f(o);
    run_hashes h;
    keep_ticks(f, h, 160);
    EXPECT_EQ(h.all(), 0xb928178c79d6c1e2ull) << told(h);
}

// ---- a world of bodies placed by hand, drawn with no screen -----------------------------------

namespace {

/// A world no fight runs: a bare wide fight (nothing spawned, never stepped) whose bodies are
/// placed by hand, and what the painter draws it with: the original painter, a compositor of the
/// plain view, the sky and the dust of the layout, and a catalogue at each of the model numbers'
/// high bytes 0, 1 and 2, each its own colour.
struct puppet {
    toys::rig rig;
    combat::wide_fight world{rig.env(), {}};
    screens::cockpit_layout layout = screens::original_cockpit_layout();
    std::shared_ptr<const formats::model_catalog> own = triangle_catalog(3),
                                                  fleet = triangle_catalog(2),
                                                  third = triangle_catalog(4);
    std::unique_ptr<present::model_painter> meshes;
    std::unique_ptr<screens::cockpit_compositor> compositor;
    std::unique_ptr<screens::wide_view_painter> painter;
    flight::sky sky;
    flight::dust dust;
    std::array<std::uint8_t, 5> sky_colours{200, 201, 202, 203, 204};
    std::array<std::uint8_t, 1> dust_colours{210};
    std::array<std::uint8_t, 256> colours{};
    space3d::view_window window;
    int across = 0, down = 0;

    puppet() {
        layout.sky.stars = 300;
        layout.dust.count = 64;
        meshes = present::make_painter(nullptr, rig.trig);
        compositor = std::make_unique<screens::cockpit_compositor>(layout, false);
        painter = std::make_unique<screens::wide_view_painter>(*meshes, *compositor);
        screens::wide_view_assets a;
        a.catalogs = {own.get(), fleet.get(), third.get()};
        a.layout = &layout;
        painter->set_assets(std::move(a));
        sky.scatter({300, 7, 4, 0, 5});
        dust.scatter({64, 8, 512, 32, 0, 1});
        for (int i = 0; i < 256; ++i)
            colours[static_cast<std::size_t>(i)] = static_cast<std::uint8_t>(i);
        // (The plain view's picture: as wide as the space, the view's rows of it.)
        across = compositor->width();
        down = static_cast<int>(compositor->picture().size()) / across;
        window.right = across - 1, window.bottom = down - 1;
        window.centre_x = across / 2, window.centre_y = down / 2;
        auto& w = world.world_ref();
        // (The player's ship, and two more of other catalogues ahead of it, turned each its way.)
        put(0, 0x000, {0, 0, 0}, 0);
        put(2, 0x100, {-350, 1500, 0}, 0x20000000u);
        put(3, 0x200, {350, 1500, 100}, 0xE0000000u);
        w.count = 4;
    }
    void put(int index, std::uint16_t model, std::array<std::int32_t, 3> at, std::uint32_t turn) {
        auto& b = world.world_ref().bodies[static_cast<std::size_t>(index)];
        b.set_state(0x205);
        b.model = model;
        b.at = {at[0] * 256, at[1] * 256, at[2] * 256};
        b.previous = b.at;
        b.radius = 40;
        b.set_angles(turn, 0, 0);
    }
    /// The picture of the view of `eye`: the sky, the dust and the bodies.
    std::vector<std::uint8_t> draw(int eye) {
        compositor->clear();
        screens::wide_sky_layers layers;
        layers.sky = &sky, layers.dust = &dust;
        layers.sky_colours = sky_colours, layers.dust_colours = dust_colours;
        painter->draw_sky(world, eye, layers, 0, 0, across, down, window.focal);
        const auto seen = painter->look(world, eye, window, {}, false, false, nullptr);
        present::view3d view;
        view.colours = &colours;
        view.window = window;
        view.camera = world.view_camera(eye);
        const present::paint_target target{compositor->picture().data(), compositor->width()};
        painter->draw_objects(world, eye, view, target,
                              {seen.seen, seen.beams, seen.ray ? &*seen.ray : nullptr, seen.glare},
                              window, 0, false);
        return compositor->picture();
    }
};

int count_of(const std::vector<std::uint8_t>& pixels, int c) {
    return static_cast<int>(std::count(pixels.begin(), pixels.end(), static_cast<std::uint8_t>(c)));
}

} // namespace

TEST(wide_view_painter, a_world_of_bodies_placed_by_hand_is_drawn_from_a_free_eye_with_no_screen) {
    puppet p;
    // (From behind and above the player's ship, looking ahead past it: the ship itself is drawn,
    // from outside, as are the two ahead.)
    p.world.set_free_eye(
        combat::wide::wide_world::aimed_eye(0, {0, -2500 * 256, 600 * 256}, {0, 1200 * 256, 0}));
    const auto before = p.world.hash();
    const auto picture = p.draw(0);
    EXPECT_GT(count_of(picture, 3), 0) << "the player's ship, of the catalogue at 0";
    EXPECT_GT(count_of(picture, 2), 0) << "the body of model 0x100, of the catalogue at 1";
    EXPECT_GT(count_of(picture, 4), 0) << "the body of model 0x200, of the catalogue at 2";
    int stars = 0;
    for (int c = 200; c <= 204; ++c)
        stars += count_of(picture, c);
    EXPECT_GT(stars, 0) << "the sky";
    EXPECT_GT(count_of(picture, 210), 0) << "the dust";
    EXPECT_EQ(p.painter->drawn_things().size(), 3u);
    EXPECT_EQ(p.world.hash(), before) << "drawing changes nothing of the world";
    EXPECT_EQ(p.draw(0), picture) << "and draws it the same again";
    // (A model number whose high byte is past the table is drawn from the catalogue at 0.)
    p.world.world_ref().bodies[3].model = 0x700;
    const auto past = p.draw(0);
    EXPECT_EQ(count_of(past, 4), 0);
    EXPECT_GT(count_of(past, 3), count_of(picture, 3));
}

TEST(wide_view_painter, the_radar_marks_of_a_world_placed_by_hand_are_its_bodies_from_the_eye) {
    puppet p;
    flight::radar radar;
    const auto marks = p.painter->radar_marks(p.world, 0, 3, radar);
    ASSERT_EQ(marks.size(), 2u);
    EXPECT_EQ(marks[0].dx, -350);
    EXPECT_EQ(marks[0].dy, 1500);
    EXPECT_FALSE(marks[0].chosen);
    EXPECT_EQ(marks[1].dx, 350);
    EXPECT_TRUE(marks[1].chosen);
    // A layout given (a 3D scene's cockpit) is the one whose target mark boxes the target.
    auto marked = screens::original_cockpit_layout();
    marked.target_mark.shown = true;
    marked.target_mark.colour = 66;
    const auto boxed = p.painter->radar_marks(p.world, 0, 3, radar, &marked);
    ASSERT_EQ(boxed.size(), 2u);
    EXPECT_EQ(boxed[1].box_colour, 66);
    EXPECT_TRUE(boxed[1].clamp);
    EXPECT_EQ(marks[1].box_colour, -1) << "the assets' layout has no mark";
}

TEST(wide_view_painter, a_window_for_another_bodys_view_moves_that_view_alone_and_not_the_hash) {
    puppet p;
    p.put(4, 0x100, {0, 3000, 0}, 0);
    p.world.world_ref().count = 5;
    const auto hash = p.world.hash();
    const auto own = p.draw(0), third = p.draw(3);
    // (Body 3's view out of a window that looks back over its right side, from 50 units up.)
    combat::wide::view_window window;
    window.offset = {0, 0, 50};
    window.yaw = 0x6000;
    window.viewer = 3;
    p.world.set_view_window(window);
    EXPECT_TRUE(p.world.view_is_moved(3));
    EXPECT_FALSE(p.world.view_is_moved(0));
    EXPECT_NE(p.draw(3), third) << "the view of body 3 looks out of its window";
    EXPECT_EQ(p.draw(0), own) << "the ship's view is its own";
    EXPECT_EQ(p.world.in_view({1, 2, 3}), (std::array<std::int32_t, 3>{1, 2, 3}));
    const auto at = p.world.world_ref().view_eye_at(3);
    EXPECT_EQ(at.z, p.world.world_ref().bodies[3].at.z + 50 * 256);
    EXPECT_EQ(p.world.hash(), hash) << "the window is no part of the world";
    // (The window of the ship, as a fight sets it, is the ship's and moves no other view.)
    window.viewer = 0;
    p.world.set_view_window(window);
    EXPECT_NE(p.draw(0), own);
    EXPECT_EQ(p.draw(3), third);
    EXPECT_EQ(p.world.hash(), hash);
}

// ---- one cinematic view read alone ------------------------------------------------------------

namespace {

std::string long_ebb_cinematic() {
    std::ifstream in(std::string(STARSPEED_SOURCE_DIR) + "/games/long_ebb/layouts/cinematic.json");
    std::stringstream text;
    text << in.rdbuf();
    return text.str();
}

} // namespace

TEST(read_cinematic_view, each_view_of_the_long_ebb_is_the_record_the_files_reader_gives) {
    const auto text = long_ebb_cinematic();
    ASSERT_FALSE(text.empty());
    const auto layout = supply::read_cinematic_layout(text, "cinematic.json");
    ASSERT_TRUE(layout) << layout.error().message;
    const auto doc = nlohmann::json::parse(text);
    const auto& views = doc.at("views");
    ASSERT_EQ(views.size(), layout->views.size());
    ASSERT_GT(views.size(), 0u);
    for (std::size_t i = 0; i < views.size(); ++i) {
        const auto one = supply::read_cinematic_view(views[i], "cinematic.json",
                                                     "views[" + std::to_string(i) + "]");
        ASSERT_TRUE(one) << one.error().message;
        EXPECT_EQ(*one, layout->views[i]) << i;
    }
}

TEST(read_cinematic_view, a_broken_view_is_told_as_the_files_reader_tells_it) {
    const auto text = long_ebb_cinematic();
    const auto doc = nlohmann::json::parse(text);
    // (Each view of the file broken in each of these ways, alone in the file and read alone.)
    const std::vector<std::function<void(nlohmann::json&)>> breaks{
        [](nlohmann::json& v) { v["colour"] = 3; },
        [](nlohmann::json& v) { v.erase("at"); },
        [](nlohmann::json& v) { v["at"] = {1, 2}; },
        [](nlohmann::json& v) { v["fov"] = 500; },
        [](nlohmann::json& v) { v["mode"] = "sideways"; },
        [](nlohmann::json& v) { v["id"] = "Not An Id"; },
        [](nlohmann::json& v) { v["label"] = " padded "; },
        [](nlohmann::json& v) { v["auto"] = {{{"on", "nothing"}}}; },
        [](nlohmann::json& v) { v["motion"] = {{"kind", "wobble"}}; },
        [](nlohmann::json& v) { v["shake"] = -1; },
    };
    const auto& views = doc.at("views");
    int told = 0;
    for (std::size_t i = 0; i < views.size(); ++i)
        for (std::size_t k = 0; k < breaks.size(); ++k) {
            auto view = views[i];
            breaks[k](view);
            auto file = doc;
            file["views"] = nlohmann::json::array({view});
            const auto whole = supply::read_cinematic_layout(file.dump(), "cinematic.json");
            const auto alone = supply::read_cinematic_view(view, "cinematic.json", "views[0]");
            ASSERT_FALSE(whole) << i << " " << k;
            ASSERT_FALSE(alone) << i << " " << k;
            EXPECT_EQ(alone.error().message, whole.error().message) << i << " " << k;
            ++told;
        }
    EXPECT_EQ(told, static_cast<int>(views.size() * breaks.size()));
}
