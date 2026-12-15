// The packs' frames made by the GPU executor (lavapipe in the suite): every picture the frame tests
// make in software (long_ebb_frames_test.cpp) is made on the GPU as well, by one executor kept
// through each run (so that the rows it keeps from the frame before are tested with it), and
// compared with the software executor's picture pixel by pixel: byte for byte, but on the pixels
// the GPU's blending laid a waiting colour on, which may differ by 2 a channel. The pictures:
// every screen the walk makes, a few ticks in, for The Long Ebb and both example packs; The Long
// Ebb's practice fight with the cinematic view, the chart and the engine room opened from it (a
// picture every other tick, with meshes, things drawn over them and soft letters waiting on what
// is under them); and the example packs' recordings (a picture every 8th tick of the first 1000).
#include "gpu_frame_check.h"
#include "long_ebb_frames.h"

#include <cstdio>

namespace {

using namespace long_ebb_tests;

/// What the GPU's pictures of a run came to.
struct gpu_tally {
    int pictures = 0;
    int exact = 0;
    int blended = 0; ///< pictures with colours laid on by the GPU
    int drawn = 0;   ///< pictures whose layer of meshes the GPU drew in the frame's pass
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
        c.log.also = [this, &c, meshes_on_gpu](const render::frame& f,
                                               const content::image& truth) {
            ++tally.pictures;
            // (Read before the executor may draw the passes on the layer.)
            const auto glows = meshes_on_gpu ? test::glow_pixels(f) : std::vector<std::uint32_t>{};
            const auto made = g->make(f);
            if (made.pixels.empty()) {
                tally.note(c.log.where + ": " + g->error);
                return;
            }
            tally.drawn += g->executor().sent().layer_drawn ? 1 : 0;
            // (Byte for byte but on the pixels the GPU blended a colour on, those within 2; and
            // where it drew the glows, those and the colours within 3.)
            auto loose = g->executor().sent().blended_at;
            loose.insert(loose.end(), glows.begin(), glows.end());
            const auto d = test::compare_frame_pictures(made, truth, loose, meshes_on_gpu ? 3 : 2);
            if (!d.same_size) {
                tally.note(c.log.where + ": the sizes differ");
                return;
            }
            const bool blended = g->executor().sent().blends > 0;
            tally.blended += blended ? 1 : 0;
            tally.exact += d.inexact == 0 && d.worst_blended == 0 ? 1 : 0;
            tally.worst = std::max(tally.worst, d.worst_blended);
            tally.beyond += d.beyond;
            if (!d.ok())
                tally.note(c.log.where + ": " + d.told());
        };
    }

    void report(const char* what) const {
        std::printf("%s: %d pictures on the GPU, %d exact, %d with colours laid on by the GPU, "
                    "%d with the layer drawn in the frame's pass, worst channel difference %d\n",
                    what, tally.pictures, tally.exact, tally.blended, tally.drawn, tally.worst);
    }

    std::unique_ptr<test::gpu_frames> g;
    gpu_tally tally;
};

} // namespace

TEST_F(long_ebb_gpu_frames, every_screen_the_walk_makes_comes_out_on_the_gpu) {
    SKIP_WITHOUT_LARGE_FILES();
    checked_run c("gpu_frames_walk", game_dir);
    check_on_gpu(c);
    ASSERT_TRUE(c.run.start());
    walk_and_draw(c);
    EXPECT_GT(tally.pictures, 20);
    EXPECT_TRUE(tally.trouble.empty()) << tally.told();
    EXPECT_TRUE(c.log.differences.empty()) << c.differences();
    report("The Long Ebb's screens");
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
}
