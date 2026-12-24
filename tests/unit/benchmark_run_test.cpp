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
        EXPECT_EQ(r["pass_frame_ms"][0].size(), 60u);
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

TEST(benchmark_program, refuses_what_it_cannot_measure) {
    std::string printed;
    const std::string data = "--benchmark --data " + quoted(pack());
    EXPECT_EQ(launch(data + " --benchmark-resolution 800x600", printed), 2) << printed;
    EXPECT_EQ(launch(data + " --benchmark-paths executor", printed), 2) << printed;
    EXPECT_EQ(launch(data + " --benchmark-profiles high", printed), 2) << printed;
    EXPECT_EQ(launch(data + " --shot x.png", printed), 2) << printed;
    EXPECT_EQ(launch("--data " + quoted(pack()) + " --benchmark-quick", printed), 2) << printed;
    EXPECT_EQ(launch(data + " --benchmark-scenes nothing", printed), 2) << printed;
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
