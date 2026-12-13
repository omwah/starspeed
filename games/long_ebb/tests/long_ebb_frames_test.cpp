// Every picture of the packs' screens, made by the software executor from the frame the renderer
// tells in its layers (the planes under the meshes, the meshes, the planes over them), is the
// picture of the renderer that draws the meshes at once, byte for byte; and so is the renderer's
// own picture, whether it makes the frame whole at once or carries it into the next picture. The
// pictures: every screen the walk makes, a few ticks in, for The Long Ebb and both example packs;
// The Long Ebb's practice fight flown as tools/picture_hashes.sh flies it, with the cinematic view,
// the chart and the engine room opened from it (a picture every other tick); and each recording of
// the example packs (a picture every 8th tick of its first 2200).
#include "assets/frame_check.h"
#include "games/common/module/front_end_requests.h"
#include "input/recording.h"
#include "long_ebb_run.h"

#include <algorithm>
#include <fstream>
#include <iterator>

namespace {

using namespace long_ebb_tests;

const std::string examples = std::string(STARSPEED_SOURCE_DIR) + "/packs/examples/";

/// A pack run whose renderer is checked (see `test::twin_renderer`).
struct checked_run {
    test::frame_check_log log;
    long_ebb_run run;

    checked_run(const char* saves, const std::string& dir) : run(fresh_dir(saves), dir) {
        run.change_services = [this](ext::registry& services) {
            services.decorate<games::present::presentation>(
                "test.frame_check",
                [this](std::unique_ptr<games::present::presentation> below)
                    -> std::unique_ptr<games::present::presentation> {
                    return std::make_unique<test::frame_check_presentation>(std::move(below), log);
                });
        };
    }

    std::string differences() const {
        std::string all;
        for (const auto& d : log.differences)
            all += d + "\n";
        return all;
    }
};

/// `recording` with a mark at every `step`th tick, after what is given at that tick.
input::recording marked(input::recording recording, std::uint64_t step) {
    std::vector<input::recorded_step> steps;
    std::size_t next = 0;
    for (std::uint64_t t = 0; t < recording.end; ++t) {
        for (; next < recording.steps.size() && recording.steps[next].tick <= t; ++next)
            steps.push_back(recording.steps[next]);
        if (t % step == 0) {
            input::recorded_step mark;
            mark.type = input::recorded_step::kind::mark;
            mark.tick = t;
            mark.mark = "t" + std::to_string(t);
            steps.push_back(std::move(mark));
        }
    }
    for (; next < recording.steps.size(); ++next)
        steps.push_back(recording.steps[next]);
    recording.steps = std::move(steps);
    return recording;
}

/// Puts each screen the walk makes alone on the session, and draws it at each of a few ticks.
void walk_and_draw(checked_run& c) {
    auto& session = *c.run.session;
    const games::common::screen_probe probe =
        [&](std::unique_ptr<games::ui::screen> made) -> std::string {
        auto& stack = session.screens();
        while (!stack.empty())
            stack.pop();
        c.log.where = std::string(made->name());
        stack.push(std::move(made));
        for (int tick = 0; tick < 4 && session.tick() && !stack.empty(); ++tick)
            session.draw();
        while (!stack.empty())
            stack.pop();
        return {};
    };
    const auto walked = games::common::walk_screens(
        *c.run.game, games::common::walk_cluster_of(c.run.files), probe);
    EXPECT_EQ(walked.not_made, 0);
}

} // namespace

TEST(long_ebb_frames, every_screen_the_walk_makes_comes_out_the_same_from_its_frame) {
    SKIP_WITHOUT_LARGE_FILES();
    checked_run c("frames_walk", game_dir);
    ASSERT_TRUE(c.run.start());
    walk_and_draw(c);
    EXPECT_GT(c.log.pictures, 20);
    EXPECT_TRUE(c.log.differences.empty()) << c.differences();
}

TEST(long_ebb_frames, the_example_packs_screens_come_out_the_same_from_their_frames) {
    for (const char* pack : {"small-trade", "small-flight"}) {
        SCOPED_TRACE(pack);
        checked_run c((std::string("frames_walk_") + pack).c_str(), examples + pack);
        ASSERT_TRUE(c.run.start());
        walk_and_draw(c);
        EXPECT_GT(c.log.pictures, 4);
        EXPECT_TRUE(c.log.differences.empty()) << c.differences();
    }
}

TEST(long_ebb_frames, the_practice_fight_and_its_views_come_out_the_same_from_their_frames) {
    SKIP_WITHOUT_LARGE_FILES();
    // (As tools/picture_hashes.sh flies it: the tug under thrust and turning, a key at tick 30.)
    const auto keys = [](const char* key) {
        std::string text = "starspeed-input 1\nseed 1\nintro 0\n";
        const auto at = [&](int t, const char* what) {
            text += std::to_string(t) + " " + what + "\n";
        };
        for (int t = 0; t < 150; ++t) {
            if (t == 5)
                at(t, "down key:=");
            if (t == 8)
                at(t, "down key:left");
            if (t == 12)
                at(t, "down key:w");
            if (key && t == 30)
                at(t, (std::string("down ") + key).c_str());
            if (key && t == 31)
                at(t, (std::string("up ") + key).c_str());
            if (t == 60)
                at(t, "up key:left");
            if (t == 66)
                at(t, "down key:right");
            if (t == 100)
                at(t, "up key:right");
            if (t == 110)
                at(t, "up key:w");
        }
        return text + "150 end\n";
    };
    int layered = 0, over = 0, blends = 0, carried = 0;
    for (const char* key : {static_cast<const char*>(nullptr), "key:f2", "key:n", "key:tab"}) {
        SCOPED_TRACE(key ? key : "cockpit");
        checked_run c("frames_fight", game_dir);
        c.run.request.species = 2;
        c.run.request.intro = false;
        ASSERT_TRUE(c.run.start());
        const auto recording = input::parse_recording(keys(key), "fight");
        ASSERT_TRUE(recording) << recording.error().message;
        games::headless_run walk(*c.run.session);
        walk.hash_pictures(true);
        c.log.where = key ? key : "cockpit";
        ASSERT_TRUE(walk.play(marked(*recording, 2)));
        EXPECT_EQ(c.log.pictures, 75);
        EXPECT_TRUE(c.log.differences.empty()) << c.differences();
        layered += c.log.layered;
        over += c.log.with_over;
        blends += c.log.with_blends;
        carried += c.log.carried;
    }
    // (The frames had meshes, things drawn over them, soft letters waiting on what is under them,
    // and frames carried into the next picture: each way through the over planes was taken.)
    EXPECT_GT(layered, 50);
    EXPECT_GT(over, 50);
    EXPECT_GT(blends, 0);
    EXPECT_GT(carried, 25);
}

TEST(long_ebb_frames, the_example_packs_recordings_come_out_the_same_from_their_frames) {
    int layered = 0;
    for (const char* pack : {"small-trade", "small-flight"}) {
        const std::filesystem::path dir = examples + pack + "/recordings";
        std::vector<std::filesystem::path> files;
        for (const auto& e : std::filesystem::directory_iterator(dir))
            if (e.path().extension() == ".input")
                files.push_back(e.path());
        std::ranges::sort(files);
        ASSERT_FALSE(files.empty()) << dir;
        for (const auto& file : files) {
            SCOPED_TRACE(file.string());
            checked_run c("frames_recordings", examples + pack);
            std::ifstream in(file, std::ios::binary);
            const std::string text{std::istreambuf_iterator<char>(in),
                                   std::istreambuf_iterator<char>()};
            const auto recording = input::parse_recording(text, file.string());
            ASSERT_TRUE(recording) << recording.error().message;
            c.run.request.intro = recording->intro;
            ASSERT_TRUE(c.run.start());
            games::headless_run walk(*c.run.session);
            walk.hash_pictures(true);
            c.log.where = file.filename().string();
            // (At most the first 2200 ticks, a picture every 8th: the long journey is the same
            // screens over again.)
            auto shorter = *recording;
            shorter.end = std::min<std::uint64_t>(shorter.end, 2200);
            std::erase_if(shorter.steps, [&](const input::recorded_step& step) {
                return step.tick >= shorter.end;
            });
            walk.play(marked(shorter, 8));
            EXPECT_GT(c.log.pictures, 10);
            EXPECT_TRUE(c.log.differences.empty()) << c.differences();
            layered += c.log.layered;
        }
    }
    // (small-flight's fight has meshes.)
    EXPECT_GT(layered, 0);
}
