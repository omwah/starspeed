// What the screen of a wide fight shows where a blow struck: a flash and sparks at the place in the
// pack's palette entries, for each weapon and what the blow did, from the cockpit and from a flown
// craft; the marks on the window when the ship's hull is struck, and how they fade; the shake a
// blow gives by its damage; the switch in the settings; and that none of it touches the fight.
#include "cockpit_test_assets.h"
#include "core/rng.h"
#include "games/common/campaign/game_data_files.h"
#include "games/common/combat/fight_effects.h"
#include "games/common/combat/fight_world.h"
#include "games/common/combat/wide/wide_fight.h"
#include "games/common/hooks/game_data.h"
#include "games/common/screens/blow_art.h"
#include "games/common/screens/cockpit_layout.h"
#include "games/common/screens/screens.h"
#include "games/common/ui/ui.h"
#include "render/indexed_renderer.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <gtest/gtest.h>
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
class sentry final : public combat::enemy_species {
public:
    int number() const override { return 2; }
    bool flies_wide() const override { return true; }
    void spawn_encounter(combat::world&, int, int) const override {}
    void think(combat::world&, int, const combat::senses&) const override {}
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
    std::shared_ptr<const screens::blow_art> art; ///< the sprites a look's picture is cut from
    bool pictures = false;                        ///< the looks and the viewport name pictures
    int picture_size = 0; ///< the looks' size when they name a picture (0: drawn as it is)
};

constexpr int strip_colour = 0xD8; ///< frame k of the test's strip is all of colour 0xD8 + k
constexpr int scorch_sprite = 0xDE, crack_sprite = 0xDF;

/// A sheet of the test's sprites: a strip of six frames of 8 x 8 (each all of its own colour),
/// and under it one 8 x 8 scorch and one crack for the window (a half square each, as the two do
/// not cover one another).
std::shared_ptr<const screens::blow_art> test_art(bool loops = false) {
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
                        if (o.picture_size != 0)
                            look.size = std::max(0, o.picture_size);
                    }
                e->viewport.picture = "marks";
            }
            a.effects = e;
        }
        a.sprites = o.art;
        *on = o.switched_on;
        a.hit_effects_on = on;
        screen = std::make_unique<screens::combat_screen>(std::move(a), core::shared_rng(5));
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
            if (other != w)
                EXPECT_EQ(find(pic, win, dealt_hull + other, dealt_hull + other).count, 0)
                    << w << " " << other;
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
         R"({"viewport": {"most_marks": 1}})",
         R"({"viewport": {"damage_per_mark": 20, "most_marks": 1}})",
         R"({"viewport": {"damage_per_mark": 20, "life_frames": 900}})",
         R"({"taken": {"ray": {"shield": {"colours": [175], "life": 5, "picture": "x"}}}})",
         R"({"sheet": "blows", "taken": {"ray": {"shield": {"colours": [175], "life": 5, "picture": "A b"}}}})"}) {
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
