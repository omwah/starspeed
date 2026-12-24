// The original games' pictures made by the GPU executor (lavapipe in the suite), from the player's
// own copies (STARSPEED_DATA; skipped without them unless STARSPEED_REQUIRE_DATA=1): a practice
// fight of each game, a picture every few ticks, made by one executor kept through the run. Each
// is 320 x 200 palette indices; the executor's picture is the one the default path shows byte for
// byte (the palette is looked up on the GPU, nothing is blended), and shown on a window three
// times its size it is that picture with each pixel three by three, at the nearest pixel and in
// sharp-bilinear alike. Shown 4:3 it fills a window of that shape.
#include "assets/game_data.h"
#include "content/convert.h"
#include "ext/mod_discovery.h"
#include "games/builtin_modules.h"
#include "games/common/campaign/campaign.h"
#include "games/common/host/game_host.h"
#include "games/common/session.h"
#include "games/common/ui/ui.h"
#include "gpu_frame_check.h"
#include "temp_root.h"
#include "vfs/vfs.h"

#include <gtest/gtest.h>
#include <set>
#include <string>

namespace {

using namespace starspeed;

class gpu_original_frames : public ::testing::Test {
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

    /// The picture `p` with each pixel `n` x `n`.
    static content::image scaled_up(const content::image& p, int n) {
        content::image out;
        out.width = p.width * n;
        out.height = p.height * n;
        out.format = content::pixel_format::rgba8;
        out.pixels.resize(static_cast<std::size_t>(out.width) *
                          static_cast<std::size_t>(out.height) * 4);
        for (int y = 0; y < out.height; ++y)
            for (int x = 0; x < out.width; ++x)
                for (std::size_t c = 0; c < 4; ++c)
                    out.pixels[(static_cast<std::size_t>(y) * static_cast<std::size_t>(out.width) +
                                static_cast<std::size_t>(x)) *
                                   4 +
                               c] = p.pixels[(static_cast<std::size_t>(y / n) *
                                                  static_cast<std::size_t>(p.width) +
                                              static_cast<std::size_t>(x / n)) *
                                                 4 +
                                             c];
        return out;
    }

    /// A practice fight of the game in the directory with `program`, run for `ticks` ticks with
    /// the throttle up and a turn; every `every`th tick's picture made on the GPU and compared.
    void fly(const char* program, int ticks = 240, int every = 6) {
        const auto dir = test::find_game_dir(program);
        if (dir.empty())
            GTEST_SKIP() << "STARSPEED_DATA has no directory with " << program;
        vfs::vfs files;
        auto src = vfs::directory_source::open(dir);
        ASSERT_TRUE(src);
        files.mount("game", std::move(*src));
        auto host = games::host::game_host::open(files);
        ASSERT_TRUE(host) << host.error().message;
        ASSERT_TRUE((*host)->load_modules(games::builtin_modules(), ext::player_mods{}));
        const auto saves = test_files::temp_root() / "starspeed_gpu_original_frames";
        auto loaded = games::common::campaign::load(files, saves, (*host)->random());
        ASSERT_TRUE(loaded) << loaded.error().message;
        games::common::campaign* const game = (*host)->keep(std::move(*loaded));
        game->use_services((*host)->services());
        games::session session(game->font(), games::ui::default_bindings(), game->cockpit_font());
        session.screens().push(game->make_practice(2));
        g->executor().forget();
        int pictures = 0, exact = 0, shown_exact = 0, sharp_exact = 0;
        std::set<std::uint32_t> colours;
        for (int t = 1; t <= ticks; ++t) {
            if (t == 20)
                session.feed({input::input_event::kind::button, "key:a", true, 0, 0});
            if (t == 120)
                session.feed({input::input_event::kind::button, "key:a", false, 0, 0});
            if (t == 30)
                session.feed({input::input_event::kind::button, "key:left", true, 0, 0});
            if (t == 90)
                session.feed({input::input_event::kind::button, "key:left", false, 0, 0});
            ASSERT_TRUE(session.tick());
            if (t % every != 0)
                continue;
            const auto f = session.draw_frame();
            ASSERT_NE(f.picture, nullptr) << "the original games tell a whole picture";
            ASSERT_EQ(f.picture->format, content::pixel_format::indexed8);
            ASSERT_EQ(f.width, 320);
            ASSERT_EQ(f.height, 200);
            const auto truth = content::to_rgba(*f.picture);
            ASSERT_TRUE(truth) << truth.error().message;
            const auto made = g->make(f);
            ASSERT_FALSE(made.pixels.empty()) << g->error;
            ++pictures;
            const auto d = test::compare_frame_pictures(made, *truth, {});
            if (d.ok())
                ++exact;
            else
                ADD_FAILURE() << program << " tick " << t << ": " << d.told();
            for (std::size_t i = 0; i < truth->pixels.size(); i += 4 * 97)
                colours.insert(static_cast<std::uint32_t>(truth->pixels[i]) << 16 |
                               static_cast<std::uint32_t>(truth->pixels[i + 1]) << 8 |
                               truth->pixels[i + 2]);
            // Shown three times its size (the launcher's usual window), at the nearest pixel and in
            // sharp-bilinear: each pixel three by three.
            const auto big = scaled_up(*truth, 3);
            const auto shown_as = [&](platform::picture_scaling scaling, const char* name) {
                const auto shown = g->show(960, 600, scaling);
                const auto same = test::compare_pictures(shown, big, 0);
                if (same.same_size && same.beyond == 0)
                    return 1;
                ADD_FAILURE() << program << " tick " << t << ", " << name << ": "
                              << g->shown_wrongly(shown, big, *truth, scaling);
                return 0;
            };
            shown_exact += shown_as(platform::picture_scaling::nearest, "nearest");
            sharp_exact += shown_as(platform::picture_scaling::sharp, "sharp");
        }
        EXPECT_GT(pictures, 0);
        EXPECT_EQ(exact, pictures);
        EXPECT_EQ(shown_exact, pictures);
        EXPECT_EQ(sharp_exact, pictures);
        EXPECT_GT(colours.size(), 4u) << "a picture of more than one colour";
        // Shown 4:3, the last picture fills a window of that shape: its corners are the picture's.
        const auto last = g->show(960, 720, platform::picture_scaling::nearest, {}, 2,
                                  platform::shown_shape(320, 200, true));
        const auto truth = content::to_rgba(*session.draw_frame().picture);
        ASSERT_TRUE(truth);
        ASSERT_EQ(last.width, 960) << g->error;
        for (const auto& [x, y, px, py] : {std::array{0, 0, 0, 0}, std::array{959, 719, 319, 199},
                                           std::array{480, 360, 160, 100}})
            for (std::size_t c = 0; c < 3; ++c)
                EXPECT_EQ(
                    last.pixels[(static_cast<std::size_t>(y) * 960 + static_cast<std::size_t>(x)) *
                                    4 +
                                c],
                    truth->pixels
                        [(static_cast<std::size_t>(py) * 320 + static_cast<std::size_t>(px)) * 4 +
                         c])
                    << x << "," << y;
    }

    std::unique_ptr<test::gpu_frames> g;
};

TEST_F(gpu_original_frames, lightspeeds_practice_fight_comes_out_as_the_default_path_shows_it) {
    fly("lightspd.exe");
}

TEST_F(gpu_original_frames, hyperspeeds_practice_fight_comes_out_as_the_default_path_shows_it) {
    fly("HYPER.EXE");
}

} // namespace
