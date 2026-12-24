// `starspeed --benchmark`, run as a program on a copy of an example pack with two sequences of this
// test's: the shape of the file it writes and what it refuses. Never how fast anything was.

#include "run_program.h"
#include "temp_root.h"

#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <gtest/gtest.h>
#include <iterator>
#include <nlohmann/json.hpp>
#include <string>
#include <vector>

#ifdef STARSPEED_LAUNCHER

namespace {

namespace fs = std::filesystem;
using nlohmann::json;

std::string quoted(const fs::path& p) {
    return "\"" + p.string() + "\"";
}

std::string text_of(const fs::path& file) {
    std::ifstream in(file, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

void set_variable(const char* name, const char* value) {
#ifdef _WIN32
    _putenv_s(name, value);
#else
    if (value[0])
        setenv(name, value, 1);
    else
        unsetenv(name);
#endif
}

void write(const fs::path& file, const std::string& text) {
    std::ofstream(file, std::ios::binary) << text;
}

/// The test's folder, with the example's copy and its two sequences.
fs::path pack() {
    static const fs::path made = [] {
        const fs::path dir = starspeed::test_files::temp_root() / "benchmark_pack";
        fs::copy(fs::path(STARSPEED_SOURCE_DIR) / "packs/examples/small-flight", dir,
                 fs::copy_options::recursive);
        fs::create_directories(dir / "benchmarks");
        write(dir / "benchmarks/hail.json",
              R"({"format": 1, "title": "Hail", "kind": "scene3d", "scene3d": "ashgate_hail",
                  "args": {"system": 2}, "answers": [1], "frames": 60, "order": 1})");
        write(dir / "benchmarks/fight.json",
              R"({"format": 1, "title": "Fight", "kind": "replay", "recording": "fight.input",
                  "skip_ticks": 900, "frames": 60, "order": 2})");
        return dir;
    }();
    return made;
}

int launch(const std::string& options, std::string& printed) {
    const fs::path out = starspeed::test_files::temp_root() / "benchmark_printed.txt";
    const int status =
        starspeed::test_files::run_program(quoted(STARSPEED_LAUNCHER) + " " + options, out);
    printed = starspeed::test_files::printed_text(out);
    return status;
}

/// A quick run of both sequences on `path`; its results file.
json quick_run(const std::string& path, int& status, std::string& printed) {
    const fs::path out = starspeed::test_files::temp_root() / ("benchmark_" + path + ".json");
    status = launch("--benchmark --data " + quoted(pack()) +
                        " --benchmark-quick --benchmark-resolution 1280x720 --benchmark-paths " +
                        path + " --benchmark-out " + quoted(out),
                    printed);
    return json::parse(text_of(out), nullptr, false);
}

TEST(benchmark_program, writes_the_results_of_two_sequences) {
    int status = 0;
    std::string printed;
    const json file = quick_run("software", status, printed);
    ASSERT_EQ(status, 0) << printed;
    ASSERT_TRUE(file.is_object()) << printed;
    EXPECT_EQ(file["format"], 1);
    EXPECT_TRUE(file["run"]["complete"].get<bool>());
    EXPECT_TRUE(file["run"]["quick"].get<bool>());
    EXPECT_EQ(file["run"]["resolution"], (json{1280, 720}));
    for (const char* key : {"build", "machine", "definitions", "sets", "scores", "results"})
        EXPECT_TRUE(file.contains(key)) << key;
    EXPECT_EQ(file["sets"][0]["id"], "small-flight");
    EXPECT_EQ(file["sets"][0]["kind"], "pack");
    EXPECT_EQ(file["sets"][0]["files_sha256"].get<std::string>().size(), 64u);
    ASSERT_EQ(file["scores"].size(), 1u);
    EXPECT_EQ(file["scores"][0]["why_none"], "quick run");
    EXPECT_TRUE(file["scores"][0]["performance"].is_null());
    ASSERT_EQ(file["results"].size(), 2u) << printed;
    for (const auto& r : file["results"]) {
        ASSERT_FALSE(r.contains("error")) << r["error"];
        EXPECT_EQ(r["set"], "small-flight");
        EXPECT_EQ(r["path"], "software");
        EXPECT_EQ(r["picture"], (json{1280, 720}));
        EXPECT_EQ(r["ticks_per_pass"], 70); // (60 pictures of a 70-tick game)
        EXPECT_EQ(r["pass_frame_ms"].size(), 1u);
        // (A quick run draws the first, the last and every fourth of the frames it times.)
        EXPECT_EQ(r["pass_frame_ms"][0].size(), 16u);
        EXPECT_EQ(r["drawn_every"], 4);
        EXPECT_TRUE(r["triangles"]["stated"].is_null());
        EXPECT_TRUE(r["triangles"]["drawn"].is_number());
        EXPECT_EQ(r["content"], "unchecked"); // (the passes agreed; nothing was expected)
        EXPECT_TRUE(r["gpu_wait_ms_mean"].is_null());
        EXPECT_GT(r["peak_memory_mib"].get<int>(), 0);
    }
    EXPECT_EQ(file["results"][0]["scene"], "hail");
    // Nothing of where the files were is written.
    const std::string text = file.dump();
    EXPECT_EQ(text.find(starspeed::test_files::temp_root().filename().string()), std::string::npos);
    EXPECT_NE(printed.find("STARSPEED BENCHMARK   Small Flight   1280x720"), std::string::npos)
        << printed;
}

TEST(benchmark_program, draws_with_the_gpu_and_reads_back) {
    const char* require = std::getenv("STARSPEED_REQUIRE_GPU");
    const bool required = require && std::string(require) == "1";
    int status = 0;
    std::string printed;
    const json file = quick_run("readback", status, printed);
    ASSERT_TRUE(file.is_object()) << printed;
    if (file["results"].empty() && !required)
        GTEST_SKIP() << "no GPU: " << printed;
    ASSERT_EQ(status, 0) << printed;
    ASSERT_EQ(file["results"].size(), 2u) << printed;
    EXPECT_TRUE(file["machine"]["gpu"].is_string());
    for (const auto& r : file["results"]) {
        ASSERT_FALSE(r.contains("error")) << r["error"];
        EXPECT_TRUE(r["gpu_wait_ms_mean"].is_number());
        EXPECT_EQ(r["flags"].dump().find("gpu_fault"), std::string::npos) << printed;
    }
    // (The scene's ships are meshes: the GPU was waited for.)
    EXPECT_TRUE(file["results"][0]["stages_ms"].contains("gpu_wait")) << file["results"][0].dump();
}

TEST(benchmark_program, the_executor_path_is_measured_off_screen) {
    const char* require = std::getenv("STARSPEED_REQUIRE_GPU");
    const bool required = require && std::string(require) == "1";
    int status = 0;
    std::string printed;
    const json file = quick_run("executor", status, printed);
    ASSERT_TRUE(file.is_object()) << printed;
    if (file["results"].empty() && !required)
        GTEST_SKIP() << "no GPU: " << printed;
    ASSERT_EQ(status, 0) << printed;
    ASSERT_EQ(file["results"].size(), 2u) << printed;
    for (const auto& r : file["results"]) {
        ASSERT_FALSE(r.contains("error")) << r["error"];
        EXPECT_EQ(r["picture"], (json{1280, 720}));
        EXPECT_EQ(r["flags"].dump().find("gpu_fault"), std::string::npos) << printed;
        EXPECT_TRUE(r["stages_ms"].contains("compose")) << r["stages_ms"].dump();
    }
}

/// The two sequences of `pack` in a folder of their own, each expecting something of a tick so that
/// what is found there is told; the replay's smooth motion to be told apart.
fs::path pack_that_expects() {
    const fs::path dir = starspeed::test_files::temp_root() / "benchmark_expects";
    if (fs::exists(dir))
        return dir;
    fs::copy(pack(), dir, fs::copy_options::recursive);
    write(dir / "benchmarks/hail.json",
          R"({"format": 1, "title": "Hail", "kind": "scene3d", "scene3d": "ashgate_hail",
              "args": {"system": 2}, "answers": [1], "frames": 60, "order": 1,
              "expect": [{"tick": 50, "picture": "0000000000000000"}]})");
    write(dir / "benchmarks/fight.json",
          R"({"format": 1, "title": "Fight", "kind": "replay", "recording": "fight.input",
              "skip_ticks": 900, "frames": 60, "order": 2, "cost_of_interpolation": true,
              "expect": [{"tick": 950, "picture": "0000000000000000"}]})");
    return dir;
}

TEST(benchmark_program, a_profile_takes_standards_result_only_where_the_picture_does_not_change) {
    // The pictures with anti-aliasing off and on: the 3D scene's differ, the fight's do not.
    const auto run = [](const std::string& samples) {
        const auto out = starspeed::test_files::temp_root() / ("benchmark_aa" + samples + ".json");
        std::string printed;
        // (What is expected is not there: the run tells what is.)
        EXPECT_EQ(launch("--benchmark --data " + quoted(pack_that_expects()) +
                             " --benchmark-quick --benchmark-paths software "
                             "--benchmark-resolution 1280x720 --antialias " +
                             samples + " --benchmark-out " + quoted(out),
                         printed),
                  0)
            << printed;
        return json::parse(text_of(out), nullptr, false);
    };
    const json off = run("0"), on = run("4");
    ASSERT_TRUE(off.is_object() && on.is_object());
    ASSERT_EQ(off["results"].size(), 2u);
    ASSERT_EQ(on["results"].size(), 2u);
    for (std::size_t i = 0; i < 2; ++i) {
        const auto& a = off["results"][i];
        const auto& b = on["results"][i];
        ASSERT_FALSE(a.contains("error") || b.contains("error")) << a.dump() << b.dump();
        const bool changes = a["seen"][0]["picture"] != b["seen"][0]["picture"];
        EXPECT_EQ(a["smoothable"].get<bool>(), changes) << a["scene"];
    }
    EXPECT_TRUE(off["results"][0]["smoothable"].get<bool>());
    EXPECT_FALSE(off["results"][1]["smoothable"].get<bool>());
}

TEST(benchmark_program, runs_each_profile_and_what_smooth_motion_costs) {
    const char* require = std::getenv("STARSPEED_REQUIRE_GPU");
    const bool required = require && std::string(require) == "1";
    const auto out = starspeed::test_files::temp_root() / "benchmark_profiles.json";
    // (The same pack with the 3D scene once more, drawn without anti-aliasing in every profile.)
    const fs::path dir = starspeed::test_files::temp_root() / "benchmark_flat";
    fs::remove_all(dir);
    fs::copy(pack_that_expects(), dir, fs::copy_options::recursive);
    write(dir / "benchmarks/flat.json",
          R"({"format": 1, "title": "Flat", "kind": "scene3d", "scene3d": "ashgate_hail",
              "args": {"system": 2}, "answers": [1], "frames": 60, "order": 3,
              "antialias": false})");
    std::string printed;
    const int status = launch("--benchmark --data " + quoted(dir) +
                                  " --benchmark-paths readback --benchmark-profiles high,standard "
                                  "--benchmark-resolution 1280x720 --benchmark-out " +
                                  quoted(out),
                              printed);
    const json file = json::parse(text_of(out), nullptr, false);
    ASSERT_TRUE(file.is_object()) << printed;
    if (file["results"].empty() && !required)
        GTEST_SKIP() << "no GPU: " << printed;
    ASSERT_EQ(status, 0) << printed;
    std::vector<std::string> made;
    for (const auto& r : file["results"]) {
        ASSERT_FALSE(r.contains("error")) << r["error"];
        made.push_back(r["scene"].get<std::string>() + " " + r["profile"].get<std::string>() + " " +
                       r["purpose"].get<std::string>() +
                       (r.contains("reused_from") ? " again" : ""));
    }
    EXPECT_EQ(made, (std::vector<std::string>{"hail standard score", "fight standard score",
                                              "fight standard feature", "flat standard score",
                                              "hail high score", "fight high score again",
                                              "flat high score again"}))
        << printed;
    EXPECT_EQ(file["results"][4]["settings"]["antialias"], 8);
    EXPECT_EQ(file["results"][6]["settings"]["antialias"], 0);
    // What smooth motion costs is measured in as many passes as what it is compared with.
    EXPECT_FALSE(file["results"][2]["settings"]["interpolation"].get<bool>());
    EXPECT_FALSE(file["results"][2]["scored"].get<bool>());
    EXPECT_EQ(file["results"][2]["passes"], file["results"][1]["passes"]);
    ASSERT_EQ(file["scores"].size(), 2u);
    EXPECT_EQ(file["scores"][1]["profile"], "high");
    EXPECT_NE(printed.find("feature costs"), std::string::npos) << printed;
    EXPECT_NE(printed.find("AA 8x"), std::string::npos) << printed;
    EXPECT_NE(printed.find("smooth motion"), std::string::npos) << printed;
}

TEST(benchmark_program, presents_in_a_window_where_asked) {
    // (On SDL's off-screen driver, which a machine with no desktop has: the file's shape and the
    // progress told, nothing of how fast.)
    const char* before = std::getenv("SDL_VIDEODRIVER");
    const std::string kept = before ? before : "";
    set_variable("SDL_VIDEODRIVER", "offscreen");
    const fs::path out = starspeed::test_files::temp_root() / "benchmark_window.json";
    std::string printed;
    const int status = launch("--benchmark --data " + quoted(pack()) +
                                  " --benchmark-quick --benchmark-window --benchmark-paths "
                                  "software --benchmark-resolution 1280x720 --benchmark-out " +
                                  quoted(out),
                              printed);
    set_variable("SDL_VIDEODRIVER", kept.c_str());
    ASSERT_EQ(status, 0) << printed;
    const json file = json::parse(text_of(out), nullptr, false);
    ASSERT_TRUE(file.is_object()) << printed;
    std::vector<std::string> made;
    for (const auto& r : file["results"]) {
        ASSERT_FALSE(r.contains("error")) << r["error"];
        if (r["purpose"] != "window")
            continue;
        made.push_back(r["scene"].get<std::string>() +
                       (r["settings"]["vsync"].get<bool>() ? " on" : " off"));
        EXPECT_FALSE(r["scored"].get<bool>());
        EXPECT_EQ(r["window"]["picture"], (json{1280, 720}));
        for (const char* key : {"window", "pixels", "display", "display_scale", "desktop_zoom",
                                "refresh_hz", "fullscreen", "video_driver", "presenter"})
            EXPECT_TRUE(r["window"].contains(key)) << key;
        for (const char* key : {"frames", "fps_avg", "fps_low1", "frame_ms", "longest_gap_ms",
                                "missed_refreshes", "vsync_took_effect", "capped", "flags"})
            EXPECT_TRUE(r.contains(key)) << key;
    }
    EXPECT_EQ(made, (std::vector<std::string>{"hail off", "hail on", "fight off", "fight on"}))
        << printed;
    EXPECT_NE(printed.find("IN A WINDOW"), std::string::npos) << printed;
    EXPECT_NE(printed.find("[4/4,"), std::string::npos) << printed;
}

TEST(benchmark_program, an_unknown_sequence_is_answered_with_those_there_are) {
    std::string printed;
    EXPECT_NE(
        launch("--benchmark --data " + quoted(pack()) + " --benchmark-scenes nothing", printed), 0);
    EXPECT_NE(printed.find("no sequence 'nothing'. There are:"), std::string::npos) << printed;
    EXPECT_NE(printed.find("hail"), std::string::npos) << printed;
    EXPECT_NE(printed.find("fight"), std::string::npos) << printed;
}

TEST(benchmark_program, a_recording_with_the_pointer_plays_the_same_at_another_size) {
    // Small Rooms' chandlery, whose recording clicks about a room of a picture of 1280 by 720.
    const fs::path dir = starspeed::test_files::temp_root() / "benchmark_rooms";
    fs::copy(fs::path(STARSPEED_SOURCE_DIR) / "packs/examples/small-rooms", dir,
             fs::copy_options::recursive);
    fs::create_directories(dir / "benchmarks");
    write(dir / "benchmarks/room.json",
          R"({"format": 1, "title": "Chandlery", "kind": "replay", "recording": "chandlery.input",
              "skip_ticks": 940, "frames": 60})");
    const auto state = [&](const std::string& size) {
        const auto out = starspeed::test_files::temp_root() / ("benchmark_rooms_" + size + ".json");
        std::string printed;
        EXPECT_EQ(launch("--benchmark --data " + quoted(dir) +
                             " --benchmark-quick --benchmark-paths software "
                             "--benchmark-resolution " +
                             size + " --benchmark-out " + quoted(out),
                         printed),
                  0)
            << printed;
        const json file = json::parse(text_of(out), nullptr, false);
        return file.is_object() ? file["results"][0].value("state_hash", std::string())
                                : std::string();
    };
    const std::string own = state("1280x720");
    EXPECT_FALSE(own.empty());
    EXPECT_EQ(state("1920x1080"), own);
}

TEST(benchmark_program, says_when_a_sets_files_are_not_those_it_lists) {
    const fs::path dir = starspeed::test_files::temp_root() / "benchmark_listed";
    fs::copy(fs::path(STARSPEED_SOURCE_DIR) / "packs/examples/small-flight", dir,
             fs::copy_options::recursive);
    fs::create_directories(dir / "benchmarks");
    write(dir / "benchmarks/hail.json",
          R"({"format": 1, "title": "Hail", "kind": "scene3d", "scene3d": "ashgate_hail",
              "args": {"system": 2}, "answers": [1], "frames": 60})");
    write(dir / "SET.json", R"({"format": 1, "set": "mine", "version": 1, "files": {}})");
    const auto out = starspeed::test_files::temp_root() / "benchmark_listed.json";
    std::string printed;
    EXPECT_EQ(launch("--benchmark --data " + quoted(dir) +
                         " --benchmark-quick --benchmark-paths software --benchmark-resolution "
                         "1280x720 --benchmark-out " +
                         quoted(out),
                     printed),
              0)
        << printed;
    EXPECT_NE(printed.find("not those SET.json lists"), std::string::npos) << printed;
    EXPECT_NE(printed.find("benchmarks/hail.json is not listed"), std::string::npos) << printed;
}

TEST(benchmark_program, compares_two_results_files_with_no_pack) {
    // What a run writes is read back: against itself, nothing is faster, slower or left out.
    int status = 0;
    std::string ran;
    const json file = quick_run("software", status, ran);
    ASSERT_EQ(status, 0) << ran;
    const fs::path run = starspeed::test_files::temp_root() / "benchmark_software.json";
    std::string said;
    EXPECT_EQ(launch("--benchmark-compare " + quoted(run) + " " + quoted(run), said), 0) << said;
    EXPECT_NE(said.find("0 faster, 0 slower, 2 within noise, 0 with no verdict, 0 not compared"),
              std::string::npos)
        << said;
    const fs::path a = starspeed::test_files::temp_root() / "compare_a.json";
    const fs::path bad = starspeed::test_files::temp_root() / "compare_bad.json";
    write(a, R"({"format": 1, "run": {"resolution": [1920, 1080]}, "sets": [], "results": []})");
    write(bad, "not one");
    std::string printed;
    EXPECT_EQ(launch("--benchmark-compare " + quoted(a) + " " + quoted(a), printed), 0) << printed;
    EXPECT_NE(printed.find("TWO RUNS COMPARED"), std::string::npos) << printed;
    EXPECT_EQ(launch("--benchmark-compare " + quoted(a) + " " + quoted(bad), printed), 1)
        << printed;
    EXPECT_NE(printed.find("is not a benchmark's results file"), std::string::npos) << printed;
    EXPECT_EQ(launch("--benchmark-compare " + quoted(a) + " nowhere.json", printed), 1) << printed;
    EXPECT_EQ(launch("--benchmark-compare " + quoted(a), printed), 2) << printed;
    EXPECT_EQ(launch("--benchmark-compare " + quoted(a) + " " + quoted(a) + " --benchmark-quick",
                     printed),
              2)
        << printed;
    EXPECT_EQ(launch("--benchmark --benchmark-compare " + quoted(a) + " " + quoted(a), printed), 2)
        << printed;
}

TEST(benchmark_program, refuses_what_it_cannot_measure) {
    std::string printed;
    const std::string data = "--benchmark --data " + quoted(pack());
    EXPECT_EQ(launch(data + " --benchmark-resolution 800x600", printed), 2) << printed;
    EXPECT_EQ(launch(data + " --benchmark-paths window", printed), 2) << printed;
    EXPECT_EQ(launch(data + " --benchmark-profiles ultra", printed), 2) << printed;
    EXPECT_EQ(launch(data + " --shot x.png", printed), 2) << printed;
    EXPECT_EQ(launch("--data " + quoted(pack()) + " --benchmark-quick", printed), 2) << printed;
    // (A name that is not there is answered with the list, and without the usage text after it.)
    EXPECT_EQ(launch(data + " --benchmark-scenes nothing", printed), 1) << printed;
    // The results are not to be put among the files that are measured.
    EXPECT_EQ(launch(data + " --benchmark-out " + quoted(pack() / "out.json"), printed), 1);
    EXPECT_NE(printed.find("inside the game's folder"), std::string::npos) << printed;
    EXPECT_FALSE(fs::exists(pack() / "out.json"));
#ifndef _WIN32
    // (A path that is not UTF-8 cannot be written into a job.)
    const auto odd = starspeed::test_files::temp_root() / "odd_\xff";
    std::error_code made;
    fs::create_directories(odd, made);
    if (!made) {
        EXPECT_EQ(launch("--benchmark --data " + quoted(odd), printed), 1) << printed;
        EXPECT_NE(printed.find("not valid UTF-8"), std::string::npos) << printed;
    }
#endif
    const auto plain = fs::path(STARSPEED_SOURCE_DIR) / "packs/examples/small-trade";
    EXPECT_EQ(launch("--benchmark --data " + quoted(plain), printed), 1);
    EXPECT_NE(printed.find("has no sequences"), std::string::npos) << printed;
    // A pack that is not drawn in true colour has no size to be given.
    const auto indexed = starspeed::test_files::temp_root() / "benchmark_indexed";
    fs::create_directories(indexed / "benchmarks");
    write(indexed / "game.toml", "id = \"indexed\"\nname = \"Indexed\"\napi = 1\n");
    write(indexed / "benchmarks/a.json", "{}");
    EXPECT_EQ(launch("--benchmark --data " + quoted(indexed), printed), 1);
    EXPECT_NE(printed.find("not drawn in true colour"), std::string::npos) << printed;
    const auto none = starspeed::test_files::temp_root() / "no_set";
    EXPECT_EQ(launch("--benchmark --benchmark-set " + quoted(none), printed), 1);
    EXPECT_NE(printed.find("the standard set was not found"), std::string::npos) << printed;
}

} // namespace

#endif
