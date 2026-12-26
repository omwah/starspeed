// The benchmark's library: its arithmetic against numbers worked out by hand, the sequence files it
// reads, the frame loop on a clock of the test's own, and the shape of what it writes. Nothing here
// says how fast anything is.

#include "core/fnv.h"
#include "core/frame_stages.h"
#include "games/common/benchmark/compare.h"
#include "games/common/benchmark/plan.h"
#include "games/common/benchmark/report.h"
#include "games/common/benchmark/run.h"
#include "games/common/benchmark/sequence_json.h"
#include "games/common/benchmark/set_files.h"
#include "games/common/benchmark/stats.h"
#include "games/common/session.h"
#include "games/common/ui/ui.h"
#include "temp_root.h"

#include <filesystem>
#include <fstream>
#include <gtest/gtest.h>
#include <numeric>

namespace {

using namespace starspeed;
using namespace starspeed::games;
namespace bench = starspeed::games::benchmark;
using nlohmann::json;

TEST(benchmark_stats, averages_and_the_slowest_hundredth) {
    // 198 frames of 10 ms and two of 40 ms: 200 frames in 2,060 ms.
    std::vector<double> frames(198, 10.0);
    frames.push_back(40);
    frames.push_back(40);
    EXPECT_DOUBLE_EQ(bench::fps_average(frames), 200 * 1000.0 / 2060);
    EXPECT_EQ(bench::low1_count(200), 2u);
    EXPECT_EQ(bench::low1_count(201), 3u);
    EXPECT_EQ(bench::low1_count(3600), 36u);
    EXPECT_DOUBLE_EQ(bench::fps_low1(frames), 25.0);
    // Place 198 of 200 is still 10 ms; place 199 is the first of 40.
    EXPECT_DOUBLE_EQ(bench::percentile(frames, 0.99), 10.0);
    EXPECT_DOUBLE_EQ(bench::percentile(frames, 0.995), 40.0);
    EXPECT_DOUBLE_EQ(bench::percentile(frames, 0.5), 10.0);
    EXPECT_DOUBLE_EQ(bench::fps_average({}), 0);
    EXPECT_DOUBLE_EQ(bench::fps_low1({}), 0);
}

TEST(benchmark_stats, hitches_spread_and_drift) {
    const std::vector<std::vector<double>> passes{{5, 5, 8}, {5, 5, 8}, {5, 11, 8}};
    EXPECT_EQ(bench::hitches(passes), 1u); // (11 ms where the other passes took 5: heavy 8s not)
    // (Of three, the two others' median is their mean: one slow frame is not hidden by itself.)
    EXPECT_EQ(bench::hitches({{1}, {1}, {4}}), 1u);
    EXPECT_EQ(bench::hitches({{1, 1}, {1, 2.5}, {1, 1}}), 0u); // (not 2 ms more)
    EXPECT_FALSE(bench::hitches({{5, 50}}));
    EXPECT_FALSE(bench::hitches({{5}, {50}})); // (of two, neither is the usual one)
    EXPECT_DOUBLE_EQ(bench::pass_spread_percent({{10}, {10}}), 0);
    EXPECT_NEAR(bench::pass_spread_percent({{10}, {12.5}}), 20.0 * 100 / 90, 1e-9);
    EXPECT_TRUE(bench::drifting({{10}, {12.5}}));
    EXPECT_FALSE(bench::drifting({{10}, {13}, {10.1}}));
}

TEST(benchmark_stats, the_score_is_the_harmonic_mean_and_a_group_is_one_scene) {
    const auto of = [](std::vector<bench::scored_scene> scenes) {
        return bench::score_of(scenes).value();
    };
    EXPECT_EQ(of({{"a", "", 40, 20}, {"b", "", 1000, 500}}).performance, 7692);
    EXPECT_EQ(of({{"a", "", 40, 20}, {"b", "", 1000, 500}}).smoothness, 3846);
    EXPECT_EQ(of({{"a", "", 80, 1}, {"b", "", 1000, 1}}).performance, 14815);
    EXPECT_EQ(of({{"a", "", 40, 1}, {"b", "", 2000, 1}}).performance, 7843);
    // Three sequences of one group (40, 60 and 120, whose harmonic mean is 60) weigh as one scene
    // beside one of 120: 2 / (1/60 + 1/120) = 80.
    const auto grouped =
        of({{"x", "g", 40, 40}, {"y", "g", 60, 60}, {"z", "", 120, 120}, {"w", "g", 120, 120}});
    EXPECT_EQ(grouped.performance, 8000);
    EXPECT_FALSE(bench::score_of({}));
    EXPECT_FALSE(bench::score_of(std::vector<bench::scored_scene>{{"a", "", 0, 0}}));
}

TEST(benchmark_passes, at_least_three_and_ten_seconds_at_most_twenty) {
    const bench::pass_rules rules;
    EXPECT_TRUE(bench::another_pass(rules, 0, 0));
    EXPECT_TRUE(bench::another_pass(rules, 2, 60));
    EXPECT_FALSE(bench::another_pass(rules, 3, 60));
    EXPECT_TRUE(bench::another_pass(rules, 3, 9));
    EXPECT_FALSE(bench::another_pass(rules, 20, 1));
    EXPECT_FALSE(bench::another_pass(rules, 1, 120));
    EXPECT_FALSE(bench::another_pass(bench::quick_rules, 1, 0));
}

TEST(benchmark_sequence, is_read_and_what_is_wrong_is_refused) {
    const auto read = bench::parse_sequence(
        R"({"format": 1, "title": "Ark", "kind": "scene3d", "scene3d": "ark", "args": {"to": 1},
            "answers": [2, 1], "frames": 1200, "group": "ladder",
            "expect": [{"tick": 7, "picture": "0123456789abcdef"}]})",
        "ark");
    ASSERT_TRUE(read) << read.error().message;
    EXPECT_EQ(read->name, "ark");
    EXPECT_EQ(read->scene, "ark");
    EXPECT_EQ(read->arguments, R"({"to":1})");
    EXPECT_EQ(read->answers, (std::vector<int>{2, 1}));
    EXPECT_EQ(read->group, "ladder");
    EXPECT_FALSE(read->seed);
    EXPECT_TRUE(read->antialias);
    ASSERT_EQ(read->expect.size(), 1u);
    EXPECT_TRUE(bench::counts(*read));

    const auto fight = bench::parse_sequence(
        R"({"format": 1, "title": "F", "kind": "replay", "recording": "a.input",
            "fight": {"species": 2}, "frames": 599})",
        "f");
    ASSERT_TRUE(fight) << fight.error().message;
    EXPECT_EQ(fight->fight->level, 2);
    EXPECT_FALSE(bench::counts(*fight)); // (too short to be scored)

    const auto flat = bench::parse_sequence(
        R"({"format": 1, "title": "S", "kind": "room", "room": "a", "frames": 600,
            "antialias": false})",
        "s");
    ASSERT_TRUE(flat) << flat.error().message;
    EXPECT_FALSE(flat->antialias);

    const std::string head = R"({"format": 1, "title": "t", "frames": 600, )";
    for (const std::string rest :
         {R"("kind": "scene3d"})",                              // no scene
          R"("kind": "scene3d", "scene3d": "a", "room": "b"})", // another kind's key
          R"("kind": "room", "room": "a", "colour": 1})",       // unknown
          R"("kind": "room", "room": "a", "seed": -1})",        // out of range
          R"("kind": "room", "room": "a", "draw": 1})",         // not a switch
          R"("kind": "room", "room": "a", "antialias": 4})",    // nor is this
          R"("kind": "replay", "recording": "../a.input"})",    // outside recordings/
          R"("kind": "replay", "recording": "a", "fight": 3})", // not a fight
          R"("kind": "film", "scene3d": "a"})",                 // no such kind
          R"("kind": "room", "room": "a", "expect": [{"tick": 1}]})"}) {
        EXPECT_FALSE(bench::parse_sequence(head + rest, "bad")) << rest;
    }
    EXPECT_FALSE(bench::parse_sequence(
        R"({"format": 2, "title": "t", "frames": 600, "kind": "room", "room": "a"})", "bad"));
    EXPECT_FALSE(bench::parse_sequence(
        R"({"format": 1, "title": "t", "frames": 59, "kind": "room", "room": "a"})", "bad"));
    EXPECT_FALSE(bench::parse_sequence("[1]", "bad"));
}

TEST(benchmark_plan, a_profile_takes_standards_result_only_where_it_changes_nothing) {
    using bench::profile;
    for (const bool smoothable : {false, true}) {
        EXPECT_FALSE(bench::reuses_standard(profile::standard, smoothable));
        EXPECT_FALSE(bench::reuses_standard(profile::custom, smoothable));
        EXPECT_EQ(bench::reuses_standard(profile::medium, smoothable), !smoothable);
        EXPECT_EQ(bench::reuses_standard(profile::high, smoothable), !smoothable);
    }
    EXPECT_EQ(bench::profile_of("high"), profile::high);
    EXPECT_FALSE(bench::profile_of("custom"));
    bench::job j;
    j.settings_of = profile::medium;
    j.antialias = 4;
    const auto again = bench::reused_result(
        {{"profile", "standard"}, {"fps_avg", 90}, {"pass_frame_ms", nlohmann::json::array()}}, j);
    EXPECT_EQ(again["profile"], "medium");
    EXPECT_EQ(again["settings"]["antialias"], 4);
    EXPECT_EQ(again["reused_from"], "standard");
    EXPECT_EQ(again["fps_avg"], 90);
    EXPECT_FALSE(again.contains("pass_frame_ms"));
}

TEST(benchmark_job, is_read_back_as_written) {
    bench::job j;
    j.data = "/a/pack";
    j.sequence = "/a/pack/benchmarks/x.json";
    j.out = "/t/result.json";
    j.path = bench::draw_path::executor;
    j.width = 2560;
    j.height = 1440;
    j.quick = true;
    j.feature = true;
    j.passes = 7;
    j.window = true;
    const auto read = bench::parse_job(bench::job_text(j));
    ASSERT_TRUE(read) << read.error().message;
    EXPECT_EQ(read->data, j.data);
    EXPECT_EQ(read->path, j.path);
    EXPECT_EQ(read->width, 2560);
    EXPECT_TRUE(read->quick);
    EXPECT_TRUE(read->feature);
    EXPECT_EQ(read->passes, 7);
    EXPECT_TRUE(read->window);
    EXPECT_FALSE(bench::parse_job("{}"));
    EXPECT_EQ(bench::resolution_of("3840x2160"), (std::pair{3840, 2160}));
    EXPECT_FALSE(bench::resolution_of("800x600"));
}

/// A screen that counts its ticks and draws a mark that moves with them; it may end itself, and
/// may draw from a count that outlasts it.
struct ticking_screen final : ui::screen {
    ticking_screen(int for_ticks, int* outlasting) : lasts(for_ticks), kept(outlasting) {}
    std::string_view name() const override { return "ticking"; }
    ui::screen_action update(ui::screen_context&) override {
        ++ticks;
        if (kept)
            ++*kept;
        return ticks >= lasts ? ui::screen_action::quit() : ui::screen_action::none();
    }
    void draw(ui::screen_context& ctx) override {
        const int at = (kept ? *kept : ticks) % 300;
        ctx.renderer.fill_rect({}, {251}, {at, 10, 4, 4});
    }
    int lasts, ticks = 0;
    int* kept;
};

struct loop {
    std::uint64_t clock = 0;
    int starts = 0;
    int lasts = 1'000'000;
    int* kept = nullptr;
    bench::stage_host host;
    bench::run_options options;
    bench::sequence seq;
    loop() {
        host.start = [this](std::string&) {
            ++starts;
            auto s = std::make_unique<session>(content::font{}, ui::default_bindings());
            s->screens().push(std::make_unique<ticking_screen>(lasts, kept));
            return s;
        };
        options.width = 320;
        options.height = 200;
        options.hash_pictures = true;
        options.now_ns = [this] { return clock += 1'000'000; };
        seq.name = seq.title = "loop";
        seq.frames = 1200;
    }
};

TEST(benchmark_run, sixty_pictures_a_second_run_1400_ticks_in_1200_frames) {
    loop l;
    l.options.rules = {3, 0, 20, 120};
    const auto m = bench::measure(l.seq, l.host, l.options);
    ASSERT_EQ(m.error, "");
    EXPECT_EQ(m.ticks_per_pass, 1400u);
    EXPECT_EQ(m.frames_per_pass, 1200);
    ASSERT_EQ(m.pass_frame_ms.size(), 3u);
    EXPECT_EQ(m.pass_frame_ms[0].size(), 1200u);
    EXPECT_EQ(m.tick_ms.size(), 3 * 1400u);
    // (The screens made once and thrown away, a check pass, three timed ones and one with the stage
    // timers, each on a session of its own.)
    EXPECT_EQ(l.starts, 6);
    ASSERT_TRUE(m.stages);
    EXPECT_EQ(m.content, "unchecked");
}

TEST(benchmark_run, passes_go_on_until_ten_seconds_are_measured) {
    loop l;
    l.seq.frames = 600; // (the test's clock makes a frame at least 1 ms: about 2 s a pass)
    const auto m = bench::measure(l.seq, l.host, l.options);
    ASSERT_EQ(m.error, "");
    double seconds = 0, but_last = 0;
    for (std::size_t p = 0; p < m.pass_frame_ms.size(); ++p) {
        const auto& pass = m.pass_frame_ms[p];
        const double s = std::accumulate(pass.begin(), pass.end(), 0.0) / 1000.0;
        seconds += s;
        but_last += p + 1 < m.pass_frame_ms.size() ? s : 0;
    }
    EXPECT_GE(seconds, 10.0);
    EXPECT_LT(but_last, 10.0);
    EXPECT_FALSE(m.time_limit);
}

TEST(benchmark_run, says_why_a_sequence_fails_and_when_its_content_differs) {
    {
        loop l;
        l.options.rules = bench::quick_rules;
        l.lasts = 100;
        const auto m = bench::measure(l.seq, l.host, l.options);
        EXPECT_NE(m.error.find("ended at tick"), std::string::npos) << m.error;
    }
    {
        loop l;
        l.options.width = 640;
        const auto m = bench::measure(l.seq, l.host, l.options);
        EXPECT_NE(m.error.find("does not fill 640x200"), std::string::npos) << m.error;
    }
    {
        loop l;
        l.options.rules = bench::quick_rules;
        l.seq.frames = 60;
        int kept = 0;
        l.kept = &kept; // (what a pass draws is then not what the one before drew)
        const auto m = bench::measure(l.seq, l.host, l.options);
        ASSERT_EQ(m.error, "");
        EXPECT_EQ(m.content, "differs");
    }
    {
        loop l;
        l.options.rules = bench::quick_rules;
        l.seq.frames = 60;
        l.seq.expect = {{5, "0000000000000000", ""}};
        EXPECT_EQ(bench::measure(l.seq, l.host, l.options).content, "differs");
    }
}

TEST(benchmark_run, content_is_ok_only_where_something_was_compared) {
    loop l;
    l.options.rules = bench::quick_rules;
    l.seq.frames = 60;
    const auto plain = bench::measure(l.seq, l.host, l.options);
    ASSERT_EQ(plain.error, "");
    EXPECT_EQ(plain.content, "unchecked");
    // The hash the run itself ends with is one to expect of its last tick.
    l.seq.expect = {{69, "", core::hash_text(plain.state_hash)}};
    const auto held = bench::measure(l.seq, l.host, l.options);
    EXPECT_EQ(held.content, "ok");
    // What was found there is told, for the sequence's author to copy.
    ASSERT_EQ(held.seen.size(), 1u);
    EXPECT_EQ(held.seen[0].state, core::hash_text(plain.state_hash));
    // A picture is not compared on a path whose pictures are not hashed.
    l.seq.expect = {{5, "0000000000000000", ""}};
    l.options.hash_pictures = false;
    EXPECT_EQ(bench::measure(l.seq, l.host, l.options).content, "unchecked");
    // A tick the run never reaches is a fault of the file.
    l.seq.expect = {{70, "", "0000000000000000"}};
    const auto past = bench::measure(l.seq, l.host, l.options);
    EXPECT_NE(past.error.find("names tick 70"), std::string::npos) << past.error;
}

TEST(benchmark_run, frames_can_be_passed_over_and_the_ticks_are_all_run) {
    loop l;
    l.options.rules = bench::quick_rules;
    l.options.check_every = 20;
    l.options.timed_every = 4;
    l.options.stage_every = 10;
    const auto m = bench::measure(l.seq, l.host, l.options);
    ASSERT_EQ(m.error, "");
    EXPECT_EQ(m.ticks_per_pass, 1400u);
    EXPECT_EQ(m.tick_ms.size(), 1400u);
    ASSERT_EQ(m.pass_frame_ms.size(), 1u);
    EXPECT_EQ(m.pass_frame_ms[0].size(), 301u); // (the first, and every fourth of 1200)
    ASSERT_TRUE(m.stages);
    EXPECT_EQ(m.stages->frames, 121);
    EXPECT_EQ(m.drawn_every, 4);
    loop whole;
    whole.options.rules = bench::quick_rules;
    const auto all = bench::measure(whole.seq, whole.host, whole.options);
    EXPECT_EQ(m.state_hash, all.state_hash);
}

/// A screen that draws a body, one a tick later than the tick `gone`, and may wait for the player.
struct body_screen final : ui::screen {
    body_screen(int* gone_at, int asks_at) : gone(gone_at), asks(asks_at) {}
    std::string_view name() const override { return "body"; }
    bool asks_player() const override { return asks >= 0 && ticks > asks; }
    ui::screen_action update(ui::screen_context&) override {
        ++ticks;
        return ui::screen_action::none();
    }
    void draw(ui::screen_context&) override {
        if (!gone || ticks <= *gone)
            starspeed::core::count_body(2, 300);
    }
    int* gone;
    int asks, ticks = 0;
};

TEST(benchmark_run, a_picture_that_lost_a_body_differs) {
    loop l;
    l.options.rules = bench::quick_rules;
    l.options.hash_pictures = false;
    l.seq.frames = 60;
    int gone = 1000;
    l.host.start = [&gone](std::string&) {
        auto s = std::make_unique<session>(content::font{}, ui::default_bindings());
        s->screens().push(std::make_unique<body_screen>(&gone, -1));
        return s;
    };
    l.seq.expect = {{30, "", "", 1, 2, 300}};
    const auto whole = bench::measure(l.seq, l.host, l.options);
    ASSERT_EQ(whole.error, "");
    EXPECT_EQ(whole.content, "ok");
    EXPECT_EQ(whole.drawn.triangles, 300u);
    ASSERT_EQ(whole.seen.size(), 1u);
    EXPECT_EQ(whole.seen[0].draws, 2u);
    gone = 10;
    const auto lost = bench::measure(l.seq, l.host, l.options);
    ASSERT_EQ(lost.error, "");
    EXPECT_EQ(lost.content, "differs");
}

TEST(benchmark_run, a_scene_that_waits_for_the_player_with_no_answers_fails) {
    loop l;
    l.options.rules = bench::quick_rules;
    l.seq.frames = 60;
    l.host.start = [](std::string&) {
        auto s = std::make_unique<session>(content::font{}, ui::default_bindings());
        s->screens().push(std::make_unique<body_screen>(nullptr, 20));
        return s;
    };
    const auto m = bench::measure(l.seq, l.host, l.options);
    EXPECT_NE(m.error.find("waits for the player at tick 20"), std::string::npos) << m.error;
    // (With answers given, what asks takes them.)
    l.seq.answers = std::vector<int>{};
    EXPECT_EQ(bench::measure(l.seq, l.host, l.options).error, "");
}

TEST(benchmark_run, a_recorded_pointer_is_moved_to_the_size_measured) {
    // 2 pixels a unit to 3: the unit a place falls in stays the same.
    for (const int at : {0, 1, 1038, 1041, 1279, -1, -2, -5}) {
        const int moved = bench::scaled_place(at, 2, 3);
        const auto unit = [](int p, int per) { return p >= 0 ? p / per : -((-p + per - 1) / per); };
        EXPECT_EQ(unit(moved, 3), unit(at, 2)) << at;
    }
}

TEST(benchmark_run, a_sequence_that_draws_nothing_times_its_ticks_alone) {
    loop l;
    l.options.rules = bench::quick_rules;
    l.seq.draw = false;
    const auto m = bench::measure(l.seq, l.host, l.options);
    ASSERT_EQ(m.error, "");
    EXPECT_TRUE(m.pass_frame_ms.empty());
    EXPECT_FALSE(m.stages);
    EXPECT_EQ(m.tick_ms.size(), 1400u);
    const bench::job j;
    const auto r = bench::result_of(l.seq, "set", j, m, 1);
    EXPECT_FALSE(r.contains("fps_avg"));
    EXPECT_EQ(r["passes"], 1);
    EXPECT_FALSE(r["scored"].get<bool>());
}

TEST(benchmark_report, a_result_has_its_measures_and_a_score_says_why_it_is_none) {
    loop l;
    l.options.rules = {2, 0, 2, 120};
    const bench::job j;
    const auto r = bench::result_of(l.seq, "set", j, bench::measure(l.seq, l.host, l.options), 42);
    for (const char* key : {"set",
                            "scene",
                            "title",
                            "path",
                            "profile",
                            "purpose",
                            "settings",
                            "picture",
                            "frames_per_pass",
                            "ticks_per_pass",
                            "passes",
                            "fps_avg",
                            "fps_low1",
                            "low1_samples",
                            "frame_ms",
                            "cpu_ms_mean",
                            "gpu_wait_ms_mean",
                            "tick_ms",
                            "stages_ms",
                            "read_back_bytes_mean",
                            "cpu_layers_per_frame",
                            "peak_memory_mib",
                            "hitches",
                            "pass_spread_percent",
                            "content",
                            "flags",
                            "pass_frame_ms"})
        EXPECT_TRUE(r.contains(key)) << key;
    EXPECT_EQ(r["picture"], (json{320, 200})); // (the pictures measured)
    EXPECT_EQ(r["low1_samples"], 24);
    EXPECT_EQ(r["pass_frame_ms"].size(), 2u);
    EXPECT_TRUE(r["gpu_wait_ms_mean"].is_null()); // (software waits for no GPU)
    EXPECT_TRUE(r["read_back_bytes_mean"].is_null());
    // A GPU path tells what it read back, and the layers the processor drew, a frame.
    bench::job gpu_job;
    gpu_job.path = bench::draw_path::executor;
    bench::measured m;
    m.stages.emplace();
    m.stages->frames = 4;
    m.stages->totals.read_back = 4000;
    m.stages->totals.cpu_layers = 2;
    const auto on_gpu = bench::result_of(l.seq, "set", gpu_job, m, 1);
    EXPECT_EQ(on_gpu["read_back_bytes_mean"], 1000);
    EXPECT_EQ(on_gpu["cpu_layers_per_frame"], 0.5);

    const std::vector<bench::draw_path> paths{bench::draw_path::software,
                                              bench::draw_path::executor};
    const std::vector<bench::draw_path> missing{bench::draw_path::executor};
    auto results = json::array({r});
    const std::vector<bench::profile> profiles{bench::profile::standard};
    const auto why = [&](const std::string& unmeasured) {
        return bench::scores_of(results, "set", paths, profiles, j, unmeasured, missing);
    };
    EXPECT_EQ(why("quick run")[0]["why_none"], "quick run");
    EXPECT_EQ(why("quick run")[1]["why_none"], "not available");
    // (A build with assertions, as the tests usually are, has no score.)
    const bool assertions = bench::build_info()["assertions"].get<bool>();
    EXPECT_EQ(why("")[0]["performance"].is_number(), !assertions);
    results.push_back({{"set", "set"},
                       {"path", "software"},
                       {"profile", "standard"},
                       {"purpose", "score"},
                       {"error", "no"},
                       {"scored", true}});
    EXPECT_TRUE(why("")[0]["performance"].is_null());
}

TEST(benchmark_report, content_that_differs_withholds_the_score) {
    const auto result = [](const char* path, const char* content, const char* state) {
        return json{
            {"set", "s"},         {"scene", "a"},       {"path", path},   {"profile", "standard"},
            {"purpose", "score"}, {"scored", true},     {"fps_avg", 100}, {"fps_low1", 50},
            {"content", content}, {"state_hash", state}};
    };
    const std::vector<bench::draw_path> paths{bench::draw_path::software,
                                              bench::draw_path::executor};
    const bench::job j;
    const std::vector<bench::profile> profiles{bench::profile::standard};
    const bool assertions = bench::build_info()["assertions"].get<bool>();

    auto same = json::array({result("software", "ok", "1"), result("executor", "unchecked", "1")});
    bench::mark_differing_states(same);
    EXPECT_EQ(same[1]["content"], "unchecked");
    EXPECT_EQ(bench::scores_of(same, "s", paths, profiles, j, "")[0]["performance"].is_number(),
              !assertions);

    auto apart = json::array({result("software", "ok", "1"), result("executor", "ok", "2")});
    bench::mark_differing_states(apart);
    EXPECT_EQ(apart[0]["content"], "differs");
    EXPECT_EQ(apart[1]["content"], "differs");
    for (const auto& score : bench::scores_of(apart, "s", paths, profiles, j, "")) {
        EXPECT_TRUE(score["performance"].is_null());
        EXPECT_EQ(score["why_none"], assertions ? "built with assertions" : "content differs");
    }
}

TEST(benchmark_report, a_cost_that_cannot_be_taken_at_its_word_is_marked) {
    json spread = 2.0;
    const auto result = [&spread](const char* path, const char* of, const char* purpose, double ms,
                                  double wait) {
        return json{{"set", "s"},
                    {"scene", "a"},
                    {"title", "Scene"},
                    {"path", path},
                    {"profile", of},
                    {"purpose", purpose},
                    {"order", 1},
                    {"frame_ms", {{"mean", ms}, {"p99", ms}}},
                    {"tick_ms", {{"mean", 0.1}}},
                    {"fps_avg", 1000.0 / ms},
                    {"fps_low1", 1000.0 / ms},
                    {"pass_spread_percent", spread},
                    {"gpu_wait_ms_mean", wait}};
    };
    const auto told = [&](const char* path, double motion_off, double wait) {
        json file{{"run", {{"resolution", {1920, 1080}}}},
                  {"build", json::object()},
                  {"machine", json::object()},
                  {"scores", json::array({{{"path", path},
                                           {"profile", "standard"},
                                           {"performance", json()},
                                           {"why_none", "quick run"}}})},
                  {"results", json::array({result(path, "standard", "score", 10, wait),
                                           result(path, "standard", "feature", motion_off, wait),
                                           result(path, "medium", "score", 12, wait)})}};
        return bench::summary(file, "Set");
    };
    const auto has = [](const std::string& in, const char* what) {
        return in.find(what) != std::string::npos;
    };
    const auto back = told("software", 9.9, 3);
    EXPECT_TRUE(has(back, "within noise")) << back; // (0.1 ms, under the passes' 0.2)
    EXPECT_FALSE(has(back, "processor cost")) << back;
    const auto device = told("executor", 9, 0.001);
    EXPECT_TRUE(has(device, "processor cost: AA 4x")) << device;
    EXPECT_TRUE(has(device, "+1.00")) << device;
    EXPECT_FALSE(has(device, "within noise")) << device;
    const auto waited = told("executor", 9, 3);
    EXPECT_FALSE(has(waited, "processor cost")) << waited;
    EXPECT_FALSE(has(waited, "1 pass")) << waited;
    // With one pass there is no spread to hold a cost against, and it is said.
    spread = json();
    const auto once = told("software", 9.9, 3);
    EXPECT_TRUE(has(once, "+0.10 (1 pass)")) << once;
    EXPECT_FALSE(has(once, "within noise")) << once;
}

TEST(benchmark_stats, what_a_window_shows_of_the_display) {
    // 100 pictures in the time of 130 refreshes of 10 ms: 30 showed nothing new. Pictures handed
    // over early and late count for nothing while the whole time holds.
    EXPECT_EQ(bench::missed_refreshes(1300, 100, 10), 30);
    EXPECT_EQ(bench::missed_refreshes(996, 100, 10), 0);
    EXPECT_EQ(bench::missed_refreshes(900, 100, 10), 0);
    EXPECT_EQ(bench::missed_refreshes(1300, 100, 0), 0);
    const std::vector<double> quick{0.2, 0.3, 16.0}, held{16.6, 16.7, 16.7};
    EXPECT_FALSE(bench::paced_by_display(quick, 16.7));
    EXPECT_TRUE(bench::paced_by_display(held, 16.7));
    EXPECT_FALSE(bench::paced_by_display(held, 0)); // (the refresh not known)
}

TEST(benchmark_stats, paths_are_ranked_by_frame_rate_unless_the_display_held_one) {
    using path = bench::window_path;
    const std::vector<path> free{{100.0, 0.5, 40}, {300.0, 0.0, 20}, {200.0, 0.0, 30}};
    const auto by_rate = bench::rank_paths(free);
    EXPECT_TRUE(by_rate.by_fps);
    EXPECT_EQ(by_rate.order, (std::vector<std::size_t>{1, 2, 0}));
    const std::vector<path> held{{100.0, 0.5, 40}, {std::nullopt, 0.0, 30}, {200.0, 0.0, 20}};
    const auto by_missed = bench::rank_paths(held);
    EXPECT_FALSE(by_missed.by_fps);
    EXPECT_EQ(by_missed.order, (std::vector<std::size_t>{2, 1, 0}));
    EXPECT_EQ(by_rate.tied, (std::vector<bool>{false, false, false}));
    // Within 3% of the first of them, or half a refresh in a hundred: too near to tell apart. A
    // third as near to the second, but not to the first, is not.
    const std::vector<path> near{{98.0, 0, 1}, {100.0, 0, 1}, {96.0, 0, 1}};
    EXPECT_EQ(bench::rank_paths(near).tied, (std::vector<bool>{false, true, false}));
    const std::vector<path> misses{
        {std::nullopt, 0.104, 9}, {std::nullopt, 0.1, 30}, {std::nullopt, 0.2, 5}};
    const auto near_missed = bench::rank_paths(misses);
    EXPECT_EQ(near_missed.order, (std::vector<std::size_t>{1, 0, 2}));
    EXPECT_EQ(near_missed.tied, (std::vector<bool>{false, true, false}));
}

TEST(benchmark_run, a_window_is_presented_with_vsync_off_and_then_on) {
    // The fake clock moves 2.5 ms a reading: with a refresh of 2 ms nothing is faster than it, and
    // with one of 10 ms everything is.
    for (const double refresh : {2.0, 10.0}) {
        loop l;
        std::vector<bool> asked;
        int again = 0;
        bench::window_hooks window;
        window.set_vsync = [&](bool on) {
            asked.push_back(on);
            return true;
        };
        window.again = [&] {
            ++again;
            (void)l.options.now_ns();
            return std::string();
        };
        window.refresh_ms = [refresh] { return refresh; };
        l.options.most_frames = 120;
        const auto passes = bench::measure_window(l.seq, l.host, window, l.options);
        ASSERT_EQ(passes.size(), 2u);
        EXPECT_EQ(asked, (std::vector<bool>{false, true}));
        EXPECT_EQ(again, 120); // (asked of the display with VSync off and on)
        for (const auto& pass : passes) {
            EXPECT_EQ(pass.error, "");
            EXPECT_EQ(pass.frame_ms.size(), 120u);
            EXPECT_EQ(pass.state_hash, 0u); // (not the whole sequence)
        }
        // (The probe's presents take one reading each, so a refresh of 2 ms holds them.)
        EXPECT_EQ(passes[0].took_effect, refresh > 5);
        EXPECT_EQ(passes[1].took_effect, refresh < 5);
    }
}

TEST(benchmark_run, an_unknown_refresh_rate_leaves_vsync_unchecked) {
    loop l;
    bench::window_hooks window;
    window.set_vsync = [](bool) { return true; };
    window.again = [] { return std::string(); };
    l.options.most_frames = 10;
    const auto passes = bench::measure_window(l.seq, l.host, window, l.options);
    ASSERT_EQ(passes.size(), 2u);
    for (const auto& pass : passes) {
        EXPECT_FALSE(pass.checked);
        EXPECT_TRUE(pass.took_effect); // (as asked)
    }
}

TEST(benchmark_run, what_a_window_was_waited_for_is_no_part_of_a_frame) {
    loop l;
    bench::window_hooks window;
    window.set_vsync = [](bool) { return true; };
    window.again = [] { return std::string(); };
    l.options.most_frames = 10;
    const auto plain = bench::measure_window(l.seq, l.host, window, l.options);
    l.host.idle = [] { return std::uint64_t{1'000'000}; };
    const auto waited = bench::measure_window(l.seq, l.host, window, l.options);
    ASSERT_EQ(plain[0].frame_ms.size(), waited[0].frame_ms.size());
    for (std::size_t i = 0; i < plain[0].frame_ms.size(); ++i)
        EXPECT_DOUBLE_EQ(waited[0].frame_ms[i], plain[0].frame_ms[i] - 1.0);
}

TEST(benchmark_run, a_window_pass_stops_at_its_time_and_tells_why_it_has_no_figures) {
    loop l;
    bench::window_hooks window;
    window.set_vsync = [](bool) { return false; };
    window.again = [] { return std::string(); };
    l.options.stop_after_ms = 25;
    const auto stopped = bench::measure_window(l.seq, l.host, window, l.options);
    ASSERT_EQ(stopped.size(), 2u);
    EXPECT_TRUE(stopped[0].stopped);
    EXPECT_LT(stopped[0].frame_ms.size(), 1200u);
    EXPECT_FALSE(stopped[1].took_effect); // (asked for, and not had)

    l.host.show = [](games::session&, std::int32_t, int&, int&) {
        return std::string("the window was closed");
    };
    const auto closed = bench::measure_window(l.seq, l.host, window, l.options);
    ASSERT_EQ(closed.size(), 1u);
    EXPECT_EQ(closed[0].error, "the window was closed");
}

TEST(benchmark_report, a_window_pass_ranks_the_paths_and_says_what_it_could_not) {
    const auto told = [](bool capped, const char* second_error) {
        const bench::sequence seq = [] {
            bench::sequence s;
            s.name = "a";
            s.title = "Scene";
            s.frames = 600;
            return s;
        }();
        const json window{{"picture", {1920, 1080}}, {"window", {1920, 1080}},
                          {"pixels", {1920, 1080}},  {"display", {3840, 2160}},
                          {"display_scale", 1.5},    {"desktop_zoom", 1.5},
                          {"refresh_hz", 100.0},     {"fullscreen", false},
                          {"video_driver", "test"},  {"presenter", "executor, mailbox"}};
        json results = json::array();
        for (const auto path : {bench::draw_path::software, bench::draw_path::executor}) {
            const bool fast = path == bench::draw_path::executor;
            bench::job j;
            j.path = path;
            j.window = true;
            for (const bool vsync : {false, true}) {
                bench::window_pass pass;
                pass.vsync = vsync;
                pass.checked = true;
                pass.took_effect = vsync || !(capped && fast);
                // (The slow one takes two refreshes for every picture, the fast one a tenth of
                // that with VSync off.)
                pass.frame_ms.assign(100, vsync ? (fast ? 10.0 : 20.0) : (fast ? 2.0 : 20.0));
                if (fast && second_error[0])
                    pass.error = second_error;
                results.push_back(bench::window_result(seq, "s", j, pass, window, 1));
            }
        }
        json file{{"run", {{"resolution", {1920, 1080}}}},
                  {"build", json::object()},
                  {"machine", json::object()},
                  {"scores", json::array()},
                  {"results", results}};
        return std::pair{bench::summary(file, "Set"), results};
    };
    const auto has = [](const std::string& in, const char* what) {
        return in.find(what) != std::string::npos;
    };
    const auto [free, results] = told(false, "");
    EXPECT_EQ(results[0]["purpose"], "window");
    EXPECT_TRUE(results[0]["missed_refreshes"].is_null());
    EXPECT_EQ(results[1]["missed_refreshes"], 100); // (software, VSync on)
    EXPECT_EQ(results[3]["missed_refreshes"], 0);
    EXPECT_EQ(results[1]["longest_gap_ms"], 20.0);
    EXPECT_FALSE(has(free, "over a second")) << free;
    EXPECT_TRUE(has(free, "1. GPU executor")) << free;
    EXPECT_TRUE(has(free, "2. Software")) << free;
    EXPECT_TRUE(has(free, "Ranked by frames a second")) << free;
    EXPECT_TRUE(has(free, "50.0%")) << free;
    EXPECT_TRUE(has(free, "mailbox")) << free;
    EXPECT_TRUE(has(free, "desktop scale 1.5")) << free;
    EXPECT_TRUE(has(free, "enlarges the window 1.5 times")) << free;

    const auto [held, unused] = told(true, "");
    EXPECT_TRUE(has(held, "capped")) << held;
    EXPECT_TRUE(has(held, "Ranked by the refreshes missed")) << held;
    EXPECT_FALSE(has(held, "500")) << held; // (no rate is printed of what the display held)

    const auto [broken, also_unused] = told(false, "the window was closed");
    EXPECT_TRUE(has(broken, "not ranked: executor (Scene: the window was closed)")) << broken;
    EXPECT_TRUE(has(broken, "1. Software")) << broken;
}

TEST(benchmark_report, a_window_ranking_is_refused_or_qualified) {
    bench::sequence seq;
    seq.name = "a";
    seq.title = "Scene";
    seq.frames = 600;
    const json shown{
        {"picture", {1280, 720}},  {"window", {1280, 720}},  {"pixels", {1280, 720}},
        {"display", {1920, 1080}}, {"display_scale", 1.0},   {"refresh_hz", 100.0},
        {"fullscreen", false},     {"video_driver", "test"}, {"presenter", "gpu renderer"}};
    // The two passes of a path: `frames` pictures of `ms` each.
    const auto made = [&](bench::draw_path path, std::size_t frames, double ms, const json& window,
                          bool stopped) {
        bench::job j;
        j.path = path;
        json out = json::array();
        for (const bool vsync : {false, true}) {
            bench::window_pass pass;
            pass.vsync = vsync;
            pass.took_effect = pass.checked = true;
            pass.stopped = stopped;
            pass.frame_ms.assign(frames, ms);
            out.push_back(bench::window_result(seq, "s", j, pass, window, 1));
        }
        return out;
    };
    const auto told = [](const json& a, const json& b) {
        json results = a;
        for (const auto& each : b)
            results.push_back(each);
        const json file{{"run", {{"resolution", {1280, 720}}}},
                        {"build", json::object()},
                        {"machine", json::object()},
                        {"scores", json::array()},
                        {"results", results}};
        return bench::summary(file, "Set");
    };
    const auto has = [](const std::string& in, const char* what) {
        return in.find(what) != std::string::npos;
    };
    const auto software = made(bench::draw_path::software, 100, 20, shown, false);
    const auto executor = made(bench::draw_path::executor, 100, 20.1, shown, false);
    const auto tied = told(software, executor);
    EXPECT_TRUE(has(tied, "1= ")) << tied;
    EXPECT_TRUE(has(tied, "too near to be told apart")) << tied;
    EXPECT_TRUE(has(tied, "may present by mailbox")) << tied;

    // A pass stopped at its time: both are taken over the 40 pictures it came to.
    auto slow = made(bench::draw_path::software, 40, 40, shown, true);
    auto whole = made(bench::draw_path::executor, 100, 10, shown, false);
    for (std::size_t i = 40; i < 100; ++i)
        whole[0]["pass_frame_ms"][0][i] = 1000.0;
    const auto cut = told(slow, whole);
    EXPECT_TRUE(has(cut, " T")) << cut;
    EXPECT_TRUE(has(cut, "100 / 0")) << cut; // (not what its later pictures would make it)

    auto faulted = executor;
    faulted[1]["flags"].push_back("gpu_fault");
    const auto lost = told(software, faulted);
    EXPECT_TRUE(has(lost, "not ranked: executor (Scene: the GPU failed")) << lost;

    json other = shown;
    other["refresh_hz"] = 60.0;
    const auto apart = told(software, made(bench::draw_path::executor, 100, 10, other, false));
    EXPECT_TRUE(has(apart, "their windows differ")) << apart;
    EXPECT_FALSE(has(apart, "Ranked by")) << apart;
}

TEST(benchmark_report, numbers_are_grouped_and_places_are_not_told) {
    EXPECT_EQ(bench::with_thousands(11319), "11,319");
    EXPECT_EQ(bench::with_thousands(7), "7");
    EXPECT_EQ(bench::with_thousands(1000000), "1,000,000");
    const std::vector<std::pair<std::string, std::string>> places{{"/home/a/game", "<game>"},
                                                                  {"/home/a", "<home>"}};
    EXPECT_EQ(bench::without_places("no /home/a/game/x.json nor /home/a/y", places),
              "no <game>/x.json nor <home>/y");
}

/// A results file of one set with one drawn sequence on the software path, at `fps`.
json results_file(double fps, double spread = 1.0) {
    return {{"format", 1},
            {"run", {{"resolution", {1920, 1080}}, {"complete", true}, {"quick", false}}},
            {"build", {{"config", "Release"}, {"commit", "abc"}, {"assertions", false}}},
            {"machine", {{"cpu", "A CPU"}, {"gpu", "A GPU"}, {"gpu_driver", "1"}}},
            {"sets", {{{"id", "standard"}, {"version", 1}, {"files_sha256", "f00d"}}}},
            {"results",
             {{{"set", "standard"},
               {"scene", "crowd"},
               {"title", "Crowd"},
               {"path", "software"},
               {"profile", "standard"},
               {"purpose", "score"},
               {"settings", {{"antialias", 0}, {"interpolation", true}}},
               {"picture", {1920, 1080}},
               {"frames_per_pass", 1200},
               {"ticks_per_pass", 1400},
               {"drawn_every", 1},
               {"fps_avg", fps},
               {"fps_low1", 60.0},
               {"frame_ms", {{"p99", 12.0}}},
               {"tick_ms", {{"mean", 0.4}}},
               {"peak_memory_mib", 300},
               {"pass_spread_percent", spread},
               {"tick_spread_percent", 1.0},
               {"state_hash", "1"},
               {"content", "ok"}}}}};
}

bench::verdict verdict_of(const json& a, const json& b) {
    const auto c = bench::compare(a, b);
    EXPECT_EQ(c.results.size(), 1u) << bench::comparison_text(c);
    return c.results.empty() ? bench::verdict::unknown : c.results.front().said;
}

TEST(benchmark_compare, faster_and_slower_need_more_than_two_percent_and_the_spread) {
    using bench::verdict;
    const json a = results_file(100);
    EXPECT_EQ(verdict_of(a, a), verdict::noise);
    EXPECT_EQ(verdict_of(a, results_file(102)), verdict::noise); // (2% is not over 2%)
    EXPECT_EQ(verdict_of(a, results_file(103)), verdict::faster);
    EXPECT_EQ(verdict_of(a, results_file(97)), verdict::slower);
    // Either run's passes being further apart than the change makes it noise.
    EXPECT_EQ(verdict_of(results_file(100, 8), results_file(107)), verdict::noise);
    EXPECT_EQ(verdict_of(a, results_file(107, 8)), verdict::noise);
    EXPECT_EQ(verdict_of(a, results_file(110, 8)), verdict::faster);
    // With one pass there is no spread to hold a change against.
    json once = results_file(150);
    once["results"][0]["pass_spread_percent"] = nullptr;
    EXPECT_EQ(verdict_of(a, once), verdict::unknown);

    const auto c = bench::compare(a, results_file(125));
    ASSERT_EQ(c.results.size(), 1u);
    const auto& measures = c.results[0].measures;
    ASSERT_EQ(measures.size(), 5u);
    EXPECT_EQ(measures[0].name, "avg FPS");
    EXPECT_DOUBLE_EQ(*measures[0].percent, 25.0);
    const std::string text = bench::comparison_text(c);
    for (const char* wanted : {"1 faster, 0 slower", "Software", "Crowd", "+25.0%", "1% low",
                               "P99 ms", "tick ms", "memory MiB"})
        EXPECT_NE(text.find(wanted), std::string::npos) << wanted << "\n" << text;
    EXPECT_EQ(text.find("Warning"), std::string::npos) << text;
    EXPECT_EQ(text.find("Not compared"), std::string::npos) << text;
}

TEST(benchmark_compare, ticks_alone_are_judged_by_the_tick_time) {
    json a = results_file(100);
    json& r = a["results"][0];
    for (const char* key : {"fps_avg", "fps_low1", "frame_ms", "pass_spread_percent", "picture"})
        r.erase(key);
    json b = a;
    b["results"][0]["tick_ms"]["mean"] = 0.3;
    EXPECT_EQ(verdict_of(a, b), bench::verdict::faster);
    EXPECT_EQ(verdict_of(b, a), bench::verdict::slower);
}

TEST(benchmark_compare, an_earlier_files_read_back_figures_are_read_and_told_as_removed) {
    // An earlier file holds a result on the read-back path too: beside a file of now it is listed
    // by that path's words with why, and the others are compared; two earlier files compare whole.
    json earlier = results_file(100);
    json read_back = earlier["results"][0];
    read_back["path"] = "readback";
    earlier["results"].push_back(read_back);
    const auto c = bench::compare(earlier, results_file(100));
    ASSERT_EQ(c.results.size(), 1u) << bench::comparison_text(c);
    ASSERT_EQ(c.left_out.size(), 1u);
    EXPECT_EQ(c.left_out[0].what, "Crowd (GPU with read-back, standard)");
    EXPECT_EQ(c.left_out[0].why, "only in A, and that way of drawing has been removed");
    const auto both = bench::compare(earlier, earlier);
    EXPECT_EQ(both.results.size(), 2u);
    EXPECT_NE(bench::comparison_text(both).find("GPU with read-back, standard"), std::string::npos)
        << bench::comparison_text(both);
}

TEST(benchmark_compare, what_does_not_match_is_listed_and_says_why) {
    const json a = results_file(100);
    const auto why = [&](const json& b) {
        const auto c = bench::compare(a, b);
        EXPECT_TRUE(c.results.empty()) << bench::comparison_text(c);
        return c.left_out.empty() ? std::string() : c.left_out.front().why;
    };
    json other = a;
    other["sets"][0]["files_sha256"] = "beef";
    EXPECT_EQ(why(other), "the set's files differ");
    other = a;
    other["sets"][0]["version"] = 2;
    EXPECT_EQ(why(other), "the set's version differs");
    other = a;
    other["results"][0]["settings"]["antialias"] = 4;
    EXPECT_EQ(why(other), "the settings differ");
    other = a;
    other["run"]["resolution"] = {1280, 720};
    EXPECT_EQ(why(other), "the picture's size differs");
    other = a;
    other["results"][0]["drawn_every"] = 4;
    EXPECT_NE(why(other).find("different frames"), std::string::npos);
    other = a;
    other["results"][0]["error"] = "it broke";
    EXPECT_EQ(why(other), "it failed in B: it broke");
    other = a;
    other["results"][0]["path"] = "executor";
    const auto c = bench::compare(a, other);
    ASSERT_EQ(c.left_out.size(), 2u);
    EXPECT_EQ(c.left_out[0].why, "only in A");
    EXPECT_EQ(c.left_out[1].why, "only in B");
    EXPECT_NE(bench::comparison_text(c).find("Not compared:"), std::string::npos);
}

TEST(benchmark_compare, another_machine_driver_or_build_is_warned_of_and_compared) {
    const json a = results_file(100);
    json b = results_file(90);
    b["machine"]["cpu"] = "Another\x1b[31m CPU";
    b["machine"]["gpu_driver"] = "2";
    b["build"]["config"] = "Debug";
    const auto c = bench::compare(a, b);
    EXPECT_EQ(c.results.size(), 1u);
    ASSERT_EQ(c.warnings.size(), 3u) << bench::comparison_text(c);
    // (What a file holds does not reach the terminal as more than text.)
    EXPECT_EQ(bench::comparison_text(c).find('\x1b'), std::string::npos);
    // A run of the software path alone names no GPU, which is no other GPU.
    b = a;
    b["machine"]["gpu"] = nullptr;
    EXPECT_TRUE(bench::compare(a, b).warnings.empty());
}

TEST(benchmark_compare, a_damaged_file_is_refused_or_its_results_left_out) {
    EXPECT_TRUE(bench::parse_results(results_file(1).dump()));
    const std::string whole = results_file(1).dump();
    for (const std::string& text :
         {std::string(), std::string("{"), whole.substr(0, whole.size() / 2), std::string("[1]"),
          std::string(R"({"format": 1})"),
          std::string(R"({"format": 1, "run": {}, "sets": [], "results": [3]})")})
        EXPECT_FALSE(bench::parse_results(text)) << text;
    json newer = results_file(1);
    newer["format"] = 2;
    const auto refused = bench::parse_results(newer.dump());
    ASSERT_FALSE(refused);
    EXPECT_EQ(refused.error().code, core::errc::unsupported);
    // Values of the wrong kind are read as absent.
    json odd = results_file(1);
    odd["machine"] = 7;
    odd["build"] = "x";
    json& r = odd["results"][0];
    r["fps_avg"] = "fast";
    r["frame_ms"] = 3;
    r["flags"] = {1, 2};
    r["title"] = {1};
    const auto c = bench::compare(results_file(1), odd);
    ASSERT_EQ(c.results.size(), 1u);
    EXPECT_EQ(c.results[0].said, bench::verdict::unknown);
    static_cast<void>(bench::comparison_text(bench::compare(odd, odd)));
}

TEST(benchmark_compare, a_verdict_is_withheld_or_noted_where_the_work_is_not_the_same) {
    const json a = results_file(100);
    json b = results_file(150);
    b["results"][0]["state_hash"] = "2";
    b["results"][0]["bodies"] = 4;
    json with = a;
    with["results"][0]["bodies"] = 3;
    const auto c = bench::compare(with, b);
    ASSERT_EQ(c.results.size(), 1u);
    EXPECT_EQ(c.results[0].said, bench::verdict::unknown);
    EXPECT_NE(c.results[0].why_unknown.find("state at the end differs"), std::string::npos);
    EXPECT_NE(bench::comparison_text(c).find("the bodies given to draw differ: 3 / 4"),
              std::string::npos)
        << bench::comparison_text(c);
    // With A's rate 0 there is no change to speak of, whatever the passes spread.
    const auto none = bench::compare(results_file(0), a);
    ASSERT_EQ(none.results.size(), 1u);
    EXPECT_EQ(none.results[0].why_unknown, "A's value is 0");
}

TEST(benchmark_compare, a_file_nested_past_any_results_is_refused) {
    const auto nested = [](int levels) {
        return R"({"format": 1, "run": {}, "sets": [], "results": [], "x": )" +
               std::string(static_cast<std::size_t>(levels), '[') +
               std::string(static_cast<std::size_t>(levels), ']') + "}";
    };
    EXPECT_TRUE(bench::parse_results(nested(63)));
    EXPECT_FALSE(bench::parse_results(nested(64)));
    EXPECT_FALSE(bench::parse_results(nested(1000000)));
    // Brackets in a string are not levels.
    // Built outside the check: MSVC cannot take a raw string with a quote in it as a macro's argument.
    const std::string in_a_string = R"({"format": 1, "run": {"x": "\"[[[[)" + std::string(100, '[') +
                                    R"("}, "sets": [], "results": []})";
    EXPECT_TRUE(bench::parse_results(in_a_string));
}

TEST(benchmark_compare, window_passes_are_taken_over_the_pictures_both_came_to) {
    json a = results_file(100);
    json& r = a["results"][0];
    r["purpose"] = "window";
    r["settings"]["vsync"] = false;
    r["window"] = {{"pixels", {1920, 1080}}, {"refresh_hz", 60.0}, {"fullscreen", false}};
    r["pass_frame_ms"] = json::array({json::array({10.0, 10.0, 40.0})});
    json b = a;
    b["results"][0]["pass_frame_ms"] = json::array({json::array({10.0, 10.0})});
    const auto c = bench::compare(a, b);
    ASSERT_EQ(c.results.size(), 1u) << bench::comparison_text(c);
    EXPECT_DOUBLE_EQ(c.results[0].measures[0].a, 100.0);
    EXPECT_EQ(c.results[0].said, bench::verdict::noise);
    json quick = b;
    quick["run"]["quick"] = true;
    EXPECT_NE(bench::compare(a, quick).left_out.at(0).why.find("quick run"), std::string::npos);
    b["results"][0]["window"]["refresh_hz"] = 144.0;
    EXPECT_EQ(bench::compare(a, b).left_out.at(0).why, "the windows differ");
}

} // namespace

TEST(benchmark_set, the_standard_sets_list_is_of_its_files) {
    const std::filesystem::path dir =
        std::filesystem::path(STARSPEED_SOURCE_DIR) / "packs/benchmark/standard-1";
    std::string wrong;
    for (const auto& line : bench::differences_from_set_list(dir))
        wrong += line + "\n";
    EXPECT_EQ(wrong, "") << "after a change: python3 tools/derive.py books, in the set's folder";
    const auto list = bench::read_set_list(dir);
    ASSERT_TRUE(list);
    EXPECT_EQ(list->set, "standard");
    EXPECT_EQ(list->version, 1);
}

TEST(benchmark_set, a_file_changed_missing_or_not_listed_is_told) {
    namespace fs = std::filesystem;
    const fs::path dir = starspeed::test_files::temp_root() / "benchmark_set";
    fs::remove_all(dir);
    fs::create_directories(dir / "models");
    const auto put = [&](const char* name, const std::string& text) {
        std::ofstream(dir / name, std::ios::binary) << text;
    };
    EXPECT_EQ(bench::differences_from_set_list(dir).size(), 1u); // (no list)
    put("models/a", "one");
    put("b", "two");
    put(".hidden", "not of the set");
    const auto hashes = bench::file_hashes(dir);
    ASSERT_EQ(hashes.size(), 2u);
    const auto whole = bench::hash_of_files(hashes);
    put("SET.json", nlohmann::json{{"version", 3}, {"files", hashes}}.dump());
    EXPECT_TRUE(bench::differences_from_set_list(dir).empty());
    ASSERT_TRUE(bench::read_set_list(dir));
    EXPECT_EQ(bench::read_set_list(dir)->version, 3);
    EXPECT_EQ(bench::read_set_list(dir)->set, "");
    EXPECT_FALSE(bench::read_set_list(dir)->frozen);
    put("models/a", "1");
    fs::remove(dir / "b");
    put("c", "three");
    EXPECT_EQ(
        bench::differences_from_set_list(dir),
        (std::vector<std::string>{"b is missing", "models/a has changed", "c is not listed"}));
    EXPECT_NE(bench::hash_of_files(bench::file_hashes(dir)), whole);
}
