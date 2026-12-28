// The packs' frames made by the GPU executor (lavapipe in the suite): every picture the frame tests
// make in software (long_ebb_frames_test.cpp) is made on the GPU as well, by one executor kept
// through each run (so that the rows it keeps from the frame before are tested with it), and
// compared with the software executor's picture pixel by pixel: byte for byte, but on the pixels
// the GPU's blending laid a waiting colour on, which may differ by 2 a channel. The pictures:
// every screen the walk makes, a few ticks in, for The Long Ebb (its first 3D scene opening over
// the chart) and both example packs; the 3D scenes of the flyby and of The Long Ebb's ark at
// Harbour, played to their ends, their fades in and out with them; The Long Ebb's practice fight
// with the cinematic view, the chart and the engine room opened from it (a picture every other
// tick, with meshes, things drawn over them and soft letters waiting on what is under them); and
// the example packs' recordings (a picture every 8th tick of the first 1000).
#include "formats/modern/png.h"
#include "games/common/hooks/screen_catalog.h"
#include "games/common/screens/screens.h"
#include "games/wide/room/room_screen.h"
#include "games/wide/screens/burst_effects.h"
#include "games/wide/screens/hit_effects.h"
#include "games/wide/supply/talk_layout_json.h"
#include "gpu_frame_check.h"
#include "gpu_fresh_targets.h"
#include "long_ebb_frames.h"
#include "render/two_plane_renderer.h"

#include <algorithm>
#include <array>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <nlohmann/json.hpp>
#include <optional>
#include <set>

namespace {

using namespace long_ebb_tests;
using test::brush_light;

/// What the GPU's pictures of a run came to.
struct gpu_tally {
    int pictures = 0;
    int exact = 0;
    int blended = 0; ///< pictures with colours laid on by the GPU
    int drawn = 0;   ///< pictures whose layer of meshes the GPU drew in the frame's pass
    int worlds = 0;  ///< pictures with the world's brushes drawn by the GPU
    int effects = 0; ///< pictures with effects drawn by the GPU
    std::size_t strokes = 0; ///< strokes drawn, all told
    std::uint64_t bytes = 0; ///< sent to the device, all told
    brush_light light{};     ///< over the brushes' pixels, the GPU's and the software's
    int worst = 0;   ///< the largest difference of a channel
    std::size_t beyond = 0;
    std::vector<std::string> trouble;

    void note(const std::string& what) {
        if (trouble.size() < 10)
            trouble.push_back(what);
    }
    std::string told() const {
        std::string all;
        for (const auto& t : trouble)
            all += t + "\n";
        return all;
    }
};

class long_ebb_gpu_frames : public ::testing::Test {
protected:
    void SetUp() override {
        std::string why;
        g = test::gpu_frames::open(why);
        if (!g) {
            if (test::gpu_required())
                FAIL() << "STARSPEED_REQUIRE_GPU=1 and no GPU: " << why;
            GTEST_SKIP() << "no GPU (" << why << "); set STARSPEED_REQUIRE_GPU=1 to fail instead";
        }
    }

    /// Has `c`'s every picture made on the GPU too, and compared. With `meshes_on_gpu` the run's
    /// painters draw on the executor's device (the GPU painter), so that the executor draws their
    /// layers itself: its glows are then held to 3 a channel, as the waiting colours are.
    void check_on_gpu(checked_run& c, bool meshes_on_gpu = false) {
        g->executor().forget();
        if (meshes_on_gpu) {
            auto checked = c.run.change_services;
            c.run.change_services = [checked, gpu = g->painters_gpu()](ext::registry& services) {
                checked(services);
                services.decorate<games::present::presentation>(
                    "test.painters_gpu",
                    [gpu](std::unique_ptr<games::present::presentation> below)
                        -> std::unique_ptr<games::present::presentation> {
                        below->use_gpu(gpu);
                        return below;
                    });
            };
        }
        before = {};
        c.log.also = [this, &c, meshes_on_gpu](const render::frame& f,
                                               const content::image& truth) {
            ++tally.pictures;
            // (Read before the executor may draw the passes on the layer.)
            const auto glows = meshes_on_gpu ? test::glow_pixels(f) : std::vector<std::uint32_t>{};
            const auto discs = meshes_on_gpu ? test::glow_discs(f) : std::vector<std::uint8_t>{};
            const auto brushed = test::brush_pixels(f);
            const auto made = g->make(f);
            if (made.pixels.empty()) {
                tally.note(c.log.where + ": " + g->error);
                return;
            }
            if (keep_made)
                keep_made->push_back(made);
            const auto& sent = g->executor().sent();
            tally.drawn += sent.layer_drawn ? 1 : 0;
            tally.worlds += sent.world_strokes > 0 ? 1 : 0;
            tally.effects += sent.effect_strokes > 0 ? 1 : 0;
            tally.strokes += sent.world_strokes + sent.effect_strokes;
            tally.bytes += sent.bytes;
            const auto light = test::light_over(made, truth, brushed);
            tally.light.made += light.made;
            tally.light.truth += light.truth;
            // (Byte for byte but on the pixels the GPU blended a colour on, those within 2; and
            // where it drew the glows, those and the colours within 3, or one a disc of the glows
            // laid on the pixel where more: lamps of many triangles, far off, lay many there.)
            auto loose = g->executor().sent().blended_at;
            loose.insert(loose.end(), glows.begin(), glows.end());
            // (The brushes' pixels are not compared here: the GPU draws them at their finer places.
            // Every other pixel is.)
            const auto compared = [&](const content::image& picture) {
                return test::compare_frame_pictures(picture, truth, loose, meshes_on_gpu ? 3 : 2,
                                                    brushed, discs);
            };
            const auto d = compared(made);
            if (!d.same_size) {
                tally.note(c.log.where + ": the sizes differ");
                return;
            }
            const bool blended = g->executor().sent().blends > 0;
            tally.blended += blended ? 1 : 0;
            tally.exact += d.inexact == 0 && d.worst_blended == 0 ? 1 : 0;
            tally.worst = std::max(tally.worst, d.worst_blended);
            tally.beyond += d.beyond;
            if (!d.same_size || d.beyond != 0 || d.worst_inexact > allowed_uneven) {
                const auto& stack = c.run.session->screens();
                tally.note(c.log.where + ": picture " + std::to_string(c.log.pictures) +
                           " of the run, " +
                           (stack.empty() ? "no screen" : std::string(stack.top()->name())) + ": " +
                           d.told() + "\n  " +
                           g->made_wrongly(f, made, truth, before, d.wrong,
                                           [&](const content::image& picture) {
                                               return compared(picture).wrong;
                                           }) +
                           "\n  " + test::told_blocks(made, truth) +
                           // (Once: it takes a while.)
                           (std::exchange(fresh_told, true)
                                ? std::string{}
                                : "\n  " + test::fresh_targets::run(g->gpu().device(),
                                                                    test::fresh_targets_seconds)
                                               .told()));
                keep_pictures(c.log.where, made, truth);
            }
            before = truth;
        };
    }

    /// That at least `least` pictures had the world's brushes drawn by the GPU, and that the light
    /// over the brushes' pixels on the GPU is within a bound of the software's: from four fifths
    /// to 1.3 times. (Measured: 0.96 to 1.09. A stroke slanting across the units is drawn as a line
    /// a unit wide, which covers up to the square root of two more than the processor's steps of
    /// units, and strokes that overlap are blended where the processor's last one covers; the bound
    /// fails where the GPU lays no strokes, or twice what it should.)
    void expect_brushes(int least) const {
        EXPECT_GE(tally.worlds, least);
        ASSERT_GT(tally.light.truth, 0u);
        const double ratio =
            static_cast<double>(tally.light.made) / static_cast<double>(tally.light.truth);
        EXPECT_GT(ratio, 0.8);
        EXPECT_LT(ratio, 1.3);
    }

    /// Where STARSPEED_GPU_FRAMES_KEEP names a folder, a picture that differs is written to it,
    /// the GPU's and the software executor's (`<n>_<where>_gpu.png`, `..._software.png`).
    static void keep_pictures(const std::string& where, const content::image& made,
                              const content::image& truth) {
        const char* folder = std::getenv("STARSPEED_GPU_FRAMES_KEEP");
        if (!folder || !*folder)
            return;
        static int kept = 0;
        std::string name = where;
        std::ranges::replace_if(name, [](char ch) { return ch == '/' || ch == ' '; }, '_');
        const auto base = std::string(folder) + "/" + std::to_string(kept++) + "_" + name;
        for (const auto& [picture, which] :
             {std::pair{&made, "_gpu.png"}, {&truth, "_software.png"}})
            if (const auto png = formats::encode_png(*picture))
                std::ofstream(base + which, std::ios::binary)
                    .write(reinterpret_cast<const char*>(png->data()),
                           static_cast<std::streamsize>(png->size()));
    }

    /// Where STARSPEED_SPEAKER_SHOTS names a folder, the picture `made` on the GPU is written to it
    /// as `<name>.png` (to look at the talk's speaker).
    static void keep_shot(const std::string& name, const content::image& made) {
        const char* folder = std::getenv("STARSPEED_SPEAKER_SHOTS");
        if (!folder || !*folder)
            return;
        if (const auto png = formats::encode_png(made))
            std::ofstream(std::string(folder) + "/" + name + ".png", std::ios::binary)
                .write(reinterpret_cast<const char*>(png->data()),
                       static_cast<std::streamsize>(png->size()));
    }

    void report(const char* what) const {
        std::printf("%s: %d pictures on the GPU, %d exact, %d with colours laid on by the GPU, "
                    "%d with the layer drawn in the frame's pass, worst channel difference %d; "
                    "%d with the world's brushes and %d with effects drawn by the GPU, %zu "
                    "strokes, %.1f kB sent a picture; light over the brushes' pixels %llu on the "
                    "GPU, %llu in software\n",
                    what, tally.pictures, tally.exact, tally.blended, tally.drawn, tally.worst,
                    tally.worlds, tally.effects, tally.strokes,
                    tally.pictures ? static_cast<double>(tally.bytes) / tally.pictures / 1000.0
                                   : 0.0,
                    static_cast<unsigned long long>(tally.light.made),
                    static_cast<unsigned long long>(tally.light.truth));
    }

    std::unique_ptr<test::gpu_frames> g;
    gpu_tally tally;
    content::image before; ///< the software executor's picture before, of the run checked
    bool fresh_told = false; ///< pictures on fresh textures have been told of a wrong one
    /// Where given, each picture the GPU made is kept here too.
    std::vector<content::image>* keep_made = nullptr;
    /// How many levels a pixel the GPU blended nothing on may differ by (0: it is the same).
    int allowed_uneven = 0;
};

} // namespace

TEST_F(long_ebb_gpu_frames, every_screen_the_walk_makes_comes_out_on_the_gpu) {
    SKIP_WITHOUT_LARGE_FILES();
    checked_run c("gpu_frames_walk", game_dir);
    // (The game's own scene, asked for as the walk's game begins, opens over the first of them,
    // the chart, fading in.)
    check_on_gpu(c);
    ASSERT_TRUE(c.run.start());
    walk_and_draw(c);
    EXPECT_GT(tally.pictures, 20);
    EXPECT_TRUE(tally.trouble.empty()) << tally.told();
    EXPECT_TRUE(c.log.differences.empty()) << c.differences();
    report("The Long Ebb's screens");
    expect_brushes(1);
}

namespace {

/// Plays the 3D scene `name` alone (as `--scene3d` plays it, with `arguments`), drawn at every
/// `step`th tick and at each tick of its first `fading` (its fade in); the pictures drawn.
int play_scene_and_draw(checked_run& c, const char* name, const char* arguments, int step,
                        int fading) {
    std::string why;
    auto scene = c.run.game->make_scene3d(name, arguments, why);
    EXPECT_NE(scene, nullptr) << name << ": " << why;
    if (!scene)
        return 0;
    auto& session = *c.run.session;
    auto& stack = session.screens();
    while (!stack.empty())
        stack.pop();
    stack.push(std::move(scene));
    int drawn = 0;
    for (int tick = 0; tick < 3000 && !stack.empty(); ++tick) {
        if (!session.tick() || stack.empty())
            break;
        if (tick % step == 0 || tick < fading) {
            c.log.where = std::string(name) + " tick " + std::to_string(tick);
            session.draw();
            ++drawn;
        }
    }
    EXPECT_TRUE(stack.empty()) << name << " did not end in 3000 ticks";
    return drawn;
}

} // namespace

TEST_F(long_ebb_gpu_frames, the_3d_scenes_come_out_on_the_gpu) {
    // The flyby of tests/fixtures/scene3d (cameras, the cockpits' panels, a craft's, words, a
    // shake, its fades in and out) and The Long Ebb's own first scene (the ark at Harbour, its
    // bodies, fading in and out), each played to its end, with the software painter and with the
    // GPU painter whose layers the executor draws (as a pack game plays on the GPU). A fade is a
    // layer of its own over the frame, of pixels laid on at once: the GPU shows it as the software
    // executor does.
    SKIP_WITHOUT_LARGE_FILES();
    int pictures = 0;
    for (const bool meshes_on_gpu : {false, true}) {
        SCOPED_TRACE(meshes_on_gpu ? "the GPU painter" : "the software painter");
        checked_run c(meshes_on_gpu ? "gpu_frames_scenes_meshes" : "gpu_frames_scenes", game_dir);
        c.run.more_mods.push_back(flyby_mod());
        check_on_gpu(c, meshes_on_gpu);
        ASSERT_TRUE(c.run.start());
        pictures += play_scene_and_draw(c, "flyby", R"({"title": "AGAIN"})", 15, 12);
        pictures += play_scene_and_draw(c, "ark_at_harbour", "{}", 30, 12);
        EXPECT_TRUE(c.log.differences.empty()) << c.differences();
    }
    EXPECT_EQ(tally.pictures, pictures);
    EXPECT_GT(tally.pictures, 200);
    EXPECT_GT(tally.drawn, 0);
    EXPECT_TRUE(tally.trouble.empty()) << tally.told();
    report("the 3D scenes");
}

TEST_F(long_ebb_gpu_frames, the_ark_holds_still_on_the_gpu_as_the_camera_comes_in) {
    // The Long Ebb's first scene as the camera comes in on the ark (tens of thousands of units
    // off), drawn by the GPU painter at nine ticks running about each of ticks 100, 200, 300 and
    // 400: a pixel that shows one colour at a tick, another at the next and the first again at the
    // one after flickers (the camera moves too slowly for a surface to come and go so). With the
    // depth kept from 0 near to 1 far, faces tens of units apart took one depth there and showed
    // by turns, all over her hull: 90,253 such pixels in all (on lavapipe); 12,726 with the depth
    // kept from 1 near to 0 far, 6,123 with the camera and her attitude given unrounded too, and
    // 2,285 with her placed by her parts of a unit at every tick (she shook by a twentieth of a
    // pixel at whole units) and each face of her bulkheads and stringers written once (the two
    // faces of a plate lay in one plane and took turns): what is left is the edges of her windows
    // and lamps, a pixel or less across out there, the tug's flame and the stars.
    // Harbour's world behind her, painted from a picture, adds about 3,700 of its own where the
    // thin edges of its painting cross pixels (2,755 pixels flicker with the world drawn from its
    // faces, 6,449 with it painted), so the bound is that much higher than the ark alone needs.
    SKIP_WITHOUT_LARGE_FILES();
    checked_run c("gpu_frames_ark_still", game_dir);
    check_on_gpu(c, true);
    std::vector<content::image> made;
    keep_made = &made;
    ASSERT_TRUE(c.run.start());
    std::string why;
    auto scene = c.run.game->make_scene3d("ark_at_harbour", "{}", why);
    ASSERT_NE(scene, nullptr) << why;
    auto& session = *c.run.session;
    auto& stack = session.screens();
    while (!stack.empty())
        stack.pop();
    stack.push(std::move(scene));
    const auto drawn_at = [](int tick) {
        return tick >= 96 && tick <= 404 && (tick % 100 >= 96 || tick % 100 <= 4);
    };
    std::vector<int> ticks;
    for (int tick = 0; tick <= 404 && !stack.empty(); ++tick) {
        if (!session.tick() || stack.empty())
            break;
        if (drawn_at(tick)) {
            c.log.where = "ark_at_harbour tick " + std::to_string(tick);
            session.draw();
            ticks.push_back(tick);
        }
    }
    keep_made = nullptr;
    ASSERT_EQ(made.size(), 36u) << tally.told();
    std::size_t flickering = 0;
    for (std::size_t i = 1; i + 1 < made.size(); ++i) {
        if (ticks[i - 1] + 1 != ticks[i] || ticks[i] + 1 != ticks[i + 1])
            continue;
        const auto &a = made[i - 1], &b = made[i], &after = made[i + 1];
        ASSERT_EQ(a.pixels.size(), b.pixels.size());
        for (std::size_t p = 0; p + 3 < a.pixels.size(); p += 4) {
            bool back = true, away = false;
            for (std::size_t ch = 0; ch < 3; ++ch) {
                back = back && std::abs(int{a.pixels[p + ch]} - int{after.pixels[p + ch]}) <= 2;
                away = away || std::abs(int{a.pixels[p + ch]} - int{b.pixels[p + ch]}) > 24;
            }
            flickering += back && away ? 1 : 0;
        }
    }
    std::printf("the ark as the camera comes in: %zu pixels flicker over %zu pictures\n",
                flickering, made.size());
    EXPECT_LT(flickering, 8000u);
    EXPECT_TRUE(tally.trouble.empty()) << tally.told();
    EXPECT_TRUE(c.log.differences.empty()) << c.differences();
}

TEST_F(long_ebb_gpu_frames, the_tug_passes_in_front_of_the_ark_on_the_gpu_as_in_software) {
    // long_ebb_scene3d's test of what is in front of what in the first scene's far shot, drawn by
    // the GPU painter.
    SKIP_WITHOUT_LARGE_FILES();
    checked_run c("gpu_frames_ark_order", game_dir);
    check_on_gpu(c, true);
    std::vector<content::image> made;
    keep_made = &made;
    ASSERT_TRUE(c.run.start());
    std::string why;
    auto scene = c.run.game->make_scene3d("ark_at_harbour", "{}", why);
    ASSERT_NE(scene, nullptr) << why;
    auto& session = *c.run.session;
    auto& stack = session.screens();
    while (!stack.empty())
        stack.pop();
    stack.push(std::move(scene));
    for (int tick = 0; tick <= 1000 && session.tick() && !stack.empty(); ++tick)
        if (tick == 104 || tick == 1000) {
            c.log.where = "ark_at_harbour tick " + std::to_string(tick);
            session.draw();
        }
    keep_made = nullptr;
    ASSERT_EQ(made.size(), 2u) << tally.told();
    EXPECT_EQ(ark_order_seen(made[0]).far_windows, 0);
    EXPECT_GE(ark_order_seen(made[1]).tugs_side, 500);
    EXPECT_TRUE(tally.trouble.empty()) << tally.told();
    EXPECT_TRUE(c.log.differences.empty()) << c.differences();
}

TEST_F(long_ebb_gpu_frames, the_windows_of_the_rooms_show_the_same_on_the_gpu_as_in_software) {
    // The rooms with windows, entered in a new game: what is outside is drawn once, off the
    // screen, by the painters of the path the game is on, and then laid in the room's picture.
    SKIP_WITHOUT_LARGE_FILES();
    for (const char* const room : {"bridge", "tug_cockpit"}) {
        SCOPED_TRACE(room);
        std::vector<games::room::pane> panes[2];
        for (const bool on_gpu : {false, true}) {
            SCOPED_TRACE(on_gpu ? "meshes on the GPU" : "meshes in software");
            checked_run c("gpu_frames_windows", game_dir);
            check_on_gpu(c, on_gpu);
            // (With the patterns on the models on both: left to itself, only the GPU draws them.)
            c.run.change_services = [before = c.run.change_services](ext::registry& services) {
                before(services);
                services.decorate<games::present::presentation>(
                    "test.surface_detail",
                    [](std::unique_ptr<games::present::presentation> below)
                        -> std::unique_ptr<games::present::presentation> {
                        below->show_surface_detail(true);
                        return below;
                    });
            };
            ASSERT_TRUE(c.run.start());
            // (Unlit on both: the sun and the lamps light what a graphics card draws alone.)
            c.run.preferences->change(
                [](settings::settings& to) { to.video.lights = settings::lights_choice::off; });
            static_cast<void>(c.run.game->start_new_game(1));
            c.run.host->requests()->drop_openings();
            std::string why;
            auto made = c.run.game->make_room(room, "{}", why, {});
            auto* const shown = dynamic_cast<games::room::screen*>(made.get());
            ASSERT_NE(shown, nullptr) << why;
            auto& stack = c.run.session->screens();
            while (!stack.empty())
                stack.pop();
            stack.push(std::move(made));
            ASSERT_TRUE(c.run.session->tick());
            c.log.where = room;
            c.run.session->draw();
            ASSERT_TRUE(shown->panes());
            panes[on_gpu] = *shown->panes();
            EXPECT_TRUE(tally.trouble.empty()) << tally.told();
            EXPECT_TRUE(c.log.differences.empty()) << c.differences();
        }
        ASSERT_EQ(panes[0].size(), room == std::string("bridge") ? 1u : 3u);
        ASSERT_EQ(panes[1].size(), panes[0].size());
        for (std::size_t i = 0; i < panes[0].size(); ++i) {
            const auto &one = panes[0][i].picture, &other = panes[1][i].picture;
            ASSERT_EQ(one.pixels.size(), other.pixels.size());
            // (An edge may fall a sample to the other side, and no more.)
            std::size_t off = 0;
            for (std::size_t k = 0; k < one.pixels.size(); ++k)
                off += std::abs(int{one.pixels[k]} - int{other.pixels[k]}) > 40;
            EXPECT_LT(off, one.pixels.size() / 500) << "pane " << i;
        }
    }
}

TEST_F(long_ebb_gpu_frames, the_flight_and_the_windows_are_lit_where_the_player_has_them_lit) {
    // A fight's first picture and the windows of the tug beside the Ark, at each choice: the ships
    // in them are lit at Medium and not at Off. The fight flown on from there with each picture
    // made is the same at every choice.
    SKIP_WITHOUT_LARGE_FILES();
    using choice = settings::lights_choice;
    struct seen {
        content::image flight, window;
        std::vector<std::uint64_t> states;
    };
    const auto shown = [&](choice level) {
        seen out;
        checked_run c("gpu_frames_flight_lights", game_dir);
        check_on_gpu(c, true);
        std::vector<content::image> kept;
        keep_made = &kept;
        EXPECT_TRUE(c.run.start());
        c.run.preferences->change([&](settings::settings& to) { to.video.lights = level; });
        static_cast<void>(c.run.game->start_new_game(1));
        c.run.host->requests()->drop_openings();
        auto& stack = c.run.session->screens();
        const auto put = [&](std::unique_ptr<games::ui::screen> made) {
            while (!stack.empty())
                stack.pop();
            stack.push(std::move(made));
            static_cast<void>(c.run.session->tick());
        };
        std::string why;
        auto room = c.run.game->make_room("tug_cockpit", "{}", why, {});
        auto* const helm = dynamic_cast<games::room::screen*>(room.get());
        EXPECT_NE(helm, nullptr) << why;
        put(std::move(room));
        // (A few pixels of the lit panes round the other way on the GPU: by one level, no more.)
        allowed_uneven = 1;
        c.run.session->draw();
        allowed_uneven = 0;
        if (helm && helm->panes() && !helm->panes()->empty())
            out.window = helm->panes()->front().picture;
        entt::entity here = entt::null;
        for (const auto e : c.run.game->world().view<games::player_tag, games::location>())
            here = c.run.game->world().get<games::location>(e).system;
        put(c.run.game->make_combat(2, 1, false, here));
        c.log.where = "flight";
        c.run.session->draw();
        if (!kept.empty())
            out.flight = kept.back();
        kept.clear();
        games::headless_run walk(*c.run.session);
        for (int n = 0; n < 24; ++n) {
            walk.feed(key("key:return", n % 2 == 0));
            walk.run_ticks(5);
            c.run.session->draw();
            kept.clear();
            out.states.push_back(
                games::check_hash(*c.run.session, [&c] { return c.run.game->state_hash(); }));
        }
        keep_made = nullptr;
        return out;
    };
    const auto off = shown(choice::off), medium = shown(choice::medium), high = shown(choice::high);
    ASSERT_FALSE(off.flight.pixels.empty());
    ASSERT_FALSE(off.window.pixels.empty());
    EXPECT_FALSE(medium.window.pixels == off.window.pixels);
    EXPECT_FALSE(medium.flight.pixels == off.flight.pixels);
    EXPECT_EQ(medium.states, off.states);
    EXPECT_EQ(high.states, off.states);
    EXPECT_TRUE(tally.trouble.empty()) << tally.told();
}

TEST_F(long_ebb_gpu_frames, the_drives_burn_is_hidden_by_the_hull_on_the_gpu_as_in_software) {
    // The scene of long_ebb_scene3d's test of the burn, its pictures made by the GPU painter and
    // the executor (as a pack game plays on the GPU): from ahead the drive full is the drive off to
    // the pixel, the hull in front of the flames by the GPU's depth; from behind, the flames are
    // there. Each picture is the software executor's too, as the other scenes' are.
    SKIP_WITHOUT_LARGE_FILES();
    checked_run c("gpu_frames_burn", game_dir);
    const auto root = test_files::temp_root() / "starspeed_gpu_frames_burn";
    c.run.more_mods.push_back(script_mod(root, burn_check_source, "burn"));
    check_on_gpu(c, true);
    std::vector<content::image> made;
    keep_made = &made;
    ASSERT_TRUE(c.run.start());
    std::string why;
    auto scene = c.run.game->make_scene3d("burn_check", "{}", why);
    ASSERT_NE(scene, nullptr) << why;
    auto& session = *c.run.session;
    auto& stack = session.screens();
    while (!stack.empty())
        stack.pop();
    stack.push(std::move(scene));
    for (int tick = 0; tick < 40 && !stack.empty(); ++tick) {
        if (!session.tick() || stack.empty())
            break;
        if (tick % 10 == 5) {
            c.log.where = "burn_check tick " + std::to_string(tick);
            session.draw();
        }
    }
    keep_made = nullptr;
    std::filesystem::remove_all(root);
    ASSERT_EQ(made.size(), 4u) << tally.told();
    EXPECT_EQ(pixels_differing(made[0], made[1]), 0u) << "the hull hides the burn";
    EXPECT_GT(pixels_differing(made[2], made[3]), 2000u) << "the burn is seen from behind";
    EXPECT_GT(tally.drawn, 0);
    EXPECT_TRUE(tally.trouble.empty()) << tally.told();
    EXPECT_TRUE(c.log.differences.empty()) << c.differences();
}

TEST_F(long_ebb_gpu_frames, the_standard_sets_blows_come_out_on_the_gpu_as_in_software) {
    // The blows of the benchmark's bursts, whose looks are their pictures alone with no disc under
    // them (rules/fight_effects.json, "disc"), their glows thinned out a pixel at a time: with the
    // layers of the software painter and with those the executor draws.
    SKIP_WITHOUT_LARGE_FILES();
    int pictures = 0;
    for (const bool meshes_on_gpu : {false, true}) {
        SCOPED_TRACE(meshes_on_gpu ? "the GPU painter" : "the software painter");
        checked_run c(meshes_on_gpu ? "gpu_frames_bursts_meshes" : "gpu_frames_bursts",
                      std::string(STARSPEED_SOURCE_DIR) + "/packs/benchmark/standard-1");
        check_on_gpu(c, meshes_on_gpu);
        ASSERT_TRUE(c.run.start());
        std::vector<content::image> made;
        keep_made = &made;
        pictures += play_scene_and_draw(c, "bursts", "{}", 100, 0);
        keep_made = nullptr;
        for (std::size_t i = 0; i < made.size(); ++i)
            keep_shot("bursts_" + std::to_string(i * 100) + (meshes_on_gpu ? "_executor" : "_sent"),
                      made[i]);
        EXPECT_TRUE(c.log.differences.empty()) << c.differences();
    }
    EXPECT_EQ(tally.pictures, pictures);
    EXPECT_GT(tally.pictures, 20);
    EXPECT_GT(tally.drawn, 0);
    EXPECT_TRUE(tally.trouble.empty()) << tally.told();
    report("the standard set's blows");
}

TEST_F(long_ebb_gpu_frames, the_standard_sets_busy_room_comes_out_on_the_gpu_as_in_software) {
    // The benchmark's room, its pilots, Warden and automatons walking and at work: a picture at
    // every hundredth tick of its twenty seconds (70 ticks each).
    SKIP_WITHOUT_LARGE_FILES();
    checked_run c("gpu_frames_busy_room",
                  std::string(STARSPEED_SOURCE_DIR) + "/packs/benchmark/standard-1");
    check_on_gpu(c);
    ASSERT_TRUE(c.run.start());
    static_cast<void>(c.run.game->start_new_game(1));
    c.run.host->requests()->drop_openings();
    std::string why;
    auto made = c.run.game->make_room("hall", "{}", why, {});
    ASSERT_NE(dynamic_cast<games::room::screen*>(made.get()), nullptr) << why;
    auto& stack = c.run.session->screens();
    while (!stack.empty())
        stack.pop();
    stack.push(std::move(made));
    std::vector<content::image> pictures;
    keep_made = &pictures;
    for (int tick = 0; tick <= 1400; ++tick) {
        ASSERT_TRUE(c.run.session->tick());
        if (tick % 100 != 0)
            continue;
        c.log.where = "hall tick " + std::to_string(tick);
        pictures.clear();
        c.run.session->draw();
        ASSERT_EQ(pictures.size(), 1u) << g->error;
        keep_shot("busy_room_" + std::to_string(tick), pictures.front());
    }
    keep_made = nullptr;
    EXPECT_EQ(tally.pictures, 15);
    EXPECT_TRUE(tally.trouble.empty()) << tally.told();
    EXPECT_TRUE(c.log.differences.empty()) << c.differences();
    report("the standard set's busy room");
}

TEST_F(long_ebb_gpu_frames, the_example_packs_screens_come_out_on_the_gpu) {
    for (const char* pack : {"small-trade", "small-flight"}) {
        SCOPED_TRACE(pack);
        checked_run c((std::string("gpu_frames_walk_") + pack).c_str(), examples + pack);
        check_on_gpu(c);
        ASSERT_TRUE(c.run.start());
        walk_and_draw(c);
    }
    EXPECT_GT(tally.pictures, 8);
    EXPECT_TRUE(tally.trouble.empty()) << tally.told();
    report("the example packs' screens");
    expect_brushes(1);
}

TEST_F(long_ebb_gpu_frames, the_practice_fight_and_its_views_come_out_on_the_gpu) {
    SKIP_WITHOUT_LARGE_FILES();
    for (const char* key : {static_cast<const char*>(nullptr), "key:f2", "key:n", "key:tab"}) {
        SCOPED_TRACE(key ? key : "cockpit");
        checked_run c("gpu_frames_fight", game_dir);
        c.run.request.species = 2;
        c.run.request.intro = false;
        check_on_gpu(c);
        ASSERT_TRUE(c.run.start());
        const auto recording = input::parse_recording(practice_fight_keys(key), "fight");
        ASSERT_TRUE(recording) << recording.error().message;
        games::headless_run walk(*c.run.session);
        walk.hash_pictures(true);
        c.log.where = key ? key : "cockpit";
        ASSERT_TRUE(walk.play(marked(*recording, 2)));
        EXPECT_TRUE(c.log.differences.empty()) << c.differences();
    }
    EXPECT_EQ(tally.pictures, 4 * 75);
    EXPECT_GT(tally.blended, 0);
    EXPECT_TRUE(tally.trouble.empty()) << tally.told();
    report("the practice fight and its views");
    expect_brushes(100);
}

TEST_F(long_ebb_gpu_frames, the_practice_fight_with_its_meshes_drawn_by_the_executor_comes_out) {
    // As above, with the GPU painter: the executor draws the layers of meshes in its own pass (no
    // read back), the software executor's truth draws them on the same device and reads them back.
    SKIP_WITHOUT_LARGE_FILES();
    for (const char* key : {static_cast<const char*>(nullptr), "key:f2", "key:n", "key:tab"}) {
        SCOPED_TRACE(key ? key : "cockpit");
        checked_run c("gpu_frames_fight_meshes", game_dir);
        c.run.request.species = 2;
        c.run.request.intro = false;
        check_on_gpu(c, true);
        ASSERT_TRUE(c.run.start());
        const auto recording = input::parse_recording(practice_fight_keys(key), "fight");
        ASSERT_TRUE(recording) << recording.error().message;
        games::headless_run walk(*c.run.session);
        walk.hash_pictures(true);
        c.log.where = key ? key : "cockpit";
        ASSERT_TRUE(walk.play(marked(*recording, 2)));
        EXPECT_TRUE(c.log.differences.empty()) << c.differences();
    }
    EXPECT_EQ(tally.pictures, 4 * 75);
    EXPECT_GT(tally.drawn, 0);
    EXPECT_TRUE(tally.trouble.empty()) << tally.told();
    report("the practice fight with its meshes drawn by the executor");
    expect_brushes(100);
}

TEST_F(long_ebb_gpu_frames, the_cockpits_frames_send_the_worlds_strokes_in_place_of_its_rows) {
    // The practice fight's cockpit with the GPU painter, its world's brushes kept and not: the
    // bytes sent a picture after the first (the planes' rows that changed, the palettes, the
    // strokes), and the strokes alone. Kept, the stars and the dust are strokes and the view's
    // rows are not sent again for them.
    SKIP_WITHOUT_LARGE_FILES();
    std::array<std::vector<std::uint64_t>, 2> bytes, stroke_bytes;
    std::array<std::uint64_t, 2> under_rows{};
    for (const bool brushes : {false, true}) {
        SCOPED_TRACE(brushes);
        checked_run c(brushes ? "gpu_frames_bytes_kept" : "gpu_frames_bytes", game_dir);
        c.run.request.species = 2;
        c.run.request.intro = false;
        c.log.brushes = brushes;
        check_on_gpu(c, true);
        auto checked = c.log.also;
        c.log.also = [&, checked, brushes](const render::frame& f, const content::image& truth) {
            checked(f, truth);
            const auto& sent = g->executor().sent();
            bytes[brushes].push_back(sent.bytes);
            if (bytes[brushes].size() > 1)
                for (const auto p :
                     {platform::frame_plane::under_index, platform::frame_plane::under_marks,
                      platform::frame_plane::under_colour})
                    under_rows[brushes] += static_cast<std::uint64_t>(sent.rows_of(p));
            stroke_bytes[brushes].push_back(sent.world_strokes + sent.effect_strokes);
        };
        ASSERT_TRUE(c.run.start());
        const auto recording = input::parse_recording(practice_fight_keys(nullptr), "fight");
        ASSERT_TRUE(recording) << recording.error().message;
        games::headless_run walk(*c.run.session);
        walk.hash_pictures(true);
        c.log.where = "cockpit";
        ASSERT_TRUE(walk.play(marked(*recording, 2)));
        EXPECT_TRUE(c.log.differences.empty()) << c.differences();
        EXPECT_EQ(c.log.worlds > 0, brushes);
    }
    EXPECT_TRUE(tally.trouble.empty()) << tally.told();
    const auto told = [](std::vector<std::uint64_t> v) {
        v.erase(v.begin()); // (the first picture sends all of every plane)
        std::ranges::sort(v);
        std::uint64_t sum = 0;
        for (const auto n : v)
            sum += n;
        return std::array<double, 3>{static_cast<double>(v[v.size() / 2]) / 1000.0,
                                     static_cast<double>(sum) / static_cast<double>(v.size()) /
                                         1000.0,
                                     static_cast<double>(v.back()) / 1000.0};
    };
    ASSERT_EQ(bytes[0].size(), 75u);
    ASSERT_EQ(bytes[1].size(), 75u);
    const auto without = told(bytes[0]), with = told(bytes[1]), strokes = told(stroke_bytes[1]);
    std::printf("the cockpit's bytes sent a picture after the first, kB median / mean / most: "
                "brushes drawn on the processor %.1f / %.1f / %.1f, kept as strokes %.1f / %.1f / "
                "%.1f (strokes drawn, thousands: %.3f / %.3f / %.3f); rows of the under planes "
                "sent, all told: %llu and %llu\n",
                without[0], without[1], without[2], with[0], with[1], with[2], strokes[0],
                strokes[1], strokes[2], static_cast<unsigned long long>(under_rows[0]),
                static_cast<unsigned long long>(under_rows[1]));
    EXPECT_LT(with[1], without[1]);
    EXPECT_LT(under_rows[1], under_rows[0]);
    EXPECT_GT(strokes[1], 0.1);
}

TEST_F(long_ebb_gpu_frames, the_example_packs_recordings_come_out_on_the_gpu) {
    for (const char* pack : {"small-trade", "small-flight"}) {
        const auto files = example_recordings(pack);
        ASSERT_FALSE(files.empty()) << pack;
        for (const auto& file : files) {
            SCOPED_TRACE(file.string());
            checked_run c("gpu_frames_recordings", examples + pack);
            check_on_gpu(c);
            const auto recording = input::parse_recording(file_text(file), file.string());
            ASSERT_TRUE(recording) << recording.error().message;
            c.run.request.intro = recording->intro;
            ASSERT_TRUE(c.run.start());
            games::headless_run walk(*c.run.session);
            walk.hash_pictures(true);
            c.log.where = file.filename().string();
            walk.play(marked(first_ticks(*recording, 1000), 8));
            EXPECT_TRUE(c.log.differences.empty()) << c.differences();
        }
    }
    EXPECT_GT(tally.pictures, 20);
    EXPECT_TRUE(tally.trouble.empty()) << tally.told();
    report("the example packs' recordings");
    expect_brushes(100);
}

TEST_F(long_ebb_gpu_frames, a_blows_flash_and_a_bodys_burst_are_drawn_by_the_gpu_over_the_meshes) {
    // A blow's flash and sparks and a destroyed body's burst (as the death burst draws), kept as
    // effects over a layer of meshes, with a HUD's box drawn after them: the GPU draws their
    // strokes at their finer places; every pixel but theirs is the software executor's picture,
    // the box is over them, and the light of their pixels is near the software's.
    namespace combat = games::combat;
    auto effects = std::make_shared<combat::fight_effects>();
    effects->given = true;
    combat::hit_look flash;
    flash.colours = {200, 201, 202};
    flash.size = 150, flash.life = 6, flash.sparks = 6, flash.reach = 300;
    for (auto& by_weapon : effects->dealt)
        for (auto& look : by_weapon)
            look = flash;
    combat::burst_look burst;
    burst.life = 12;
    burst.flash_colours = {210, 211};
    burst.flash_size = 3000, burst.flash_frames = 3, burst.flash_least = 2;
    burst.shell_colours = {212};
    burst.shell_start = 1000, burst.shell_speed = 1500, burst.shell_frames = 6;
    burst.shell_dots = 60;
    burst.spark_colours = {213};
    burst.spark_count = 8, burst.spark_speed = 1500, burst.spark_frames = 6;
    burst.ember_colours = {214};
    burst.ember_count = 6, burst.ember_speed = 500, burst.ember_size = 800;
    burst.ember_frames = 8;
    effects->destroyed = {burst};
    const games::space3d::view_window window{20, 10, 299, 179, 160, 95, 256};
    games::screens::hit_effects flashes;
    flashes.set_effects(effects);
    combat::strike blow;
    blow.how = combat::strike::weapon::missile;
    blow.what = combat::strike::result::hull;
    blow.offset = {-300 * 256 + 91, 1500 * 256, 80 * 256 + 37};
    flashes.add(blow, {0, 0, 0});
    games::screens::burst_effects bursts;
    bursts.set_effects(effects);
    std::vector<games::screens::burst_effects::blast> blasts{
        {2, 20, {200 * 256 + 13, 1200 * 256, -40 * 256 + 211}, {0, 0, 0}, 60}};
    std::uint64_t light_made = 0, light_truth = 0;
    std::size_t strokes = 0;
    for (int age = 0; age < 6; ++age) {
        SCOPED_TRACE(age);
        bursts.step(blasts);
        --blasts[0].timer;
        render::two_plane_renderer r(2, core::layout_space{320, 200});
        r.set_layers_kept(true);
        std::vector<content::rgb> colours(256);
        for (int n = 0; n < 256; ++n)
            colours[static_cast<std::size_t>(n)] = {static_cast<std::uint8_t>(n), 40,
                                                    static_cast<std::uint8_t>(255 - n)};
        colours[0] = {0, 0, 0};
        r.set_palette(0, colours);
        r.clear(0, 0);
        render::mesh_layer layer;
        layer.start(640, 400);
        r.place_layer({}, 0, 0, 320, 200, layer);
        flashes.draw_flash(r, {0, 0, 0}, games::flight::identity(), window, true);
        bursts.draw(r, {0, 0, 0}, games::flight::identity(), window, true);
        r.fill_rect({}, {9}, {150, 90, 20, 20});
        const auto f = r.describe_frame();
        ASSERT_NE(f.effects, nullptr);
        const auto brushed = test::brush_pixels(f);
        content::image truth;
        render::execute_software(f, truth);
        const auto made = g->make(f);
        ASSERT_FALSE(made.pixels.empty()) << g->error;
        strokes += g->executor().sent().effect_strokes;
        const auto d = test::compare_frame_pictures(made, truth, {}, 0, brushed);
        EXPECT_TRUE(d.ok()) << d.told();
        const auto light = test::light_over(made, truth, brushed);
        light_made += light.made, light_truth += light.truth;
        for (int y = 180; y < 220; ++y)
            for (int x = 300; x < 340; ++x)
                EXPECT_EQ(made.pixels[(static_cast<std::size_t>(y) * 640 + x) * 4 + 2], 255 - 9);
        flashes.step();
    }
    EXPECT_GT(strokes, 100u);
    std::printf("a blow's flash and a burst: %zu strokes, light over their pixels %llu on the GPU, "
                "%llu in software\n",
                strokes, static_cast<unsigned long long>(light_made),
                static_cast<unsigned long long>(light_truth));
    EXPECT_NEAR(static_cast<double>(light_made), static_cast<double>(light_truth),
                0.2 * static_cast<double>(light_truth));
}

TEST_F(long_ebb_gpu_frames, the_blows_on_the_tug_and_its_end_draw_their_effects_on_the_gpu) {
    // The practice fight against the fleet, the tug's hands off the keys: the blows flash where
    // they strike, then the tug's hull is taken away and it breaks up (the death burst). The
    // effects are kept in the screens' own frames and drawn over the meshes by the GPU, and every
    // pixel but the brushes' is the software executor's.
    SKIP_WITHOUT_LARGE_FILES();
    checked_run c("gpu_frames_effects", game_dir);
    c.run.request.species = 3;
    c.run.request.intro = false;
    check_on_gpu(c, true);
    ASSERT_TRUE(c.run.start());
    auto& session = *c.run.session;
    games::headless_run walk(session);
    walk.run_ticks(30);
    auto* const cockpit = dynamic_cast<games::screens::combat_screen*>(session.screens().top());
    ASSERT_NE(cockpit, nullptr);
    c.log.where = "the tug's end";
    const auto before = tally.pictures;
    // (A picture every 20 ticks while the fleet's blows fall on the tug for a minute, then its
    // hull is gone and the end is drawn every other tick.)
    int drawn_after = -1, effects_before_end = 0;
    for (int tick = 0; tick < 70 * 120 && drawn_after < 80; tick += 2) {
        if (!walk.run_ticks(2) || session.screens().empty() || session.screens().top() != cockpit)
            break;
        if (drawn_after < 0 && cockpit->exploding()) {
            drawn_after = 0;
            effects_before_end = c.log.effects;
        } else if (drawn_after < 0 && tick >= 70 * 60)
            const_cast<games::combat::ship_model&>(cockpit->ship_model()).declared()->hull = 0;
        if (drawn_after >= 0 || tick % 20 == 0) {
            (void)session.draw();
            if (drawn_after >= 0)
                ++drawn_after;
        }
    }
    EXPECT_GT(drawn_after, 0) << "the tug did not break up";
    EXPECT_GT(tally.pictures - before, 20);
    // (Both the blows' flashes and the end's bursts.)
    std::printf("the tug's end: effects kept in %d pictures before the end and %d during it\n",
                effects_before_end, c.log.effects - effects_before_end);
    EXPECT_GT(effects_before_end, 0);
    EXPECT_GT(c.log.effects - effects_before_end, 0);
    EXPECT_GT(tally.effects, 0);
    EXPECT_TRUE(c.log.differences.empty()) << c.differences();
    EXPECT_TRUE(tally.trouble.empty()) << tally.told();
    report("the tug's end");
    expect_brushes(10);
}

TEST_F(long_ebb_gpu_frames, small_flights_wardens_talk_shows_its_sprite_speaker_on_the_gpu) {
    // (The recording of the path to the talk with the wardens; its pictures there, the
    // speaker idling and talking, made on the GPU and held to the software executor's.)
    checked_run c("gpu_frames_wardens_talk", examples + "small-flight");
    check_on_gpu(c);
    std::vector<content::image> made;
    std::optional<games::headless_run> walk;
    auto* const talk = play_to_the_wardens_talk(c, walk);
    ASSERT_NE(talk, nullptr) << "the recording ends in a talk";
    const auto* const speaker = talk->speaker_sprite();
    ASSERT_NE(speaker, nullptr) << "the wardens' speaker is the sprite scenes/2d/warden.json names";
    keep_made = &made;
    std::set<int> frames;
    for (int tick = 0; tick < 280; ++tick) {
        ASSERT_TRUE(walk->tick());
        if (tick % 14 != 0)
            continue;
        frames.insert(speaker->body().frame());
        made.clear();
        c.run.session->draw();
        ASSERT_EQ(made.size(), 1u) << g->error;
        const auto missing = colours_missing(made.front(), speaker_colours(*speaker));
        EXPECT_TRUE(missing.empty()) << "tick " << tick << ": " << missing.size()
                                     << " of the speaker's colours not drawn on the GPU";
        keep_shot("wardens_gpu_talk_tick" + std::to_string(tick), made.front());
    }
    keep_made = nullptr;
    EXPECT_GT(frames.size(), 2u);
    EXPECT_GT(tally.pictures, 15);
    EXPECT_TRUE(tally.trouble.empty()) << tally.told();
    EXPECT_TRUE(c.log.differences.empty()) << c.differences();
}

TEST_F(long_ebb_gpu_frames, the_long_ebbs_four_speakers_come_out_on_the_gpu_talking_and_resting) {
    // (A new game's talk with the Warden, then the talks with the three peoples, opened as a
    // system's page opens them: each speaker talking as its first node's words come up and
    // resting after, a picture every 50th tick, made on the GPU and held to the software
    // executor's; the Warden with its mouth shut as it rests.)
    SKIP_WITHOUT_LARGE_FILES();
    checked_run c("gpu_frames_speakers", game_dir);
    check_on_gpu(c);
    ASSERT_TRUE(c.run.start());
    games::headless_run walk(*c.run.session);
    ASSERT_TRUE(through_the_title(walk));
    ASSERT_TRUE(new_game(walk));
    ASSERT_TRUE(warden_page(walk, *c.run.session, *c.run.game));
    // (The row of the scene the captions' shade starts at.)
    std::ifstream layout_file(game_dir + "/layouts/talk.json", std::ios::binary);
    const auto layout = games::supply::talk_layout_from_json(nlohmann::json::parse(layout_file),
                                                             "layouts/talk.json");
    ASSERT_TRUE(layout && layout->captions);
    const int shade_row = layout->captions->shade_top - layout->captions->scene.y;
    std::vector<content::image> made;
    keep_made = &made;
    for (const int species : {5, 2, 3, 4}) {
        SCOPED_TRACE(species);
        if (species != 5) {
            ASSERT_TRUE(leave_the_talk(walk, *c.run.session));
            games::hooks::screen_args args;
            args.numbers["species"] = species;
            auto screen = c.run.game->make_named("talk", args);
            ASSERT_NE(screen, nullptr);
            c.run.session->screens().push(std::move(screen));
        }
        const auto* const talk =
            dynamic_cast<games::screens::conversation_screen*>(c.run.session->screens().top());
        ASSERT_NE(talk, nullptr);
        const auto* const speaker = talk->speaker_sprite();
        ASSERT_NE(speaker, nullptr) << "the speaker is a sprite";
        bool talking = false, resting = false;
        for (int tick = 0; tick <= 1500; ++tick) {
            ASSERT_TRUE(walk.tick());
            if (tick % 50 != 0)
                continue;
            (speaker->talking() ? talking : resting) = true;
            if (species == 5 && !speaker->talking()) {
                // The Warden rests with its mouth shut: what it shows is one of the first ten
                // frames of its sheet, five to a row.
                const auto& cut =
                    speaker->speaker()
                        .sheet->frames[static_cast<std::size_t>(speaker->body().frame())];
                const int shown = cut.y / cut.h * 5 + cut.x / cut.w;
                EXPECT_LT(shown, 10) << "tick " << tick << ": the Warden rests in a frame of its talk";
            }
            made.clear();
            c.log.where = "speaker " + std::to_string(species) + " tick " + std::to_string(tick);
            c.run.session->draw();
            ASSERT_EQ(made.size(), 1u) << g->error;
            // (The shade behind the captions darkens the speaker's foot: a colour that is only
            // under it need not be in the picture.)
            const auto missing =
                colours_missing(made.front(), speaker_colours(*speaker, shade_row));
            EXPECT_TRUE(missing.empty()) << "tick " << tick << ": " << missing.size()
                                         << " of the speaker's colours not drawn on the GPU";
            keep_shot("long_ebb_speaker_" + std::to_string(species) + "_tick" +
                          std::to_string(tick),
                      made.front());
        }
        EXPECT_TRUE(talking && resting);
    }
    keep_made = nullptr;
    EXPECT_GT(tally.pictures, 100);
    EXPECT_TRUE(tally.trouble.empty()) << tally.told();
    EXPECT_TRUE(c.log.differences.empty()) << c.differences();
}

TEST_F(long_ebb_gpu_frames,
       a_speaker_read_from_an_aseprite_file_comes_out_on_the_gpu_as_in_software) {
    // (small-flight without the warden's JSON and sheet: the game reads her body from
    // sprites/warden.ase as the artist drew it. The pictures of the talk, made on the GPU, are held
    // to the software executor's.)
    const auto pack = fresh_dir("gpu_frames_ase_pack") / "small-flight";
    std::filesystem::copy(examples + "small-flight", pack,
                          std::filesystem::copy_options::recursive);
    std::filesystem::remove(pack / "sprites/warden.json");
    std::filesystem::remove(pack / "sprites/warden.png");
    checked_run c("gpu_frames_ase_talk", pack.string());
    check_on_gpu(c);
    std::vector<content::image> made;
    std::optional<games::headless_run> walk;
    auto* const talk = play_to_the_wardens_talk(c, walk);
    ASSERT_NE(talk, nullptr) << "the recording ends in a talk";
    const auto* const speaker = talk->speaker_sprite();
    ASSERT_NE(speaker, nullptr) << "the speaker's sprite is read from sprites/warden.ase";
    EXPECT_TRUE(speaker->speaker().sheet->layers.empty()) << "an Aseprite file has no layer";
    keep_made = &made;
    std::set<int> frames;
    for (int tick = 0; tick < 280; ++tick) {
        ASSERT_TRUE(walk->tick());
        if (tick % 14 != 0)
            continue;
        frames.insert(speaker->body().frame());
        made.clear();
        c.run.session->draw();
        ASSERT_EQ(made.size(), 1u) << g->error;
        const auto missing = colours_missing(made.front(), speaker_colours(*speaker));
        EXPECT_TRUE(missing.empty()) << "tick " << tick << ": " << missing.size()
                                     << " of the speaker's colours not drawn on the GPU";
        keep_shot("ase_body_gpu_talk_tick" + std::to_string(tick), made.front());
    }
    keep_made = nullptr;
    EXPECT_GT(frames.size(), 2u);
    EXPECT_GT(tally.pictures, 15);
    EXPECT_TRUE(tally.trouble.empty()) << tally.told();
    EXPECT_TRUE(c.log.differences.empty()) << c.differences();
}

TEST_F(long_ebb_gpu_frames, small_trades_captain_walks_on_the_gpu_as_in_software) {
    // (The recording of the captain's walks to the tick the room has been entered; then a click on
    // the floor at the left walks the captain round the wheel's foot, drawn at its scale, which
    // shrinks going back, over the wheel, then a click on the wheel walks the captain back to its
    // lever and pulls it: the pictures made on the GPU, held to the software executor's.)
    checked_run c("gpu_frames_captain", examples + "small-trade");
    check_on_gpu(c);
    std::optional<games::headless_run> walk;
    auto* const room = play_to_the_lamp_wheel(c, walk, 305, "walk.input");
    ASSERT_NE(room, nullptr) << "the recording enters the room";
    const auto& d = room->room();
    const int captain = d.find("captain");
    ASSERT_GE(captain, 0);
    const auto click_at = [&](int x, int y) {
        walk->feed({input::input_event::kind::pointer, {}, false, x - 2, y - 2});
        ASSERT_TRUE(walk->tick());
        walk->feed({input::input_event::kind::pointer, {}, false, x, y});
        ASSERT_TRUE(walk->tick());
        walk->feed(key("mouse:left", true));
        walk->feed(key("mouse:left", false));
    };
    click_at(400, 588);
    std::vector<content::image> made;
    keep_made = &made;
    std::set<std::string> tags;
    std::set<int> scales;
    for (int tick = 0; tick < 420; ++tick) {
        if (tick == 180) {
            keep_made = nullptr;
            click_at(650, 538);
            keep_made = &made;
        }
        ASSERT_TRUE(walk->tick());
        if (tick % 6 != 0)
            continue;
        tags.insert(std::string(d.at(captain).figure->tag()));
        scales.insert(d.scale_of(captain));
        made.clear();
        c.run.session->draw();
        ASSERT_EQ(made.size(), 1u) << g->error;
    }
    keep_made = nullptr;
    EXPECT_TRUE(tags.contains("walk_w"));
    EXPECT_TRUE(tags.contains("walk_e"));
    EXPECT_TRUE(tags.contains("stand_w"));
    EXPECT_GE(scales.size(), 3u) << "drawn smaller going back";
    EXPECT_EQ(d.at(d.find("wheel")).state, "spin") << "pulled as the captain arrived";
    EXPECT_GT(tally.pictures, 60);
    EXPECT_TRUE(tally.trouble.empty()) << tally.told();
    EXPECT_TRUE(c.log.differences.empty()) << c.differences();
}

TEST_F(long_ebb_gpu_frames, small_trades_lamp_wheel_comes_out_on_the_gpu_as_in_software) {
    // (The recording of the way into the room of the lamp wheel, the pointer over the wheel; then
    // a click pulls it: its pictures, the reels turning, stopping, the lights and idle again, the
    // wheel's words over it and its offer of another pull in the strip, made on the GPU and held
    // to the software executor's.)
    checked_run c("gpu_frames_lamp_wheel", examples + "small-trade");
    check_on_gpu(c);
    std::optional<games::headless_run> walk;
    auto* const room = play_to_the_lamp_wheel(c, walk, 305);
    ASSERT_NE(room, nullptr) << "the recording enters the room";
    const int wheel = room->room().find("wheel");
    ASSERT_GE(wheel, 0);
    EXPECT_EQ(room->pointed(), wheel);
    walk->feed(key("mouse:left", true));
    walk->feed(key("mouse:left", false));
    std::vector<content::image> made;
    keep_made = &made;
    std::set<std::string> states;
    bool said = false, offered = false;
    for (int tick = 0; tick < 420; ++tick) {
        ASSERT_TRUE(walk->tick());
        if (tick % 7 != 0)
            continue;
        states.insert(room->room().at(wheel).state);
        said = said || !room->room().lines().empty();
        offered = offered || room->room().choice().has_value();
        made.clear();
        c.run.session->draw();
        ASSERT_EQ(made.size(), 1u) << g->error;
    }
    keep_made = nullptr;
    EXPECT_TRUE(states.contains("spin"));
    EXPECT_TRUE(states.contains("idle"));
    EXPECT_GE(states.size(), 3u) << "the reels stop on a win or on no match";
    EXPECT_TRUE(said);
    EXPECT_TRUE(offered);
    EXPECT_GT(tally.pictures, 55);
    EXPECT_TRUE(tally.trouble.empty()) << tally.told();
    EXPECT_TRUE(c.log.differences.empty()) << c.differences();
}
