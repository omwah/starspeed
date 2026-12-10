// The example pack, packs/examples/small-trade: a small game of files alone that a new author copies. It
// passes the pack tool's check and its provenance check, every screen the game can be asked for is made,
// the ending is made, and each recording in its recordings/ ends on the screen its first line names.
#include "pack/pack_tool.h"
#include "temp_root.h"

#include <algorithm>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <gtest/gtest.h>
#include <iterator>
#include <string>
#include <vector>

#ifndef _WIN32
#include <sys/wait.h>
#endif

#ifdef STARSPEED_LAUNCHER

namespace {

namespace fs = std::filesystem;
using namespace starspeed::tools::pack;

const fs::path source = STARSPEED_SOURCE_DIR;
const fs::path example = source / "packs/examples/small-trade";

std::string text_of(const fs::path& file) {
    std::ifstream in(file, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

std::string quoted(const fs::path& p) {
    return "\"" + p.string() + "\"";
}

std::string all_of(const std::vector<problem>& found) {
    std::string out;
    for (const auto& p : found)
        out += format(p) + "\n";
    return out;
}

/// Runs the program on the pack at `pack` with `options`; what it printed goes to `out`.
int launch(const fs::path& pack, const std::string& options, std::string& out) {
    const fs::path work = starspeed::test_files::temp_root() / "example_pack";
    fs::create_directories(work);
    std::string command = quoted(STARSPEED_LAUNCHER) + " --data " + quoted(pack) + " --save-dir " +
                          quoted(work / "saves") + " --settings " +
                          quoted(work / "no_settings.toml") + " --no-sound --seed 3 " + options +
                          " > " + quoted(work / "out.txt") + " 2>&1";
#ifdef _WIN32
    command = "\"" + command + "\"";
#endif
    const int status = std::system(command.c_str());
    out = text_of(work / "out.txt");
#ifdef _WIN32
    return status;
#else
    return WIFEXITED(status) ? WEXITSTATUS(status) : -1;
#endif
}

/// The recordings of `pack`, sorted by name.
std::vector<fs::path> recordings_of(const fs::path& pack) {
    std::vector<fs::path> found;
    if (fs::is_directory(pack / "recordings"))
        for (const auto& e : fs::directory_iterator(pack / "recordings"))
            if (e.path().extension() == ".input")
                found.push_back(e.path());
    std::ranges::sort(found);
    return found;
}

/// The screen a recording's line `# expect-screen: <name>` names (empty if it has none).
std::string expected_screen(const fs::path& recording) {
    std::ifstream in(recording);
    const std::string key = "# expect-screen:";
    for (std::string line; std::getline(in, line);)
        if (line.rfind(key, 0) == 0) {
            auto name = line.substr(key.size());
            name.erase(0, name.find_first_not_of(" \t"));
            name.erase(name.find_last_not_of(" \t\r") + 1);
            return name;
        }
    return {};
}

} // namespace

TEST(example_pack, the_pack_passes_the_check) {
    ASSERT_TRUE(fs::is_regular_file(example / "game.toml")) << example;
    const auto found = check_pack(example);
    EXPECT_TRUE(found.empty()) << all_of(found);
}

TEST(example_pack, every_file_is_in_the_ledger_with_its_hash_and_licence) {
    ASSERT_TRUE(fs::is_regular_file(example / "ASSETS.toml")) << example;
    const auto found = check_provenance(example, example / "ASSETS.toml");
    EXPECT_TRUE(found.empty()) << all_of(found);
}

TEST(example_pack, the_walk_makes_every_screen_the_game_has) {
    std::string said;
    EXPECT_EQ(launch(example, "--walk", said), 0) << said;
    EXPECT_NE(said.find(" made, 0 not made"), std::string::npos) << said;
    EXPECT_NE(said.find("walk: ending: made"), std::string::npos) << said;
    EXPECT_NE(said.find("walk: chart: made"), std::string::npos) << said;
    EXPECT_NE(said.find("walk: trade (species 2"), std::string::npos) << said;
    EXPECT_NE(said.find("walk: talk (species 2"), std::string::npos) << said;
}

TEST(example_pack, the_ending_is_made_and_written_as_a_picture) {
    const fs::path shot = starspeed::test_files::temp_root() / "example_pack" / "ending.png";
    fs::create_directories(shot.parent_path());
    fs::remove(shot);
    std::string said;
    EXPECT_EQ(launch(example, "--ending --shot " + quoted(shot), said), 0) << said;
    EXPECT_TRUE(fs::is_regular_file(shot)) << said;
    EXPECT_GT(fs::exists(shot) ? fs::file_size(shot) : 0u, 1000u);
}

TEST(example_pack, the_pack_has_a_recording_for_each_part_of_the_game) {
    std::vector<std::string> screens;
    for (const auto& recording : recordings_of(example))
        screens.push_back(expected_screen(recording));
    for (const std::string want : {"chart", "trade", "talk", "ending"})
        EXPECT_NE(std::ranges::find(screens, want), screens.end()) << "no recording ends on " << want;
}

TEST(example_pack, each_recording_ends_on_the_screen_its_first_line_names) {
    const auto recordings = recordings_of(example);
    ASSERT_FALSE(recordings.empty()) << (example / "recordings");
    for (const auto& recording : recordings) {
        const auto want = expected_screen(recording);
        ASSERT_FALSE(want.empty()) << recording << " has no '# expect-screen: <name>' line";
        std::string said;
        EXPECT_EQ(launch(example, "--replay " + quoted(recording), said), 0)
            << recording << "\n" << said;
        EXPECT_NE(said.find(", screen " + want + ","), std::string::npos)
            << recording << " should end on " << want << "\n" << said;
    }
}

#endif
