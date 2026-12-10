// `starspeed --walk` makes every screen a game can be asked for, and says which it cannot and why;
// `--ending` says why the ending cannot be made.
#include "temp_root.h"

#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <gtest/gtest.h>
#include <iterator>
#include <string>

#ifndef _WIN32
#include <sys/wait.h>
#endif

#ifdef STARSPEED_LAUNCHER

namespace {

namespace fs = std::filesystem;

const fs::path source = STARSPEED_SOURCE_DIR;

std::string text_of(const fs::path& file) {
    std::ifstream in(file, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

void write(const fs::path& file, const std::string& text) {
    fs::create_directories(file.parent_path());
    std::ofstream(file, std::ios::binary) << text;
}

std::string quoted(const fs::path& p) {
    return "\"" + p.string() + "\"";
}

/// A copy of the fixture pack of files alone, in a folder of this test's, to change.
fs::path copy_of_pack(const std::string& name) {
    const fs::path to = starspeed::test_files::temp_root() / "walk" / name;
    fs::remove_all(to);
    fs::create_directories(to.parent_path());
    fs::copy(source / "tests/fixtures/own_data_pack", to, fs::copy_options::recursive);
    return to;
}

/// Runs the program on `pack` with `options`; what it printed goes to `out`.
int launch(const fs::path& pack, const std::string& options, std::string& out) {
    const fs::path work = starspeed::test_files::temp_root() / "walk" / "run";
    fs::create_directories(work);
    std::string command = quoted(STARSPEED_LAUNCHER) + " --data " + quoted(pack) +
                          " --save-dir " + quoted(work / "saves") + " --settings " +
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

/// The line of `said` that starts with `start` (empty if none).
std::string line_with(const std::string& said, const std::string& start) {
    const auto at = said.find(start);
    return at == std::string::npos ? std::string() : said.substr(at, said.find('\n', at) - at);
}

/// Gives the copy of the pack an ending: its layout, its picture and its fonts, and, if `scene`,
/// its scene. The outcome has `paragraphs` if `words`.
void give_ending(const fs::path& pack, bool words, bool scene) {
    auto toml = text_of(pack / "game.toml");
    const std::string from = "\"talks\"]";
    const auto at = toml.find(from);
    ASSERT_NE(at, std::string::npos);
    toml.replace(at, from.size(), "\"talks\", \"ending\"]");
    write(pack / "game.toml", toml);
    const std::string page =
        words ? ", \"paragraphs\": [\"The ship is home.\"], \"prompt\": \"Press a key\"" : "";
    write(pack / "layouts/ending.json",
          "{\"space\": [320, 200], \"shape\": \"tall\", \"text_colour\": 10,"
          " \"text_shade\": [0, 63, 0], \"fonts\": \"body\", \"text_font\": 0, \"title_font\": 1,"
          " \"stars\": {\"centre\": [159, 99], \"field\": [320, 200], \"spread\": 1},"
          " \"scene\": [0, 0], \"page\": {\"at\": [0, 0], \"width\": 320},"
          " \"narration\": {\"at\": [0, 20], \"width\": 320},"
          " \"closing_title\": [95, 1], \"closing_line\": [0, 190],"
          " \"planet\": {\"cut\": [0, 0, 32, 16], \"x\": 40, \"start\": 125, \"stop\": 1,"
          " \"gone\": -200}, \"glow\": [64, 95],"
          " \"fades\": [{\"from\": [0, 0, 0], \"to\": [63, 40, 0], \"colours\": [64, 79]}],"
          " \"outcomes\": [{\"name\": \"foothold\", \"passes\": [[0], [0]]" +
              page + "}]}");
    fs::copy_file(pack / "pictures/title.png", pack / "pictures/ending.png");
    if (scene) {
        fs::create_directories(pack / "scenes");
        fs::copy_file(pack / "pictures/title.png", pack / "scenes/ending_picture.png",
                      fs::copy_options::overwrite_existing);
        write(pack / "scenes/ending.json",
              "{\"picture\": \"ending_picture.png\", \"space\": [32, 16], \"at\": [0, 0],"
              " \"frames\": [[0, 0, 32, 16]], \"loop\": [0], \"ticks_a_frame\": 255}");
    }
}

} // namespace

TEST(pack_walk, the_walk_reaches_the_chart_and_the_trade_page_of_each_species) {
    const auto pack = copy_of_pack("plain");
    std::string said;
    EXPECT_EQ(launch(pack, "--walk", said), 0) << said;
    EXPECT_NE(said.find("walk: chart"), std::string::npos) << said;
    EXPECT_NE(said.find("walk: trade (species 2"), std::string::npos) << said;
    EXPECT_NE(said.find("walk: trade (species 3"), std::string::npos) << said;
    EXPECT_NE(said.find(" made, 0 not made"), std::string::npos) << said;
}

TEST(pack_walk, an_ending_whose_outcomes_have_no_words_is_reported_with_the_words_it_lacks) {
    const auto pack = copy_of_pack("ending_no_words");
    give_ending(pack, false, true);
    std::string said;
    EXPECT_EQ(launch(pack, "--walk", said), 1) << said;
    EXPECT_NE(line_with(said, "walk: ending").find("paragraphs"), std::string::npos) << said;
    EXPECT_EQ(launch(pack, "--ending --shot " + quoted(pack / "x.png"), said), 1) << said;
    EXPECT_NE(said.find("paragraphs"), std::string::npos) << said;
}

TEST(pack_walk, an_ending_without_its_scene_is_reported_naming_the_scene) {
    const auto pack = copy_of_pack("ending_no_scene");
    give_ending(pack, true, false);
    std::string said;
    EXPECT_EQ(launch(pack, "--walk", said), 1) << said;
    EXPECT_NE(line_with(said, "walk: ending").find("scene"), std::string::npos) << said;
}

TEST(pack_walk, a_complete_ending_is_made) {
    const auto pack = copy_of_pack("ending_whole");
    give_ending(pack, true, true);
    std::string said;
    EXPECT_EQ(launch(pack, "--walk", said), 0) << said;
    EXPECT_NE(said.find("walk: ending: made"), std::string::npos) << said;
}

TEST(pack_walk, the_walk_does_not_mix_with_the_other_ways_of_running) {
    const auto pack = copy_of_pack("clash");
    std::string said;
    EXPECT_EQ(launch(pack, "--walk --keys key:a", said), 2);
    EXPECT_EQ(launch(pack, "--walk --replay x.txt", said), 2);
    EXPECT_EQ(launch(pack, "--walk --record x.txt", said), 2);
    EXPECT_EQ(launch(pack, "--walk --shot x.png", said), 2);
}

#endif
