// What a fight of The Long Ebb shows where blows strike and where ships end stays in the view it is
// seen in: the cockpit's window (ahead and out of each of the other windows), and the glass of a
// flown craft (the maul's and the hornet's, whose frames and consoles stand over the view, and a
// craft with no places of its own). Each is drawn twice, once with the blows (or the bursts) round
// the view's edges and once without them to be seen, and every pixel of the panel and of the
// craft's frame must be the same.
//
// Set EBB_CLIP_SHOTS to a folder to have the pictures of the tug struck below the hornet's glass
// written there.
#include "content/content.h"
#include "formats/modern/png.h"
#include "formats/modern/png_read.h"
#include "games/common/combat/wide/wide_fight.h"
#include "games/common/flight/projection.h"
#include "games/common/replay.h"
#include "games/common/screens/screens.h"
#include "games/common/session.h"
#include "games/long_ebb/tests/long_ebb_pilot.h"
#include "games/long_ebb/tests/long_ebb_play.h"
#include "games/long_ebb/tests/long_ebb_run.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <gtest/gtest.h>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace {

using namespace starspeed;
using namespace long_ebb_tests;
using games::combat::strike;

/// The views of a fight that have a panel round them (the turret's is the whole screen).
/// `bare` is a craft flown with no places of its own in the layout: the plain craft's panel.
enum class seat { ahead, right, astern, left, hornet, maul, bare };

constexpr std::array<seat, 7> every_seat{seat::ahead,  seat::right, seat::astern, seat::left,
                                         seat::hornet, seat::maul,  seat::bare};

const char* name_of(seat where) {
    constexpr std::array<const char*, 7> names{"ahead",  "right", "astern", "left",
                                               "hornet", "maul",  "bare"};
    return names[static_cast<std::size_t>(where)];
}

/// A place seen from the eye: how far right and up of the way it looks, for each unit ahead.
struct direction {
    double right = 0, up = 0;
};

/// What of a view's screen is not its glass, in units of the 960 x 540 space.
struct panel_mask {
    seat where;
    content::image frame; ///< the craft's frame (empty: none)
    int view_h = 0;       ///< rows of a craft's view (0: the cockpit's window)
    int upto = 540;       ///< rows from here down are not looked at

    explicit panel_mask(seat at) : where(at) {
        const auto layout = json_of("layouts/cockpit.json");
        if (at == seat::bare)
            view_h = layout.at("missile").at("view_h").get<int>();
        if (at != seat::hornet && at != seat::maul)
            return;
        const int craft = at == seat::hornet ? 2 : 0;
        for (const auto& c : layout.at("crafts"))
            if (c.at("craft").get<int>() == craft) {
                view_h = c.at("missile").at("view_h").get<int>();
                const auto bytes = text_of("pictures/" + c.at("frame").get<std::string>() + ".png");
                if (auto picture = formats::decode_png(
                        {reinterpret_cast<const std::uint8_t*>(bytes.data()), bytes.size()}))
                    frame = std::move(*picture);
            }
    }
    /// Whether the unit at (x, y) is the panel's or the frame's.
    bool holds(int x, int y) const {
        if (y >= upto)
            return false;
        if (view_h == 0) // (the cockpit's window)
            return x < 64 || x >= 896 || y < 12 || y >= 342;
        if (y >= view_h)
            return true;
        return !frame.pixels.empty() &&
               frame.pixels[static_cast<std::size_t>(y * frame.width + x)] != 0;
    }
};

/// How many pixels differ between the two pictures (two to a unit) in the mask's part, which is
/// moved by (dx, dy) pixels as a shaken picture is.
int differing(const content::image& a, const content::image& b, const panel_mask& mask, int dx = 0,
              int dy = 0) {
    if (a.pixels.size() != b.pixels.size() || a.width != 1920 || a.height != 1080)
        return -1;
    int found = 0;
    for (int y = 0; y < a.height; ++y)
        for (int x = 0; x < a.width; ++x) {
            const int from_x = x - dx, from_y = y - dy;
            if (from_x < 0 || from_y < 0 || from_x >= a.width || from_y >= a.height ||
                !mask.holds(from_x / 2, from_y / 2))
                continue;
            const auto at = (static_cast<std::size_t>(y) * 1920 + static_cast<std::size_t>(x)) * 4;
            found += a.pixels[at] != b.pixels[at] || a.pixels[at + 1] != b.pixels[at + 1] ||
                     a.pixels[at + 2] != b.pixels[at + 2];
        }
    return found;
}

/// A fight with the tug still, the fleet far off, and the view in one of its seats.
struct clip_fight {
    explicit clip_fight(const std::string& saves, bool bursts = true)
        : run(fresh_dir(saves.c_str())) {
        if (bursts)
            return;
        auto effects = json_of("rules/fight_effects.json");
        effects.erase("destroyed");
        auto source = std::make_unique<vfs::memory_source>();
        source->add("rules/fight_effects.json", effects.dump());
        // (The game reads these rules from its own files only: the layer takes their name.)
        run.files.mount("pack", std::move(source));
    }

    /// Takes the crafts' own places out of the cockpit's layout.
    void without_craft_places() {
        auto layout = json_of("layouts/cockpit.json");
        layout.erase("crafts");
        auto source = std::make_unique<vfs::memory_source>();
        source->add("layouts/cockpit.json", layout.dump());
        run.files.mount("bare_crafts", std::move(source));
    }

    games::combat::wide::wide_world& world() { return wide_world_of(*screen); }
    games::combat::wide::body& body(int i) { return world().bodies[static_cast<std::size_t>(i)]; }
    int eye() const { return screen->sim().viewpoint(); }

    ::testing::AssertionResult begin(seat where) {
        if (where == seat::bare)
            without_craft_places();
        if (auto ok = run.start(); !ok)
            return ok;
        // (These tests look at the cockpit's views; the shot that comes by itself as a craft is
        // let go has tests of its own in long_ebb_cinematic_test.cpp.)
        run.preferences->change([](settings::settings& s) { s.video.cinematic_auto = false; });
        walk = std::make_unique<games::headless_run>(*run.session);
        if (!through_the_title(*walk) || !press(*walk, "key:return") ||
            walk->screen_name() != "talk" || !leave_the_first_talk(*walk, *run.session, *run.game))
            return ::testing::AssertionFailure() << "a new game does not open the chart";
        auto made = run.game->make_combat(3, 1, false);
        screen = dynamic_cast<games::screens::combat_screen*>(made.get());
        if (!screen)
            return ::testing::AssertionFailure() << "the fight is not a cockpit";
        run.session->screens().push(std::move(made));
        walk->run_ticks(8);
        int apart = 0;
        for (int i = 2; i < world().count; ++i) {
            auto& o = body(i);
            if (o.category != 5 || o.state() == 0)
                continue;
            ships.push_back(i);
            o.speed = o.top_speed = o.want_speed = o.accel = o.turn_rate = 0;
            put_body(world(), i, -300000 - 20000 * apart++, -300000, 0);
        }
        put_body(world(), 0, 0, 0, 0);
        turn_body(world(), 0, 0, 0, 0);
        body(0).speed = body(0).want_speed = 0;
        switch (where) {
        case seat::ahead:
            break;
        case seat::right:
        case seat::astern:
        case seat::left:
            for (int n = 0; n < static_cast<int>(where); ++n)
                press(*walk, "key:v");
            break;
        case seat::hornet:
        case seat::maul:
        case seat::bare: {
            press(*walk, where == seat::maul ? "key:m" : "key:h");
            walk->run_ticks(60);
            if (eye() < 2)
                return ::testing::AssertionFailure() << "no craft is flown";
            auto& craft = body(eye());
            craft.speed = craft.top_speed = craft.want_speed = craft.accel = 0;
            craft.drift = {};
            craft.spin = {};
            break;
        }
        }
        for (int f = 0; f < 4; ++f)
            frame();
        return ::testing::AssertionSuccess();
    }

    /// One frame of the fight.
    void frame() {
        const auto before = screen->sim().hash();
        for (int tick = 0; tick < 8 && screen->sim().hash() == before; ++tick)
            walk->run_ticks(1);
    }

    /// The place `units` from the eye toward `d` of the way it looks (behind it when `units` is
    /// negative), in the world's fine units.
    std::array<std::int32_t, 3> seen_at(const direction& d, int units) {
        const auto camera = screen->sim().wide()->view_projection(eye());
        const auto from = world().view_eye_at(eye());
        const double length = std::sqrt(d.right * d.right + d.up * d.up + 1.0);
        std::array<std::int32_t, 3> out{from.x, from.y, from.z};
        for (std::size_t k = 0; k < 3; ++k) {
            const auto axis = games::flight::camera_vector(camera, k == 0 ? 30000 : 0,
                                                           k == 1 ? 30000 : 0, k == 2 ? 30000 : 0);
            const double r = static_cast<double>(axis.right), u = static_cast<double>(axis.up),
                         a = static_cast<double>(axis.ahead);
            const double part = (r * d.right + u * d.up + a) / std::sqrt(r * r + u * u + a * a);
            out[k] += static_cast<std::int32_t>(part / length * units * fine_units);
        }
        return out;
    }

    /// A blow that strikes body `victim` so that it is seen toward `d`.
    void strike_at(const direction& d, int units, int victim = 0, int damage = 0) {
        const auto at = seen_at(d, units);
        const auto& v = body(victim);
        strike s;
        s.how = strike::weapon::missile, s.what = strike::result::hull;
        s.victim = victim, s.damage = damage;
        s.offset = {at[0] - v.at.x, at[1] - v.at.y, at[2] - v.at.z};
        s.ours = victim == 0;
        world().strikes.push_back(s);
    }

    long_ebb_run run;
    std::unique_ptr<games::headless_run> walk;
    games::screens::combat_screen* screen = nullptr;
    std::vector<int> ships;
};

/// How far right and up the edges of a seat's view are, for each unit ahead.
direction edges_of(seat where) {
    // (The cockpit's window is 832 x 330 with the picture plane 832 away at half; a craft's view
    // is the whole width, as wide a field, and as many rows as its panel leaves.)
    if (where == seat::hornet || where == seat::maul)
        return {1.0, 200.0 / 480.0};
    if (where == seat::bare)
        return {1.0, 165.0 / 480.0};
    return {1.0, 165.0 / 416.0};
}

/// Places all round a view of those edges: just inside each edge, on it and beyond it.
std::vector<direction> round_the_edges(const direction& edge) {
    std::vector<direction> out;
    for (const double x : {-0.97, -0.6, -0.2, 0.2, 0.6, 0.97}) {
        out.push_back({x * edge.right, -1.06 * edge.up});
        out.push_back({x * edge.right, -1.3 * edge.up});
        out.push_back({x * edge.right, 1.04 * edge.up});
    }
    for (const double y : {-0.97, -0.5, 0.0, 0.5, 0.97}) {
        out.push_back({-1.03 * edge.right, y * edge.up});
        out.push_back({1.03 * edge.right, y * edge.up});
    }
    return out;
}

/// The pictures of `frames` frames after blows round the edges: seen (`shown`), or all of them
/// behind the eye, where nothing of them is.
std::vector<content::image> struck(clip_fight& fight, seat where, bool shown, int frames,
                                   int shaken_by = 0) {
    std::vector<content::image> out;
    const int units = shown ? 1500 : -1500;
    for (const auto& d : round_the_edges(edges_of(where)))
        fight.strike_at(d, units);
    fight.strike_at({0, 0}, units); // (one in the middle, so that there is something to see)
    // (A blow that does harm to what is flown, to shake the picture: it is behind the eye.)
    if (shaken_by > 0)
        fight.strike_at({0, 0}, -1500, fight.eye(), shaken_by);
    for (int f = 0; f < frames; ++f) {
        fight.frame();
        out.push_back(fight.walk->picture());
    }
    return out;
}

void keep(const content::image& picture, const std::string& name) {
    const char* const folder = std::getenv("EBB_CLIP_SHOTS");
    if (!folder)
        return;
    std::filesystem::create_directories(folder);
    if (const auto png = formats::encode_png(picture))
        std::ofstream(std::filesystem::path(folder) / name, std::ios::binary)
            .write(reinterpret_cast<const char*>(png->data()),
                   static_cast<std::streamsize>(png->size()));
}

TEST(long_ebb_clip, blows_round_the_edges_of_every_view_leave_its_panel_and_frame_alone) {
    SKIP_WITHOUT_LARGE_FILES();
    for (const auto where : every_seat) {
        SCOPED_TRACE(name_of(where));
        clip_fight shown(std::string("starspeed_long_ebb_clip_on_") + name_of(where));
        clip_fight hidden(std::string("starspeed_long_ebb_clip_off_") + name_of(where));
        ASSERT_TRUE(shown.begin(where));
        ASSERT_TRUE(hidden.begin(where));
        const panel_mask mask(where);
        const auto with = struck(shown, where, true, 6);
        const auto without = struck(hidden, where, false, 6);
        EXPECT_NE(with[0].pixels, without[0].pixels) << "the blows are seen";
        for (std::size_t f = 0; f < with.size(); ++f)
            EXPECT_EQ(differing(with[f], without[f], mask), 0) << "frame " << f;
    }
}

TEST(long_ebb_clip, the_same_holds_while_a_blow_shakes_the_picture) {
    SKIP_WITHOUT_LARGE_FILES();
    for (const auto where : {seat::ahead, seat::astern, seat::hornet, seat::maul, seat::bare}) {
        SCOPED_TRACE(name_of(where));
        const auto run = [&](const char* tag, bool shown, int shaken_by) {
            clip_fight fight(std::string("starspeed_long_ebb_clip_shake_") + tag + name_of(where));
            EXPECT_TRUE(fight.begin(where));
            return struck(fight, where, shown, 1, shaken_by);
        };
        const auto with = run("on_", true, 60);
        const auto without = run("off_", false, 60);
        const auto still = run("still_", false, 0);
        // How far the picture is moved: where the panel without the blow's shake is found.
        const panel_mask mask(where);
        int dx = 0, dy = 0, best = -1;
        for (int y = -40; y <= 40; y += 2)
            for (int x = -40; x <= 40; x += 2) {
                int same = 0;
                for (int row = 1000; row < 1040; row += 3)
                    for (int col = 100; col < 1820; col += 7) {
                        const auto a = static_cast<std::size_t>(row * 1920 + col) * 4;
                        const auto b = static_cast<std::size_t>((row - y) * 1920 + col - x) * 4;
                        same += without[0].pixels[a] == still[0].pixels[b] &&
                                without[0].pixels[a + 1] == still[0].pixels[b + 1];
                    }
                if (same > best)
                    best = same, dx = x, dy = y;
            }
        EXPECT_TRUE(dx != 0 || dy != 0) << "the picture is shaken";
        EXPECT_EQ(differing(with[0], without[0], mask, dx, dy), 0);
    }
}

TEST(long_ebb_clip, ships_that_burst_round_the_edges_of_every_view_leave_its_panel_alone) {
    SKIP_WITHOUT_LARGE_FILES();
    for (const auto where : every_seat) {
        SCOPED_TRACE(name_of(where));
        clip_fight shown(std::string("starspeed_long_ebb_clip_burst_") + name_of(where));
        clip_fight plain(std::string("starspeed_long_ebb_clip_plain_") + name_of(where), false);
        const panel_mask mask(where);
        const auto edge = edges_of(where);
        const std::array<direction, 4> places{{{0.1, -1.1 * edge.up},
                                               {-0.2, 1.05 * edge.up},
                                               {-1.03 * edge.right, 0.05},
                                               {1.03 * edge.right, -0.1}}};
        for (auto* fight : {&shown, &plain}) {
            ASSERT_TRUE(fight->begin(where));
            ASSERT_FALSE(fight->ships.empty());
            // (A blast of a ship's size at each place: a ship is stood there, blows up and is
            // stood back where it was, so that the fleet and the fight go on.)
            const int ship = fight->ships[0];
            const auto home = fight->body(ship).at;
            for (const auto& place : places) {
                const auto at = fight->seen_at(place, 1500);
                fight->body(ship).at = {at[0], at[1], at[2]};
                fight->world().explode(ship);
            }
            fight->body(ship).at = fight->body(ship).previous = home;
        }
        const int seat_eye = shown.eye();
        bool seen = false;
        for (int f = 0; f < 24; ++f) {
            shown.frame();
            plain.frame();
            const auto with = shown.walk->picture();
            const auto without = plain.walk->picture();
            seen = seen || with.pixels != without.pixels;
            ASSERT_EQ(shown.eye(), seat_eye) << "the view is still the seat's, frame " << f;
            ASSERT_EQ(differing(with, without, mask), 0) << "frame " << f;
        }
        EXPECT_TRUE(seen) << "the bursts are seen";
    }
}

TEST(long_ebb_clip, the_tug_struck_below_the_hornets_glass_does_not_show_through_its_console) {
    SKIP_WITHOUT_LARGE_FILES();
    clip_fight shown("starspeed_long_ebb_clip_tug_on");
    clip_fight hidden("starspeed_long_ebb_clip_tug_off");
    const panel_mask mask(seat::hornet);
    // (The tug is put below the glass, behind the hornet's console, and close.)
    const direction below{-0.15, -1.04 * edges_of(seat::hornet).up};
    for (auto* fight : {&shown, &hidden}) {
        ASSERT_TRUE(fight->begin(seat::hornet));
        const auto at = fight->seen_at(below, 1400);
        put_body(fight->world(), 0, at[0] / fine_units, at[1] / fine_units, at[2] / fine_units);
        fight->frame();
    }
    const auto hit = [&](clip_fight& fight, int units) {
        for (const double x : {-0.35, -0.15, 0.05, 0.25})
            fight.strike_at({x, below.up}, units);
    };
    hit(shown, 1400);
    hit(hidden, -1400);
    content::image with, without;
    int most = 0;
    for (int f = 0; f < 5; ++f) {
        shown.frame();
        hidden.frame();
        with = shown.walk->picture();
        without = hidden.walk->picture();
        most = std::max(most, differing(with, without, mask));
        if (f == 2) {
            keep(with, "hornet_struck.png");
            keep(without, "hornet_clean.png");
        }
    }
    EXPECT_EQ(most, 0);
}

} // namespace

TEST(long_ebb_clip, ships_across_the_edges_of_every_view_are_cut_there) {
    SKIP_WITHOUT_LARGE_FILES();
    for (const auto where : every_seat) {
        SCOPED_TRACE(name_of(where));
        clip_fight shown(std::string("starspeed_long_ebb_clip_ship_on_") + name_of(where));
        clip_fight hidden(std::string("starspeed_long_ebb_clip_ship_off_") + name_of(where));
        ASSERT_TRUE(shown.begin(where));
        ASSERT_TRUE(hidden.begin(where));
        // (The radar, the target's picture and the gauges change with where a ship is, as they
        // should: only what is round the glass is looked at, and a craft's frame over it.)
        panel_mask mask(where);
        mask.upto = mask.view_h == 0 ? 350 : where == seat::bare ? mask.view_h + 8 : mask.view_h;
        const auto edge = edges_of(where);
        const std::array<direction, 3> places{
            {{0.15, -1.0 * edge.up}, {-1.0 * edge.right, 0.05}, {0.9 * edge.right, 1.0 * edge.up}}};
        ASSERT_GE(shown.ships.size(), places.size());
        for (std::size_t n = 0; n < places.size(); ++n) {
            const int ship = shown.ships[n];
            const auto at = shown.seen_at(places[n], 1500);
            shown.body(ship).at = shown.body(ship).previous = {at[0], at[1], at[2]};
        }
        shown.frame();
        hidden.frame();
        const auto with = shown.walk->picture();
        const auto without = hidden.walk->picture();
        keep(with, std::string("ships_") + name_of(where) + ".png");
        EXPECT_NE(with.pixels, without.pixels) << "the ships are seen";
        EXPECT_EQ(differing(with, without, mask), 0);
    }
}
