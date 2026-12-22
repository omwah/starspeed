// The way the bodies of a fight of The Long Ebb are turned in the pictures drawn between the ticks,
// in the chase view and in the cockpit's own view: each ship is drawn turned as it is where it is
// drawn (its attitude on the render clock, as its place and the camera are), in every picture, with
// the tug turned by a drag of the mouse and rolled by its thrusters, and another ship turning by
// itself; and a ship struck in a frame stays as its shield's boxes for the frames the hit is
// counted down in, turned by its own attitude as it is drawn. (The way each was turned used to be
// the frame's: the newest frame's, changed 15 times a second, a frame or two ahead of the place,
// so that a turning ship shook against the camera and the sky.) Loops as the game's loop does at
// 60 pictures a second: ticks at 70 a second, a picture after each refresh's ticks at the part of
// the next tick gone by.
#include "games/common/combat/wide/wide_fight.h"
#include "games/common/screens/cinematic_layout.h"
#include "games/common/screens/screens.h"
#include "games/common/screens/wide_combat_screen.h"
#include "games/common/session.h"
#include "games/common/supply/cinematic_layout_json.h"
#include "games/long_ebb/tests/long_ebb_pilot.h"
#include "games/long_ebb/tests/long_ebb_play.h"
#include "games/long_ebb/tests/long_ebb_run.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <functional>
#include <gtest/gtest.h>
#include <memory>
#include <string>
#include <vector>

namespace {

using namespace starspeed;
using namespace long_ebb_tests;
namespace screens = starspeed::games::screens;
namespace wide = starspeed::games::combat::wide;

/// A new game's fight under the quick controls, the tug at the middle at rest, one ship of the
/// fleet 120 units ahead of it, turning about its own up 2 degrees a frame, and the rest far off.
struct turning_fight {
    explicit turning_fight(const char* saves) : run(fresh_dir(saves)) {}

    ::testing::AssertionResult open() {
        if (auto ok = run.start(); !ok)
            return ok;
        run.preferences->change([](settings::settings& s) {
            s.controls.flight = "quick";
            s.controls.mouse_speed = 1.25;
        });
        walk = std::make_unique<games::headless_run>(*run.session);
        if (!through_the_title(*walk) || !new_game(*walk) ||
            walk->screen_name() != "talk" || !leave_the_first_talk(*walk, *run.session, *run.game))
            return ::testing::AssertionFailure() << "the game does not begin";
        auto screen = run.game->make_combat(2, 1, false);
        cockpit = dynamic_cast<screens::wide_combat_screen*>(screen.get());
        if (!cockpit)
            return ::testing::AssertionFailure() << "no fight";
        run.session->screens().push(std::move(screen));
        walk->run_ticks(4);
        auto& w = world();
        int apart = 0;
        for (int i = 2; i < w.count; ++i)
            if (w.bodies[static_cast<std::size_t>(i)].category == 5) {
                auto& b = w.bodies[static_cast<std::size_t>(i)];
                b.speed = b.top_speed = b.want_speed = b.accel = b.turn_rate = 0;
                if (other < 0) {
                    other = i;
                    put_body(w, i, 0, 120, 0);
                } else {
                    put_body(w, i, 900000 + 1000 * apart++, 900000, 0);
                }
            }
        if (other < 0)
            return ::testing::AssertionFailure() << "no ship of the fleet";
        put_body(w, 0, 0, 0, 0);
        turn_body(w, 0, 0, 0, 0);
        w.bodies[0].speed = w.bodies[0].want_speed = 0;
        point(x);
        walk->run_ticks(1);
        return ::testing::AssertionSuccess();
    }

    wide::wide_world& world() { return wide_world_of(*cockpit); }
    void point(int at) { walk->feed({input::input_event::kind::pointer, {}, false, at, 300}); }
    /// Keeps the other ship where it is and turning (its own flight would take it away).
    void keep_the_other_turning() {
        auto& b = world().bodies[static_cast<std::size_t>(other)];
        b.speed = b.want_speed = 0;
        b.drift = {};
        b.spin = {0, 0, static_cast<std::int32_t>(2.0 / 360.0 * 4294967296.0)};
    }

    long_ebb_run run;
    std::unique_ptr<games::headless_run> walk;
    screens::wide_combat_screen* cockpit = nullptr;
    int other = -1;
    int x = 400;
};

/// How far apart (degrees) two orientations for drawing are.
double degrees_between(const games::space3d::mat3& a, const games::space3d::mat3& b) {
    double aa = 0, bb = 0, ab = 0;
    for (std::size_t i = 0; i < 3; ++i)
        for (std::size_t k = 0; k < 3; ++k) {
            aa += double(a[i][k]) * a[i][k];
            bb += double(b[i][k]) * b[i][k];
            ab += double(a[i][k]) * b[i][k];
        }
    if (aa == 0 || bb == 0)
        return 180;
    // (The trace of a's transpose times b over the scale of a turn: 1 + 2 cos of the angle.)
    const double trace = ab / std::sqrt(aa * bb) * 3;
    return std::acos(std::clamp((trace - 1) / 2, -1.0, 1.0)) * 180.0 / 3.14159265358979;
}

/// What the pictures showed of the ships' turns.
struct measured {
    int pictures = 0;    ///< pictures drawn between the ticks
    int ships = 0;       ///< ships drawn in them, all told
    int frame_apart = 0; ///< of them, ones whose frame's attitude was 0.2 degrees or more off
    int own = 0;         ///< pictures that drew the tug
    int own_apart = 0;   ///< of them, ones whose frame's attitude of the tug was off
    int other = 0;       ///< pictures that drew the other ship
    double most = 0, squares = 0; ///< degrees drawn off the attitude where drawn
    double rms() const { return ships ? std::sqrt(squares / ships) : 0; }
};

/// `seconds` of the loop at 60 refreshes a second, `each` run before a refresh's ticks; after each
/// refresh's ticks a picture at the part of the next tick gone by, and every ship it drew compared
/// with its attitude where it is drawn.
measured fly(turning_fight& f, double seconds, const std::function<void(int)>& each) {
    measured out;
    auto& screen = *f.cockpit;
    std::int64_t done = 0;
    const int refreshes = static_cast<int>(seconds * 60);
    for (int r = 1; r <= refreshes; ++r) {
        each(r);
        f.keep_the_other_turning();
        const std::int64_t due = std::int64_t{r} * 70 / 60;
        if (due > done) {
            EXPECT_TRUE(f.walk->run_ticks(static_cast<std::uint64_t>(due - done)));
            done = due;
        }
        const auto part = static_cast<std::int32_t>((std::int64_t{r} * 70 % 60) * 65536 / 60);
        if (part == 0)
            continue; // (a picture at a tick: the fight as it stands)
        f.run.session->draw(part);
        ++out.pictures;
        for (const auto& item : screen.drawn_things()) {
            if (item.sky || item.scenery || item.how != screens::seen_object::as::ship)
                continue;
            const auto attitude = screen.drawn_attitude(item.index, part);
            if (!attitude)
                continue;
            const double off =
                degrees_between(item.orientation, games::combat::orientation_of(*attitude));
            const double frame_off =
                degrees_between(games::combat::orientation_of(
                                    f.world().bodies[static_cast<std::size_t>(item.index)].facing),
                                games::combat::orientation_of(*attitude));
            EXPECT_EQ(item.orientation, games::combat::orientation_of(*attitude))
                << "picture " << r << " body " << item.index << " drawn " << off
                << " degrees off its attitude where it is drawn";
            ++out.ships;
            out.frame_apart += frame_off >= 0.2;
            out.own += item.index == 0;
            out.own_apart += item.index == 0 && frame_off >= 0.2;
            out.other += item.index == f.other;
            out.most = std::max(out.most, off);
            out.squares += off * off;
        }
    }
    return out;
}

/// The pointer's move at refresh `r`: right, from about 150 to 450 pixels a second and back, as a
/// hand drags it, with a pixel or two of shake.
int drag_step(int r) {
    return 5 + static_cast<int>(std::lround(2.5 * std::sin(r * 0.07))) + (r * 7 % 3) - 1;
}

int index_of_view(const char* id) {
    auto read = games::supply::read_cinematic_layout(text_of("layouts/cinematic.json"),
                                                     "layouts/cinematic.json");
    if (!read)
        return -1;
    for (std::size_t i = 0; i < read->views.size(); ++i)
        if (read->views[i].id == id)
            return static_cast<int>(i);
    return -1;
}

void report(const char* what, const measured& m) {
    std::printf("%s: %d pictures, %d ships drawn (%d whose frame's attitude was apart), drawn off "
                "their attitude %.3f degrees rms, %.3f at most\n",
                what, m.pictures, m.ships, m.frame_apart, m.rms(), m.most);
}

} // namespace

TEST(long_ebb_drawn_turn, the_chase_view_draws_each_ship_turned_as_it_is_where_it_is_drawn) {
    SKIP_WITHOUT_LARGE_FILES();
    turning_fight f("starspeed_long_ebb_drawn_turn_chase");
    ASSERT_TRUE(f.open());
    const int chase = index_of_view("chase");
    ASSERT_GE(chase, 0);
    ASSERT_TRUE(f.cockpit->show_cinematic(chase));
    f.walk->run_ticks(30);
    // A drag of the mouse to the right for three seconds.
    const auto dragged = fly(f, 3.0, [&](int r) { f.point(f.x += drag_step(r)); });
    report("chase, a drag of the mouse", dragged);
    // Then Q held (the roll thrusters) for three seconds.
    f.walk->feed(key("key:q", true));
    const auto rolled = fly(f, 3.0, [](int) {});
    f.walk->feed(key("key:q", false));
    report("chase, Q held", rolled);
    for (const auto* m : {&dragged, &rolled}) {
        EXPECT_GT(m->pictures, 140);
        EXPECT_EQ(m->own, m->pictures) << "the tug in every picture";
        // (Most of the pictures show the tug where the frame has it turned some way on from where
        // it is drawn: what the pictures would show of the frame's turn.)
        EXPECT_GT(m->own_apart, m->pictures / 2);
        EXPECT_LT(m->most, 0.001);
    }
    EXPECT_EQ(f.cockpit->cinematic_shown(), chase);
}

TEST(long_ebb_drawn_turn,
     the_cockpit_between_the_ticks_draws_each_ship_turned_as_it_is_where_it_is_drawn) {
    SKIP_WITHOUT_LARGE_FILES();
    turning_fight f("starspeed_long_ebb_drawn_turn_cockpit");
    ASSERT_TRUE(f.open());
    f.walk->run_ticks(30);
    // A small drag back and forth (the other ship stays in view) for three seconds, then Q held
    // for three: the other ship turns by itself all the while.
    const auto dragged =
        fly(f, 3.0, [&](int r) { f.point(f.x += (r / 30 % 2 ? -1 : 1) * drag_step(r) / 2); });
    report("cockpit, a drag of the mouse", dragged);
    f.walk->feed(key("key:q", true));
    const auto rolled = fly(f, 3.0, [](int) {});
    f.walk->feed(key("key:q", false));
    report("cockpit, Q held", rolled);
    for (const auto* m : {&dragged, &rolled}) {
        EXPECT_GT(m->pictures, 140);
        EXPECT_EQ(m->own, 0) << "the tug is not drawn from its own cockpit";
        EXPECT_EQ(m->other, m->pictures) << "the other ship in every picture";
        EXPECT_GT(m->frame_apart, m->pictures / 2);
        EXPECT_LT(m->most, 0.001);
    }
}

TEST(long_ebb_drawn_turn, a_struck_ship_stays_as_its_shield_turned_as_it_is_where_it_is_drawn) {
    SKIP_WITHOUT_LARGE_FILES();
    turning_fight f("starspeed_long_ebb_drawn_turn_shield");
    ASSERT_TRUE(f.open());
    ASSERT_TRUE(f.cockpit->show_cinematic(index_of_view("chase")));
    f.walk->run_ticks(30);
    auto& screen = *f.cockpit;
    auto& flash = f.world().bodies[static_cast<std::size_t>(f.other)].flash;
    f.walk->feed(key("key:q", true));
    // The other ship struck between two frames (its shield's boxes for two frames): the frame after
    // shows it so and counts the hit down, and so does the next; the one after that shows the ship.
    // Between the frames the look taken again sees the count as the last frame left it, so in the
    // pictures before the first of them it is still the ship, and in those after the second the
    // look again has the ship where the frame showed the shield.
    int struck_at = -1;
    int ship_before = 0, shield = 0, shield_kept = 0, ship_after = 0, pictures = 0;
    std::int64_t done = 0;
    for (int r = 1; r <= 240; ++r) {
        f.keep_the_other_turning();
        if (r == 60) {
            flash = static_cast<std::uint8_t>(-2);
            struck_at = screen.frames();
        }
        const std::int64_t due = std::int64_t{r} * 70 / 60;
        if (due > done) {
            ASSERT_TRUE(f.walk->run_ticks(static_cast<std::uint64_t>(due - done)));
            done = due;
        }
        const auto part = static_cast<std::int32_t>((std::int64_t{r} * 70 % 60) * 65536 / 60);
        if (part == 0 || struck_at < 0)
            continue;
        f.run.session->draw(part);
        const auto frames_since = screen.frames() - struck_at;
        if (frames_since > 4)
            break;
        for (const auto& item : screen.drawn_things()) {
            if (item.sky || item.scenery || item.index != f.other)
                continue;
            ++pictures;
            const auto attitude = screen.drawn_attitude(item.index, part);
            ASSERT_TRUE(attitude);
            // (The Long Ebb tips no ship: a shield and a ship are both turned by the attitude.)
            EXPECT_EQ(item.orientation, games::combat::orientation_of(*attitude))
                << "picture " << r << " frames since the hit " << frames_since;
            const bool boxes = item.how == screens::seen_object::as::shield;
            if (frames_since == 0)
                ship_before += !boxes;
            else if (frames_since <= 2) {
                EXPECT_TRUE(boxes) << "picture " << r << " frames since the hit " << frames_since;
                shield += boxes;
                shield_kept += boxes && frames_since == 2 && flash == 0;
            } else
                ship_after += !boxes;
        }
    }
    f.walk->feed(key("key:q", false));
    EXPECT_GE(pictures, 12);
    EXPECT_GT(ship_before, 0) << "the frame before the hit was counted showed the ship";
    EXPECT_GE(shield, 6) << "two frames of pictures as the shield's boxes";
    EXPECT_GT(shield_kept, 0) << "the shield kept where the look taken again has the ship";
    EXPECT_GT(ship_after, 0) << "the ship again once the hit is counted down";
}
