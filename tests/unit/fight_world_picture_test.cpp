// What a fight of the wide world draws, as pictures: the view with the ships in it, the radar, the
// target's bracket, the dust and the sky, from the ship and from the turret, while the ship turns
// and goes. Each picture is checked for what it shows (which side a mark is on, which marks there
// are) and against the same fight in the original games' world, which draws the same radar, the
// same bracket and the same view for ships near the player, so that a change to a sign, a unit or
// an eye moves a picture. The cockpit is the plain test one: its models are one triangle, its
// palette a ramp.
#include "cockpit_test_assets.h"
#include "core/rng.h"
#include "engine/audio/cue_map.h"
#include "engine/audio/sound_driver.h"
#include "formats/original/model.h"
#include "games/builtin_modules.h"
#include "games/common/combat/fight_world.h"
#include "games/common/combat/wide/wide_fight.h"
#include "games/common/combat/world.h"
#include "games/common/present/mesh_painter.h"
#include "games/common/screens/cockpit_instruments.h"
#include "games/common/screens/cockpit_layout.h"
#include "games/common/screens/screens.h"
#include "games/common/screens/wide_marks.h"
#include "games/common/ui/ui.h"
#include "render/indexed_renderer.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <functional>
#include <gtest/gtest.h>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>

namespace {

using namespace starspeed;
using namespace starspeed::games;
using combat::fight_world;

/// The bytes of a catalog with one object: a triangle of 300 units with its own colour 2, facing
/// the player's ship from the other side (its front is toward -y of the model).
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
class sentries final : public combat::enemy_species,
                       public combat::dos_species,
                       public combat::wide_species {
public:
    explicit sentries(std::vector<place> places) : places_(std::move(places)) {}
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
    void think_wide(combat::wide::wide_world&, int, const combat::senses&) const override {}

private:
    std::vector<place> places_;
};

/// The view's window, the radar's field and the bracket's colour in the pictures.
constexpr int bracket_colour = 0xF1;
constexpr int sky_first = 200, sky_last = 204, dust_colour = 210;

/// A cockpit of the wide world on a headless renderer, flown by key presses.
struct flown {
    screens::cockpit_layout layout;
    std::unique_ptr<screens::combat_screen> screen;
    std::unique_ptr<render::indexed_renderer> r;
    content::font font = test::block_font();
    ui::theme theme;
    input::bindings bindings = ui::default_bindings();
    std::unique_ptr<input::input_state> input;
    std::unique_ptr<ui::screen_context> ctx;

    explicit flown(std::vector<place> places, int sky_stars = 300, int dust = 64,
                   int drive_frames = 0, bool is_wide = true, bool models = true,
                   const fight_world& numbers = {}, bool windows = false,
                   std::vector<std::string> window_names = {},
                   const std::function<void(screens::cockpit_layout&)>& change = {},
                   const std::function<void(screens::combat_screen::assets&)>& tweak = {}) {
        layout = screens::original_cockpit_layout();
        if (windows) {
            // (The windows of the tug's cabin: ahead, left, right, astern.)
            layout.window_count = 4;
            const std::array<int, 4> yaws{0, 0xC000, 0x4000, 0x8000};
            for (std::size_t k = 0; k < 4; ++k)
                layout.windows[k].yaw = yaws[k];
            bindings.set("flight.window_next", {"key:v"});
        }
        layout.sky.stars = sky_stars;
        layout.sky.seed = 7;
        layout.sky.colours.count = 5;
        layout.sky.colours.entries = {{sky_first, 201, 202, 203, sky_last}};
        layout.dust.count = dust;
        layout.dust.colours.count = 1;
        layout.dust.colours.entries[0] = dust_colour;
        if (change)
            change(layout);
        auto a = test::cockpit_assets(layout);
        auto catalog = formats::parse_model_catalog(big_triangle());
        EXPECT_TRUE(catalog);
        a.enemy = std::make_shared<formats::model_catalog>(models ? std::move(*catalog)
                                                                  : formats::model_catalog{});
        a.species = std::make_shared<sentries>(std::move(places));
        a.approach = true;
        a.world_numbers = numbers;
        a.window_views = std::move(window_names);
        if (tweak)
            tweak(a);
        if (is_wide)
            a.world_numbers.world = fight_world::kind::wide;
        a.drive_frames = drive_frames;
        auto bracket = std::make_shared<content::image>();
        bracket->width = 9, bracket->height = 9;
        bracket->pixels.assign(81, bracket_colour);
        a.bracket = bracket;
        screen = games::make_cockpit_maker()->make(std::move(a), core::shared_rng(5));
        r = std::make_unique<render::indexed_renderer>(layout.space);
        input = std::make_unique<input::input_state>(bindings);
        ctx = std::make_unique<ui::screen_context>(*r, *input, font, theme);
    }
    /// What the screen asks the sound driver to play (effect numbers, in order) once `listen` is
    /// called.
    struct note_driver final : audio::sound_driver {
        void play(int effect, int) override { heard.push_back(effect); }
        void stop() override {}
        void tick() override {}
        std::vector<int> heard;
    };
    note_driver driver;
    std::unique_ptr<audio::cue_map> cues;
    std::unique_ptr<audio::cue_player> player;
    void listen() {
        cues = std::make_unique<audio::cue_map>(audio::cue_map::parse(R"({"cues": {}})").value());
        player = std::make_unique<audio::cue_player>(*cues, driver);
        ctx->sound = player.get();
    }
    /// Runs `n` frames, drawing each.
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
    /// The world the fight is flown in.
    combat::wide::wide_world& world() {
        return const_cast<combat::wide::wide_world&>(screen->sim().wide()->world_ref());
    }
    content::image picture() { return r->snapshot(); }
};

/// The colour at (x, y) of a picture.
int pixel(const content::image& f, int x, int y) {
    return f.pixels[static_cast<std::size_t>(y) * static_cast<std::size_t>(f.width) +
                    static_cast<std::size_t>(x)];
}

/// A hash of the part of a picture inside `box` (FNV-1a over its pixels, row by row).
std::uint64_t hash_of(const content::image& f, const screens::cockpit_rect& box) {
    std::uint64_t h = 1469598103934665603ull;
    for (int y = box.y; y < box.y + box.h; ++y)
        for (int x = box.x; x < box.x + box.w; ++x)
            h = (h ^ static_cast<std::uint64_t>(pixel(f, x, y))) * 1099511628211ull;
    return h;
}
/// How many pixels of `box` are in colours `first` to `last`, and where their middle is (the sum of
/// x and y over them, divided by the count: -1 when there are none).
struct marks {
    int count = 0;
    int mean_x = -1, mean_y = -1;
};
marks find_marks(const content::image& f, const screens::cockpit_rect& box, int first, int last) {
    marks m;
    long sx = 0, sy = 0;
    for (int y = box.y; y < box.y + box.h; ++y)
        for (int x = box.x; x < box.x + box.w; ++x) {
            const int c = pixel(f, x, y);
            if (c < first || c > last)
                continue;
            ++m.count, sx += x, sy += y;
        }
    if (m.count > 0)
        m.mean_x = static_cast<int>(sx / m.count), m.mean_y = static_cast<int>(sy / m.count);
    return m;
}

} // namespace

namespace {

/// The pixels of `box` where two pictures differ: how many and where their middle is.
marks difference(const content::image& a, const content::image& b,
                 const screens::cockpit_rect& box) {
    marks m;
    long sx = 0, sy = 0;
    for (int y = box.y; y < box.y + box.h; ++y)
        for (int x = box.x; x < box.x + box.w; ++x) {
            if (pixel(a, x, y) == pixel(b, x, y))
                continue;
            ++m.count, sx += x, sy += y;
        }
    if (m.count > 0)
        m.mean_x = static_cast<int>(sx / m.count), m.mean_y = static_cast<int>(sy / m.count);
    return m;
}

constexpr std::array<place, 3> three_places{place{-700, 1400, 0}, place{900, 1800, 0},
                                            place{0, 2200, 600}};

} // namespace

TEST(fight_world_picture, a_ship_is_drawn_and_its_bracket_put_on_it_where_it_is) {
    for (const place p : three_places) {
        flown f({p});
        f.frames(3);
        const auto pic = f.picture();
        const auto& w = f.layout.window;
        const int mid_x = w.x + w.w / 2, mid_y = w.y + w.h / 2;
        const auto ship = find_marks(pic, w, 2, 2);
        const auto bracket = find_marks(pic, w, bracket_colour, bracket_colour);
        ASSERT_GT(ship.count, 100) << p.x << " " << p.z;
        EXPECT_EQ(bracket.count, 81) << "one bracket, whole";
        // The ship is on the side of the view that it is on, and so is the bracket, on the ship.
        if (p.x != 0) {
            EXPECT_EQ(ship.mean_x < mid_x, p.x < 0) << p.x;
        }
        if (p.z != 0) {
            EXPECT_EQ(ship.mean_y < mid_y, p.z > 0) << p.z;
        }
        EXPECT_NEAR(bracket.mean_x, ship.mean_x, 6) << p.x;
        EXPECT_NEAR(bracket.mean_y, ship.mean_y, 6) << p.z;
    }
}

TEST(fight_world_picture, a_wide_fight_draws_what_the_flat_one_does_for_ships_near_the_player) {
    for (const place p : three_places) {
        std::array<content::image, 2> pic;
        for (const bool is_wide : {false, true}) {
            flown f({p}, 300, 64, 0, is_wide);
            f.frames(4);
            pic[is_wide] = f.picture();
        }
        const auto layout = screens::original_cockpit_layout();
        // The radar is the same, and the bracket and the sky where they are; the ship's model,
        // where its corners round off differently, is the same but for a few pixels.
        EXPECT_EQ(hash_of(pic[0], layout.radar), hash_of(pic[1], layout.radar)) << p.x;
        const auto& w = layout.window;
        for (const auto& [first, last] :
             {std::pair{bracket_colour, bracket_colour}, std::pair{sky_first, sky_last},
              std::pair{dust_colour, dust_colour}}) {
            const auto flat = find_marks(pic[0], w, first, last);
            const auto wide = find_marks(pic[1], w, first, last);
            const int slack = first == bracket_colour ? 0 : 3;
            EXPECT_NEAR(flat.count, wide.count, slack * 10) << first << " " << p.x;
            EXPECT_NEAR(flat.mean_x, wide.mean_x, slack) << first << " " << p.x;
            EXPECT_NEAR(flat.mean_y, wide.mean_y, slack) << first << " " << p.x;
        }
        // (Pixels where both pictures show the sky, a star or a speck are left out: the stars and
        // the dust are compared above, by their counts and their middles, since the wide fight
        // places them at the nearest unit of their finer places and the flat one at the
        // original's whole-number places, a few units apart.)
        const auto sky = [](int c) {
            return c == 0 || (c >= sky_first && c <= sky_last) || c == dust_colour;
        };
        int other = 0;
        for (int y = w.y; y < w.y + w.h; ++y)
            for (int x = w.x; x < w.x + w.w; ++x) {
                const int a = pixel(pic[0], x, y), b = pixel(pic[1], x, y);
                other += a != b && !(sky(a) && sky(b));
            }
        EXPECT_LT(other, 100) << p.x;
        EXPECT_GT(difference(pic[0], pic[1], w).count, other) << "the stars are placed apart";
    }
}

TEST(fight_world_picture,
     the_radar_marks_a_ship_on_the_side_it_is_and_leaves_out_one_out_of_range) {
    flown empty({});
    empty.frames(3);
    const auto base = empty.picture();
    const auto& radar = empty.layout.radar;
    const int mid_x = radar.x + radar.w / 2, mid_y = radar.y + radar.h / 2;
    for (const place p : three_places) {
        flown f({p});
        f.frames(3);
        const auto drawn = difference(f.picture(), base, radar);
        ASSERT_GT(drawn.count, 0) << p.x;
        if (p.x != 0) {
            EXPECT_EQ(drawn.mean_x < mid_x, p.x < 0) << p.x;
        }
        EXPECT_LT(drawn.mean_y, mid_y) << "ahead is up the radar";
    }
    // (A ship a million units off is beyond the radar's range: nothing is drawn for it.)
    flown far({place{3000000, 3000000, 0}});
    far.frames(3);
    EXPECT_EQ(difference(far.picture(), base, radar).count, 0);
}

TEST(fight_world_picture, the_radar_is_drawn_from_the_eye_that_looks_the_turret_when_it_does) {
    // A ship ahead and to the right, seen from the turret before and after it is turned, in each
    // world: the radar on the missile's panel is the same picture in both, and moves with the
    // turret.
    std::array<std::array<content::image, 2>, 2> panels_of; // [turned][wide]
    for (const bool is_wide : {false, true}) {
        flown f({place{600, 900, 0}}, 0, 0, 0, is_wide, false);
        f.frames(3);
        f.key("key:space", true);
        f.frames(1);
        f.key("key:space", false);
        ASSERT_EQ(f.screen->sim().viewpoint(), 1);
        f.frames(2);
        panels_of[0][is_wide] = f.picture();
        f.key("key:left", true);
        f.frames(90);
        f.key("key:left", false);
        f.frames(2);
        panels_of[1][is_wide] = f.picture();
    }
    const auto layout = screens::original_cockpit_layout();
    const screens::cockpit_rect panel{layout.missile.radar_x, layout.missile.radar_y,
                                      layout.radar.w, layout.radar.h};
    for (int turned = 0; turned < 2; ++turned)
        EXPECT_EQ(hash_of(panels_of[turned][0], panel), hash_of(panels_of[turned][1], panel))
            << turned;
    EXPECT_NE(hash_of(panels_of[0][1], panel), hash_of(panels_of[1][1], panel))
        << "the turret's own attitude is used";
}

TEST(fight_world_picture, a_beam_that_holds_the_ship_holds_the_stars_too) {
    std::array<int, 2> heading{};
    std::array<std::uint64_t, 2> sky{};
    for (const bool held : {false, true}) {
        flown f({}, 0, 0);
        f.frames(2);
        f.key("key:left", true);
        for (int i = 0; i < 10; ++i) {
            f.world().held = held; // (the beam held it in the frame before)
            f.frames(1);
        }
        f.key("key:left", false);
        heading[held] = f.screen->sim().at(0).heading;
        sky[held] = hash_of(f.picture(), f.layout.window);
    }
    EXPECT_NE(heading[0], 0) << "a free ship turns";
    EXPECT_EQ(heading[1], 0) << "a held one does not";
    EXPECT_NE(sky[0], sky[1]);
}

TEST(fight_world_picture, the_dust_goes_by_as_many_whole_units_as_the_eye_has_gone) {
    flown f({}, 0, 64);
    f.frames(8); // (the dust is at rest with the eye's place from the game's first frames on)
    const auto before = f.screen->ship_dust().specks();
    const auto eye0 = f.world().eye_at(0);
    for (int i = 0; i < 40; ++i) {
        // The ship is put on 3 units and a bit (in fine units) each frame, along its nose and
        // sideways, as a bump or a tow would.
        auto& ship = f.world().bodies[0];
        ship.at.y += 777, ship.at.x -= 301, ship.at.z += 4000;
        ship.previous = ship.at;
        f.frames(1);
    }
    f.frames(12); // (the dust is moved when the game's frames come, a few draws apart)
    const auto after = f.screen->ship_dust().specks();
    const auto eye1 = f.world().eye_at(0);
    ASSERT_EQ(before.size(), after.size());
    constexpr int side = 1024; // (the box is 512 each way)
    const auto same_modulo = [](int a, int b) { return ((a - b) % side + side) % side == 0; };
    // The dust goes by the other way, by the whole units the eye is now from where it was.
    const std::array<int, 3> moved{(eye1.x >> 8) - (eye0.x >> 8), (eye1.y >> 8) - (eye0.y >> 8),
                                   (eye1.z >> 8) - (eye0.z >> 8)};
    EXPECT_GT(moved[1], 100);
    EXPECT_LT(moved[0], -30);
    EXPECT_GT(moved[2], 400);
    for (std::size_t k = 0; k < before.size(); ++k) {
        EXPECT_TRUE(same_modulo(after[k].x - before[k].x, -moved[0])) << k;
        EXPECT_TRUE(same_modulo(after[k].y - before[k].y, -moved[1])) << k;
        EXPECT_TRUE(same_modulo(after[k].z - before[k].z, -moved[2])) << k;
    }
}

TEST(fight_world_picture, the_stars_follow_a_turn_as_they_do_in_the_flat_world) {
    for (const char* turn : {"key:left", "key:right", "key:up", "key:down"}) {
        std::array<std::array<int, 30>, 2> xs{}, ys{};
        for (const bool is_wide : {false, true}) {
            flown f({}, 0, 0, 0, is_wide);
            f.frames(2);
            f.key(turn, true);
            f.frames(3);
            f.key(turn, false);
            f.frames(1);
            for (std::size_t k = 0; k < 30; ++k)
                xs[is_wide][k] = f.screen->stars().x[k], ys[is_wide][k] = f.screen->stars().y[k];
        }
        EXPECT_EQ(xs[0], xs[1]) << turn;
        EXPECT_EQ(ys[0], ys[1]) << turn;
    }
}

namespace {
/// The sideways shift of `b` from `a` that lines the sky's marks up best (the marks of `a` found
/// `shift` pixels over in `b`, most of them), between -30 and 30.
int best_shift(const content::image& a, const content::image& b, const screens::cockpit_rect& box) {
    int best = 0, most = -1;
    for (int shift = -30; shift <= 30; ++shift) {
        int agree = 0;
        for (int y = box.y; y < box.y + box.h; ++y)
            for (int x = box.x + 30; x < box.x + box.w - 30; ++x) {
                const int ca = pixel(a, x, y), cb = pixel(b, x + shift, y);
                agree += ca >= sky_first && ca <= sky_last && ca == cb;
            }
        if (agree > most)
            best = shift, most = agree;
    }
    return best;
}
} // namespace

TEST(fight_world_picture, the_sky_turns_against_the_ship) {
    flown still({}, 60, 0);
    still.frames(3);
    const auto before = still.picture();
    std::array<int, 2> shifted{};
    int at = 0;
    for (const char* turn : {"key:left", "key:right"}) {
        flown f({}, 60, 0);
        f.frames(3);
        f.key(turn, true);
        f.frames(12);
        f.key(turn, false);
        f.frames(1);
        shifted[static_cast<std::size_t>(at++)] = best_shift(before, f.picture(), f.layout.window);
    }
    EXPECT_GT(shifted[0], 0) << "a left turn moves the sky to the right";
    EXPECT_LT(shifted[1], 0) << "a right turn moves it to the left";
}

namespace {

/// The numbers of a game that shakes on a blow: 2 to 10 pixels over 8 frames, a bump sound of 10, a
/// heavy one of 15 above an impulse of a million, and a scrape sound of 11.
fight_world shaking_numbers() {
    fight_world n;
    n.shake_least = 2, n.shake_most = 10, n.shake_frames = 8;
    n.bump_sound = 10, n.heavy_sound = 15, n.heavy_impulse = 1000000, n.scrape_sound = 11;
    n.bump_rest_frames = 30;
    return n;
}

/// What a ship sent at the player's ship did to the picture: how it was moved in each of the frames
/// of the shake, the sounds asked for and a hash of every picture.
struct blow {
    std::vector<std::pair<int, int>> offsets;
    std::vector<int> heard;
    std::vector<std::uint64_t> pictures;
};
blow ram_with(int closing, const fight_world& numbers) {
    flown f({{0, 300, 0}}, 60, 0, 0, true, true, numbers);
    f.listen();
    f.frames(2);
    f.world().bodies[2].drift = {0, -closing, 0};
    blow out;
    bool begun = false;
    const screens::cockpit_rect all{0, 0, f.layout.space.width, f.layout.space.height};
    // (A frame of the fight is four updates; the offset is noted once for each.)
    int last_frame = f.screen->frames();
    for (int i = 0; i < 200; ++i) {
        f.frames(1);
        out.pictures.push_back(hash_of(f.picture(), all));
        if (f.screen->frames() == last_frame)
            continue;
        last_frame = f.screen->frames();
        const auto off = f.screen->impact_shake_offset();
        begun = begun || off.first != 0 || off.second != 0;
        if (begun && (off.first != 0 || off.second != 0))
            out.offsets.push_back(off);
    }
    out.heard = f.driver.heard;
    return out;
}

int largest(const blow& b) {
    int most = 0;
    for (const auto& [x, y] : b.offsets)
        most = std::max({most, std::abs(x), std::abs(y)});
    return most;
}

} // namespace

TEST(fight_world_picture, a_ram_shakes_the_picture_on_both_axes_and_it_ends_within_its_frames) {
    const auto b = ram_with(24000, shaking_numbers());
    ASSERT_FALSE(b.offsets.empty()) << "the ram shook nothing";
    EXPECT_LE(b.offsets.size(), 8u);
    bool x_moved = false, y_moved = false;
    for (const auto& [x, y] : b.offsets)
        x_moved = x_moved || x != 0, y_moved = y_moved || y != 0;
    EXPECT_TRUE(x_moved);
    EXPECT_TRUE(y_moved);
    EXPECT_GE(largest(b), 6) << "a hard ram is near the most";
    EXPECT_LE(largest(b), 10);
    // It dies away: the last offset is smaller than the first.
    EXPECT_LT(std::abs(b.offsets.back().first) + std::abs(b.offsets.back().second),
              std::abs(b.offsets.front().first) + std::abs(b.offsets.front().second));
}

TEST(fight_world_picture, a_glance_shakes_less_than_a_ram) {
    const auto ram = ram_with(24000, shaking_numbers());
    const auto glance = ram_with(9000, shaking_numbers());
    ASSERT_FALSE(glance.offsets.empty());
    EXPECT_LT(largest(glance), largest(ram));
    EXPECT_GE(largest(glance), 1);
}

TEST(fight_world_picture, the_shaken_picture_differs_from_the_still_one_and_comes_back) {
    const auto b = ram_with(24000, shaking_numbers());
    ASSERT_FALSE(b.pictures.empty());
    // Once the shake is over the last pictures are the same one again, as nothing else moves.
    EXPECT_EQ(b.pictures[b.pictures.size() - 1], b.pictures[b.pictures.size() - 2]);
    EXPECT_NE(std::set<std::uint64_t>(b.pictures.begin(), b.pictures.end()).size(), 1u);
}

TEST(fight_world_picture, a_blow_shakes_by_the_same_pictures_every_time) {
    const auto a = ram_with(24000, shaking_numbers());
    const auto b = ram_with(24000, shaking_numbers());
    EXPECT_EQ(a.pictures, b.pictures);
    EXPECT_EQ(a.offsets, b.offsets);
    EXPECT_EQ(a.heard, b.heard);
}

TEST(fight_world_picture, no_shake_frames_leave_the_picture_still) {
    auto n = shaking_numbers();
    n.shake_frames = 0;
    EXPECT_TRUE(ram_with(24000, n).offsets.empty());
}

TEST(fight_world_picture, a_hard_ram_sounds_the_heavy_sound_and_a_light_one_the_bump_sound) {
    const auto hard = ram_with(24000, shaking_numbers());
    const auto light = ram_with(3000, shaking_numbers());
    EXPECT_NE(std::find(hard.heard.begin(), hard.heard.end(), 15), hard.heard.end());
    EXPECT_EQ(std::find(hard.heard.begin(), hard.heard.end(), 10), hard.heard.end());
    EXPECT_NE(std::find(light.heard.begin(), light.heard.end(), 10), light.heard.end());
    EXPECT_EQ(std::find(light.heard.begin(), light.heard.end(), 15), light.heard.end());
}

TEST(fight_world_picture, a_sound_of_minus_one_says_nothing) {
    auto n = shaking_numbers();
    n.bump_sound = -1, n.heavy_sound = -1, n.scrape_sound = -1;
    for (const int closing : {24000, 3000}) {
        const auto b = ram_with(closing, n);
        for (const int s : b.heard)
            EXPECT_TRUE(s != 10 && s != 15 && s != 11) << s;
    }
}

TEST(fight_world_picture, a_scrape_sounds_at_most_every_eight_frames) {
    // The fight is told of a hull rubbing along the player's ship at every update for many frames
    // (a real scrape is over too soon to count), the way the world tells it.
    flown f({}, 60, 0, 0, true, true, shaking_numbers());
    f.listen();
    f.frames(2);
    std::vector<int> frames_of_sound;
    for (int i = 0; i < 400; ++i) {
        f.world().events.push_back({combat::event::kind::impact, 0x100});
        const auto before = f.driver.heard.size();
        f.frames(1);
        for (auto k = before; k < f.driver.heard.size(); ++k)
            if (f.driver.heard[k] == 11)
                frames_of_sound.push_back(f.screen->frames());
    }
    ASSERT_GE(frames_of_sound.size(), 5u) << "a long scrape sounds more than once";
    for (std::size_t k = 1; k < frames_of_sound.size(); ++k)
        EXPECT_GE(frames_of_sound[k] - frames_of_sound[k - 1], 8);
    EXPECT_TRUE(f.screen->impact_shake_offset() == std::make_pair(0, 0))
        << "a scrape alone does not shake the picture";
}

namespace {
/// Runs the screen until one more frame of the fight has been run.
void one_frame(flown& f) {
    const int before = f.screen->frames();
    for (int i = 0; i < 8 && f.screen->frames() == before; ++i)
        f.frames(1);
}

/// Tells the screen of a blow as the world does: an `impact` event of `bits`, and the blow with
/// the side it came from (x right, z up, in the struck ship's own axes).
void blow_from(flown& f, int bits, int x, int z, int closing = 500) {
    f.world().events.push_back({combat::event::kind::impact, bits});
    combat::impact b;
    b.object = 0, b.other = 2, b.strength = closing;
    b.direction = {x, 0, z};
    f.world().impacts.push_back(b);
}
} // namespace

TEST(fight_world_picture, a_ship_pushing_on_a_hull_shakes_once_in_a_window_and_the_pattern_moves) {
    // The ship is driven into the other every frame (above the closing that costs nothing): the
    // world tells of a bump at each frame and announces the first of each window only.
    flown f({{0, 300, 0}}, 60, 0, 0, true, true, shaking_numbers());
    f.frames(2);
    std::vector<std::pair<int, int>> offsets;
    int last_frame = f.screen->frames();
    for (int i = 0; i < 200 && offsets.size() < 40; ++i) {
        f.world().bodies[2].drift = {0, -9000, 0};
        f.frames(1);
        if (f.screen->frames() == last_frame)
            continue;
        last_frame = f.screen->frames();
        offsets.push_back(f.screen->impact_shake_offset());
    }
    ASSERT_GE(f.world().bumps, 10) << "the push goes on touching";
    int starts = 0, longest_still = 0, run = 0;
    bool was_moved = false, returned = false;
    for (std::size_t k = 0; k < offsets.size(); ++k) {
        const bool moved = offsets[k] != std::make_pair(0, 0);
        starts += moved && !was_moved;
        returned = returned || (was_moved && !moved);
        run = k > 0 && moved && offsets[k] == offsets[k - 1] ? run + 1 : 0;
        longest_still = std::max(longest_still, run);
        was_moved = moved;
    }
    EXPECT_GE(starts, 1) << "the first bump shakes";
    EXPECT_LE(starts, 2) << "a shake for each rest window, not for each frame";
    EXPECT_TRUE(returned) << "the picture is back in its place between the shakes";
    EXPECT_EQ(longest_still, 0) << "the picture never sits at one offset: the pattern moves on";
    std::set<std::pair<int, int>> distinct(offsets.begin(), offsets.end());
    EXPECT_GE(distinct.size(), 4u);
}

TEST(fight_world_picture, a_weaker_announced_blow_does_not_cut_a_harder_shake_short) {
    flown f({}, 60, 0, 0, true, true, shaking_numbers());
    f.frames(2);
    blow_from(f, 255 | 0x400, 0, 0);
    one_frame(f);
    blow_from(f, 10 | 0x400, 0, 0, 500); // the weakest shake: 2 pixels, the hardest 10
    int most = 0;
    for (int i = 0; i < 3; ++i) {
        one_frame(f);
        const auto [x, y] = f.screen->impact_shake_offset();
        most = std::max({most, std::abs(x), std::abs(y)});
    }
    EXPECT_GE(most, 4) << "the harder shake goes on at its own size";
}

TEST(fight_world_picture, a_bump_the_world_did_not_announce_or_a_slow_one_does_not_shake) {
    flown f({}, 60, 0, 0, true, true, shaking_numbers());
    f.frames(2);
    blow_from(f, 200, 0, 0); // not announced
    one_frame(f);
    EXPECT_TRUE(f.screen->impact_shake_offset() == std::make_pair(0, 0));
    blow_from(f, 200 | 0x400, 0, 0, 100); // announced, closing under the floor of 220
    one_frame(f);
    EXPECT_TRUE(f.screen->impact_shake_offset() == std::make_pair(0, 0));
    blow_from(f, 200 | 0x400, 0, 0, 300);
    one_frame(f);
    EXPECT_TRUE(f.screen->impact_shake_offset() != std::make_pair(0, 0));
}

TEST(fight_world_picture, the_first_jolt_goes_away_from_the_blow) {
    // A blow from the right throws the view to the left, one from the left to the right; one from
    // above throws it down, one from below up.
    for (const int side : {1, -1}) {
        flown f({}, 60, 0, 0, true, true, shaking_numbers());
        f.frames(2);
        blow_from(f, 255 | 0x400, side * 100, 0);
        one_frame(f);
        const auto [x, y] = f.screen->impact_shake_offset();
        EXPECT_EQ(x < 0, side > 0) << side;
        EXPECT_NE(x, 0);
        EXPECT_NE(y, 0);
    }
    for (const int side : {1, -1}) {
        flown f({}, 60, 0, 0, true, true, shaking_numbers());
        f.frames(2);
        blow_from(f, 255 | 0x400, 0, side * 100);
        one_frame(f);
        const auto [x, y] = f.screen->impact_shake_offset();
        EXPECT_EQ(y > 0, side > 0) << side;
    }
}

TEST(fight_world_picture, a_beam_hit_in_the_frame_of_a_ram_shakes_once_by_the_larger) {
    flown g({}, 60, 0, 0, true, true, shaking_numbers());
    g.frames(2);
    blow_from(g, 255 | 0x400 | 0x200, 100, 0);
    g.world().events.push_back({combat::event::kind::player_hit, 20}); // (the ram's own cost)
    g.world().events.push_back({combat::event::kind::rammed, 0});
    g.world().events.push_back({combat::event::kind::systems_hit, 3}); // (a beam's hit)
    one_frame(g);
    int largest = 0;
    for (int i = 0; i < 4; ++i) {
        const auto [x, y] = g.screen->impact_shake_offset();
        largest = std::max({largest, std::abs(x), std::abs(y)});
        one_frame(g);
    }
    EXPECT_GE(largest, 6) << "the ram's size, not the lightest";
}

TEST(fight_world_picture, a_hit_on_the_ship_shakes_the_view_from_its_turret_too) {
    auto n = shaking_numbers();
    n.hit_effects = 1, n.hit_shake = 100;
    for (const int viewpoint : {0, 1}) {
        flown f({}, 60, 0, 0, true, true, n);
        f.frames(2);
        f.world().viewpoint = viewpoint;
        combat::strike hit;
        hit.how = combat::strike::weapon::beam, hit.what = combat::strike::result::hull;
        hit.victim = 0, hit.damage = 80, hit.ours = true;
        f.world().strikes.push_back(hit);
        one_frame(f);
        int most = 0;
        for (int i = 0; i < 4; ++i) {
            const auto [x, y] = f.screen->impact_shake_offset();
            most = std::max({most, std::abs(x), std::abs(y)});
            one_frame(f);
        }
        EXPECT_GT(most, 0) << "viewpoint " << viewpoint;
    }
}

namespace {
/// A hash of the whole picture after one frame in which the fight is told of a ram (or not), with
/// the view from `viewpoint`.
std::uint64_t picture_after(bool rammed, int viewpoint) {
    flown f({}, 60, 0, 0, true, true, shaking_numbers());
    f.frames(2);
    f.world().viewpoint = viewpoint;
    if (rammed)
        f.world().events.push_back({combat::event::kind::rammed, 0});
    one_frame(f);
    f.frames(1);
    const screens::cockpit_rect all{0, 0, f.layout.space.width, f.layout.space.height};
    return hash_of(f.picture(), all);
}
} // namespace

TEST(fight_world_picture, a_ram_on_the_ship_seen_from_the_craft_shakes_the_rows_as_it_always_did) {
    EXPECT_NE(picture_after(true, 2), picture_after(false, 2));
}

namespace {
/// Looks out of the next window of a flown cockpit that has the four, `n` times over (a press of
/// the key for each).
void look_out_of_next(flown& f, int n) {
    for (int k = 0; k < n; ++k) {
        f.key("key:v", true);
        f.frames(1);
        f.key("key:v", false);
        f.frames(1);
    }
}

/// Runs `n` frames of the fight (each is several updates).
void fight_frames(flown& f, int n) {
    for (int k = 0; k < n; ++k)
        one_frame(f);
}

const std::vector<std::string> window_names{"Looking ahead.", "Looking left.", "Looking right.",
                                            "Looking astern."};
} // namespace

TEST(fight_world_picture, a_blow_shakes_the_view_by_the_side_of_the_view_it_comes_from) {
    // A blow from the ship's right throws the view to the left out of the window that looks ahead,
    // and to the right out of the one that looks astern (the ship's right is its left).
    struct row {
        int presses, side;
        bool thrown_left;
    };
    for (const auto& [presses, side, thrown_left] :
         {row{1, 1, true}, row{1, -1, false}, row{4, 1, false}, row{4, -1, true}}) {
        flown f({}, 60, 0, 0, true, true, shaking_numbers(), true);
        f.frames(2);
        look_out_of_next(f, presses);
        blow_from(f, 255 | 0x400, side * 100, 0);
        one_frame(f);
        const auto [x, y] = f.screen->impact_shake_offset();
        EXPECT_NE(x, 0);
        EXPECT_EQ(x < 0, thrown_left) << presses << " presses, a blow from " << side;
    }
    // Out of the window that looks to the ship's right, the ship's nose is the view's left: a blow
    // from ahead is thrown to the view's right, and one from astern to its left.
    for (const auto& [ahead, thrown_left] : {std::pair{1, false}, std::pair{-1, true}}) {
        flown f({}, 60, 0, 0, true, true, shaking_numbers(), true);
        f.frames(2);
        look_out_of_next(f, 3);
        blow_from(f, 255 | 0x400, 0, 0);
        f.world().impacts.back().direction = {0, ahead * 100, 0};
        one_frame(f);
        EXPECT_EQ(f.screen->impact_shake_offset().first < 0, thrown_left) << ahead;
    }
}

TEST(fight_world_picture, the_view_says_which_window_it_is_at_for_a_second_and_a_half) {
    flown f({}, 60, 0, 0, true, true, {}, true, window_names);
    f.frames(2);
    EXPECT_TRUE(f.screen->message_line().empty()) << "nothing is said before the key is pressed";
    for (int n = 0; n < 5; ++n) {
        look_out_of_next(f, 1);
        EXPECT_EQ(f.screen->message_line(), window_names[static_cast<std::size_t>(n % 4)]) << n;
        fight_frames(f, 14);
        EXPECT_EQ(f.screen->message_line(), window_names[static_cast<std::size_t>(n % 4)])
            << "still up after a second";
        fight_frames(f, 10);
        EXPECT_TRUE(f.screen->message_line().empty()) << "gone after a second and a half";
    }
}

TEST(fight_world_picture, the_window_name_goes_back_to_the_line_that_was_up) {
    flown f({}, 60, 0, 0, true, true, {}, true, window_names);
    f.frames(2);
    f.screen->say("Detail high.");
    look_out_of_next(f, 1);
    EXPECT_EQ(f.screen->message_line(), "Looking ahead.");
    fight_frames(f, 30);
    EXPECT_EQ(f.screen->message_line(), "Detail high.") << "the line that was up is back";
}

TEST(fight_world_picture, a_warning_of_a_fleet_near_is_not_covered_by_a_window_name) {
    // (The warning is given in the drive, where the view's window is not changed: the line goes
    // on saying it whichever key is pressed, and no name is put over it.)
    flown f({}, 60, 0, 900, true, true, {}, true, window_names);
    f.frames(2);
    screens::combat_screen::warning_plan plan;
    plan.engage_at = -1;
    plan.species = 3;
    plan.level = 1;
    f.screen->warn("Ships near.", std::move(plan));
    ASSERT_TRUE(f.screen->warning());
    EXPECT_EQ(f.screen->message_line(), "Ships near.");
    look_out_of_next(f, 2);
    EXPECT_TRUE(f.screen->warning());
    for (const auto& name : window_names)
        EXPECT_NE(f.screen->message_line(), name) << "no window's name is put over the warning";
}

TEST(fight_world_picture, a_cockpit_without_words_for_its_windows_says_nothing_of_them) {
    flown f({}, 60, 0, 0, true, true, {}, true);
    f.frames(2);
    look_out_of_next(f, 2);
    EXPECT_TRUE(f.screen->message_line().empty());
}

// ---- the mark on the chosen target ------------------------------------------------------------

namespace {

constexpr int mark_colour = 0xE5, own_sight_colour = 0xE6;

/// A cockpit whose layout puts the target mark on, with windows ahead, left, right and astern.
flown marked(std::vector<place> places, bool square = false, bool on = true) {
    return flown(std::move(places), 0, 0, 0, true, true, {}, true, {},
                 [=](screens::cockpit_layout& l) {
                     l.sight_colour = own_sight_colour;
                     l.square_models = square;
                     l.target_mark.shown = on;
                     l.target_mark.colour = mark_colour;
                     l.target_mark.least = 8;
                     l.target_mark.arrow = 8;
                 });
}

/// The middle of the view, as the meshes have it.
std::pair<int, int> middle_of(const flown& f) {
    const auto& w = f.layout.window;
    return {w.x + (w.w - 1) / 2, w.y + (w.h - 1) / 2};
}

/// The mark's pixels in the view.
marks mark_in_view(const flown& f, const content::image& pic) {
    return find_marks(pic, f.layout.window, mark_colour, mark_colour);
}

/// Whether the lance's range box (the sight's, which blinks) shows in any of the next frames.
bool range_box_shows(flown& f) {
    const auto& w = f.layout.window;
    const int mx = w.x + (w.w + 1) / 2, my = w.y + (w.h + 1) / 2;
    bool seen = false;
    for (int i = 0; i < 40; ++i) {
        f.frames(1);
        seen = seen || pixel(f.picture(), mx - 11, my - 11) == own_sight_colour;
    }
    return seen;
}

void press_once(flown& f, const char* code) {
    f.key(code, true);
    f.frames(1);
    f.key(code, false);
    f.frames(20);
}

} // namespace

TEST(fight_target_mark, a_far_target_has_the_mark_round_it_and_no_range_box) {
    auto f = marked({place{4000, 20000, 0}});
    f.frames(3);
    ASSERT_EQ(f.screen->target(), 2);
    const auto m = mark_in_view(f, f.picture());
    const auto [mx, my] = middle_of(f);
    ASSERT_GT(m.count, 0);
    EXPECT_NEAR(m.mean_x, mx + 4000 * 128 / 20000, 2);
    EXPECT_NEAR(m.mean_y, my, 2);
    // (Four corners at the least size: the sides' middles are open, so the ship is not covered.)
    EXPECT_NE(pixel(f.picture(), mx + 4000 * 128 / 20000, my - 8), mark_colour);
    EXPECT_FALSE(range_box_shows(f));
}

TEST(fight_target_mark, the_range_box_is_the_nearer_ships_and_the_mark_stays_on_the_target) {
    // The target is the first ship; another is nearer, dead ahead.
    auto f = marked({place{900, 1800, 0}, place{0, 700, 0}});
    f.frames(3);
    ASSERT_EQ(f.screen->target(), 2);
    const auto [mx, my] = middle_of(f);
    auto m = mark_in_view(f, f.picture());
    EXPECT_NEAR(m.mean_x, mx + 900 * 128 / 1800, 2);
    EXPECT_NEAR(m.mean_y, my, 2);
    EXPECT_TRUE(range_box_shows(f));
    // The next target is the nearer one: the mark goes to it, round the box.
    press_once(f, "key:t");
    ASSERT_EQ(f.screen->target(), 3);
    m = mark_in_view(f, f.picture());
    EXPECT_NEAR(m.mean_x, mx, 2);
    EXPECT_NEAR(m.mean_y, my, 2);
    EXPECT_TRUE(range_box_shows(f)) << "both show on the one ship";
    EXPECT_GT(mark_in_view(f, f.picture()).count, 0);
}

namespace {

/// The distance from the view's middle to the inner side of the mark's corners about a target dead
/// ahead whose radius is `radius` at `depth` units: the mark's outermost pixel across, less the
/// corners' second unit.
int half_of(int radius, int depth) {
    auto f = marked({place{0, depth, 0}});
    f.world().bodies[2].radius = radius;
    f.frames(3);
    const auto pic = f.picture();
    const auto [mx, my] = middle_of(f);
    const auto& w = f.layout.window;
    int furthest = -1;
    for (int y = w.y; y < w.y + w.h; ++y)
        for (int x = w.x; x < w.x + w.w; ++x)
            if (pixel(pic, x, y) == mark_colour)
                furthest = std::max({furthest, std::abs(x - mx), std::abs(y - my)});
    return furthest - 1;
}

} // namespace

TEST(fight_target_mark, it_is_least_for_a_far_ship_follows_the_ship_as_seen_and_stops_at_most) {
    // (`least` is 8 here, `padding` 5 and `most` 26; a radius shows as radius * 128 / depth.)
    EXPECT_EQ(half_of(40, 20000), 8);
    EXPECT_EQ(half_of(40, 640), 8 + 5);  // (shows 8)
    EXPECT_EQ(half_of(40, 320), 16 + 5); // (shows 16)
    EXPECT_EQ(half_of(40, 100), 26);     // (shows 51)
    EXPECT_EQ(half_of(200, 100), 26);    // (shows 256: more than the view)
}

TEST(fight_target_mark, each_arm_of_a_corner_reaches_the_stroke_back_from_it) {
    for (const int stroke : {3, 7}) {
        auto f = flown({place{0, 100, 0}}, 0, 0, 0, true, true, {}, true, {},
                       [=](screens::cockpit_layout& l) {
                           l.target_mark = {true, mark_colour, 8, 8, 30, stroke, 5};
                       });
        f.frames(3);
        const auto pic = f.picture();
        const auto [mx, my] = middle_of(f);
        // The inner line of the top left corner: along its top and down its side.
        for (int back = 0; back <= 12; ++back) {
            EXPECT_EQ(pixel(pic, mx - 30 + back, my - 30) == mark_colour, back <= stroke) << back;
            EXPECT_EQ(pixel(pic, mx - 30, my - 30 + back) == mark_colour, back <= stroke) << back;
        }
    }
}

TEST(fight_target_mark, the_sights_box_is_whole_and_apart_from_the_mark_on_one_ship) {
    // Dead ahead at several distances, with the Long Ebb's sizes, and then a little aside and up,
    // where a corner crosses the box.
    for (const place p :
         {place{0, 100, 0}, place{0, 320, 0}, place{0, 900, 0}, place{75, 900, 45}}) {
        auto f = flown({p}, 0, 0, 0, true, true, {}, true, {}, [](screens::cockpit_layout& l) {
            l.sight_colour = own_sight_colour;
            l.target_mark.shown = true;
            l.target_mark.colour = mark_colour;
        });
        f.frames(3);
        ASSERT_TRUE(range_box_shows(f)) << p.y;
        const auto& w = f.layout.window;
        const int mx = w.x + (w.w + 1) / 2, my = w.y + (w.h + 1) / 2;
        content::image pic = f.picture();
        for (int i = 0; i < 4 && pixel(pic, mx - 11, my - 11) != own_sight_colour; ++i) {
            f.frames(1);
            pic = f.picture();
        }
        for (int k = -11; k <= 9; ++k) {
            EXPECT_EQ(pixel(pic, mx + k, my - 11), own_sight_colour) << p.x << " " << p.y;
            EXPECT_EQ(pixel(pic, mx + k, my + 9), own_sight_colour) << p.x << " " << p.y;
            EXPECT_EQ(pixel(pic, mx - 11, my + k), own_sight_colour) << p.x << " " << p.y;
            EXPECT_EQ(pixel(pic, mx + 9, my + k), own_sight_colour) << p.x << " " << p.y;
        }
        int touching = 0, red = 0; // (of the mark: all, and inside the box's square)
        for (int y = w.y; y < w.y + w.h; ++y)
            for (int x = w.x; x < w.x + w.w; ++x)
                if (pixel(pic, x, y) == mark_colour) {
                    ++red;
                    touching += x >= mx - 11 && x <= mx + 9 && y >= my - 11 && y <= my + 9;
                }
        EXPECT_GT(red, 20) << p.x << " " << p.y;
        if (p.x == 0) {
            EXPECT_EQ(touching, 0) << p.y;
        } else {
            EXPECT_GT(touching, 0) << "the corner does cross it";
        }
    }
}

TEST(fight_target_mark, it_is_about_the_middle_of_what_is_seen_and_not_the_models_own) {
    const screens::cockpit_layout::target_mark_style style{true, 1, 16, 14, 26, 5, 5};
    const int width = 832, height = 330, cx = 415, cy = 164;
    // A target whose own middle is dead ahead and whose hull is seen reaching to the left of it.
    const games::flight::camera_point ahead{0, 0, std::int64_t{1000} << 16};
    const auto at = [&](std::optional<games::present::seen_extent> drawn,
                        const games::flight::camera_point& seen) {
        return screens::place_target_mark(seen, 100, drawn, width, height, 832, true, style);
    };
    auto m = at(games::present::seen_extent{cx - 40, cy + 12, 15, 6}, ahead);
    EXPECT_TRUE(m.in_view);
    EXPECT_EQ(m.x, cx - 40);
    EXPECT_EQ(m.y, cy + 12);
    EXPECT_EQ(m.half, 20); // (the larger half size and the padding)
    EXPECT_EQ(m.stroke, 5);
    EXPECT_EQ(at(games::present::seen_extent{cx, cy, 2, 1}, ahead).half, 16);
    EXPECT_EQ(at(games::present::seen_extent{cx, cy, 900, 100}, ahead).half, 26);
    // The middle of what is seen is out of the view, the model's own is not: the arrow, that way.
    m = at(games::present::seen_extent{-300, cy, 500, 100}, ahead);
    EXPECT_FALSE(m.in_view);
    EXPECT_EQ(m.way_x, -1024);
    EXPECT_EQ(m.way_y, 0);
    // And the other way about: the corners, where what is seen is.
    const games::flight::camera_point aside{std::int64_t{900} << 16, 0, std::int64_t{1000} << 16};
    m = at(games::present::seen_extent{width - 20, cy, 300, 100}, aside);
    EXPECT_TRUE(m.in_view);
    EXPECT_EQ(m.x, width - 20);
}

TEST(fight_target_mark, a_meshs_extent_is_the_box_round_it_as_it_is_placed) {
    // A triangle that reaches three times as far to the right of its model's middle as to the left,
    // and only above it.
    games::present::mesh_model model;
    games::present::mesh_model::part part;
    part.points.resize(3);
    part.points[0].x = -100, part.points[1].x = 300, part.points[2].x = 100, part.points[2].y = 200;
    part.indices = {0, 1, 2};
    model.parts.push_back(part);
    games::present::mesh_placement place;
    place.axes = {{{1, 0, 0}, {0, -1, 0}, {0, 0, 1}}}; // (the model's up is the picture's up)
    place.centre = {0, 0, 131072};
    place.centre_x = 400, place.centre_y = 200;
    place.focal = 1 << 17;
    const auto seen = games::present::mesh_extent(model, place);
    ASSERT_TRUE(seen);
    EXPECT_EQ(seen->x, 500);
    EXPECT_EQ(seen->y, 100);
    EXPECT_EQ(seen->half_w, 200);
    EXPECT_EQ(seen->half_h, 100);
    place.centre = {0, 0, -131072}; // (behind the eye)
    EXPECT_FALSE(games::present::mesh_extent(model, place));
}

TEST(fight_target_mark, a_target_out_of_the_view_has_an_arrow_at_the_edge_toward_it) {
    struct way {
        place at;
        int x, y; ///< the edge the arrow is at: -1, 0 (the middle) or 1
    };
    const std::array<way, 7> ways{{{{5000, 1000, 0}, 1, 0},
                                   {{-5000, 1000, 0}, -1, 0},
                                   {{0, 1000, 5000}, 0, -1},
                                   {{0, 1000, -5000}, 0, 1},
                                   {{1500, -3000, 0}, 1, 0},
                                   {{-1500, -3000, 0}, -1, 0},
                                   {{0, -3000, 0}, 1, 0}}}; // (dead astern: turn right)
    for (const auto& way : ways) {
        auto f = marked({way.at});
        f.frames(3);
        const auto m = mark_in_view(f, f.picture());
        const auto& w = f.layout.window;
        const auto [mx, my] = middle_of(f);
        const auto where = std::to_string(way.at.x) + " " + std::to_string(way.at.y) + " " +
                           std::to_string(way.at.z);
        ASSERT_GT(m.count, 10) << where;
        if (way.x != 0) {
            EXPECT_NEAR(m.mean_x, way.x > 0 ? w.x + w.w - 8 : w.x + 8, 6) << where;
            EXPECT_NEAR(m.mean_y, my, 3) << where;
        } else {
            EXPECT_NEAR(m.mean_y, way.y > 0 ? w.y + w.h - 8 : w.y + 8, 6) << where;
            EXPECT_NEAR(m.mean_x, mx, 3) << where;
        }
    }
}

TEST(fight_target_mark, each_window_has_the_mark_where_the_target_is_in_its_view) {
    // (V looks ahead, left, right and astern in turn.)
    auto right = marked({place{3000, 0, 0}});
    auto astern = marked({place{0, -3000, 0}});
    auto left = marked({place{-3000, 0, 0}});
    right.frames(3), astern.frames(3), left.frames(3);
    const auto [mx, my] = middle_of(right);
    const auto at_middle = [&, mx = mx, my = my](flown& f, int window) {
        const auto m = mark_in_view(f, f.picture());
        EXPECT_NEAR(m.mean_x, mx, 3) << "window " << window;
        EXPECT_NEAR(m.mean_y, my, 3) << "window " << window;
    };
    for (int i = 0; i < 2; ++i)
        press_once(right, "key:v"), press_once(left, "key:v");
    // The left window: the left ship in the middle; the right one behind it, an arrow.
    at_middle(left, 2);
    EXPECT_GT(std::abs(mark_in_view(right, right.picture()).mean_x - mx), 90);
    press_once(right, "key:v");
    at_middle(right, 3);
    for (int i = 0; i < 4; ++i)
        press_once(astern, "key:v");
    at_middle(astern, 4);
}

TEST(fight_target_mark, on_square_pixels_the_mark_is_on_the_ship_that_is_drawn) {
    for (const bool square : {false, true}) {
        auto f = marked({place{300, 1500, 180}}, square);
        f.frames(3);
        const auto pic = f.picture();
        const auto ship = find_marks(pic, f.layout.window, 2, 2);
        const auto m = mark_in_view(f, pic);
        ASSERT_GT(ship.count, 50);
        EXPECT_NEAR(m.mean_x, ship.mean_x, 2) << square;
        EXPECT_NEAR(m.mean_y, ship.mean_y, 2) << square;
    }
}

TEST(fight_target_mark, the_radar_boxes_the_target_in_the_marks_colour_at_the_rim_when_far) {
    for (const int depth : {1500, 3000000}) {
        auto on = marked({place{depth / 3, depth, 0}});
        auto off = marked({place{depth / 3, depth, 0}}, false, false);
        on.frames(3), off.frames(3);
        const auto with = on.picture(), without = off.picture();
        // (The test cockpit's panel has every colour: only what the mark changed is counted.)
        const auto& field = on.layout.radar;
        int count = 0, sum = 0;
        for (int y = field.y; y < field.y + field.h; ++y)
            for (int x = field.x; x < field.x + field.w; ++x)
                if (pixel(with, x, y) == mark_colour && pixel(without, x, y) != mark_colour)
                    ++count, sum += x;
        ASSERT_GT(count, 8) << depth;
        EXPECT_GT(sum / count, field.x + field.w / 2) << depth;
    }
}

TEST(fight_target_mark, without_it_in_the_layout_nothing_of_it_is_drawn) {
    for (const place p : {place{0, 2000, 0}, place{5000, 1000, 0}}) {
        // A mark that is not shown is no mark: the same picture as a layout that never had one.
        auto off = marked({p}, false, false);
        auto none = flown({p}, 0, 0, 0, true, true, {}, true, {},
                          [](screens::cockpit_layout& l) { l.sight_colour = own_sight_colour; });
        off.frames(3), none.frames(3);
        const auto pic = off.picture();
        EXPECT_EQ(pic.pixels, none.picture().pixels) << p.x;
        const auto bracket = find_marks(pic, off.layout.window, bracket_colour, bracket_colour);
        EXPECT_EQ(bracket.count > 0, p.x == 0) << "the bracket's picture, as before";
        // With it, the bracket's picture is not drawn.
        auto on = marked({p});
        on.frames(3);
        EXPECT_EQ(find_marks(on.picture(), on.layout.window, bracket_colour, bracket_colour).count,
                  0);
    }
}

TEST(fight_target_mark, nothing_of_it_is_drawn_over_the_panel_round_the_view) {
    // Ships just inside each edge of the view, whose corners would reach past it.
    for (const place p : {place{990, 1000, 0}, place{-990, 1000, 0}, place{0, 1000, 530},
                          place{0, 1000, -530}, place{0, 100, 0}}) {
        auto on = marked({p});
        auto off = marked({p}, false, false);
        on.world().bodies[2].radius = off.world().bodies[2].radius = 200;
        on.frames(3), off.frames(3);
        const auto with = on.picture(), without = off.picture();
        const auto& w = on.layout.window;
        const auto& radar = on.layout.radar;
        const auto in = [](const screens::cockpit_rect& r, int x, int y) {
            return x >= r.x && x < r.x + r.w && y >= r.y && y < r.y + r.h;
        };
        int outside = 0, inside = 0;
        for (int y = 0; y < with.height; ++y)
            for (int x = 0; x < with.width; ++x) {
                if (pixel(with, x, y) != mark_colour || pixel(without, x, y) == mark_colour)
                    continue;
                inside += in(w, x, y);
                outside += !in(w, x, y) && !in(radar, x, y);
            }
        EXPECT_EQ(outside, 0) << p.x << " " << p.z;
        EXPECT_GT(inside, 0) << p.x << " " << p.z;
    }
}

// ---- The label that names the view ----

namespace {

/// A cockpit with the four windows (ahead, left, right, astern), no dust and no ships, whose game
/// has the view label (unless `in_the_game` is false) and where the player has it `is_on`.
struct labelled {
    std::shared_ptr<bool> on;
    flown f;
    explicit labelled(bool is_on = true,
                      const std::function<void(screens::cockpit_layout&)>& change = {},
                      const screens::view_label_words& words = {}, bool in_the_game = true)
        : on(std::make_shared<bool>(is_on)),
          f({}, 0, 0, 0, true, false, {}, true, {},
            [&](screens::cockpit_layout& l) {
                l.stars = 1;
                if (change)
                    change(l);
            },
            [&](screens::combat_screen::assets& a) {
                // (A grey ramp: entry i is grey i, so a darker colour is a lower entry.)
                for (int i = 0; i < 256; ++i)
                    a.player.palette.colors[static_cast<std::size_t>(i)] = {
                        static_cast<std::uint8_t>(i), static_cast<std::uint8_t>(i),
                        static_cast<std::uint8_t>(i)};
                a.enemy_palette = a.player.palette;
                a.view_words = words;
                if (in_the_game)
                    a.view_label_on = on;
            }) {
        f.frames(3);
    }
};

/// How many pixels of `box` are in colour `c`, and the box they stand in.
struct ink {
    int count = 0, x = 1 << 20, y = 1 << 20, right = -1, bottom = -1;
};
ink ink_of(const content::image& pic, const screens::cockpit_rect& box, int c) {
    ink k;
    for (int y = box.y; y < box.y + box.h; ++y)
        for (int x = box.x; x < box.x + box.w; ++x)
            if (pixel(pic, x, y) == c) {
                ++k.count, k.x = std::min(k.x, x), k.y = std::min(k.y, y);
                k.right = std::max(k.right, x), k.bottom = std::max(k.bottom, y);
            }
    return k;
}

/// What the block font makes of a word: 3 x 5 pixels for each letter.
constexpr int block_pixels(int letters) {
    return letters * 15;
}

} // namespace

TEST(view_label, each_window_is_named_by_the_way_it_looks_and_only_the_forward_one_is_dim) {
    labelled g;
    const auto& w = g.f.layout.window;
    const int bright = g.f.layout.message.colour; // (the colour a label has where none is given)
    struct view {
        const char* words;
        bool dim;
    };
    // (The windows of this cockpit look ahead, left, right and astern.)
    const std::array<view, 4> views{
        {{"FORE", true}, {"PORT", false}, {"STARBOARD", false}, {"AFT", false}}};
    // Before the first press the view is from the eye, which looks ahead.
    EXPECT_EQ(ink_of(g.f.picture(), w, bright).count, 0) << "the forward view is dim";
    EXPECT_EQ(ink_of(g.f.picture(), w, bright - 1).count, block_pixels(4)) << "FORE";
    for (int n = 0; n < 5; ++n) {
        const auto& v = views[static_cast<std::size_t>(n % 4)];
        SCOPED_TRACE(v.words);
        look_out_of_next(g.f, 1);
        g.f.frames(2);
        const auto pic = g.f.picture();
        const int letters = static_cast<int>(std::string(v.words).size());
        EXPECT_EQ(ink_of(pic, w, bright).count, v.dim ? 0 : block_pixels(letters));
        EXPECT_EQ(ink_of(pic, w, bright - 1).count, v.dim ? block_pixels(letters) : 0);
        // It stands at the window's top left, a little way in.
        const auto at = ink_of(pic, w, v.dim ? bright - 1 : bright);
        EXPECT_EQ(at.x, w.x + screens::view_label_margin_x);
        EXPECT_EQ(at.y, w.y + screens::view_label_margin_y);
        EXPECT_EQ(at.right, at.x + letters * 4 - 2);
        EXPECT_EQ(at.bottom, at.y + 4);
    }
}

TEST(view_label, the_layout_gives_its_place_and_colours_and_the_dim_one_of_the_forward_view) {
    labelled g(true, [](screens::cockpit_layout& l) {
        l.view_label.given = true;
        l.view_label.x = 60, l.view_label.y = 20;
        l.view_label.colour = 100, l.view_label.dim_colour = 70;
    });
    const auto& w = g.f.layout.window;
    auto at = ink_of(g.f.picture(), w, 70);
    EXPECT_EQ(at.count, block_pixels(4)) << "the dim colour the layout gives, in the forward view";
    EXPECT_EQ(at.x, 60);
    EXPECT_EQ(at.y, 20);
    EXPECT_EQ(ink_of(g.f.picture(), w, 100).count, 0);
    look_out_of_next(g.f, 2);
    g.f.frames(2);
    at = ink_of(g.f.picture(), w, 100);
    EXPECT_EQ(at.count, block_pixels(4)) << "PORT";
    EXPECT_EQ(at.x, 60);
    EXPECT_EQ(ink_of(g.f.picture(), w, 70).count, 0);
}

TEST(view_label, a_dim_colour_the_layout_does_not_give_is_the_nearest_darker_entry_of_the_palette) {
    // (The test palette is a ramp: entry i is grey i. The dim colour is the entry nearest to 55
    // per cent of the colour, and no entry the glow or the lights cycle.)
    labelled g(true, [](screens::cockpit_layout& l) {
        l.view_label.given = true;
        l.view_label.colour = 100;
    });
    const auto& w = g.f.layout.window;
    const auto pic = g.f.picture();
    EXPECT_EQ(ink_of(pic, w, 100).count, 0);
    int found = -1;
    for (int c = 1; c < 100; ++c)
        if (ink_of(pic, w, c).count == block_pixels(4))
            found = c;
    EXPECT_EQ(found, 55);
    // (The nearest darker entries of 28 would be the cycling ones, 26 to 30 and 16 to 18.)
    labelled near_glow(true, [](screens::cockpit_layout& l) {
        l.view_label.given = true;
        l.view_label.colour = 28;
    });
    const auto picture = near_glow.f.picture();
    int dimmer = -1;
    for (int c = 1; c < 28; ++c)
        if (ink_of(picture, near_glow.f.layout.window, c).count == block_pixels(4))
            dimmer = c;
    EXPECT_GT(dimmer, 0);
    EXPECT_LT(dimmer, 28);
    for (const int skipped : {13, 16, 17, 18, 26, 27, 28, 29, 30})
        EXPECT_NE(dimmer, skipped);
}

TEST(view_label, the_turret_is_named_in_its_own_view_the_same_distance_from_the_corner) {
    labelled g;
    g.f.key("key:space", true);
    g.f.frames(1);
    g.f.key("key:space", false);
    ASSERT_EQ(g.f.screen->sim().viewpoint(), 1);
    g.f.frames(2);
    const auto& l = g.f.layout;
    const screens::cockpit_rect corner{0, 0, 120, 20};
    const auto at = ink_of(g.f.picture(), corner, l.message.colour);
    EXPECT_EQ(at.count, block_pixels(6)) << "TURRET, in the bright colour";
    EXPECT_EQ(at.x, screens::view_label_margin_x);
    EXPECT_EQ(at.y, screens::view_label_margin_y);
    EXPECT_EQ(at.right, at.x + 6 * 4 - 2);
}

TEST(view_label, a_launched_craft_has_no_label) {
    labelled g;
    auto& w = g.f.world();
    const int c = w.allocate();
    auto& craft = w.bodies[static_cast<std::size_t>(c)];
    craft.set_state(0x103);
    craft.model = 0;
    craft.at = craft.previous = {0, 800 * 256, 0};
    craft.hull = 1000, craft.radius = 10;
    w.viewpoint = c;
    g.f.frames(3);
    ASSERT_GT(g.f.screen->sim().viewpoint(), 1);
    const screens::cockpit_rect corner{0, 0, 120, 20};
    for (const int colour : {static_cast<int>(g.f.layout.message.colour), g.f.layout.message.colour - 1})
        EXPECT_EQ(ink_of(g.f.picture(), corner, colour).count, 0) << colour;
}

TEST(view_label, the_words_are_the_games_and_an_empty_one_draws_nothing) {
    screens::view_label_words words;
    words.fore = "AHEAD", words.starboard = "RIGHT", words.aft = "", words.port = "LEFT",
    words.turret = "GUNS";
    labelled g(true, {}, words);
    const auto& w = g.f.layout.window;
    const int bright = g.f.layout.message.colour;
    EXPECT_EQ(ink_of(g.f.picture(), w, bright - 1).count, block_pixels(5)) << "AHEAD";
    look_out_of_next(g.f, 1);
    g.f.frames(2);
    EXPECT_EQ(ink_of(g.f.picture(), w, bright - 1).count, block_pixels(5)) << "window 0 is ahead too";
    look_out_of_next(g.f, 1);
    g.f.frames(2);
    EXPECT_EQ(ink_of(g.f.picture(), w, bright).count, block_pixels(4)) << "LEFT";
    look_out_of_next(g.f, 1);
    g.f.frames(2);
    EXPECT_EQ(ink_of(g.f.picture(), w, bright).count, block_pixels(5)) << "RIGHT";
    look_out_of_next(g.f, 1);
    g.f.frames(2);
    for (const int colour : {bright, bright - 1})
        EXPECT_EQ(ink_of(g.f.picture(), w, colour).count, 0) << "no word for astern";
}

TEST(view_label,
     with_the_setting_off_or_in_a_game_without_it_nothing_is_drawn_and_the_picture_is_unchanged) {
    labelled off(false);
    labelled none(true, {}, {}, false);
    labelled on(true);
    // The same fight drawn three ways: only the one with the label differs, and only in the label.
    const auto plain = none.f.picture();
    EXPECT_EQ(off.f.picture().pixels, plain.pixels);
    EXPECT_NE(on.f.picture().pixels, plain.pixels);
    EXPECT_EQ(difference(on.f.picture(), plain, on.f.layout.window).count, block_pixels(4));
    EXPECT_EQ(difference(on.f.picture(), plain, {0, 0, 320, 200}).count, block_pixels(4));
    // The setting is read as the fight goes on.
    *on.on = false;
    on.f.frames(2);
    none.f.frames(2);
    EXPECT_EQ(on.f.picture().pixels, none.f.picture().pixels);
    *on.on = true;
    on.f.frames(2);
    none.f.frames(2);
    EXPECT_NE(on.f.picture().pixels, none.f.picture().pixels);
    // (A fight of the original games' flat world has none whatever its assets say.)
    flown flat({}, 0, 0, 0, false, false, {}, false, {},
               [](screens::cockpit_layout& l) { l.stars = 1; },
               [](screens::combat_screen::assets& a) {
                   a.view_label_on = std::make_shared<bool>(true);
               });
    flown original({}, 0, 0, 0, false, false, {}, false, {},
                   [](screens::cockpit_layout& l) { l.stars = 1; });
    flat.frames(3);
    original.frames(3);
    EXPECT_EQ(flat.picture().pixels, original.picture().pixels);
}

namespace {

/// The palette entry the word of `letters` letters at the view's corner is drawn in (the one entry that has exactly its
/// pixels in the window or in the box given), or 0 where there is none.
int label_entry(labelled& g, int letters, const screens::cockpit_rect* box = nullptr) {
    const auto pic = g.f.picture();
    const auto& w = box ? *box : g.f.layout.window;
    std::array<int, 256> count{};
    for (int y = w.y; y < w.y + w.h; ++y)
        for (int x = w.x; x < w.x + w.w; ++x)
            ++count[static_cast<std::size_t>(pixel(pic, x, y))];
    int found = 0;
    for (int c = 1; c < 256; ++c)
        if (count[static_cast<std::size_t>(c)] == block_pixels(letters))
            found = c;
    return found;
}

/// The ticks of the game's clock that make `seconds` of the screen's own frames (15 a second; a frame is four ticks, and
/// one tick in seven is missed).
int ticks_in(double seconds) {
    return static_cast<int>(seconds * 15 * 4 * 7 / 6);
}

} // namespace

TEST(view_label, the_forward_word_fades_out_after_ten_seconds_in_steps_of_the_palette) {
    labelled g(true, [](screens::cockpit_layout& l) {
        l.view_label.given = true;
        l.view_label.colour = 100;
    });
    EXPECT_EQ(screens::default_fore_fade_seconds, 10);
    EXPECT_EQ(g.f.layout.view_label.fore_fade_seconds, 10);
    // (The test palette is a ramp of greys: the dim colour is 55, and each step is 55 per cent of the one before.)
    EXPECT_EQ(label_entry(g, 4), 55) << "FORE is there, dim, at once";
    // It stays whole for nine seconds, and goes over the tenth.
    std::vector<int> seen;
    for (int t = 3; t < ticks_in(10) + 40; ++t) {
        g.f.frames(1);
        const int entry = label_entry(g, 4);
        if (seen.empty() || seen.back() != entry)
            seen.push_back(entry);
        if (t == ticks_in(8.5)) {
            EXPECT_EQ(entry, 55) << "still whole at eight and a half seconds";
        }
    }
    // (The glow's and the lights' entries, 26 to 30, 16 to 18 and 13, are left out of the steps as of the dim colour.)
    EXPECT_EQ(seen, (std::vector<int>{55, 31, 15, 8, 0})) << "the last second in three darker steps, then gone";
    // And it stays gone while the view is looked out of.
    g.f.frames(ticks_in(5));
    EXPECT_EQ(label_entry(g, 4), 0);
    for (const int c : {55, 31, 15, 8, 100})
        EXPECT_EQ(ink_of(g.f.picture(), g.f.layout.window, c).count, 0) << c;
}

TEST(view_label, the_forward_word_is_shown_again_each_time_the_view_is_switched_back_to_it) {
    labelled g(true, [](screens::cockpit_layout& l) {
        l.view_label.given = true;
        l.view_label.colour = 100;
    });
    g.f.frames(ticks_in(11));
    ASSERT_EQ(label_entry(g, 4), 0) << "gone after ten seconds";
    // The first press looks out of the window ahead: the view is the forward one anew, and the word is back, dim.
    look_out_of_next(g.f, 1);
    g.f.frames(2);
    EXPECT_EQ(label_entry(g, 4), 55) << "FORE";
    g.f.frames(ticks_in(11));
    EXPECT_EQ(label_entry(g, 4), 0) << "and goes again";
    // The other words never fade: each stays for as long as its view is on, and well past ten seconds.
    const std::array<std::pair<const char*, int>, 3> others{{{"PORT", 4}, {"STARBOARD", 9}, {"AFT", 3}}};
    for (const auto& [words, letters] : others) {
        look_out_of_next(g.f, 1);
        g.f.frames(2);
        SCOPED_TRACE(words);
        EXPECT_EQ(label_entry(g, letters), 100);
        g.f.frames(ticks_in(25));
        EXPECT_EQ(label_entry(g, letters), 100) << "not faded after twenty-five seconds";
    }
    // Round to the forward window again: back, and it fades again at its own ten seconds.
    look_out_of_next(g.f, 1);
    g.f.frames(2);
    EXPECT_EQ(label_entry(g, 4), 55);
    g.f.frames(ticks_in(8.5));
    EXPECT_EQ(label_entry(g, 4), 55);
    g.f.frames(ticks_in(2.5));
    EXPECT_EQ(label_entry(g, 4), 0);
    // The turret's word stays, however long it is looked from; coming back from it brings the forward word back.
    g.f.key("key:space", true);
    g.f.frames(1);
    g.f.key("key:space", false);
    ASSERT_EQ(g.f.screen->sim().viewpoint(), 1);
    g.f.frames(ticks_in(25));
    const screens::cockpit_rect corner{0, 0, 120, 20};
    EXPECT_EQ(label_entry(g, 6, &corner), 100) << "TURRET, whole";
    g.f.key("key:space", true);
    g.f.frames(1);
    g.f.key("key:space", false);
    ASSERT_EQ(g.f.screen->sim().viewpoint(), 0);
    g.f.frames(2);
    EXPECT_EQ(label_entry(g, 4), 55) << "FORE again on leaving the turret";
}

TEST(view_label, the_seconds_are_the_layouts_and_with_no_darker_entry_the_word_is_just_gone) {
    // Three seconds, by the layout.
    labelled three(true, [](screens::cockpit_layout& l) {
        l.view_label.given = true;
        l.view_label.colour = 100;
        l.view_label.fore_fade_seconds = 3;
    });
    three.f.frames(ticks_in(2.1));
    EXPECT_EQ(label_entry(three, 4), 31) << "in the last second's first step, at two seconds and a tenth";
    three.f.frames(ticks_in(1));
    EXPECT_EQ(label_entry(three, 4), 0);
    // None: never.
    labelled never(true, [](screens::cockpit_layout& l) {
        l.view_label.given = true;
        l.view_label.colour = 100;
        l.view_label.fore_fade_seconds = 0;
    });
    never.f.frames(ticks_in(40));
    EXPECT_EQ(label_entry(never, 4), 55);
    // One second: no last second to fade over, so it is just gone at the end.
    labelled one(true, [](screens::cockpit_layout& l) {
        l.view_label.given = true;
        l.view_label.colour = 100;
        l.view_label.fore_fade_seconds = 1;
    });
    one.f.frames(ticks_in(0.8));
    EXPECT_EQ(label_entry(one, 4), 55) << "whole until its second is up";
    one.f.frames(ticks_in(0.4));
    EXPECT_EQ(label_entry(one, 4), 0);
    // A dim colour with no darker entry in the palette: no steps either, and it is gone at the end.
    labelled bare(true, [](screens::cockpit_layout& l) {
        l.view_label.given = true;
        l.view_label.colour = 100;
        l.view_label.dim_colour = 1; // (the darkest entry but black: nothing is darker)
    });
    bare.f.frames(ticks_in(9.5));
    EXPECT_EQ(label_entry(bare, 4), 1) << "no ramp: it stays as it was";
    bare.f.frames(ticks_in(1));
    EXPECT_EQ(label_entry(bare, 4), 0) << "and is gone at the end";
}

TEST(view_label, the_fade_changes_only_what_is_drawn_not_the_fight) {
    labelled fading(true, [](screens::cockpit_layout& l) {
        l.view_label.given = true;
        l.view_label.colour = 100;
    });
    labelled steady(true, [](screens::cockpit_layout& l) {
        l.view_label.given = true;
        l.view_label.colour = 100;
        l.view_label.fore_fade_seconds = 0;
    });
    fading.f.frames(ticks_in(12));
    steady.f.frames(ticks_in(12));
    ASSERT_EQ(label_entry(fading, 4), 0);
    ASSERT_EQ(label_entry(steady, 4), 55);
    // The two fights are the same to the last body; the pictures differ in the word's pixels alone.
    ASSERT_EQ(fading.f.world().count, steady.f.world().count);
    for (int i = 0; i < fading.f.world().count; ++i) {
        EXPECT_EQ(fading.f.world().bodies[static_cast<std::size_t>(i)].at,
                  steady.f.world().bodies[static_cast<std::size_t>(i)].at)
            << i;
        EXPECT_EQ(fading.f.world().bodies[static_cast<std::size_t>(i)].heading,
                  steady.f.world().bodies[static_cast<std::size_t>(i)].heading)
            << i;
    }
    EXPECT_EQ(difference(fading.f.picture(), steady.f.picture(), {0, 0, 320, 200}).count, block_pixels(4));
}

TEST(view_label, a_windows_word_is_by_its_yaw_and_the_label_by_the_view) {
    using screens::view_direction;
    const auto way = [](int yaw) {
        screens::cockpit_window w;
        w.yaw = yaw;
        return screens::window_direction(w);
    };
    EXPECT_EQ(way(0), view_direction::fore);
    EXPECT_EQ(way(8191), view_direction::fore);
    EXPECT_EQ(way(8192), view_direction::starboard);
    EXPECT_EQ(way(15690), view_direction::starboard) << "the tug's right window";
    EXPECT_EQ(way(16384), view_direction::starboard);
    EXPECT_EQ(way(24575), view_direction::starboard);
    EXPECT_EQ(way(24576), view_direction::aft);
    EXPECT_EQ(way(32768), view_direction::aft);
    EXPECT_EQ(way(40959), view_direction::aft);
    EXPECT_EQ(way(40960), view_direction::port);
    EXPECT_EQ(way(49846), view_direction::port) << "the tug's left window";
    EXPECT_EQ(way(57343), view_direction::port);
    EXPECT_EQ(way(57344), view_direction::fore);
    EXPECT_EQ(way(65535), view_direction::fore);
    EXPECT_EQ(way(65536 + 16384), view_direction::starboard);

    screens::cockpit_layout layout;
    layout.window_count = 4;
    const std::array<int, 4> yaws{0, 15690, 32768, 49846};
    for (std::size_t i = 0; i < 4; ++i)
        layout.windows[i].yaw = yaws[i];
    const screens::view_label_words words;
    const std::array<std::pair<const char*, bool>, 4> wanted{
        {{"FORE", true}, {"STARBOARD", false}, {"AFT", false}, {"PORT", false}}};
    for (int window = 0; window < 4; ++window) {
        const auto label = screens::view_label_for(words, layout, 0, window);
        EXPECT_EQ(label.text, wanted[static_cast<std::size_t>(window)].first) << window;
        EXPECT_EQ(label.dim, wanted[static_cast<std::size_t>(window)].second) << window;
    }
    // The eye (no window chosen yet) looks ahead; so does a number past the list.
    EXPECT_EQ(screens::view_label_for(words, layout, 0, -1).text, "FORE");
    EXPECT_TRUE(screens::view_label_for(words, layout, 0, -1).dim);
    EXPECT_EQ(screens::view_label_for(words, layout, 0, 7).text, "FORE");
    // The turret is bright; a craft has none, in any window.
    const auto turret = screens::view_label_for(words, layout, 1, 2);
    EXPECT_EQ(turret.text, "TURRET");
    EXPECT_FALSE(turret.dim);
    for (const int viewpoint : {2, 3, 9})
        for (int window = -1; window < 4; ++window)
            EXPECT_TRUE(screens::view_label_for(words, layout, viewpoint, window).text.empty());
    // The default place is a little inside the window's top left.
    EXPECT_EQ(screens::view_label_x(layout), layout.window.x + 4);
    EXPECT_EQ(screens::view_label_y(layout), layout.window.y + 3);
    layout.view_label.x = 50, layout.view_label.y = 9;
    EXPECT_EQ(screens::view_label_x(layout), 50);
    EXPECT_EQ(screens::view_label_y(layout), 9);
}

// The free eye: the view looks from a place outside the ship and the ship is drawn like any other
// from outside. Here the ship stands for a ship of the enemy's catalogue (a triangle in colour 2),
// alone in the fight, so that colour 2 in the view is the ship.
TEST(fight_world_picture, the_ship_is_drawn_from_a_free_eye_outside_it_and_not_from_its_own) {
    flown f({});
    f.world().bodies[0].model = 0x100;
    const auto& w = f.layout.window;
    const int mid_x = w.x + w.w / 2, mid_y = w.y + w.h / 2;
    f.frames(3);
    EXPECT_EQ(find_marks(f.picture(), w, 2, 2).count, 0) << "from its own eye the ship is not seen";

    // Behind the ship and a little above it, looking at it: it is in the middle of the view.
    f.world().camera = f.world().eye_beside(0, {0, -1500, 200}, {0, 0, 0});
    f.frames(2);
    const auto ship = find_marks(f.picture(), w, 2, 2);
    ASSERT_GT(ship.count, 100);
    EXPECT_NEAR(ship.mean_x, mid_x, 12);
    EXPECT_NEAR(ship.mean_y, mid_y, 12);

    // Looking elsewhere (further astern) it is not in the view; to one side of it, it is at the
    // other side of the view.
    f.world().camera = f.world().eye_beside(0, {0, -1500, 200}, {0, -3000, 200});
    f.frames(2);
    EXPECT_EQ(find_marks(f.picture(), w, 2, 2).count, 0);
    f.world().camera = f.world().eye_beside(0, {0, -1500, 200}, {-600, 0, 200});
    f.frames(2);
    const auto aside = find_marks(f.picture(), w, 2, 2);
    ASSERT_GT(aside.count, 100);
    EXPECT_GT(aside.mean_x, mid_x + 40) << "the eye looks to the left of the ship";
}

TEST(fight_world_picture, a_view_that_was_from_a_free_eye_and_is_not_is_drawn_as_it_was) {
    flown never({});
    never.world().bodies[0].model = 0x100;
    never.frames(3);
    flown set({});
    set.world().bodies[0].model = 0x100;
    set.frames(1);
    set.world().camera = set.world().eye_beside(0, {0, -1500, 200}, {0, 0, 0});
    set.frames(1);
    set.world().camera.reset();
    set.frames(1);
    EXPECT_EQ(hash_of(set.picture(), set.layout.window),
              hash_of(never.picture(), never.layout.window))
        << "the view";
    EXPECT_EQ(hash_of(set.picture(), set.layout.radar),
              hash_of(never.picture(), never.layout.radar))
        << "the radar";
    EXPECT_EQ(set.screen->sim().hash(), never.screen->sim().hash());
}
