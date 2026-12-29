// The Long Ebb's cinematic views (`layouts/cinematic.json`): the file reads and checks clean, the
// cinematic key goes through the four views of the tug in their order and back, the views that
// come by themselves are not in that cycle, every camera stands outside the hull it looks at and in
// the world, and each view shows the tug (or the craft) in the middle of a picture that is not the
// ordinary view's. Set EBB_CINEMATIC_SHOTS to a folder to have the pictures the tests look at
// written there (960 x 540).
#include "content/content.h"
#include "formats/modern/png.h"
#include "games/common/campaign/campaign.h"
#include "games/common/replay.h"
#include "games/common/screens/cinematic_layout.h"
#include "games/common/screens/screens.h"
#include "games/common/session.h"
#include "games/common/world/components.h"
#include "games/long_ebb/tests/long_ebb_pilot.h"
#include "games/long_ebb/tests/long_ebb_play.h"
#include "games/long_ebb/tests/long_ebb_run.h"
#include "games/wide/combat/contact.h"
#include "games/wide/combat/wide_fight.h"
#include "games/wide/screens/wide_combat_screen.h"
#include "games/wide/supply/cinematic_layout_json.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <gtest/gtest.h>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace {

using namespace starspeed;
using namespace long_ebb_tests;
namespace screens = starspeed::games::screens;
namespace wide = starspeed::games::combat::wide;
using screens::cinematic_event;

/// The pack's views, read from its file.
screens::cinematic_layout the_layout() {
    auto read = games::supply::read_cinematic_layout(text_of("layouts/cinematic.json"),
                                                     "layouts/cinematic.json");
    EXPECT_TRUE(read) << (read ? "" : read.error().message);
    return read ? *read : screens::cinematic_layout{};
}

/// The index of the view named `id` in the file.
int index_of(const screens::cinematic_layout& layout, const std::string& id) {
    for (std::size_t i = 0; i < layout.views.size(); ++i)
        if (layout.views[i].id == id)
            return static_cast<int>(i);
    return -1;
}

/// The game started to a new game on its chart, and the cockpit of a system opened from it, the
/// ship come out of the drive with no fleet about, at rest.
struct quiet_fight {
    explicit quiet_fight(const char* saves, const char* system = "Harbour")
        : run(fresh_dir(saves)), system_(system) {}

    ::testing::AssertionResult begin() {
        if (auto ok = run.start(); !ok)
            return ok;
        walk = std::make_unique<games::headless_run>(*run.session);
        if (!through_the_title(*walk))
            return ::testing::AssertionFailure() << "the title does not end";
        if (!new_game(*walk) || walk->screen_name() != "room.bridge" ||
            !leave_the_first_talk(*walk, *run.session, *run.game))
            return ::testing::AssertionFailure() << "a new game does not open the chart";
        entt::entity where = entt::null;
        for (const auto e : run.game->world().view<games::star_system_info>())
            if (run.game->world().get<games::star_system_info>(e).name == system_)
                where = e;
        if (where == entt::null)
            return ::testing::AssertionFailure() << "no system " << system_;
        auto screen = run.game->make_cockpit(where);
        screen_ = dynamic_cast<screens::wide_combat_screen*>(screen.get());
        if (!screen_)
            return ::testing::AssertionFailure() << "the cockpit does not open";
        screen_->come_out_of_drive();
        run.session->screens().push(std::move(screen));
        walk->run_ticks(700); // (the way in)
        world().bodies[0].speed = 0;
        return hold(8) ? ::testing::AssertionSuccess()
                       : ::testing::AssertionFailure() << "no cockpit";
    }

    /// Runs `ticks` of the fight with the tug at rest (a craft that is flown is let go as it is).
    /// False if the screen is no longer on top.
    bool hold(int ticks) {
        for (int done = 0; done < ticks; done += 10) {
            if (viewpoint_craft_ < 0)
                world().bodies[0].speed = 0;
            if (!walk->run_ticks(static_cast<std::uint64_t>(std::min(10, ticks - done))) ||
                run.session->screens().top() != screen_)
                return false;
        }
        return true;
    }

    screens::wide_combat_screen& screen() { return *screen_; }
    static wide::wide_world& world_of(screens::wide_combat_screen& s) {
        return const_cast<wide::wide_world&>(s.sim().wide()->world_ref());
    }
    wide::wide_world& world() { return world_of(*screen_); }

    /// Launches a craft of the kind (0 the maul, 2 the hornet) and flies it, with the tug at rest.
    int fly_craft(int kind) {
        const int craft = world().launch_missile(kind, -1);
        if (craft < 2)
            return -1;
        auto& b = world().bodies[static_cast<std::size_t>(craft)];
        b.eject = 0, b.release_left = 0, b.turn_rate = 0;
        world().viewpoint = craft;
        viewpoint_craft_ = craft;
        hold(8);
        return craft;
    }

    long_ebb_run run;
    std::unique_ptr<games::headless_run> walk;

private:
    screens::wide_combat_screen* screen_ = nullptr;
    std::string system_;
    int viewpoint_craft_ = -1;
};

/// The name each view flashes when it comes up: its id in capitals, but for the dock's own word.
std::string name_of(const std::string& id) {
    if (id == "dock")
        return "DOCKING";
    std::string out = id;
    for (char& c : out)
        c = c == '_' ? ' ' : static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    return out;
}

/// The colour of the picture (1920 x 1080) at a place.
struct rgb {
    int r, g, b;
};
rgb at(const content::image& picture, int x, int y) {
    const auto* p =
        &picture.pixels[(static_cast<std::size_t>(y) * 1920 + static_cast<std::size_t>(x)) * 4];
    return {p[0], p[1], p[2]};
}

/// How many pixels of the middle third of the picture are lit (not the black of space, nor a star
/// or a speck of dust).
int lit_in_the_middle(const content::image& picture) {
    int lit = 0;
    for (int y = 360; y < 720; ++y)
        for (int x = 640; x < 1280; ++x) {
            const auto c = at(picture, x, y);
            lit += std::max({c.r, c.g, c.b}) > 40;
        }
    return lit;
}

/// How many pixels of the picture differ between two.
int differing(const content::image& a, const content::image& b) {
    int n = 0;
    for (int y = 0; y < 1080; ++y)
        for (int x = 0; x < 1920; ++x) {
            const auto p = at(a, x, y), q = at(b, x, y);
            n += p.r != q.r || p.g != q.g || p.b != q.b;
        }
    return n;
}

/// Writes the picture, halved to 960 x 540, to `name` in the folder EBB_CINEMATIC_SHOTS (nothing
/// when it is not set).
void shoot(const content::image& picture, const std::string& name) {
    const char* const folder = std::getenv("EBB_CINEMATIC_SHOTS");
    if (!folder || picture.format != content::pixel_format::rgba8 || picture.width != 1920)
        return;
    content::image small;
    small.width = 960, small.height = 540;
    small.format = content::pixel_format::rgba8;
    small.pixels.resize(960 * 540 * 4);
    for (int y = 0; y < 540; ++y)
        for (int x = 0; x < 960; ++x)
            for (int c = 0; c < 4; ++c) {
                int sum = 0;
                for (int j = 0; j < 2; ++j)
                    for (int i = 0; i < 2; ++i)
                        sum += picture.pixels[(static_cast<std::size_t>(2 * y + j) * 1920 +
                                               static_cast<std::size_t>(2 * x + i)) *
                                                  4 +
                                              static_cast<std::size_t>(c)];
                small.pixels[(static_cast<std::size_t>(y) * 960 + static_cast<std::size_t>(x)) * 4 +
                             static_cast<std::size_t>(c)] = static_cast<std::uint8_t>(sum / 4);
            }
    std::filesystem::create_directories(folder);
    if (const auto png = formats::encode_png(small))
        std::ofstream(std::filesystem::path(folder) / name, std::ios::binary)
            .write(reinterpret_cast<const char*>(png->data()),
                   static_cast<std::streamsize>(png->size()));
}

/// Whether a camera at `eye` is clear of the hull of the body `of` (a body of scenery's own hull
/// boxes, as the fight keeps ships out of them).
bool outside_the_hull(wide::wide_world& world, int of, const wide::free_eye& eye) {
    const auto probe = wide::shape_of({}, 2);
    wide::pose camera;
    camera.at = eye.at;
    const auto* scenery = world.scenery_hull(of);
    return !wide::touch(probe, camera, scenery ? *scenery : world.shape_of_body(of),
                        world.pose_of(of))
                .hit;
}

/// The world's bound on each axis in fine units (about 1.5 * 2^30).
constexpr std::int64_t world_bound = std::int64_t{3} << 29;

bool in_the_world(const wide::vec& v) {
    return std::abs(std::int64_t{v.x}) <= world_bound &&
           std::abs(std::int64_t{v.y}) <= world_bound && std::abs(std::int64_t{v.z}) <= world_bound;
}

} // namespace

TEST(long_ebb_cinematic, the_file_reads_and_has_no_warning_for_a_game_that_launches_three_craft) {
    const auto layout = the_layout();
    EXPECT_EQ(layout.views.size(), 9u);
    EXPECT_TRUE(
        games::supply::check_cinematic_game(layout, {.wide_world = true, .launch_kinds = 3}, "x"));
    for (const auto& w : games::supply::cinematic_warnings(layout))
        ADD_FAILURE() << w.place << ": " << w.what;
    EXPECT_FALSE(layout.free) << "the free camera is a later package";
}

TEST(long_ebb_cinematic,
     the_cycle_of_the_tug_is_bow_stern_hero_chase_and_the_others_come_by_themselves) {
    const auto layout = the_layout();
    std::vector<std::string> in_the_cycle, by_themselves;
    for (const auto& v : layout.views) {
        if (v.for_ == screens::cinematic_for::craft)
            continue;
        (v.cycle ? in_the_cycle : by_themselves).push_back(v.id);
        // Only the ones that come by themselves are for events of the tug; the hero is both.
        if (!v.cycle) {
            EXPECT_FALSE(v.autos.empty()) << v.id;
        }
    }
    EXPECT_EQ(in_the_cycle, (std::vector<std::string>{"bow", "stern", "hero", "chase"}));
    EXPECT_EQ(by_themselves, (std::vector<std::string>{"dock", "launch", "wreck"}));
    // The events and their times.
    const auto shot = [&](const char* id, cinematic_event on) -> int {
        const auto* v = layout.find(id);
        if (!v)
            return -1;
        for (const auto& t : v->autos)
            if (t.on == on)
                return t.seconds;
        return -1;
    };
    EXPECT_EQ(shot("launch", cinematic_event::launch), 4);
    EXPECT_EQ(shot("dock", cinematic_event::docked), 0);
    EXPECT_EQ(shot("dock", cinematic_event::dock_approach), 0);
    EXPECT_EQ(shot("wreck", cinematic_event::destroyed), 4);
    EXPECT_EQ(shot("hero", cinematic_event::arrive), 4);
    EXPECT_EQ(shot("craft_chase", cinematic_event::recall_home), 4);
    // The chase is the one to fly from; the others look.
    EXPECT_EQ(layout.find("chase")->mode, screens::cinematic_mode::steer);
    EXPECT_EQ(layout.find("hero")->mode, screens::cinematic_mode::look);
}

TEST(long_ebb_cinematic, the_muzzle_is_the_lances_and_the_glows_are_the_three_bells_throats) {
    const auto layout = the_layout();
    ASSERT_TRUE(layout.muzzle);
    // The lance is slung along the port side (left, negative x), run out to the bow.
    EXPECT_LT(layout.muzzle->x, 0);
    EXPECT_GT(layout.muzzle->y, 500);
    ASSERT_EQ(layout.glows.size(), 3u);
    for (const auto& g : layout.glows) {
        EXPECT_LT(g.at.y, -400) << "astern";
        EXPECT_TRUE(g.throttle);
        EXPECT_GE(g.colour, 1);
        EXPECT_LE(g.colour, 239) << "an entry of the palette that the world is drawn in";
    }
    // Three bells in a row, the starboard outer mount capped: none out at the right end.
    EXPECT_LT(layout.glows[0].at.x, layout.glows[1].at.x);
    EXPECT_LT(layout.glows[1].at.x, layout.glows[2].at.x);
    EXPECT_LT(layout.glows[2].at.x, 100);
}

TEST(long_ebb_cinematic,
     f2_goes_through_the_four_views_of_the_tug_in_order_and_back_to_the_ordinary_view) {
    SKIP_WITHOUT_LARGE_FILES();
    const auto layout = the_layout();
    quiet_fight game("starspeed_long_ebb_cinematic_cycle");
    ASSERT_TRUE(game.begin());
    auto& screen = game.screen();
    const std::vector<int> want{index_of(layout, "bow"), index_of(layout, "stern"),
                                index_of(layout, "hero"), index_of(layout, "chase")};
    EXPECT_EQ(screen.cinematic_cycle(), want);
    EXPECT_EQ(screen.cinematic_shown(), -1);
    for (int round = 0; round < 2; ++round) {
        for (const int index : want) {
            ASSERT_TRUE(press(*game.walk, "key:f2"));
            EXPECT_EQ(screen.cinematic_shown(), index)
                << layout.views[static_cast<std::size_t>(index)].id;
            EXPECT_FALSE(screen.cinematic_automatic());
        }
        ASSERT_TRUE(press(*game.walk, "key:f2"));
        EXPECT_EQ(screen.cinematic_shown(), -1);
        EXPECT_TRUE(screen.free_camera_on()) << "after the last view, the free camera";
        ASSERT_TRUE(press(*game.walk, "key:f2"));
        EXPECT_FALSE(screen.free_camera_on()) << "and after it, the ordinary view";
        EXPECT_EQ(screen.cinematic_shown(), -1);
    }
}

TEST(long_ebb_cinematic, every_view_has_a_name_that_fits_the_corner_and_the_banner_is_the_default) {
    const auto layout = the_layout();
    EXPECT_EQ(layout.banner, screens::cinematic_banner{}) << "shown for 5 seconds, in the defaults";
    EXPECT_TRUE(layout.banner.show);
    EXPECT_EQ(layout.banner.seconds, 5);
    ASSERT_EQ(layout.views.size(), 9u);
    for (const auto& v : layout.views) {
        const auto name = v.shown_label();
        EXPECT_EQ(name, name_of(v.id)) << v.id;
        EXPECT_FALSE(name.empty()) << v.id;
        EXPECT_LE(name.size(), screens::cinematic_view::most_label) << v.id;
        // (At the body font's widest letters, 8 pixels, twenty letters are 160 of a picture 320
        // wide or more, with the margin to spare: it fits the corner.)
        EXPECT_LE(name.size() * 8 + 2 * layout.banner.margin, 320u) << v.id;
        EXPECT_TRUE(std::ranges::all_of(name, [](char c) { return c >= 0x20 && c <= 0x7E; }))
            << v.id;
    }
    EXPECT_EQ(layout.find("craft_chase")->shown_label(), "CRAFT CHASE");
    EXPECT_EQ(layout.find("dock")->label, "DOCKING");
}

TEST(long_ebb_cinematic,
     f2_flashes_the_name_of_each_view_in_the_top_right_corner_for_five_seconds) {
    SKIP_WITHOUT_LARGE_FILES();
    const auto layout = the_layout();
    quiet_fight game("starspeed_long_ebb_cinematic_banner");
    ASSERT_TRUE(game.begin());
    auto& screen = game.screen();
    EXPECT_FALSE(screen.view_name_banner().visible()) << "the ordinary view has no banner";
    for (const char* id : {"bow", "stern", "hero", "chase"}) {
        ASSERT_TRUE(press(*game.walk, "key:f2"));
        EXPECT_EQ(screen.cinematic_shown(), index_of(layout, id));
        EXPECT_TRUE(screen.view_name_banner().visible()) << id;
        EXPECT_EQ(screen.view_name_banner().label(), name_of(id)) << id;
        // Five seconds at 70 ticks a second, less the few ticks of the press.
        EXPECT_GT(screen.view_name_banner().ticks_left(), 340) << id;
        EXPECT_LE(screen.view_name_banner().ticks_left(), 350) << id;
    }
    ASSERT_TRUE(press(*game.walk, "key:f2"));
    EXPECT_EQ(screen.cinematic_shown(), -1);
    EXPECT_EQ(screen.view_name_banner().label(), "FREE CAMERA");
    ASSERT_TRUE(press(*game.walk, "key:f2"));
    EXPECT_FALSE(screen.view_name_banner().visible());

    // The bow stands still with the tug at rest: its picture with the name and without it differ
    // in the top right corner and nowhere else.
    ASSERT_TRUE(press(*game.walk, "key:f2"));
    ASSERT_EQ(screen.cinematic_shown(), index_of(layout, "bow"));
    game.hold(10);
    const auto named = game.walk->picture();
    shoot(named, "bow_named.png");
    // (The tug is held where it was: at rest it still moves a little, some 77 256ths of a unit
    // down in these five seconds, and the dust, placed to the nearest unit of its finer place,
    // shows that much of a move as the meshes do.)
    const auto still = game.world().bodies[0].at;
    for (int i = 0; i < 36; ++i) {
        game.world().bodies[0].at = game.world().bodies[0].previous = still;
        game.hold(10);
    }
    game.world().bodies[0].at = game.world().bodies[0].previous = still;
    ASSERT_FALSE(screen.view_name_banner().visible());
    const auto bare = game.walk->picture();
    int left = 1920, top = 1080, right = -1, bottom = -1, changed = 0;
    for (int y = 0; y < 1080; ++y)
        for (int x = 0; x < 1920; ++x) {
            const auto p = at(named, x, y), q = at(bare, x, y);
            if (p.r != q.r || p.g != q.g || p.b != q.b) {
                left = std::min(left, x), right = std::max(right, x);
                top = std::min(top, y), bottom = std::max(bottom, y);
                ++changed;
            }
        }
    EXPECT_GT(changed, 300) << "the name was drawn";
    EXPECT_GT(left, 1920 * 6 / 10);
    EXPECT_LT(bottom, 1080 / 5);
    EXPECT_GT(right, 1920 - 1920 / 12) << "to the corner's edge";
    EXPECT_LT(top, 1080 / 20);
}

namespace {
/// How far (units) the camera is from where the view keeps it from body `index`, as the screen
/// draws that body: `at` of the view in the body's own axes.
double off_the_view(screens::wide_combat_screen& screen, const screens::cinematic_view& view,
                    int index) {
    const auto eye = screen.cinematic_eye();
    const auto at = screen.drawn_at(index);
    const auto att = screen.drawn_attitude(index);
    if (!eye || !at || !att)
        return 1e9;
    const auto kept =
        wide::rotate(*att, wide::vec64{std::int64_t{view.at.x} * 256, std::int64_t{view.at.y} * 256,
                                       std::int64_t{view.at.z} * 256});
    return std::sqrt(std::pow(double(eye->at.x) - (at->x + kept.x), 2) +
                     std::pow(double(eye->at.y) - (at->y + kept.y), 2) +
                     std::pow(double(eye->at.z) - (at->z + kept.z), 2)) /
           256.0;
}

/// How far (degrees) the body `index` is drawn turned from `then`.
double turned_from(screens::wide_combat_screen& screen, int index, const wide::mat& then) {
    const auto att = screen.drawn_attitude(index);
    if (!att)
        return 0;
    double trace = 0;
    for (int i = 0; i < 3; ++i)
        for (int k = 0; k < 3; ++k)
            trace += double((*att)[static_cast<std::size_t>(i * 3 + k)]) *
                     double(then[static_cast<std::size_t>(i * 3 + k)]);
    trace /= 1073741824.0 * 1073741824.0 / 1.0;
    return std::acos(std::clamp((trace - 1) / 2, -1.0, 1.0)) * 180.0 / 3.14159265358979;
}
} // namespace

TEST(long_ebb_cinematic, the_chase_view_keeps_its_place_from_a_tug_that_flies_and_is_steered) {
    SKIP_WITHOUT_LARGE_FILES();
    const auto layout = the_layout();
    const auto& chase = *layout.find("chase");
    quiet_fight game("starspeed_long_ebb_cinematic_chase");
    ASSERT_TRUE(game.begin());
    ASSERT_TRUE(game.screen().show_cinematic(index_of(layout, "chase")));
    auto& screen = game.screen();
    // The tug is flown at a speed and turned 1.4 degrees at each of the fight's frames, as a hand
    // on the mouse turns it (the turn is made in the frame and drawn between the frames): 0.3
    // degrees a tick, a fifth of a frame's turn or a quarter of it.
    constexpr std::int64_t per_frame = 1.4 / 360.0 * 4294967296.0;
    std::int64_t heading = 0;
    game.world().bodies[0].facing = wide::from_angles(0, 0, 0);
    int frames = screen.frames();
    const auto before = *screen.drawn_attitude(0);
    double flying = 0, starting = 0, turning = 0, after_the_stop = 0;
    for (int tick = 0; tick < 700; ++tick) {
        game.world().bodies[0].speed = 36;
        ASSERT_TRUE(game.walk->run_ticks(1));
        ASSERT_EQ(screen.cinematic_shown(), index_of(layout, "chase"));
        // (Measured as the tick left it, before the turn is put into the frame that ran: the
        // camera was stepped before it.)
        const double off = off_the_view(screen, chase, 0);
        if (screen.frames() != frames) {
            frames = screen.frames();
            if (tick >= 200 && tick < 400)
                heading += per_frame;
            game.world().bodies[0].facing =
                wide::from_angles(static_cast<std::uint32_t>(heading), 0, 0);
        }
        if (tick >= 100 && tick < 200)
            flying = std::max(flying, off);
        if (tick >= 200 && tick < 230)
            starting = std::max(starting, off);
        if (tick >= 300 && tick < 400)
            turning = std::max(turning, off);
        if (tick >= 400 && tick < 460)
            after_the_stop = std::max(after_the_stop, off);
    }
    EXPECT_GT(turned_from(screen, 0, before), 50.0) << "the tug turned";
    // (A camera that lagged the place and the attitude alone would be 7 units off at a steady
    // speed and 45 off under the steady turn, at its start and after its stop.)
    EXPECT_LT(flying, 1.0);
    EXPECT_LT(starting, 4.0);
    EXPECT_LT(turning, 2.0);
    EXPECT_LT(after_the_stop, 2.0);
}

TEST(long_ebb_cinematic, the_craft_chase_view_keeps_its_place_from_the_craft_after_the_pause) {
    SKIP_WITHOUT_LARGE_FILES();
    const auto layout = the_layout();
    const auto& chase = *layout.find("craft_chase");
    quiet_fight game("starspeed_long_ebb_cinematic_chase");
    ASSERT_TRUE(game.begin());
    const int craft = game.fly_craft(2);
    ASSERT_GE(craft, 2);
    game.screen().end_cinematic();
    ASSERT_TRUE(game.screen().show_cinematic(index_of(layout, "craft_chase")));
    auto& screen = game.screen();
    // The pause is opened six times, at places in the fight's frames that are not the same, for
    // 30 ticks each; the camera is measured for 80 ticks after each.
    double steady = 0, worst_after = 0;
    int next_pause = 250, last_pause = -1000;
    for (int tick = 0; tick < 1500; ++tick) {
        game.world().bodies[static_cast<std::size_t>(craft)].speed = 255;
        if (tick == next_pause) {
            ASSERT_TRUE(press(*game.walk, "key:escape"));
            ASSERT_NE(game.run.session->screens().top(), &screen)
                << "the pause is over the cockpit";
            ASSERT_TRUE(game.walk->run_ticks(30));
            ASSERT_TRUE(press(*game.walk, "key:escape"));
            ASSERT_EQ(game.run.session->screens().top(), &screen) << "back from the pause";
            last_pause = tick;
            next_pause += 203;
        }
        ASSERT_TRUE(game.walk->run_ticks(1));
        ASSERT_EQ(screen.cinematic_shown(), index_of(layout, "craft_chase")) << tick;
        const double off = off_the_view(screen, chase, craft);
        if (tick >= 200 && tick < 250)
            steady = std::max(steady, off);
        if (tick - last_pause < 80)
            worst_after = std::max(worst_after, off);
    }
    // (Without the camera taking the first moving tick after a pause as it is, the camera is up
    // to 19 units off a craft that flies at 8 units a tick, in some of the places in a frame.)
    EXPECT_LT(steady, 4.0);
    EXPECT_LT(worst_after, 6.0);
}

TEST(long_ebb_cinematic, a_craft_has_its_own_two_views_in_its_own_cycle) {
    SKIP_WITHOUT_LARGE_FILES();
    const auto layout = the_layout();
    for (const int kind : {0, 2}) {
        quiet_fight game("starspeed_long_ebb_cinematic_craft_cycle");
        ASSERT_TRUE(game.begin());
        ASSERT_GE(game.fly_craft(kind), 2);
        const std::vector<int> want{index_of(layout, "craft_chase"),
                                    index_of(layout, "craft_side")};
        EXPECT_EQ(game.screen().cinematic_cycle(), want) << kind;
        ASSERT_TRUE(press(*game.walk, "key:f2"));
        EXPECT_EQ(game.screen().cinematic_shown(), want[0]);
        ASSERT_TRUE(press(*game.walk, "key:f2"));
        EXPECT_EQ(game.screen().cinematic_shown(), want[1]);
        ASSERT_TRUE(press(*game.walk, "key:f2"));
        EXPECT_EQ(game.screen().cinematic_shown(), -1);
    }
}

TEST(long_ebb_cinematic, every_camera_stands_outside_the_hull_and_in_the_world_through_its_motion) {
    SKIP_WITHOUT_LARGE_FILES();
    const auto layout = the_layout();
    // (The views of the ship, in a fight where the tug is flown; the dock's has no target and aims
    // where its `look_at` would, at the origin.)
    for (const auto& view : layout.views) {
        if (view.for_ != screens::cinematic_for::ship)
            continue;
        quiet_fight game("starspeed_long_ebb_cinematic_places");
        ASSERT_TRUE(game.begin());
        ASSERT_TRUE(game.screen().show_cinematic(index_of(layout, view.id))) << view.id;
        // Through its motion: a drift goes to and fro in 32 seconds, an orbit turns for 60.
        for (int step = 0; step < 24; ++step) {
            ASSERT_TRUE(game.hold(step < 4 ? 10 : 200))
                << view.id << " step " << step << " on " << game.walk->screen_name();
            const auto eye = game.screen().cinematic_eye();
            ASSERT_TRUE(eye) << view.id;
            EXPECT_TRUE(outside_the_hull(game.world(), 0, *eye)) << view.id << " step " << step;
            EXPECT_TRUE(in_the_world(eye->at)) << view.id;
            EXPECT_EQ(eye->viewer, 0);
        }
    }
}

TEST(long_ebb_cinematic, the_camera_of_a_craft_view_stands_outside_the_craft_and_in_the_world) {
    SKIP_WITHOUT_LARGE_FILES();
    const auto layout = the_layout();
    for (const int kind : {0, 2}) {
        for (const auto& view : layout.views) {
            if (view.for_ != screens::cinematic_for::craft)
                continue;
            quiet_fight game("starspeed_long_ebb_cinematic_craft_places");
            ASSERT_TRUE(game.begin());
            const int craft = game.fly_craft(kind);
            ASSERT_GE(craft, 2);
            ASSERT_TRUE(game.screen().show_cinematic(index_of(layout, view.id))) << view.id;
            for (int step = 0; step < 12; ++step) {
                game.hold(step < 4 ? 10 : 200);
                const auto eye = game.screen().cinematic_eye();
                ASSERT_TRUE(eye) << view.id;
                EXPECT_TRUE(outside_the_hull(game.world(), craft, *eye)) << view.id << " " << kind;
                EXPECT_TRUE(in_the_world(eye->at)) << view.id;
                EXPECT_EQ(eye->viewer, craft);
            }
        }
    }
}

TEST(long_ebb_cinematic,
     each_view_shows_the_tug_in_the_middle_of_a_picture_that_is_not_the_ordinary_view) {
    SKIP_WITHOUT_LARGE_FILES();
    const auto layout = the_layout();
    quiet_fight game("starspeed_long_ebb_cinematic_pictures");
    ASSERT_TRUE(game.begin());
    game.hold(12);
    const auto ordinary = game.walk->picture();
    shoot(ordinary, "ordinary.png");
    ASSERT_EQ(ordinary.width, 1920);
    for (const auto& view : layout.views) {
        if (view.for_ != screens::cinematic_for::ship)
            continue;
        const int index = index_of(layout, view.id);
        game.screen().end_cinematic();
        ASSERT_TRUE(game.screen().show_cinematic(index)) << view.id;
        // (The chase and the orbits have time to come to where they stand.)
        game.hold(view.id == "chase" ? 300 : 60);
        const auto picture = game.walk->picture();
        shoot(picture, view.id + ".png");
        EXPECT_GT(differing(picture, ordinary), 200000) << view.id << " is not the ordinary view";
        // The tug stands in the middle third: a good part of it is lit by the tug's paint and
        // steel, where the ordinary view's middle is sky and the sights.
        EXPECT_GT(lit_in_the_middle(picture), 60000) << view.id << " shows the tug in the middle";
    }
    game.screen().end_cinematic();
}

TEST(long_ebb_cinematic, the_views_of_a_craft_show_the_craft_in_the_middle) {
    SKIP_WITHOUT_LARGE_FILES();
    const auto layout = the_layout();
    for (const int kind : {0, 2}) {
        quiet_fight game("starspeed_long_ebb_cinematic_craft_pictures");
        ASSERT_TRUE(game.begin());
        const int craft = game.fly_craft(kind);
        ASSERT_GE(craft, 2);
        // (The craft is held still in open space, with the tug a little way off behind it.)
        auto& world = game.world();
        const auto tug_at = world.bodies[0].at;
        put_body(world, craft, tug_at.x / 256, tug_at.y / 256 + 1500, tug_at.z / 256 + 100);
        world.bodies[static_cast<std::size_t>(craft)].speed = 0;
        for (const auto& view : layout.views) {
            if (view.for_ != screens::cinematic_for::craft)
                continue;
            game.screen().end_cinematic();
            ASSERT_TRUE(game.screen().show_cinematic(index_of(layout, view.id))) << view.id;
            game.hold(view.id == "craft_chase" ? 300 : 60);
            const auto picture = game.walk->picture();
            shoot(picture, std::string(kind == 0 ? "maul_" : "hornet_") + view.id + ".png");
            EXPECT_GT(lit_in_the_middle(picture), 20000) << view.id << " " << kind;
        }
    }
}

TEST(long_ebb_cinematic, the_shots_that_come_by_themselves_show_their_views_for_their_seconds) {
    SKIP_WITHOUT_LARGE_FILES();
    const auto layout = the_layout();
    const struct {
        cinematic_event what;
        const char* view;
    } shots[] = {{cinematic_event::launch, "launch"},
                 {cinematic_event::arrive, "hero"},
                 {cinematic_event::destroyed, "wreck"}};
    for (const auto& s : shots) {
        quiet_fight game("starspeed_long_ebb_cinematic_shots");
        ASSERT_TRUE(game.begin());
        // (A launch is of a hornet let go from its bay, which the tug does not fly.)
        if (s.what == cinematic_event::launch)
            game.world().launch_missile(2, -1);
        game.screen().note_cinematic_event(s.what);
        game.hold(10);
        EXPECT_EQ(game.screen().cinematic_shown(), index_of(layout, s.view)) << s.view;
        EXPECT_TRUE(game.screen().cinematic_automatic()) << s.view;
        // (The name of the shot is flashed in the corner as it begins.)
        EXPECT_TRUE(game.screen().view_name_banner().visible()) << s.view;
        EXPECT_EQ(game.screen().view_name_banner().label(), name_of(s.view)) << s.view;
        game.hold(30);
        shoot(game.walk->picture(), std::string("auto_") + s.view + "_early.png");
        game.hold(120); // (2 seconds in)
        EXPECT_EQ(game.screen().cinematic_shown(), index_of(layout, s.view)) << s.view;
        shoot(game.walk->picture(), std::string("auto_") + s.view + ".png");
        game.hold(300); // (past 4 seconds)
        if (s.what != cinematic_event::destroyed) {
            EXPECT_EQ(game.screen().cinematic_shown(), -1) << s.view << " is over";
        }
    }
    // A craft let go and flown (the hornet): the craft's view, as it is let go.
    {
        quiet_fight game("starspeed_long_ebb_cinematic_shots");
        ASSERT_TRUE(game.begin());
        ASSERT_GE(game.fly_craft(2), 2);
        game.screen().note_cinematic_event(cinematic_event::launch);
        game.hold(10);
        EXPECT_EQ(game.screen().cinematic_shown(), index_of(layout, "craft_chase"));
        EXPECT_TRUE(game.screen().cinematic_automatic());
    }
    // A craft taken back in while the craft is flown: the craft's view.
    {
        quiet_fight game("starspeed_long_ebb_cinematic_shots");
        ASSERT_TRUE(game.begin());
        ASSERT_GE(game.fly_craft(2), 2);
        game.screen().note_cinematic_event(cinematic_event::recall_home);
        game.hold(10);
        EXPECT_EQ(game.screen().cinematic_shown(), index_of(layout, "craft_chase"));
        game.hold(450);
        EXPECT_EQ(game.screen().cinematic_shown(), -1);
    }
    // The approach to a port is kept and shows nothing yet.
    {
        quiet_fight game("starspeed_long_ebb_cinematic_shots");
        ASSERT_TRUE(game.begin());
        game.screen().note_cinematic_event(cinematic_event::dock_approach);
        game.hold(10);
        EXPECT_EQ(game.screen().cinematic_shown(), -1);
    }
}

TEST(long_ebb_cinematic, the_views_that_come_by_themselves_are_not_reached_by_the_key) {
    SKIP_WITHOUT_LARGE_FILES();
    const auto layout = the_layout();
    quiet_fight game("starspeed_long_ebb_cinematic_not_in_cycle");
    ASSERT_TRUE(game.begin());
    const auto cycle = game.screen().cinematic_cycle();
    for (const char* id : {"dock", "launch", "wreck"})
        EXPECT_EQ(std::count(cycle.begin(), cycle.end(), index_of(layout, id)), 0) << id;
}

TEST(long_ebb_cinematic,
     the_dock_view_stands_clear_of_the_tug_and_the_ark_and_shows_the_tug_at_her_airlock) {
    SKIP_WITHOUT_LARGE_FILES();
    const auto layout = the_layout();
    quiet_fight game("starspeed_long_ebb_cinematic_dock");
    ASSERT_TRUE(game.begin());
    auto& world = game.world();
    // The tug is put at the docking place beside the ark's airlock, as `cockpit.json` gives it
    // (in her frame), and left there at rest.
    int ark = -1;
    for (int i = 0; i < world.count; ++i)
        if (world.bodies[static_cast<std::size_t>(i)].category == 8 &&
            world.bodies[static_cast<std::size_t>(i)].radius == 17000)
            ark = i;
    ASSERT_GE(ark, 0);
    const auto& ark_body = world.bodies[static_cast<std::size_t>(ark)];
    const auto dock = json_of("content/cockpit.json")
                          .at("scenery")
                          .at("second")
                          .at("places")
                          .at("harbour")
                          .at("dock");
    const auto at = dock.at("at");
    const auto turn = [&](std::size_t k) {
        return static_cast<wide::angle>(
                   static_cast<std::uint16_t>(dock.at("turn").at(k).get<int>()))
               << 16;
    };
    const auto off = wide::rotate(ark_body.facing, {at.at(0).get<std::int64_t>() * 256,
                                                    at.at(1).get<std::int64_t>() * 256,
                                                    at.at(2).get<std::int64_t>() * 256});
    auto& tug = world.bodies[0];
    tug.at = tug.previous = {static_cast<std::int32_t>(ark_body.at.x + off.x),
                             static_cast<std::int32_t>(ark_body.at.y + off.y),
                             static_cast<std::int32_t>(ark_body.at.z + off.z)};
    tug.facing = wide::multiply(ark_body.facing, wide::from_angles(turn(0), turn(1), turn(2)));
    tug.drift = {};
    tug.spin = {};
    tug.speed = 0;
    const int index = index_of(layout, "dock");
    ASSERT_TRUE(game.screen().show_cinematic(index));
    for (int step = 0; step < 8; ++step) {
        ASSERT_TRUE(game.hold(step < 3 ? 10 : 100));
        const auto eye = game.screen().cinematic_eye();
        ASSERT_TRUE(eye);
        EXPECT_TRUE(outside_the_hull(world, 0, *eye)) << step;
        EXPECT_TRUE(outside_the_hull(world, ark, *eye)) << step;
        EXPECT_TRUE(in_the_world(eye->at));
    }
    const auto picture = game.walk->picture();
    shoot(picture, "dock_at_the_ark.png");
    EXPECT_GT(lit_in_the_middle(picture), 60000);
}

namespace {

/// The body of scenery of a fight with that radius (the forge's 59,000, the ark's 17,000), or -1.
int scenery_of(wide::wide_world& world, int radius) {
    for (int i = 0; i < world.count; ++i)
        if (world.bodies[static_cast<std::size_t>(i)].category == 8 &&
            world.bodies[static_cast<std::size_t>(i)].radius == radius)
            return i;
    return -1;
}

/// Whether `p` (fine units) is in a box of `hull` of a body at `at`, turned `facing`.
bool in_boxes(const wide::shape& hull, const wide::vec& at, const wide::mat& facing,
              const wide::vec& p) {
    const auto v =
        wide::unrotate(facing, wide::vec64{std::int64_t{p.x} - at.x, std::int64_t{p.y} - at.y,
                                           std::int64_t{p.z} - at.z});
    for (const auto& b : hull.boxes) {
        wide::vec64 w{v.x - b.centre.x, v.y - b.centre.y, v.z - b.centre.z};
        if (b.turned)
            w = wide::unrotate(b.turn, w);
        if (std::abs(w.x) < b.half.x && std::abs(w.y) < b.half.y && std::abs(w.z) < b.half.z)
            return true;
    }
    return false;
}

/// Whether the straight line from `a` to `b` (fine units) passes through a box of `hull` of a
/// body at `at`, turned `facing` (the slabs of each box, in its own axes).
bool line_through_boxes(const wide::shape& hull, const wide::vec& at, const wide::mat& facing,
                        const wide::vec& a, const wide::vec& b) {
    const auto local = [&](const wide::vec& p) {
        return wide::unrotate(facing,
                              wide::vec64{std::int64_t{p.x} - at.x, std::int64_t{p.y} - at.y,
                                          std::int64_t{p.z} - at.z});
    };
    const auto la = local(a), lb = local(b);
    for (const auto& box : hull.boxes) {
        wide::vec64 p{la.x - box.centre.x, la.y - box.centre.y, la.z - box.centre.z};
        wide::vec64 q{lb.x - box.centre.x, lb.y - box.centre.y, lb.z - box.centre.z};
        if (box.turned) {
            p = wide::unrotate(box.turn, p);
            q = wide::unrotate(box.turn, q);
        }
        const double from[3] = {double(p.x), double(p.y), double(p.z)};
        const double to[3] = {double(q.x), double(q.y), double(q.z)};
        const double half[3] = {double(box.half.x), double(box.half.y), double(box.half.z)};
        double enter = 0, leave = 1;
        for (int k = 0; k < 3 && enter < leave; ++k) {
            const double d = to[k] - from[k];
            if (d == 0) {
                if (std::abs(from[k]) >= half[k])
                    leave = -1;
                continue;
            }
            double t0 = (-half[k] - from[k]) / d, t1 = (half[k] - from[k]) / d;
            if (t0 > t1)
                std::swap(t0, t1);
            enter = std::max(enter, t0);
            leave = std::min(leave, t1);
        }
        if (enter < leave)
            return true;
    }
    return false;
}

/// A place `local` (whole units, in the body's own axes) from the middle of `body`, in the world
/// (fine units).
wide::vec beside(const wide::body& body, const wide::vec64& local) {
    const auto off =
        wide::rotate(body.facing, wide::vec64{local.x * 256, local.y * 256, local.z * 256});
    return {static_cast<std::int32_t>(body.at.x + off.x),
            static_cast<std::int32_t>(body.at.y + off.y),
            static_cast<std::int32_t>(body.at.z + off.z)};
}

/// What a view showed of a flight at a large body, picture by picture (each tick).
struct hull_run {
    double most_off = 0;  ///< the most the camera was from the body flown (units)
    double most_jump = 0; ///< the most the camera moved in a tick beyond what the body flown did
    int in_hull = 0;      ///< ticks with the camera in the large body's hull or the flown body's
    int unseen = 0;       ///< ticks with the body flown not in the picture
    int hidden = 0;       ///< ticks with the large body's hull between the camera and it
    double flew = 0;      ///< how far the body flown went from where it began (units)
};

/// A flight at a large body of scenery.
struct hull_flight {
    const char* name;
    wide::vec64 from, to; ///< whole units, in the large body's axes
    /// Units short of the hull, on the line from `from` to `to`, where it begins; below 0: at
    /// `from`, in the large body's own attitude (its up the flown body's up), skimming the hull.
    double gap;
};

/// The body `flown` (0 the tug, else the craft) flown at `speed` along `f` at the body of scenery
/// `large` for `ticks`, with the view `view` shown, the camera measured at every tick as the
/// screen draws it.
hull_run fly_at_a_hull(quiet_fight& game, int large, int flown, const std::string& view,
                       const hull_flight& f, int speed, int ticks) {
    const auto layout = the_layout();
    auto& world = game.world();
    auto& screen = game.screen();
    const auto& big = world.bodies[static_cast<std::size_t>(large)]; // (it may turn)
    const auto* hull = world.scenery_hull(large);
    EXPECT_NE(hull, nullptr);
    if (!hull)
        return {};
    // Where it begins: `gap` units short of where the line first meets the hull.
    wide::vec64 start = f.from;
    const auto along = [&](double t, double len) {
        return wide::vec64{f.from.x + static_cast<std::int64_t>((f.to.x - f.from.x) * t / len),
                           f.from.y + static_cast<std::int64_t>((f.to.y - f.from.y) * t / len),
                           f.from.z + static_cast<std::int64_t>((f.to.z - f.from.z) * t / len)};
    };
    const double len =
        std::sqrt(std::pow(double(f.to.x - f.from.x), 2) + std::pow(double(f.to.y - f.from.y), 2) +
                  std::pow(double(f.to.z - f.from.z), 2));
    for (double t = 0; f.gap >= 0 && t < len; t += 16)
        if (in_boxes(*hull, big.at, big.facing, beside(big, along(t, len)))) {
            start = along(std::max(0.0, t - f.gap), len);
            break;
        }
    auto& b = world.bodies[static_cast<std::size_t>(flown)];
    b.at = b.previous = beside(big, start);
    b.set_facing(f.gap < 0 ? big.facing
                           : wide::wide_world::aimed_eye(0, b.at, beside(big, f.to)).facing);
    b.drift = {};
    b.spin = {};
    const auto began = b.at;
    if (flown != 0) { // (the tug waits a little further out)
        auto& tug = world.bodies[0];
        tug.at = tug.previous = beside(big, {start.x * 6 / 5, start.y * 6 / 5, start.z * 6 / 5});
        tug.drift = {};
    }
    screen.end_cinematic();
    const int index = index_of(layout, view);
    EXPECT_TRUE(screen.show_cinematic(index)) << view;
    const double half =
        std::tan(layout.views[static_cast<std::size_t>(index)].fov * 3.14159265358979 / 360.0);
    const auto apart = [](const wide::vec& p, const wide::vec& q) {
        return std::sqrt(std::pow(double(p.x) - q.x, 2) + std::pow(double(p.y) - q.y, 2) +
                         std::pow(double(p.z) - q.z, 2)) /
               256.0;
    };
    hull_run out;
    std::optional<wide::vec> last_eye, last_at;
    for (int tick = 0; tick < ticks; ++tick) {
        world.bodies[static_cast<std::size_t>(flown)].speed = speed;
        if (flown != 0)
            world.bodies[0].speed = 0;
        if (!game.walk->run_ticks(1))
            break;
        const auto eye = screen.cinematic_eye();
        const auto at = screen.drawn_at(flown);
        if (!eye || !at)
            continue;
        out.most_off = std::max(out.most_off, apart(eye->at, *at));
        if (last_eye && tick > 2)
            out.most_jump =
                std::max(out.most_jump, apart(eye->at, *last_eye) - apart(*at, *last_at));
        last_eye = eye->at, last_at = *at;
        // (The body flown as the camera was given it: where the screen draws it, which is where
        // the fight has it only at the frames.)
        const auto drawn_att = screen.drawn_attitude(flown);
        const wide::pose own{*at, drawn_att ? *drawn_att : b.facing};
        wide::pose probe_at;
        probe_at.at = eye->at;
        out.in_hull +=
            in_boxes(*hull, big.at, big.facing, eye->at) ||
            wide::touch(wide::shape_of({}, 2), probe_at, world.shape_of_body(flown), own).hit;
        // The body flown is in the picture: ahead of the camera, within the field of view across
        // and the 16:9 picture's up and down.
        const auto rel = wide::unrotate(eye->facing, wide::vec64{std::int64_t{at->x} - eye->at.x,
                                                                 std::int64_t{at->y} - eye->at.y,
                                                                 std::int64_t{at->z} - eye->at.z});
        out.unseen += !(rel.y > 0 && std::abs(double(rel.x)) < half * double(rel.y) &&
                        std::abs(double(rel.z)) < half * 9 / 16 * double(rel.y));
        // And nothing of the large body's hull is between them (the line to its middle).
        out.hidden += line_through_boxes(*hull, big.at, big.facing, eye->at, *at);
    }
    if (last_at)
        out.flew = apart(*last_at, began);
    return out;
}

/// How far a view keeps its camera from the body it is of (units): `at` of the view.
double kept_from(const screens::cinematic_view& view) {
    return std::sqrt(double(view.at.x) * view.at.x + double(view.at.y) * view.at.y +
                     double(view.at.z) * view.at.z);
}

/// The flights of `flights` at the body of scenery of `radius` in `system`, by the tug and by the
/// hornet, each in each of their views from outside: the camera is never in a hull, the body
/// flown is within the field of view in every picture and nothing of the large body's hull is on
/// the line between them (but for at most the ticks given where a view that turns about the body,
/// skimming the forge's flat bottom, passes behind a part of it: 5 for the hornet's side view and
/// 25 for the tug's stern, a view's place only just inside a part on its far side being kept just
/// out of that side), the camera is never further from it than the view keeps it (and a
/// twentieth for the chase's follow), and it moves in a tick by no more than the body flown and 48
/// units for the tug (the stern's view turning under the forge moves most; the bow's camera,
/// ahead of a tug that flies into the hull, is taken aside a little at each tick as the tug comes
/// up to it) and 200 for the hornet (its side view turning about it under the forge moves most:
/// where its place comes out from behind a part of the hull it is a cut, for the camera is kept
/// out of hulls, not from behind them).
void flights_keep_the_camera(const char* system, int radius,
                             const std::vector<hull_flight>& flights, bool hornet) {
    const auto layout = the_layout();
    for (const auto& f : flights) {
        quiet_fight game("starspeed_long_ebb_cinematic_hulls", system);
        ASSERT_TRUE(game.begin());
        const int large = scenery_of(game.world(), radius);
        ASSERT_GE(large, 0) << system;
        const int flown = hornet ? game.fly_craft(2) : 0;
        ASSERT_GE(flown, 0);
        const auto views = hornet ? std::vector<std::string>{"craft_chase", "craft_side"}
                                  : std::vector<std::string>{"chase", "stern", "bow"};
        for (const auto& id : views) {
            const auto r = fly_at_a_hull(game, large, flown, id, f, hornet ? 255 : 36, 700);
            const auto where = std::string(system) + " " + f.name + " " + id;
            EXPECT_GT(r.flew, hornet ? 1000.0 : 150.0) << where << ": it flew";
            EXPECT_EQ(r.in_hull, 0) << where;
            EXPECT_EQ(r.unseen, 0) << where;
            // (The views that turn about the body, skimming the bottom, pass behind parts of
            // it for at most these ticks.)
            const bool skims = f.gap < 0;
            const int behind_parts = skims && id == "craft_side" ? 5
                                     : skims && id == "stern"    ? 25
                                                                 : 0;
            EXPECT_LE(r.hidden, behind_parts) << where;
            EXPECT_LE(r.most_off, kept_from(*layout.find(id)) * 1.05) << where;
            EXPECT_LE(r.most_jump, hornet ? 200.0 : 48.0) << where;
        }
    }
}

} // namespace

TEST(long_ebb_cinematic, the_views_from_outside_keep_to_the_hornet_at_the_forge) {
    SKIP_WITHOUT_LARGE_FILES();
    // (The forge's axes: x right, y along the spine, z up; it is 20,804 x 112,690 x 23,418 units.
    // Before the camera knew the station's own boxes, it kept out of a cube of its radius, 94,000
    // units on a side, and stood 17,000 to 80,000 units from the craft by its side.)
    flights_keep_the_camera("Anvil", 59000,
                            {{"from the right", {40000, 0, 0}, {0, 0, 0}, 3000},
                             {"over the works", {0, 0, 40000}, {0, 0, 0}, 3000},
                             {"to the dock", {15000, -15074, -4391}, {6433, -15074, -4391}, 3000},
                             {"under the bottom", {0, 5000, -7440}, {0, 25000, -7440}, -1}},
                            true);
}

TEST(long_ebb_cinematic, the_views_from_outside_keep_to_the_tug_at_the_forge) {
    SKIP_WITHOUT_LARGE_FILES();
    flights_keep_the_camera("Anvil", 59000,
                            {{"from the right", {40000, 0, 0}, {0, 0, 0}, 900},
                             {"from the bow", {0, 60000, 0}, {0, 0, 0}, 900},
                             {"to the dock", {15000, -15074, -4391}, {6433, -15074, -4391}, 900},
                             {"under the bottom", {0, 5000, -7640}, {0, 25000, -7640}, -1}},
                            false);
}

TEST(long_ebb_cinematic, the_views_from_outside_keep_to_the_tug_at_the_ark) {
    SKIP_WITHOUT_LARGE_FILES();
    flights_keep_the_camera("Harbour", 17000,
                            {{"from the right", {20000, 0, 0}, {0, 0, 0}, 900},
                             {"from above", {0, 0, 20000}, {0, 0, 0}, 900},
                             {"from the bow", {0, 30000, 0}, {0, 0, 0}, 900}},
                            false);
}

TEST(long_ebb_cinematic, the_views_from_outside_keep_to_the_tug_at_lecterns_rings) {
    SKIP_WITHOUT_LARGE_FILES();
    // (The station's axes: x right, y ahead, z up out of the rings' plane; the gap between the
    // outer ring and the middle one is 3,600 units wide and its middle 27,100 from the middle.)
    flights_keep_the_camera(
        "Lectern", 36000,
        {{"into a dock and at its back wall", {60000, -330, -700}, {0, -330, -700}, 900},
         {"at the outer ring", {-60000, 7000, 0}, {0, 0, 0}, 900},
         {"at the dome", {0, 0, 40000}, {0, 0, 0}, 900},
         {"down through a gap", {27100, 0, 700}, {27100, 0, -9000}, 900},
         {"up through a gap", {0, 27100, -700}, {0, 27100, 9000}, 900},
         {"to the dock", {45000, -330, -1303}, {33185, -330, -1303}, 900}},
        false);
}

TEST(long_ebb_cinematic, the_views_from_outside_keep_to_the_tug_at_shepherds_domes) {
    SKIP_WITHOUT_LARGE_FILES();
    // (The station's axes: z up its stalk, twelve domes about it, the dock in its foot.)
    flights_keep_the_camera("Shepherd", 30000,
                            {{"from the right", {60000, 0, 0}, {0, 0, 0}, 900},
                             {"from the left", {-60000, 0, 0}, {0, 0, 0}, 900},
                             {"from ahead", {0, 60000, 0}, {0, 0, 0}, 900},
                             {"at the head", {0, 0, 60000}, {0, 0, 0}, 900},
                             {"to the dock", {-8, 27, -45000}, {-8, 27, -26022}, 900}},
                            false);
}

namespace {

/// The tug put still on its way into the dock of `system` (a body of scenery of `radius`), `outs`
/// units along `way` (the body's axes) from the mark and lying as the dock asks, the dock's view
/// shown: at each the camera is in no hull, the tug is in the picture, and no part of the station
/// is between the two.
void the_dock_view_sees_the_tug(const char* system, const char* place, int radius,
                                const std::array<std::int64_t, 3>& way,
                                const std::vector<std::int64_t>& outs) {
    SCOPED_TRACE(system);
    const auto layout = the_layout();
    quiet_fight game("starspeed_long_ebb_cinematic_dock_view", system);
    ASSERT_TRUE(game.begin());
    auto& world = game.world();
    const int large = scenery_of(world, radius);
    ASSERT_GE(large, 0);
    const auto& station = world.bodies[static_cast<std::size_t>(large)]; // (Shepherd's turns)
    const auto* const hull = world.scenery_hull(large);
    ASSERT_NE(hull, nullptr);
    const auto dock = json_of("content/cockpit.json")
                          .at("scenery")
                          .at("second")
                          .at("places")
                          .at(place)
                          .at("dock");
    const auto mark = dock.at("at").get<std::array<std::int64_t, 3>>();
    const auto turn = dock.at("turn").get<std::array<int, 3>>();
    const auto angle = [&](std::size_t k) {
        return static_cast<wide::angle>(static_cast<std::uint16_t>(turn[k])) << 16;
    };
    const int index = index_of(layout, "dock");
    const double half =
        std::tan(layout.views[static_cast<std::size_t>(index)].fov * 3.14159265358979 / 360.0);
    for (const std::int64_t out : outs) {
        SCOPED_TRACE(out);
        auto& tug = world.bodies[0];
        tug.at = tug.previous = beside(
            station, {mark[0] + way[0] * out, mark[1] + way[1] * out, mark[2] + way[2] * out});
        tug.set_facing(
            wide::multiply(station.facing, wide::from_angles(angle(0), angle(1), angle(2))));
        tug.drift = {}, tug.spin = {}, tug.speed = 0;
        ASSERT_TRUE(game.screen().show_cinematic(index));
        for (int step = 0; step < 6; ++step) {
            ASSERT_TRUE(game.hold(step < 3 ? 10 : 100));
            const auto eye = game.screen().cinematic_eye();
            const auto at = game.screen().drawn_at(0);
            ASSERT_TRUE(eye && at);
            EXPECT_TRUE(outside_the_hull(world, 0, *eye)) << step;
            EXPECT_TRUE(outside_the_hull(world, large, *eye)) << step;
            EXPECT_FALSE(line_through_boxes(*hull, station.at, station.facing, eye->at, *at))
                << step << ": a part of the station is between the camera and the tug";
            const auto rel =
                wide::unrotate(eye->facing, wide::vec64{std::int64_t{at->x} - eye->at.x,
                                                        std::int64_t{at->y} - eye->at.y,
                                                        std::int64_t{at->z} - eye->at.z});
            EXPECT_TRUE(rel.y > 0 && std::abs(double(rel.x)) < half * double(rel.y) &&
                        std::abs(double(rel.z)) < half * 9 / 16 * double(rel.y))
                << step << ": the tug is in the picture";
        }
        if (out == 0) {
            const auto picture = game.walk->picture();
            shoot(picture, std::string("dock_at_") + place + ".png");
            EXPECT_GT(lit_in_the_middle(picture), 60000);
        }
    }
}

} // namespace

TEST(long_ebb_cinematic, the_dock_view_sees_the_tug_at_every_dock_and_on_its_way_in) {
    SKIP_WITHOUT_LARGE_FILES();
    // (At the ark and in the side bays the tug goes in sideways, at Shepherd's foot nose up.)
    const std::vector<std::int64_t> outs{5000, 3000, 2000, 1200, 600, 250, 0};
    the_dock_view_sees_the_tug("Harbour", "harbour", 17000, {1, 0, 0}, {600, 250, 0});
    the_dock_view_sees_the_tug("Lectern", "lectern", 36000, {1, 0, 0}, outs);
    the_dock_view_sees_the_tug("Anvil", "anvil", 59000, {1, 0, 0}, outs);
    the_dock_view_sees_the_tug("Shepherd", "shepherd", 30000, {0, 0, -1}, outs);
}
