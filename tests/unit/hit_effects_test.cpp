// What the screen of a wide fight shows where a blow struck: a flash and sparks at the place in the
// pack's palette entries, for each weapon and what the blow did, from the cockpit and from a flown
// craft; the marks on the window when the ship's hull is struck, and how they fade; the shake a
// blow gives by its damage; the switch in the settings; and that none of it touches the fight.
#include "cockpit_test_assets.h"
#include "core/rng.h"
#include "games/builtin_modules.h"
#include "games/common/campaign/game_data_files.h"
#include "games/common/combat/fight_effects.h"
#include "games/common/combat/fight_world.h"
#include "games/common/hooks/game_data.h"
#include "games/common/screens/cockpit_layout.h"
#include "games/common/screens/screens.h"
#include "games/common/ui/ui.h"
#include "games/wide/combat/wide_fight.h"
#include "games/wide/combat/wide_math.h"
#include "games/wide/screens/blow_art.h"
#include "games/wide/screens/burst_effects.h"
#include "games/wide/screens/hit_effects.h"
#include "games/wide/screens/hull_cover.h"
#include "render/frame.h"
#include "render/indexed_renderer.h"
#include "render/two_plane_renderer.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <gtest/gtest.h>
#include <initializer_list>
#include <memory>
#include <utility>
#include <vector>

namespace {

using namespace starspeed;
using namespace starspeed::games;
using combat::fight_effects;
using combat::strike;

/// The colours of the test's effects: the weapon's number added to a base.
constexpr int dealt_hull = 0xE0, taken_hull = 0xE8, dealt_shield = 0xD0, taken_shield = 0xD2,
              dealt_turned = 0xD4, flash = 0xC0, soot = 0xC1, crack = 0xC2;

combat::hit_look look_of(int colour, int life = 6) {
    combat::hit_look l;
    l.colours = {colour};
    l.size = 150, l.life = life, l.sparks = 4, l.reach = 200;
    return l;
}

std::shared_ptr<const fight_effects> test_effects(int other_per_mille = 0) {
    auto e = std::make_shared<fight_effects>();
    for (int w = 0; w < fight_effects::weapons; ++w) {
        e->dealt[static_cast<std::size_t>(w)][0] = look_of(dealt_hull + w);
        e->taken[static_cast<std::size_t>(w)][0] = look_of(taken_hull + w);
        e->dealt[static_cast<std::size_t>(w)][1] = look_of(dealt_shield);
        e->taken[static_cast<std::size_t>(w)][1] = look_of(taken_shield);
        e->dealt[static_cast<std::size_t>(w)][2] = look_of(dealt_turned);
    }
    auto& v = e->viewport;
    v.cabin_box = 4, v.other_per_mille = other_per_mille;
    v.flash_colour = flash, v.flash_frames = 4;
    v.scorch_colour = soot, v.crack_colour = crack;
    v.damage_per_mark = 20, v.most_marks = 4, v.life_frames = 10, v.fade_frames = 10;
    e->given = true;
    return e;
}

/// A ship that stands where it is put.
class sentry final : public combat::wide_enemy_species {
public:
    int number() const override { return 2; }
    void spawn_wide(combat::wide::wide_world& w, int, int) const override {
        const int n = w.allocate();
        auto& b = w.bodies[static_cast<std::size_t>(n)];
        b.set_state(0x205);
        b.model = 0x100;
        b.at = {0, 1400 * 256, 0};
        b.previous = b.at;
        b.hull = 100, b.radius = 40;
        b.set_angles(0, 0, 0);
    }
    void think_wide(combat::wide::wide_world&, int, const combat::senses&) const override {}
};

struct options {
    bool effects = true;
    bool switched_on = true;
    bool world_keeps = true;
    int other_per_mille = 0;
    int hit_shake = 0;
    int window_yaw = -1; ///< a window turned by this (16-bit units), when 0 or more
    std::shared_ptr<const screens::blow_art> art{}; ///< the sprites a look's picture is cut from
    bool pictures = false;                        ///< the looks and the viewport name pictures
    int picture_size = 0; ///< the looks' size when they name a picture (0: drawn as it is)
    bool disc = true;     ///< the discs of the flash are drawn under a look's picture
    /// What a destroyed body shows (none: the models of a blast), and whether a blast goes on
    /// with its body's velocity.
    std::vector<combat::burst_look> bursts{};
    bool blast_keeps_velocity = false;
};

/// The colours of the test's burst.
constexpr int burst_flash = 0xB0, burst_shell = 0xB1, burst_spark = 0xB2, burst_ember = 0xB3,
              burst_piece = 0xB4;

/// A burst for a body of any size: twelve frames, the flash in the first two.
combat::burst_look test_burst() {
    combat::burst_look b;
    b.life = 12;
    b.flash_colours = {burst_flash};
    b.flash_size = 5000, b.flash_frames = 2, b.flash_least = 2;
    b.shell_colours = {burst_shell};
    b.shell_start = 1000, b.shell_speed = 1500, b.shell_frames = 6, b.shell_dots = 60;
    b.pieces = {"spark"};
    b.piece_count = 6, b.piece_speed = 600, b.piece_size = 800, b.piece_colour = burst_piece;
    b.ember_colours = {burst_ember};
    b.ember_count = 4, b.ember_speed = 500, b.ember_size = 800, b.ember_frames = 8;
    b.spark_colours = {burst_spark};
    b.spark_count = 8, b.spark_speed = 1500, b.spark_frames = 6;
    return b;
}

constexpr int strip_colour = 0xD8; ///< frame k of the test's strip is all of colour 0xD8 + k
constexpr int scorch_sprite = 0xDE, crack_sprite = 0xDF;

/// A sheet of the test's sprites: a strip of six frames of 8 x 8 (each all of its own colour),
/// and under it one 8 x 8 scorch and one crack for the window (a half square each, as the two do
/// not cover one another).
/// With `colours` the sheet is in full colour: each entry as that palette has it, entry 0 clear.
std::shared_ptr<const screens::blow_art> test_art(bool loops = false,
                                                  const content::palette* colours = nullptr) {
    content::image sheet;
    sheet.width = 64, sheet.height = 16;
    sheet.pixels.assign(64 * 16, 0);
    for (int k = 0; k < 6; ++k)
        for (int y = 0; y < 8; ++y)
            for (int x = 0; x < 8; ++x)
                sheet.pixels[static_cast<std::size_t>(y * 64 + k * 8 + x)] =
                    static_cast<std::uint8_t>(strip_colour + k);
    for (int y = 8; y < 16; ++y)
        for (int x = 0; x < 4; ++x) {
            // (the scorch is the left half of its square and the crack the right half of its own)
            sheet.pixels[static_cast<std::size_t>(y * 64 + x)] = scorch_sprite;
            sheet.pixels[static_cast<std::size_t>(y * 64 + 12 + x)] = crack_sprite;
        }
    if (colours) {
        auto full = sheet;
        full.format = content::pixel_format::rgba8;
        full.pixels.clear();
        for (const auto entry : sheet.pixels) {
            const auto& c = colours->colors[entry];
            full.pixels.insert(full.pixels.end(),
                               {c.r, c.g, c.b, static_cast<std::uint8_t>(entry ? 255 : 0)});
        }
        sheet = std::move(full);
    }
    std::string json = R"({"cuts": {)";
    for (int k = 0; k < 6; ++k)
        json += "\"f" + std::to_string(k) + "\": [" + std::to_string(k * 8) + ", 0, 8, 8],";
    json += R"("s": [0, 8, 8, 8], "c": [8, 8, 8, 8]},
      "strips": {"spark": {"frames": ["f0","f1","f2","f3","f4","f5"], "centre": [4, 4], "loops": )";
    json += loops ? "true" : "false";
    json += R"(}}, "marks": {"scorch": ["s"], "crack": ["c"], "centre": [4, 4]}})";
    auto art = std::make_shared<screens::blow_art>();
    const auto wrong = screens::blow_art::read(json, sheet, *art);
    EXPECT_EQ(wrong, "");
    return art;
}

struct flown {
    screens::cockpit_layout layout;
    std::unique_ptr<screens::combat_screen> screen;
    std::unique_ptr<render::indexed_renderer> r;
    content::font font = test::block_font();
    ui::theme theme;
    input::bindings bindings = ui::default_bindings();
    std::unique_ptr<input::input_state> input;
    std::unique_ptr<ui::screen_context> ctx;
    std::shared_ptr<bool> on = std::make_shared<bool>(true);
    core::shared_rng chance{5}; ///< the fight's random numbers (the screen holds the same stream)

    explicit flown(const options& o = {}) {
        layout = screens::original_cockpit_layout();
        layout.sky.stars = 0;
        layout.dust.count = 0;
        if (o.window_yaw >= 0) {
            layout.window_count = 1;
            layout.windows[0].yaw = o.window_yaw;
        }
        auto a = test::cockpit_assets(layout);
        a.species = std::make_shared<sentry>();
        a.approach = true;
        a.world_numbers.world = combat::fight_world::kind::wide;
        a.world_numbers.hit_effects = o.world_keeps ? 1 : 0;
        a.world_numbers.hit_shake = o.hit_shake;
        a.world_numbers.shake_least = 2, a.world_numbers.shake_most = 10,
        a.world_numbers.shake_frames = 8;
        if (o.effects) {
            auto e = std::make_shared<fight_effects>(*test_effects(o.other_per_mille));
            if (o.pictures) {
                e->sheet = "sheet";
                for (auto& by_weapon : e->dealt)
                    for (auto& look : by_weapon) {
                        look.picture = "spark";
                        look.disc = o.disc;
                        if (o.picture_size != 0)
                            look.size = std::max(0, o.picture_size);
                    }
                e->viewport.picture = "marks";
            }
            e->destroyed = o.bursts;
            a.effects = e;
        }
        a.world_numbers.explosion_keeps_velocity = o.blast_keeps_velocity ? 1 : 0;
        a.sprites = o.art;
        *on = o.switched_on;
        a.hit_effects_on = on;
        screen = games::make_cockpit_maker()->make(std::move(a), chance);
        r = std::make_unique<render::indexed_renderer>(layout.space);
        input = std::make_unique<input::input_state>(bindings);
        ctx = std::make_unique<ui::screen_context>(*r, *input, font, theme);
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
    /// Runs until one more frame of the fight has been run.
    void one_frame() {
        const int before = screen->frames();
        for (int i = 0; i < 8 && screen->frames() == before; ++i)
            frames(1);
    }
    combat::wide::wide_world& world() {
        return const_cast<combat::wide::wide_world&>(screen->sim().wide()->world_ref());
    }
    /// A blow the world tells of.
    void blow(strike::weapon how, strike::result what, int victim, bool ours, int damage = 40,
              int box = -1, std::array<int, 3> offset = {0, 0, 0},
              std::array<int, 3> direction = {0, 0, 0}) {
        strike s;
        s.how = how, s.what = what, s.victim = victim, s.ours = ours, s.damage = damage;
        s.box = box;
        s.offset = {offset[0], offset[1], offset[2]};
        s.direction = {direction[0], direction[1], direction[2]};
        world().strikes.push_back(s);
    }
    /// Destroys the body at `victim` as a blow that took the last of its hull does, while it
    /// moves across the view at `drift` units a frame.
    void destroy(int victim, int drift = 0) {
        auto& b = world().bodies[static_cast<std::size_t>(victim)];
        b.speed = 0;
        b.drift = {drift * 256, 0, 0};
        world().explode(victim);
        world().remove(victim);
    }
    /// `n` more frames of the fight (not of the screen: it may draw more often than it steps).
    void fight_frames(int n) {
        for (int i = 0; i < n; ++i)
            one_frame();
    }
    content::image picture() { return r->snapshot(); }
};

struct marks {
    int count = 0;
    int mean_x = -1, mean_y = -1;
};
marks find(const content::image& f, const screens::cockpit_rect& box, int first, int last) {
    marks m;
    long sx = 0, sy = 0;
    for (int y = box.y; y < box.y + box.h; ++y)
        for (int x = box.x; x < box.x + box.w; ++x) {
            const int c = f.pixels[static_cast<std::size_t>(y) * static_cast<std::size_t>(f.width) +
                                   static_cast<std::size_t>(x)];
            if (c < first || c > last)
                continue;
            ++m.count, sx += x, sy += y;
        }
    if (m.count > 0)
        m.mean_x = static_cast<int>(sx / m.count), m.mean_y = static_cast<int>(sy / m.count);
    return m;
}

std::uint64_t hash_of(const content::image& f) {
    std::uint64_t h = 1469598103934665603ull;
    for (const auto p : f.pixels)
        h = (h ^ p) * 1099511628211ull;
    return h;
}

constexpr int ship_body = 2;

} // namespace

TEST(hit_effects, each_weapon_makes_its_own_flash_at_the_ship_it_struck) {
    for (int w = 0; w < fight_effects::weapons; ++w) {
        flown f;
        f.frames(3);
        f.blow(static_cast<strike::weapon>(w), strike::result::hull, ship_body, false);
        f.one_frame();
        const auto pic = f.picture();
        const auto& win = f.layout.window;
        const auto m = find(pic, win, dealt_hull + w, dealt_hull + w);
        EXPECT_GT(m.count, 40) << w;
        // At the middle of the window, where the ship stands dead ahead.
        EXPECT_NEAR(m.mean_x, win.x + win.w / 2, 8) << w;
        EXPECT_NEAR(m.mean_y, win.y + win.h / 2, 12) << w;
        // The other weapons' colours are not there.
        for (int other = 0; other < fight_effects::weapons; ++other)
            if (other != w) {
                EXPECT_EQ(find(pic, win, dealt_hull + other, dealt_hull + other).count, 0)
                    << w << " " << other;
            }
    }
}

TEST(hit_effects, a_flash_is_drawn_from_the_window_the_view_looks_out_of) {
    constexpr int turned = 0x0400; // about six degrees
    const auto flash_x = [&](int yaw) {
        options o;
        o.window_yaw = yaw;
        flown f(o);
        if (yaw >= 0) {
            f.bindings.set("flight.window_next", {"key:v"});
            f.key("key:v", true);
            f.frames(1);
            f.key("key:v", false);
        }
        f.frames(3);
        f.blow(strike::weapon::bolt, strike::result::hull, ship_body, false);
        f.one_frame();
        const auto& win = f.layout.window;
        const auto m = find(f.picture(), win, dealt_hull, dealt_hull + fight_effects::weapons);
        EXPECT_GT(m.count, 40);
        return m.mean_x;
    };
    // The ship stands dead ahead of the eye; from a window turned aside it is off to one side, and
    // the flash is where the ship is drawn.
    const int ahead = flash_x(-1);
    EXPECT_GT(std::abs(flash_x(turned) - ahead), 8);
}

TEST(hit_effects, a_blow_right_at_the_eye_does_not_fill_the_window) {
    flown f;
    f.frames(3);
    // (The place of the blow a unit or so ahead of the eye: its size by distance would be huge.)
    f.blow(strike::weapon::missile, strike::result::hull, ship_body, false, 40, -1,
           {0, -(1400 * 256 - 300), 0});
    f.one_frame();
    const auto& win = f.layout.window;
    const auto m = find(f.picture(), win, dealt_hull + 1, dealt_hull + 1);
    EXPECT_LT(m.count, win.w * win.h / 8) << "a flash is kept to a sixth of the window's width";
}

TEST(hit_effects, what_the_blow_did_picks_the_look_and_a_blow_on_us_looks_different) {
    flown f;
    f.frames(3);
    const auto& win = f.layout.window;
    const auto count = [&](int colour) { return find(f.picture(), win, colour, colour).count; };
    f.blow(strike::weapon::bolt, strike::result::shield, ship_body, false);
    f.one_frame();
    EXPECT_GT(count(dealt_shield), 20);
    f.fight_frames(8);
    f.blow(strike::weapon::bolt, strike::result::turned, ship_body, false);
    f.one_frame();
    EXPECT_GT(count(dealt_turned), 20);
    f.fight_frames(8);
    EXPECT_EQ(count(dealt_turned), 0) << "it is over";
}

TEST(hit_effects, an_effect_lasts_its_life_and_shrinks_as_it_goes) {
    flown f;
    f.frames(3);
    f.blow(strike::weapon::bolt, strike::result::hull, ship_body, false);
    f.one_frame();
    const auto& win = f.layout.window;
    std::vector<int> sizes;
    for (int i = 0; i < 12; ++i) {
        sizes.push_back(find(f.picture(), win, dealt_hull, dealt_hull).count);
        f.one_frame();
    }
    EXPECT_GT(sizes[0], 0);
    EXPECT_GT(sizes[0], sizes[3]);
    EXPECT_EQ(sizes[10], 0);
    EXPECT_EQ(sizes[11], 0);
}

TEST(hit_effects, nothing_is_shown_without_the_pack_the_fight_or_the_switch) {
    for (const auto& o :
         {options{false, true, true}, options{true, false, true}, options{true, true, false}}) {
        flown f(o);
        f.frames(3);
        f.blow(strike::weapon::bolt, strike::result::hull, ship_body, false);
        f.one_frame();
        const auto pic = f.picture();
        EXPECT_EQ(find(pic, f.layout.window, 0xE0, 0xE7).count, 0);
    }
}

TEST(hit_effects, the_switch_takes_effect_while_a_fight_is_flown) {
    flown f;
    f.frames(3);
    f.blow(strike::weapon::bolt, strike::result::hull, ship_body, false);
    f.one_frame();
    EXPECT_GT(find(f.picture(), f.layout.window, 0xE0, 0xE7).count, 0);
    *f.on = false;
    f.one_frame();
    EXPECT_EQ(find(f.picture(), f.layout.window, 0xE0, 0xE7).count, 0);
}

TEST(hit_effects, a_blow_on_the_tug_is_seen_from_a_craft_looking_back_at_it) {
    flown f;
    f.frames(3);
    // A craft of ours 800 units ahead of the tug, turned round to look at it.
    auto& w = f.world();
    const int c = w.allocate();
    auto& craft = w.bodies[static_cast<std::size_t>(c)];
    craft.set_state(0x103);
    craft.model = 0;
    craft.at = craft.previous = {0, 800 * 256, 0};
    craft.hull = 1000, craft.radius = 10;
    craft.set_angles(static_cast<combat::wide::angle>(0x80000000u), 0, 0);
    w.viewpoint = c;
    f.frames(2);
    f.blow(strike::weapon::bolt, strike::result::hull, 0, true, 40, -1, {0, 100 * 256, 0});
    f.one_frame();
    const auto pic = f.picture();
    // (The part of the picture over the craft's panel, which is a random pattern, is left out.)
    const screens::cockpit_rect view{0, 0, f.layout.space.width, f.layout.missile.view_h};
    const auto taken = find(pic, view, taken_hull, taken_hull);
    EXPECT_GT(taken.count, 20) << "the look of a blow on us";
    EXPECT_EQ(find(pic, view, dealt_hull, dealt_hull).count, 0);
    // Where it is: toward the middle of the width, over the panel.
    EXPECT_NEAR(taken.mean_x, f.layout.space.width / 2, 20);
}

TEST(hit_effects, a_blow_on_the_cabin_marks_the_window_and_the_marks_fade_away) {
    flown f;
    f.frames(3);
    const auto& win = f.layout.window;
    const auto clean = f.picture();
    f.blow(strike::weapon::bolt, strike::result::hull, 0, true, 60, 4, {0, 0, 0}, {10000, 0, 0});
    f.one_frame();
    const auto first = f.picture();
    EXPECT_GT(find(first, win, flash, flash).count, 100) << "the window flashes";
    EXPECT_GT(find(first, win, soot, soot).count, 20);
    EXPECT_GT(find(first, win, crack, crack).count, 5);
    EXPECT_EQ(find(clean, win, soot, crack).count, 0);
    // The flash is soon over; the soot and cracks stay their life, then fade.
    f.fight_frames(8);
    const auto later = f.picture();
    EXPECT_EQ(find(later, win, flash, flash).count, 0);
    const int held = find(later, win, soot, crack).count;
    EXPECT_GT(held, 20);
    f.fight_frames(14);
    int fading = find(f.picture(), win, soot, crack).count;
    EXPECT_LT(fading, held);
    f.fight_frames(30);
    EXPECT_EQ(find(f.picture(), win, soot, crack).count, 0) << "gone";
}

TEST(hit_effects,
     from_a_free_eye_outside_the_ship_there_is_no_glass_to_mark_and_no_cockpit_to_shake) {
    options o;
    o.hit_shake = 100;
    flown f(o);
    f.frames(3);
    const auto& win = f.layout.window;
    // The eye is outside the ship, behind it, looking at it (set before the blow and after).
    const auto outside = f.world().eye_beside(0, {0, -1500, 200}, {0, 0, 0});
    ASSERT_TRUE(outside);
    f.world().camera = outside;
    f.blow(strike::weapon::bolt, strike::result::hull, 0, true, 100, 4, {0, 0, 0}, {10000, 0, 0});
    f.one_frame();
    EXPECT_EQ(find(f.picture(), win, soot, crack).count, 0)
        << "no marks on a glass that is not there";
    EXPECT_EQ(f.screen->impact_shake_offset(), std::make_pair(0, 0)) << "and no shake";
    for (int i = 0; i < 4; ++i) {
        f.one_frame();
        EXPECT_EQ(f.screen->impact_shake_offset(), std::make_pair(0, 0));
        EXPECT_EQ(find(f.picture(), win, soot, crack).count, 0);
    }
    // Back at the ship's own eye the marks, which were kept all the while, are drawn, and the
    // shake that was left of the blow with them.
    f.world().camera.reset();
    f.frames(1);
    EXPECT_GT(find(f.picture(), win, soot, crack).count, 20);
    EXPECT_NE(f.screen->impact_shake_offset(), std::make_pair(0, 0));
}

TEST(hit_effects, with_no_free_eye_the_marks_and_the_shake_are_as_they_were) {
    options o;
    o.hit_shake = 100;
    flown f(o);
    f.frames(3);
    f.blow(strike::weapon::bolt, strike::result::hull, 0, true, 100, 4, {0, 0, 0}, {10000, 0, 0});
    f.one_frame();
    EXPECT_GT(find(f.picture(), f.layout.window, soot, crack).count, 20);
    EXPECT_NE(f.screen->impact_shake_offset(), std::make_pair(0, 0));
}

TEST(hit_effects, a_blow_of_any_size_makes_no_more_marks_than_the_window_holds) {
    // (A pack may set the damage a mark stands for to 1: a huge blow is then a huge count of
    // marks, of which the window keeps the last few; the count is held to what it keeps.)
    auto effects = std::make_shared<fight_effects>(*test_effects());
    effects->viewport.damage_per_mark = 1;
    screens::hit_effects fx;
    fx.set_effects(effects);
    strike blow;
    blow.what = strike::result::hull, blow.ours = true, blow.victim = 0;
    blow.damage = 1 << 30;
    blow.box = effects->viewport.cabin_box;
    EXPECT_EQ(fx.mark_window(blow), 1 << 30);
    EXPECT_EQ(static_cast<int>(fx.marks().size()), effects->viewport.most_marks);
}

TEST(hit_effects, a_huge_blow_elsewhere_counts_its_share_in_whole_numbers_that_do_not_overflow) {
    // (The share of a blow on another box is worked out in 64 bits: a blow far past the usual
    // counts as much as it should, held to what an int holds, and a usual one as before.)
    auto effects = std::make_shared<fight_effects>(*test_effects());
    effects->viewport.damage_per_mark = 1;
    effects->viewport.other_per_mille = 1000;
    screens::hit_effects fx;
    fx.set_effects(effects);
    strike blow;
    blow.what = strike::result::hull, blow.ours = true, blow.victim = 0;
    blow.box = effects->viewport.cabin_box + 1;
    blow.damage = 2147483647;
    EXPECT_EQ(fx.mark_window(blow), 2147483647);
    effects->viewport.other_per_mille = 250;
    blow.damage = 40;
    EXPECT_EQ(fx.mark_window(blow), 10);
    blow.damage = 2000000000;
    EXPECT_EQ(fx.mark_window(blow), 500000000);
}

TEST(hit_effects, a_blow_on_the_right_marks_the_right_of_the_window) {
    const auto where = [](int x) {
        flown f;
        f.frames(3);
        f.blow(strike::weapon::bolt, strike::result::hull, 0, true, 60, 4, {0, 0, 0}, {x, 0, 0});
        f.one_frame();
        f.fight_frames(6);
        return find(f.picture(), f.layout.window, soot, soot).mean_x;
    };
    EXPECT_GT(where(20000), where(-20000) + 20);
}

TEST(hit_effects, the_window_takes_a_share_of_blows_on_other_boxes_by_the_pack_and_not_of_shields) {
    const auto marked = [](int per_mille, strike::result what, int box) {
        flown f({true, true, true, per_mille});
        f.frames(3);
        f.blow(strike::weapon::bolt, what, 0, true, 60, box);
        f.one_frame();
        f.fight_frames(6);
        return find(f.picture(), f.layout.window, soot, crack).count;
    };
    EXPECT_EQ(marked(0, strike::result::hull, 0), 0) << "another box counts nothing by default";
    EXPECT_GT(marked(500, strike::result::hull, 0), 0);
    EXPECT_GT(marked(0, strike::result::hull, 4), 0);
    EXPECT_EQ(marked(1000, strike::result::shield, 4), 0) << "the shields took it";
}

TEST(hit_effects, a_window_that_holds_no_marks_still_flashes) {
    auto effects = std::make_shared<fight_effects>(*test_effects());
    effects->viewport.most_marks = 0, effects->viewport.life_frames = 0;
    screens::hit_effects fx;
    fx.set_effects(effects);
    strike blow;
    blow.what = strike::result::hull, blow.ours = true, blow.victim = 0;
    blow.damage = 60, blow.box = effects->viewport.cabin_box;
    EXPECT_EQ(fx.mark_window(blow), 60);
    EXPECT_GT(fx.flash_left(), 0) << "the window flashes";
    EXPECT_TRUE(fx.marks().empty()) << "and takes no mark";
}

TEST(hit_effects, marks_are_made_in_the_ships_cockpit_only_and_with_the_pack_and_the_switch) {
    for (const auto& o :
         {options{false, true, true}, options{true, false, true}, options{true, true, false}}) {
        flown f(o);
        f.frames(3);
        f.blow(strike::weapon::bolt, strike::result::hull, 0, true, 60, 4);
        f.one_frame();
        EXPECT_EQ(find(f.picture(), f.layout.window, soot, crack).count, 0);
    }
}

TEST(hit_effects, a_blow_that_does_harm_shakes_the_picture_by_its_damage) {
    const auto biggest = [](strike::weapon how, strike::result what, int damage, int shake) {
        options o;
        o.hit_shake = shake;
        flown f(o);
        f.frames(3);
        f.blow(how, what, 0, true, damage, -1, {0, 0, 0}, {0, 0, 0});
        f.one_frame();
        int most = 0;
        for (int i = 0; i < 4; ++i) {
            const auto [x, y] = f.screen->impact_shake_offset();
            most = std::max({most, std::abs(x), std::abs(y)});
            f.one_frame();
        }
        return most;
    };
    const int light = biggest(strike::weapon::bolt, strike::result::hull, 20, 100);
    const int heavy = biggest(strike::weapon::bolt, strike::result::hull, 100, 100);
    EXPECT_GT(light, 0);
    EXPECT_GT(heavy, light);
    EXPECT_EQ(biggest(strike::weapon::bolt, strike::result::hull, 100, 0), 0) << "off by default";
    EXPECT_EQ(biggest(strike::weapon::bolt, strike::result::shield, 100, 100), 0);
    EXPECT_EQ(biggest(strike::weapon::ram, strike::result::hull, 100, 100), 0)
        << "a ram has its own shake";
    // A beam and a ray shake as a bolt does.
    EXPECT_GT(biggest(strike::weapon::beam, strike::result::hull, 50, 100), 0);
    EXPECT_GT(biggest(strike::weapon::ray, strike::result::hull, 50, 100), 0);
}

TEST(hit_effects, what_is_shown_is_drawn_only_the_fight_is_the_same_with_or_without) {
    options plain;
    plain.world_keeps = false;
    flown with, without(plain);
    for (auto* f : {&with, &without}) {
        f->frames(3);
        f->blow(strike::weapon::bolt, strike::result::hull, ship_body, false);
        f->blow(strike::weapon::missile, strike::result::hull, 0, true, 60, 4);
        f->fight_frames(10);
    }
    EXPECT_EQ(with.screen->sim().hash(), without.screen->sim().hash());
    EXPECT_NE(hash_of(with.picture()), hash_of(without.picture()));
}

TEST(hit_effects, the_same_blows_draw_the_same_pictures) {
    std::vector<std::uint64_t> pictures[2];
    for (auto& run : pictures) {
        flown f;
        f.frames(3);
        f.blow(strike::weapon::bolt, strike::result::hull, ship_body, false);
        f.blow(strike::weapon::ray, strike::result::hull, 0, true, 60, 4, {0, 0, 0},
               {5000, 0, 800});
        for (int i = 0; i < 12; ++i) {
            f.one_frame();
            run.push_back(hash_of(f.picture()));
        }
    }
    EXPECT_EQ(pictures[0], pictures[1]);
}

namespace {
std::string read_says(hooks::game_data& data, const std::string& text) {
    const auto added = common::add_game_data(data, common::fight_effects_file, text);
    return added ? std::string() : added.error().message;
}
} // namespace

TEST(hit_effects, the_pack_file_is_read_and_a_bad_one_refused_by_name) {
    hooks::game_data data;
    ASSERT_EQ(read_says(data, R"({
      "dealt": {"bolt": {"hull": {"colours": [95, 88, 76], "size": 40, "life": 8, "sparks": 6, "reach": 120}}},
      "taken": {"ray": {"shield": {"colours": [175], "life": 5, "picture": "sheet"}}},
      "sheet": "blows",
      "viewport": {"cabin_box": 4, "damage_per_mark": 20, "most_marks": 6, "life_frames": 900,
                   "fade_frames": 300, "flash_colour": 95, "flash_frames": 6}})"),
              "");
    const auto& e = data.fight_effects;
    EXPECT_TRUE(e.given);
    EXPECT_EQ(e.look(0, 0, false).colours, (std::vector<int>{95, 88, 76}));
    EXPECT_EQ(e.look(0, 0, false).sparks, 6);
    EXPECT_FALSE(e.look(0, 0, true).shown());
    EXPECT_EQ(e.look(4, 1, true).picture, "sheet");
    EXPECT_EQ(e.sheet, "blows");
    EXPECT_EQ(e.viewport.cabin_box, 4);
    EXPECT_TRUE(e.viewport.shown());
    EXPECT_TRUE(e.look(4, 1, true).disc);
    hooks::game_data soft;
    ASSERT_EQ(read_says(soft, R"({"sheet": "blows", "taken": {"ray": {"shield":
                  {"colours": [175], "life": 5, "picture": "x", "disc": false}}}})"),
              "");
    EXPECT_FALSE(soft.fight_effects.look(4, 1, true).disc);
    hooks::game_data sparks;
    ASSERT_EQ(read_says(sparks, R"({"dealt": {"bolt": {"hull":
                  {"colours": [95], "life": 5, "particles": ["hit", "chips"]}}},
                  "destroyed": [{"life": 9, "particles": ["pieces"]}]})"),
              "");
    EXPECT_EQ(sparks.fight_effects.look(0, 0, false).particles,
              (std::vector<std::string>{"hit", "chips"}));
    EXPECT_EQ(sparks.fight_effects.destroyed[0].particles, std::vector<std::string>{"pieces"});
    // A window that only flashes names no number or life of marks.
    hooks::game_data flashing;
    ASSERT_EQ(read_says(flashing, R"({"viewport": {"damage_per_mark": 20, "flash_colour": 95,
                                                  "flash_frames": 6}})"),
              "");
    EXPECT_TRUE(flashing.fight_effects.viewport.shown());
    EXPECT_EQ(flashing.fight_effects.viewport.most_marks, 0);
    for (
        const char* bad :
        {R"({"mystery": 1})", R"({"dealt": {"club": {}}})",
         R"({"dealt": {"bolt": {"hull": {"life": 5}}}})",
         R"({"dealt": {"bolt": {"hull": {"colours": [300], "life": 5}}}})",
         R"({"dealt": {"bolt": {"hull": {"colours": [95], "life": 5, "particles": []}}}})",
         R"({"dealt": {"bolt": {"hull": {"colours": [95], "life": 5, "particles": "hit"}}}})",
         R"({"destroyed": [{"life": 9, "particles": ["a", "b", "c", "d", "e"]}]})",
         R"({"viewport": {"most_marks": 1}})",
         R"({"viewport": {"damage_per_mark": 20, "most_marks": 1}})",
         R"({"viewport": {"damage_per_mark": 20, "life_frames": 900}})",
         R"({"taken": {"ray": {"shield": {"colours": [175], "life": 5, "picture": "x"}}}})",
         R"({"sheet": "blows", "taken": {"ray": {"shield": {"colours": [175], "life": 5, "picture": "A b"}}}})",
         R"({"taken": {"ray": {"shield": {"colours": [175], "life": 5, "disc": false}}}})",
         R"({"sheet": "blows", "taken": {"ray": {"shield": {"colours": [175], "life": 5, "picture": "x", "disc": 0}}}})"}) {
        hooks::game_data other;
        EXPECT_NE(read_says(other, bad), "") << bad;
        EXPECT_FALSE(other.fight_effects.given) << bad;
    }
}

TEST(hit_effects, a_look_that_names_a_picture_draws_its_frames_one_after_another_at_the_place) {
    options o;
    o.pictures = true;
    o.picture_size = -1;
    o.art = test_art();
    flown f(o);
    f.frames(3);
    const auto& win = f.layout.window;
    // (Off to one side of the window's middle, where the target's bracket is drawn over it.)
    const std::array<int, 3> aside = {100000, 0, 0};
    f.blow(strike::weapon::bolt, strike::result::hull, ship_body, false, 40, -1, aside);
    // Where the drawn flash of the same blow is, with no picture named.
    flown plain;
    plain.frames(3);
    plain.blow(strike::weapon::bolt, strike::result::hull, ship_body, false, 40, -1, aside);
    plain.one_frame();
    const auto flashed = find(plain.picture(), win, dealt_hull, dealt_hull);
    ASSERT_GT(flashed.count, 40);
    std::vector<int> seen;
    for (int i = 0; i < 9; ++i) {
        f.one_frame();
        const auto pic = f.picture();
        int which = -1;
        for (int k = 0; k < 6; ++k) {
            const auto m = find(pic, win, strip_colour + k, strip_colour + k);
            if (m.count == 0)
                continue;
            EXPECT_EQ(m.count, 64) << i;
            which = k;
            // The centre of the frame is on the blow, where the flash is drawn.
            EXPECT_NEAR(m.mean_x, flashed.mean_x, 3) << i;
            EXPECT_NEAR(m.mean_y, flashed.mean_y, 3) << i;
        }
        seen.push_back(which);
    }
    // The look lasts six frames: the six frames of the strip in order, then nothing.
    EXPECT_EQ(std::vector<int>(seen.begin(), seen.begin() + 6),
              (std::vector<int>{0, 1, 2, 3, 4, 5}));
    EXPECT_EQ(seen.back(), -1);
}

TEST(hit_effects, a_picture_with_a_size_is_drawn_as_wide_as_the_flash_and_smaller_far_away) {
    const auto drawn_at = [](int distance) {
        options o;
        o.pictures = true;
        o.art = test_art();
        o.picture_size = 400;
        flown f(o);
        f.frames(3);
        f.blow(strike::weapon::bolt, strike::result::hull, ship_body, false, 40, -1,
               {0, distance, 0});
        f.one_frame();
        return find(f.picture(), f.layout.window, strip_colour, strip_colour + 5).count;
    };
    const int near_count = drawn_at(-600 * 256), far_count = drawn_at(0);
    EXPECT_GT(near_count, far_count);
    EXPECT_GT(far_count, 0);
}

TEST(hit_effects, a_look_that_asks_for_no_disc_draws_its_picture_alone_and_by_default_both) {
    // (The strip with the left half of each frame clear, so that what is under it shows.)
    auto half = std::make_shared<screens::blow_art>(*test_art());
    for (auto& frame : half->strips.at("spark").frames) {
        auto cut = *frame;
        for (int y = 0; y < cut.height; ++y)
            for (int x = 0; x < cut.width / 2; ++x)
                cut.pixels[static_cast<std::size_t>(y * cut.width + x)] = 0;
        frame = std::make_shared<content::image>(std::move(cut));
    }
    const auto pictures_of = [&](bool disc, bool art) {
        options o;
        o.pictures = true;
        o.picture_size = 400;
        o.disc = disc;
        if (art)
            o.art = half;
        flown f(o);
        f.frames(3);
        f.blow(strike::weapon::bolt, strike::result::hull, ship_body, false);
        std::vector<content::image> out;
        for (int i = 0; i < 4; ++i) {
            f.one_frame();
            out.push_back(f.picture());
        }
        return std::pair(out, f.layout.window);
    };
    EXPECT_TRUE(combat::hit_look{}.disc); // (what a file that does not say gets)
    const auto [with, window] = pictures_of(true, true);
    const auto alone = pictures_of(false, true).first;
    for (std::size_t i = 0; i < with.size(); ++i) {
        SCOPED_TRACE(i);
        const auto strip_of = [&](const content::image& p) {
            return find(p, window, strip_colour, strip_colour + 5).count;
        };
        // (The sprite is as large and at the same place in both: only what is about it differs.)
        EXPECT_GT(strip_of(with[i]), 0);
        EXPECT_EQ(strip_of(with[i]), strip_of(alone[i]));
        int discs = 0;
        ASSERT_EQ(with[i].pixels.size(), alone[i].pixels.size());
        for (std::size_t k = 0; k < with[i].pixels.size(); ++k)
            if (with[i].pixels[k] != alone[i].pixels[k]) {
                EXPECT_EQ(with[i].pixels[k], dealt_hull);
                ++discs;
            }
        if (i == 0) {
            EXPECT_GT(discs, 0);
        }
    }
    // Without the picture the flash is the discs, whatever the look asks.
    const auto bare = pictures_of(false, false).first, flash_only = pictures_of(true, false).first;
    for (std::size_t i = 0; i < bare.size(); ++i)
        EXPECT_EQ(hash_of(bare[i]), hash_of(flash_only[i])) << i;
}

TEST(hit_effects, without_a_picture_nothing_is_drawn_differently) {
    // The same blows with the sprites at hand but no look naming one, and with none at hand.
    std::vector<std::uint64_t> pictures[2];
    int n = 0;
    for (const bool art : {false, true}) {
        options o;
        if (art)
            o.art = test_art();
        flown f(o);
        f.frames(3);
        f.blow(strike::weapon::bolt, strike::result::hull, ship_body, false);
        f.blow(strike::weapon::ray, strike::result::hull, 0, true, 60, 4, {0, 0, 0},
               {5000, 0, 800});
        for (int i = 0; i < 12; ++i) {
            f.one_frame();
            pictures[n].push_back(hash_of(f.picture()));
        }
        ++n;
    }
    EXPECT_EQ(pictures[0], pictures[1]);
}

TEST(hit_effects, a_strip_that_is_missing_or_no_art_at_all_draws_the_flash_only) {
    flown reference;
    options named;
    named.pictures = true;
    named.art = std::make_shared<screens::blow_art>(); // (no strips, no marks)
    flown none(named);
    options absent;
    absent.pictures = true;
    flown unloaded(absent);
    for (auto* f : {&reference, &none, &unloaded}) {
        f->frames(3);
        f->blow(strike::weapon::bolt, strike::result::hull, ship_body, false);
        f->blow(strike::weapon::bolt, strike::result::hull, 0, true, 60, 4, {0, 0, 0},
                {5000, 0, 0});
        f->fight_frames(3);
    }
    EXPECT_EQ(hash_of(reference.picture()), hash_of(none.picture()));
    EXPECT_EQ(hash_of(reference.picture()), hash_of(unloaded.picture()));
}

TEST(hit_effects, a_blow_on_the_cabin_lays_the_sprites_of_a_scorch_and_a_crack_over_the_window) {
    options o;
    o.pictures = true;
    o.art = test_art();
    flown f(o);
    f.frames(3);
    const auto& win = f.layout.window;
    f.blow(strike::weapon::bolt, strike::result::hull, 0, true, 60, 4, {0, 0, 0}, {10000, 0, 0});
    f.one_frame();
    const auto pic = f.picture();
    EXPECT_GT(find(pic, win, scorch_sprite, scorch_sprite).count, 100);
    EXPECT_GT(find(pic, win, crack_sprite, crack_sprite).count, 100);
    // The sprites are laid on the marks' place, over the drawn soot.
    flown plain;
    plain.frames(3);
    plain.blow(strike::weapon::bolt, strike::result::hull, 0, true, 60, 4, {0, 0, 0},
               {10000, 0, 0});
    plain.one_frame();
    const auto soot_at = find(plain.picture(), win, soot, soot);
    ASSERT_GT(soot_at.count, 20);
    // (A half square each: the two together are about the middle of the mark.)
    const auto left_half = find(pic, win, scorch_sprite, scorch_sprite);
    const auto right_half = find(pic, win, crack_sprite, crack_sprite);
    EXPECT_NEAR((left_half.mean_x + right_half.mean_x) / 2, soot_at.mean_x, 12);
    EXPECT_NEAR((left_half.mean_y + right_half.mean_y) / 2, soot_at.mean_y, 12);
    // They fade with the mark and are gone with it.
    f.fight_frames(8);
    const int held = find(f.picture(), win, scorch_sprite, crack_sprite).count;
    EXPECT_GT(held, 100);
    f.fight_frames(14);
    EXPECT_LT(find(f.picture(), win, scorch_sprite, crack_sprite).count, held);
    f.fight_frames(30);
    EXPECT_EQ(find(f.picture(), win, scorch_sprite, crack_sprite).count, 0);
}

TEST(hit_effects, the_cuts_are_read_and_a_bad_file_or_a_missing_strip_is_told) {
    content::image sheet;
    sheet.width = 16, sheet.height = 8;
    sheet.pixels.assign(16 * 8, 5);
    screens::blow_art art;
    EXPECT_EQ(screens::blow_art::read(
                  R"({"cuts": {"a": [0,0,8,8], "b": [8,0,8,8]},
                      "strips": {"x.y": {"frames": ["a","b"], "centre": [4,4], "loops": true}}})",
                  sheet, art),
              "");
    ASSERT_TRUE(art.strips.contains("x.y"));
    EXPECT_EQ(art.strips.at("x.y").frames.size(), 2u);
    EXPECT_TRUE(art.strips.at("x.y").loops);
    for (const char* bad :
         {"not json",
          R"({"cuts": {"a": [0,0,99,8]}, "strips": {"s": {"frames": ["a"], "centre": [0,0]}}})",
          R"({"cuts": {}, "strips": {"s": {"frames": ["a"], "centre": [0,0]}}})"}) {
        screens::blow_art other;
        EXPECT_NE(screens::blow_art::read(bad, sheet, other), "") << bad;
    }
    fight_effects fx;
    fx.sheet = "s";
    fx.dealt[0][0] = look_of(1);
    fx.dealt[0][0].picture = "nothere";
    EXPECT_EQ(art.lacks(fx), std::vector<std::string>{"strip nothere"});
    fx.dealt[0][0].picture = "x.y";
    EXPECT_TRUE(art.lacks(fx).empty());
}

// A destroyed body: the burst the pack's effects give for its size, in place of the blast's models.

TEST(hit_effects, a_destroyed_body_shows_the_packs_burst_where_it_was_and_the_burst_ends) {
    options o;
    o.bursts = {test_burst()};
    flown f(o), plain;
    const auto& win = f.layout.window;
    for (auto* each : {&f, &plain}) {
        each->frames(3);
        each->destroy(ship_body);
        each->one_frame();
    }
    // The flash, at the middle of the window where the ship stood.
    const auto first = find(f.picture(), win, burst_flash, burst_flash);
    EXPECT_GT(first.count, 300);
    EXPECT_NEAR(first.mean_x, win.x + win.w / 2, 4);
    EXPECT_NEAR(first.mean_y, win.y + win.h / 2, 6);
    // (A pack without bursts shows none of it.)
    EXPECT_EQ(find(plain.picture(), win, burst_flash, burst_piece).count, 0);
    // The flash shrinks and is gone in its two frames; the shell, the sparks and the pieces go on.
    f.one_frame();
    const int second = find(f.picture(), win, burst_flash, burst_flash).count;
    EXPECT_GT(second, 0);
    EXPECT_LT(second, first.count / 2);
    f.one_frame();
    auto pic = f.picture();
    EXPECT_EQ(find(pic, win, burst_flash, burst_flash).count, 0);
    EXPECT_GT(find(pic, win, burst_shell, burst_shell).count, 10);
    EXPECT_GT(find(pic, win, burst_spark, burst_spark).count, 8);
    EXPECT_GT(find(pic, win, burst_ember, burst_ember).count, 2);
    EXPECT_GT(find(pic, win, burst_piece, burst_piece).count, 2);
    // The shell runs out and thins away, and the pieces fly on: farther from the middle later.
    const auto spread = [&](const content::image& p) {
        long sum = 0;
        int count = 0;
        for (int y = win.y; y < win.y + win.h; ++y)
            for (int x = win.x; x < win.x + win.w; ++x) {
                const int c = p.pixels[static_cast<std::size_t>(y * p.width + x)];
                if (c == burst_ember || c == burst_piece)
                    sum += std::abs(x - (win.x + win.w / 2)) + std::abs(y - (win.y + win.h / 2)),
                        ++count;
            }
        return count ? static_cast<int>(sum / count) : 0;
    };
    const int near = spread(pic);
    f.fight_frames(4);
    pic = f.picture();
    EXPECT_GT(spread(pic), near);
    EXPECT_EQ(find(pic, win, burst_shell, burst_shell).count, 0);
    // After its life nothing of it is left.
    f.fight_frames(8);
    EXPECT_EQ(find(f.picture(), win, burst_flash, burst_piece).count, 0);
}

TEST(hit_effects, a_bursts_pieces_are_the_strips_of_the_sheet_and_turn) {
    options o;
    o.bursts = {test_burst()};
    o.bursts[0].piece_size = 6000;
    o.art = test_art();
    flown f(o);
    const auto& win = f.layout.window;
    f.frames(3);
    f.destroy(ship_body);
    f.fight_frames(3);
    const auto pic = f.picture();
    // (Each piece shows the frame it has turned to: more than one of the strip's colours.)
    int shown = 0;
    for (int k = 0; k < 6; ++k)
        shown += find(pic, win, strip_colour + k, strip_colour + k).count > 0;
    EXPECT_GE(shown, 2);
    EXPECT_GT(find(pic, win, strip_colour, strip_colour + 5).count, 60);
    // Without the sheet they are dots of the look's colour.
    o.art = nullptr;
    flown bare(o);
    bare.frames(3);
    bare.destroy(ship_body);
    bare.fight_frames(3);
    EXPECT_EQ(find(bare.picture(), win, strip_colour, strip_colour + 5).count, 0);
    EXPECT_GT(find(bare.picture(), win, burst_piece, burst_piece).count, 4);
}

TEST(hit_effects, a_burst_is_drawn_only_the_fight_and_its_chance_are_the_same_with_or_without) {
    options o;
    o.bursts = {test_burst()};
    flown with(o), without;
    for (auto* f : {&with, &without}) {
        f->frames(3);
        f->destroy(ship_body);
    }
    for (int frame = 0; frame < 16; ++frame) {
        with.one_frame();
        without.one_frame();
        ASSERT_EQ(with.screen->sim().hash(), without.screen->sim().hash()) << frame;
        ASSERT_EQ(with.chance.state(), without.chance.state()) << frame;
        if (frame == 2) {
            EXPECT_NE(hash_of(with.picture()), hash_of(without.picture()));
        }
    }
}

TEST(hit_effects, the_same_end_draws_the_same_burst) {
    std::vector<std::uint64_t> pictures[2];
    for (auto& run : pictures) {
        options o;
        o.bursts = {test_burst()};
        flown f(o);
        f.frames(3);
        f.destroy(ship_body);
        for (int i = 0; i < 14; ++i) {
            f.one_frame();
            run.push_back(hash_of(f.picture()));
        }
    }
    EXPECT_EQ(pictures[0], pictures[1]);
}

TEST(hit_effects, a_burst_goes_on_with_the_velocity_its_blast_keeps) {
    options o;
    o.bursts = {test_burst()};
    o.blast_keeps_velocity = true;
    flown still(o), moving(o);
    const auto& win = still.layout.window;
    still.frames(3);
    moving.frames(3);
    still.destroy(ship_body);
    moving.destroy(ship_body, 30);
    still.fight_frames(7);
    moving.fight_frames(7);
    const auto at_rest = find(still.picture(), win, burst_ember, burst_piece);
    const auto carried = find(moving.picture(), win, burst_ember, burst_piece);
    ASSERT_GT(at_rest.count, 4);
    ASSERT_GT(carried.count, 4);
    // (Thirty units a frame for six frames, 1400 units off: some sixteen pixels.)
    EXPECT_NEAR(std::abs(carried.mean_x - at_rest.mean_x), 16, 6);
    EXPECT_NEAR(carried.mean_y, at_rest.mean_y, 3);
}

TEST(hit_effects, a_body_takes_the_burst_of_its_size_and_one_too_large_for_any_keeps_the_blast) {
    // (The ship's radius is 40.)
    options o;
    o.bursts = {test_burst(), test_burst()};
    o.bursts[0].radius_to = 30;
    o.bursts[0].flash_colours = {burst_shell};
    flown f(o);
    const auto& win = f.layout.window;
    f.frames(3);
    f.destroy(ship_body);
    f.one_frame();
    EXPECT_GT(find(f.picture(), win, burst_flash, burst_flash).count, 300);
    o.bursts.pop_back();
    flown small_only(o);
    small_only.frames(3);
    small_only.destroy(ship_body);
    small_only.one_frame();
    EXPECT_EQ(find(small_only.picture(), win, burst_flash, burst_piece).count, 0);
}

TEST(hit_effects, a_burst_may_begin_with_small_flashes_before_its_flash) {
    options o;
    o.bursts = {test_burst()};
    o.bursts[0].before = 2, o.bursts[0].pops_before = 2, o.bursts[0].pop_size = 1000;
    flown f(o);
    const auto& win = f.layout.window;
    f.frames(3);
    f.destroy(ship_body);
    f.one_frame();
    const int early = find(f.picture(), win, burst_flash, burst_flash).count;
    EXPECT_GT(early, 0);
    EXPECT_EQ(find(f.picture(), win, burst_shell, burst_piece).count, 0);
    f.fight_frames(2);
    EXPECT_GT(find(f.picture(), win, burst_flash, burst_flash).count, 4 * early);
}

TEST(hit_effects, the_bursts_of_the_pack_file_are_read_and_bad_ones_refused) {
    hooks::game_data data;
    ASSERT_EQ(read_says(data, R"({"sheet": "blows", "destroyed": [
        {"radius_to": 300, "life": 20,
         "flash": {"colours": [16, 95], "size": 2000, "frames": 3, "least": 2},
         "sparks": {"colours": [95, 80], "count": 12, "speed": 400, "frames": 9}},
        {"life": 40, "before": 3,
         "flash": {"colours": [16], "size": 1500, "frames": 3, "least": 4},
         "shell": {"colours": [207, 200], "start": 500, "speed": 450, "frames": 10, "dots": 200},
         "pieces": {"pictures": ["plate.a", "plate.b"], "count": 20, "speed": 85, "size": 340,
                    "colour": 24},
         "embers": {"picture": "ember", "colours": [16, 80, 70], "count": 6, "speed": 70,
                    "size": 300, "frames": 24},
         "pops": {"count": 4, "early": 3, "size": 180, "frames": 8}}]})"),
              "");
    const auto& e = data.fight_effects;
    ASSERT_EQ(e.destroyed.size(), 2u);
    EXPECT_EQ(e.burst_for(300), &e.destroyed[0]);
    EXPECT_EQ(e.burst_for(301), &e.destroyed[1]);
    EXPECT_EQ(e.destroyed[0].spark_count, 12);
    EXPECT_EQ(e.destroyed[0].piece_count, 0);
    const auto& large = e.destroyed[1];
    EXPECT_EQ(large.life, 40);
    EXPECT_EQ(large.before, 3);
    EXPECT_EQ(large.pops_before, 3);
    EXPECT_EQ(large.shell_dots, 200);
    EXPECT_EQ(large.pieces, (std::vector<std::string>{"plate.a", "plate.b"}));
    EXPECT_EQ(large.embers, "ember");
    EXPECT_EQ(large.ember_colours, (std::vector<int>{16, 80, 70}));
    EXPECT_EQ(large.pop_frames, 8);
    // A file without them shows the blast's models, as it always did.
    hooks::game_data none;
    ASSERT_EQ(read_says(none, R"({"sheet": "blows"})"), "");
    EXPECT_EQ(none.fight_effects.burst_for(100), nullptr);
    for (
        const char* bad :
        {R"({"destroyed": {}})", R"({"destroyed": [{}]})", R"({"destroyed": [{"life": 0}]})",
         R"({"destroyed": [{"life": 10, "mystery": 1}]})",
         R"({"destroyed": [{"life": 10, "before": 10}]})",
         R"({"destroyed": [{"life": 10}, {"life": 10}]})",
         R"({"destroyed": [{"life": 10, "radius_to": 50}, {"life": 10, "radius_to": 50}]})",
         R"({"destroyed": [{"life": 10, "flash": {"colours": [16], "size": 100}}]})",
         R"({"destroyed": [{"life": 10, "sparks": {"colours": [], "count": 1, "speed": 1, "frames": 1}}]})",
         R"({"destroyed": [{"life": 10, "pops": {"count": 1, "early": 0, "size": 100, "frames": 4}}]})",
         R"({"destroyed": [{"life": 10, "embers": {"picture": "ember", "colours": [16], "count": 1, "speed": 1, "size": 1, "frames": 1}}]})"}) {
        hooks::game_data other;
        EXPECT_NE(read_says(other, bad), "") << bad;
        EXPECT_FALSE(other.fight_effects.given) << bad;
    }
    // The art says which of a burst's strips it lacks.
    content::image sheet;
    sheet.width = 8, sheet.height = 8;
    sheet.pixels.assign(64, 5);
    screens::blow_art art;
    ASSERT_EQ(
        screens::blow_art::read(
            R"({"cuts": {"a": [0,0,8,8]}, "strips": {"plate.a": {"frames": ["a"], "centre": [4,4]}}})",
            sheet, art),
        "");
    EXPECT_EQ(art.lacks(e), (std::vector<std::string>{"strip plate.b", "strip ember"}));
}

namespace {

/// A window in the middle of a 320 x 200 page, for an eye at the origin that looks along +y with
/// +z up.
constexpr space3d::view_window clip_window{110, 60, 209, 139, 160, 100, 256};

/// The place (fine units) that shows `dx` across and `dy` down from the window's middle, 1280
/// units ahead (ten units there to a pixel).
std::array<std::int32_t, 3> shows(int dx, int dy) {
    return {dx * 10 * 256, 1280 * 256, -dy * 10 * 256};
}

/// How many pixels are drawn outside the window, and inside it.
std::pair<int, int> drawn(const render::indexed_renderer& r) {
    int outside = 0, inside = 0;
    for (int y = 0; y < 200; ++y)
        for (int x = 0; x < 320; ++x) {
            if (r.get_pixel(0, x, y) == 0)
                continue;
            const bool in = x >= clip_window.left && x <= clip_window.right &&
                            y >= clip_window.top && y <= clip_window.bottom;
            ++(in ? inside : outside);
        }
    return {outside, inside};
}

/// Places on the window's four edges, in its corners and beyond them, from its middle.
constexpr std::array<std::array<int, 2>, 16> edge_places{{{0, 39},
                                                          {0, 46},
                                                          {-30, 42},
                                                          {30, 40},
                                                          {0, -40},
                                                          {-25, -46},
                                                          {49, 0},
                                                          {56, -10},
                                                          {-50, 0},
                                                          {-57, 12},
                                                          {49, 39},
                                                          {-50, -40},
                                                          {51, -41},
                                                          {-52, 41},
                                                          {20, 52},
                                                          {-70, -30}}};

} // namespace

TEST(hit_effects, no_flash_spark_or_sprite_of_a_blow_is_drawn_outside_its_window) {
    const core::layout_space space{320, 200};
    const auto camera = flight::identity();
    for (const bool pictures : {false, true}) {
        screens::hit_effects shown;
        auto effects = std::make_shared<fight_effects>(*test_effects());
        if (pictures)
            for (auto& by_weapon : effects->dealt)
                for (auto& look : by_weapon)
                    look.picture = "spark";
        shown.set_effects(effects);
        shown.set_art(test_art());
        for (const auto& p : edge_places) {
            strike blow;
            blow.how = strike::weapon::missile, blow.what = strike::result::hull;
            const auto at = shows(p[0], p[1]);
            blow.offset = {at[0], at[1], at[2]};
            shown.add(blow, {0, 0, 0});
        }
        render::indexed_renderer r(space);
        int inside = 0;
        for (int age = 0; age < 6; ++age) {
            r.clear(0, 0);
            shown.draw_flash(r, {0, 0, 0}, camera, clip_window, true);
            const auto [out, in] = drawn(r);
            EXPECT_EQ(out, 0) << "age " << age << " pictures " << pictures;
            inside += in;
            shown.step();
        }
        EXPECT_GT(inside, 500);
    }
}

TEST(hit_effects, sprites_in_full_colour_are_drawn_and_fade_as_palette_ones_do) {
    // A palette with no two colours alike: in 256 colours each colour finds its own entry again,
    // so the two sheets come out the same.
    content::palette colours{};
    for (int i = 0; i < 256; ++i)
        colours.colors[static_cast<std::size_t>(i)] = {static_cast<std::uint8_t>(i),
                                                       static_cast<std::uint8_t>(255 - i),
                                                       static_cast<std::uint8_t>(i * 7)};
    auto effects = std::make_shared<fight_effects>(*test_effects());
    effects->sheet = "sheet";
    for (auto& by_weapon : effects->dealt)
        for (auto& look : by_weapon)
            look.picture = "spark";
    effects->viewport.picture = "marks";
    screens::hit_effects of_palette, in_colour;
    of_palette.set_art(test_art());
    in_colour.set_art(test_art(false, &colours));
    strike blow;
    blow.how = strike::weapon::missile, blow.what = strike::result::hull;
    const auto at = shows(0, 0);
    blow.offset = {at[0], at[1], at[2]};
    strike cabin;
    cabin.what = strike::result::hull, cabin.ours = true, cabin.victim = 0, cabin.damage = 80;
    cabin.box = 4;
    for (auto* const shown : {&of_palette, &in_colour}) {
        shown->set_effects(effects);
        shown->add(blow, {0, 0, 0});
        shown->mark_window(cabin);
    }
    const core::layout_space space{320, 200};
    render::indexed_renderer a(space), b(space);
    render::two_plane_renderer planes(1, space), full(1, space);
    for (render::renderer* const r :
         std::initializer_list<render::renderer*>{&a, &b, &planes, &full})
        r->set_palette(0, colours.colors);
    const auto camera = flight::identity();
    const auto draw = [&](const screens::hit_effects& shown, render::renderer& r) {
        r.clear(0, 0);
        shown.draw_flash(r, {0, 0, 0}, camera, clip_window, true);
        shown.draw_window(r, clip_window);
    };
    const auto& v = effects->viewport;
    int own_colours = 0, fading = 0;
    for (int age = 0; age < v.life_frames + v.fade_frames; ++age) {
        draw(of_palette, a), draw(in_colour, b);
        draw(of_palette, planes), draw(in_colour, full);
        const auto entries = planes.planes(0), pixels = full.planes(0);
        int differ = 0;
        for (int y = 0; y < 200; ++y)
            for (int x = 0; x < 320; ++x) {
                const auto i = static_cast<std::size_t>(y * 320 + x);
                differ += a.get_pixel(0, x, y) != b.get_pixel(0, x, y);
                const auto& c = colours.colors[entries.index[i]];
                if (pixels.indexed[i]) {
                    differ += pixels.index[i] != entries.index[i];
                    continue;
                }
                ++own_colours;
                fading += age > v.life_frames;
                differ += pixels.rgba[i * 4] != c.r || pixels.rgba[i * 4 + 1] != c.g ||
                          pixels.rgba[i * 4 + 2] != c.b;
            }
        EXPECT_EQ(differ, 0) << "age " << age;
        of_palette.step(), in_colour.step();
    }
    EXPECT_GT(own_colours, 500);
    EXPECT_GT(fading, 0);
}

TEST(hit_effects, no_mark_or_crack_on_the_window_is_drawn_outside_it) {
    const core::layout_space space{320, 200};
    constexpr std::array<std::array<int, 2>, 8> ways{
        {{1, 0}, {-1, 0}, {0, 1}, {0, -1}, {1, 1}, {-1, -1}, {1, -1}, {-1, 1}}};
    for (const auto& way : ways) {
        screens::hit_effects shown;
        shown.set_effects(test_effects());
        strike blow;
        blow.what = strike::result::hull, blow.ours = true, blow.victim = 0, blow.damage = 80;
        blow.box = 4;
        blow.direction = {way[0] * 100000, 0, way[1] * 100000};
        for (int k = 0; k < 6; ++k)
            shown.mark_window(blow);
        render::indexed_renderer r(space);
        shown.draw_window(r, clip_window);
        const auto [out, in] = drawn(r);
        EXPECT_EQ(out, 0) << way[0] << ", " << way[1];
        EXPECT_GT(in, 100);
    }
}

TEST(hit_effects, bursts_laid_out_in_a_bodys_axes_are_drawn_where_the_body_turns_them) {
    // A burst 400 units ahead of the middle: drawn in the middle of the window as laid out, and
    // to the right of it when the body is turned a quarter turn to its right.
    auto effects = std::make_shared<fight_effects>();
    effects->given = true;
    effects->destroyed = {test_burst()};
    const auto middle_across = [&](const std::array<std::int32_t, 9>* axes) {
        screens::burst_effects shown;
        shown.set_effects(effects);
        shown.step({{2, 20, {0, 400 * 256, 0}, {0, 0, 0}, 60}});
        render::indexed_renderer r(core::layout_space{320, 200});
        r.clear(0, 0);
        shown.draw(r, {0, -2000 * 256, 0}, flight::identity(), clip_window, true, axes);
        long sum = 0, n = 0;
        for (int y = 0; y < 200; ++y)
            for (int x = 0; x < 320; ++x)
                if (r.get_pixel(0, x, y) != 0)
                    sum += x, ++n;
        EXPECT_GT(n, 0);
        return n ? static_cast<int>(sum / n) : -1;
    };
    const auto quarter = combat::wide::from_angles(0x40000000u, 0, 0);
    const auto identity = combat::wide::identity();
    EXPECT_NEAR(middle_across(nullptr), 160, 3);
    EXPECT_NEAR(middle_across(&identity), 160, 3);
    EXPECT_GT(middle_across(&quarter), 160 + 10);
}

TEST(hit_effects, no_layer_of_a_burst_is_drawn_outside_its_window) {
    const core::layout_space space{320, 200};
    const auto camera = flight::identity();
    // (Every layer, small flashes before the main one and among the pieces too; without art the
    // pieces and embers are dots, with it sprites.)
    auto look = test_burst();
    look.before = 3, look.pops_before = 3, look.pop_size = 400;
    look.pop_count = 4, look.pop_frames = 4;
    look.flash_size = 800;
    auto effects = std::make_shared<fight_effects>();
    effects->given = true;
    effects->destroyed = {look};
    for (const bool art : {false, true}) {
        // (A radius so small that its flashes are a pixel or two, and larger ones.)
        for (const int radius : {3, 60, 300}) {
            screens::burst_effects shown;
            shown.set_effects(effects);
            if (art)
                shown.set_art(test_art());
            std::vector<screens::burst_effects::blast> blasts;
            for (std::size_t i = 0; i < edge_places.size(); ++i)
                blasts.push_back({static_cast<int>(i) + 2,
                                  20,
                                  shows(edge_places[i][0], edge_places[i][1]),
                                  {0, 0, 0},
                                  radius});
            render::indexed_renderer r(space);
            int inside = 0;
            for (int age = 0; age < look.life; ++age) {
                shown.step(blasts);
                for (auto& blast : blasts)
                    --blast.timer;
                r.clear(0, 0);
                shown.draw(r, {0, 0, 0}, camera, clip_window, true);
                const auto [out, in] = drawn(r);
                EXPECT_EQ(out, 0) << "age " << age << " radius " << radius << " art " << art;
                inside += in;
            }
            EXPECT_GT(inside, 20) << "radius " << radius;
        }
    }
}

// (Beams and rays are filled by the original's own clipper, not by the effects' brush: shapes of
// any corners stay in their window.)
TEST(hit_effects, no_beam_or_ray_shape_is_filled_outside_its_window) {
    constexpr int stride = 320, width = 100, height = 80, left = 110, top = 60;
    std::vector<std::uint8_t> page(stride * 200, 0);
    core::msc_lcg chance{11};
    int inside = 0;
    for (int n = 0; n < 20000; ++n) {
        screens::beam_shape shape;
        shape.colour = 5;
        // (Corners near the window's edges, far outside it, and as far as the numbers go.)
        const int reach = n % 3 == 0 ? 130 : n % 3 == 1 ? 2000 : 32000;
        for (auto& corner : shape.at) {
            const auto any = [&] {
                return static_cast<std::int16_t>(chance.below(static_cast<std::int16_t>(reach)) *
                                                     (chance.below(2) ? 1 : -1) +
                                                 40);
            };
            corner = {any(), any()};
        }
        screens::fill_shape(page.data() + top * stride + left, stride, width - 1, height - 1,
                            shape);
        int outside = 0;
        for (int y = 0; y < 200; ++y)
            for (int x = 0; x < stride; ++x) {
                auto& pixel = page[static_cast<std::size_t>(y * stride + x)];
                if (pixel == 0)
                    continue;
                const bool in = x >= left && x < left + width && y >= top && y < top + height;
                ++(in ? inside : outside);
                pixel = 0;
            }
        ASSERT_EQ(outside, 0) << "shape " << n;
    }
    EXPECT_GT(inside, 100000);
}

// Where the renderer keeps effects for a GPU (a layer of meshes kept, nothing yet over it), the
// flashes, sparks and bursts are kept as calls and strokes in place of being drawn: the frame made
// whole is the picture they make drawn at once, byte for byte, with what is drawn after them over
// them; the strokes are moved by their blows' finer places; and a sprite of the art, which is
// drawn, ends the keeping (what follows it is drawn).
TEST(hit_effects, effects_kept_for_a_gpu_come_out_as_drawn_and_lie_under_what_follows) {
    const core::layout_space space{320, 200};
    const auto camera = flight::identity();
    auto bursts = std::make_shared<fight_effects>(*test_effects());
    bursts->destroyed = {test_burst()};
    for (const bool art : {false, true}) {
        SCOPED_TRACE(art);
        screens::hit_effects flashes;
        flashes.set_effects(bursts);
        screens::burst_effects shown;
        shown.set_effects(bursts);
        if (art)
            shown.set_art(test_art());
        for (const auto& p : edge_places) {
            strike blow;
            blow.how = strike::weapon::missile, blow.what = strike::result::hull;
            const auto at = shows(p[0], p[1]);
            // (A part of a unit off the whole place: the strokes are moved by it.)
            blow.offset = {at[0] + 77, at[1], at[2] + 131};
            flashes.add(blow, {0, 0, 0});
        }
        std::vector<screens::burst_effects::blast> blasts{
            {2, 20, {0, 900 * 256 + 51, 0}, {0, 0, 0}, 60}};
        int kept_strokes = 0, shifted = 0;
        for (int age = 0; age < 6; ++age) {
            shown.step(blasts);
            --blasts[0].timer;
            render::two_plane_renderer kept(2, space), at_once(2, space);
            kept.set_layers_kept(true);
            for (auto* r : {&kept, &at_once}) {
                r->clear(0, 5);
                render::mesh_layer layer;
                layer.start(640, 400);
                r->place_layer({}, 0, 0, 320, 200, layer);
            }
            // (The twin of the screen's renderer: kept where it may be, drawn at once otherwise.)
            struct both final : render::renderer {
                render::two_plane_renderer &a, &b;
                both(render::two_plane_renderer& x, render::two_plane_renderer& y) : a(x), b(y) {}
                render::page_id create_page() override { return 0; }
                void destroy_page(render::page_id) override {}
                void clear(render::page_id p, render::color_index c) override {
                    a.clear(p, c), b.clear(p, c);
                }
                void show(render::page_id) override {}
                void swap_with_screen(render::page_id) override {}
                void set_palette(int f, std::span<const content::rgb> c) override {
                    a.set_palette(f, c), b.set_palette(f, c);
                }
                const content::palette& palette() const override { return a.palette(); }
                render::color_index get_pixel(render::page_id p, int x, int y) const override {
                    return a.get_pixel(p, x, y);
                }
                void plot(const render::view& v, const render::pen& p, int x, int y) override {
                    a.plot(v, p, x, y), b.plot(v, p, x, y);
                }
                void line(const render::view& v, const render::pen& p, int x0, int y0, int x1,
                          int y1) override {
                    a.line(v, p, x0, y0, x1, y1), b.line(v, p, x0, y0, x1, y1);
                }
                void fill_spans(const render::view& v, render::color_index c, int y0, int y1,
                                std::span<const std::uint16_t> l,
                                std::span<const std::uint16_t> r) override {
                    a.fill_spans(v, c, y0, y1, l, r), b.fill_spans(v, c, y0, y1, l, r);
                }
                void fill_rect(const render::view& v, const render::pen& p,
                               const render::rect& r) override {
                    a.fill_rect(v, p, r), b.fill_rect(v, p, r);
                }
                void replace_color(const render::view& v, const render::rect& r,
                                   render::color_index f, render::color_index t) override {
                    a.replace_color(v, r, f, t), b.replace_color(v, r, f, t);
                }
                void copy_rect(const render::view& s, int sx, int sy, int w, int h,
                               const render::view& d, int dx, int dy) override {
                    a.copy_rect(s, sx, sy, w, h, d, dx, dy),
                        b.copy_rect(s, sx, sy, w, h, d, dx, dy);
                }
                std::optional<render::rect> draw_sprite(const render::view& v, int x, int y,
                                                        const content::image& s) override {
                    b.draw_sprite(v, x, y, s);
                    return a.draw_sprite(v, x, y, s);
                }
                std::optional<render::rect> draw_sprite_scaled(const render::view& v, int x, int y,
                                                               int w, int h,
                                                               const content::image& s) override {
                    b.draw_sprite_scaled(v, x, y, w, h, s);
                    return a.draw_sprite_scaled(v, x, y, w, h, s);
                }
                int draw_text(const render::view&, const content::font&, render::text_style&, int,
                              int, std::string_view, unsigned) override {
                    return 0;
                }
                int text_width(const content::font&, std::string_view) const override { return 0; }
                bool keeps_brushes() const override { return a.keeps_brushes(); }
                bool keep_effect(const render::view& v, const render::pen& p, int x0, int y0,
                                 int x1, int y1, bool line, int sx, int sy) override {
                    if (!a.keep_effect(v, p, x0, y0, x1, y1, line, sx, sy))
                        return false;
                    if (line)
                        b.line(v, p, x0, y0, x1, y1);
                    else
                        b.plot(v, p, x0, y0);
                    return true;
                }
                const content::image& screen_image() override { return a.screen_image(); }
                content::image snapshot() override { return a.snapshot(); }
            } r(kept, at_once);
            flashes.draw_flash(r, {0, 0, 0}, camera, clip_window, true);
            shown.draw(r, {0, 0, 0}, camera, clip_window, true);
            // (What follows lies over the effects.)
            r.fill_rect({}, {9}, {150, 90, 20, 20});
            const auto f = kept.describe_frame();
            if (f.effects) {
                kept_strokes += static_cast<int>(f.effects->strokes.strokes.size());
                for (const auto& s : f.effects->strokes.strokes)
                    shifted += s.x0 - std::floor(s.x0) != 0.5f ? 1 : 0;
            }
            content::image made;
            render::execute_software(f, made);
            ASSERT_EQ(made.pixels, at_once.screen_image().pixels) << "age " << age;
            ASSERT_EQ(kept.screen_image().pixels, at_once.screen_image().pixels) << "age " << age;
            flashes.step();
        }
        EXPECT_GT(kept_strokes, 50);
        EXPECT_GT(shifted, 10);
    }
}

namespace {

/// A hull `ahead` units ahead over the left half of a picture of 320 x 200 units.
class half_hidden final : public present::mesh_depths {
public:
    explicit half_hidden(double ahead) : ahead_(ahead) {}
    int width() const override { return 320 * 2; }
    int height() const override { return 200 * 2; }
    int per_unit() const override { return 2; }
    void over(const render::rect& pixels, std::vector<float>& depths) const override {
        depths.clear();
        for (int y = 0; y < pixels.h; ++y)
            for (int x = 0; x < pixels.w; ++x)
                depths.push_back(pixels.x + x < 320 ? at(ahead_) : 0.0f);
    }
    float at(double ahead) const override { return static_cast<float>(1 / ahead); }

private:
    double ahead_;
};

} // namespace

TEST(hit_effects, hulls_in_front_hide_bursts_and_flashes_and_hulls_behind_do_not) {
    // A burst and a blow 2000 units ahead in the middle of the window.
    auto effects = std::make_shared<fight_effects>(*test_effects());
    effects->destroyed = {test_burst()};
    screens::burst_effects bursts;
    bursts.set_effects(effects);
    screens::hit_effects blows;
    blows.set_effects(effects);
    strike blow;
    blow.what = strike::result::hull, blow.ours = true, blow.victim = 2;
    for (int f = 0; f < 4; ++f) {
        SCOPED_TRACE(f);
        bursts.step({{2, 20 - f, {0, 0, 0}, {0, 0, 0}, 60}});
        if (f == 0)
            blows.add(blow, {0, 0, 0});
        else
            blows.step();
        for (const bool a_burst : {true, false}) {
            // The lit pixels left and right of the hull's edge, with a hull `ahead` (0: none).
            const auto lit = [&](double ahead) {
                render::two_plane_renderer r(2, core::layout_space{320, 200});
                std::vector<content::rgb> white(256, content::rgb{255, 255, 255});
                white[0] = {0, 0, 0};
                r.set_palette(0, white);
                r.clear(0, 0);
                screens::hull_cover hulls;
                if (ahead > 0)
                    hulls.take(std::make_shared<half_hidden>(ahead));
                if (a_burst)
                    bursts.draw(r, {0, -2000 * 256, 0}, flight::identity(), clip_window, true,
                                nullptr, false, &hulls);
                else
                    blows.draw_flash(r, {0, -2000 * 256, 0}, flight::identity(), clip_window, true,
                                     false, &hulls);
                const auto picture = r.screen_image();
                std::array<int, 2> count{};
                for (std::size_t i = 0; i < picture.pixels.size(); i += 4)
                    count[i / 4 % 640 >= 320] += picture.pixels[i] != 0;
                return count;
            };
            const auto bare = lit(0), before = lit(1000), after = lit(4000);
            ASSERT_GT(bare[0], 0);
            ASSERT_GT(bare[1], 0);
            EXPECT_EQ(before, (std::array{0, bare[1]})) << "burst " << a_burst;
            EXPECT_EQ(after, bare) << "burst " << a_burst;
        }
    }
}
