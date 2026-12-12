// The launcher's headless ways of running, driven as a program: a recorded input played again
// (`--replay`), the list of files a run may read (`--allow-files`) and the record of the files it
// asked for (`--trace-files`). Needs a game's files; skipped without them.
#include "game_data.h"
#include "input/recording.h"
#include "temp_root.h"

#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <gtest/gtest.h>
#include <ios>
#include <iterator>
#include <set>
#include <sstream>
#include <string>
#include <vector>

#ifndef _WIN32
#include <sys/wait.h>
#endif

namespace fs = std::filesystem;

namespace {

std::string quoted(const fs::path& p) {
    return "\"" + p.string() + "\"";
}

/// Runs the launcher with `arguments` and gives its exit status (-1 if it did not run).
int launch(const std::string& arguments) {
    std::string command = quoted(STARSPEED_LAUNCHER) + " " + arguments + " > " +
                          quoted(starspeed::test_files::temp_root() / "launcher_out.txt") + " 2>&1";
#ifdef _WIN32
    // cmd.exe /c strips the first and the last quote of a command that starts with one.
    command = "\"" + command + "\"";
#endif
    const int status = std::system(command.c_str());
#ifdef _WIN32
    return status;
#else
    return WIFEXITED(status) ? WEXITSTATUS(status) : -1;
#endif
}

std::string text_of(const fs::path& file) {
    std::ifstream in(file, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

void write(const fs::path& file, const std::string& text) {
    std::ofstream(file, std::ios::binary) << text;
}

/// A game's directory and a folder of this test's to write in.
struct launcher_rig {
    fs::path game, work;
    std::string common() const {
        return "--data " + quoted(game) + " --save-dir " + quoted(work / "saves") + " --settings " +
               quoted(work / "no_settings.toml") + " --seed 3 ";
    }
};

bool rig_for(const char* marker, launcher_rig& rig, const char* name) {
    rig.game = starspeed::test::find_game_dir(marker);
    if (rig.game.empty())
        return false;
    rig.work = starspeed::test_files::temp_root() / name;
    fs::remove_all(rig.work);
    fs::create_directories(rig.work);
    return true;
}

const char* walk_text =
    "starspeed-input 1\n5 mark a\n6 down key:return\n7 up key:return\n20 mark b\n30 end\n";

void replayed_and_limited(const char* marker, const char* name) {
    launcher_rig rig;
    if (!rig_for(marker, rig, name))
        GTEST_SKIP() << "STARSPEED_DATA has no directory with " << marker;
    write(rig.work / "walk.txt", walk_text);

    // Played twice, a recording gives the same hashes at its marks; the Return key changed them.
    ASSERT_EQ(launch(rig.common() + "--replay " + quoted(rig.work / "walk.txt") + " --hashes " +
                     quoted(rig.work / "one.txt") + " --trace-files " +
                     quoted(rig.work / "trace.txt")),
              0)
        << text_of(starspeed::test_files::temp_root() / "launcher_out.txt");
    ASSERT_EQ(launch(rig.common() + "--replay " + quoted(rig.work / "walk.txt") + " --hashes " +
                     quoted(rig.work / "two.txt")),
              0);
    const auto one = text_of(rig.work / "one.txt");
    EXPECT_EQ(one, text_of(rig.work / "two.txt"));
    // The pictures at the marks are written on request, a line for each, with the same names and
    // ticks, and the state's hashes are what they were.
    ASSERT_EQ(launch(rig.common() + "--replay " + quoted(rig.work / "walk.txt") + " --hashes " +
                     quoted(rig.work / "four.txt") + " --picture-hashes " +
                     quoted(rig.work / "pictures.txt")),
              0);
    EXPECT_EQ(text_of(rig.work / "four.txt"), one);
    const auto pictures = text_of(rig.work / "pictures.txt");
    EXPECT_NE(pictures.find("a 5 "), std::string::npos);
    EXPECT_NE(pictures.find("b 20 "), std::string::npos);
    EXPECT_NE(pictures, one) << "(a picture's hash is not the state's)";
    EXPECT_NE(one.find("a 5 "), std::string::npos);
    EXPECT_NE(one.find("b 20 "), std::string::npos);
    const auto hash_of = [&one](const std::string& mark) {
        const auto at = one.find(mark + " ");
        return one.substr(one.find(' ', one.find(' ', at) + 1) + 1, 16);
    };
    EXPECT_NE(hash_of("a"), hash_of("b"));
    write(rig.work / "other.txt",
          "starspeed-input 1\n5 mark a\n6 down key:down\n7 up key:down\n20 mark b\n30 end\n");
    ASSERT_EQ(launch(rig.common() + "--replay " + quoted(rig.work / "other.txt") + " --hashes " +
                     quoted(rig.work / "three.txt")),
              0);
    EXPECT_NE(text_of(rig.work / "three.txt"), one);

    // A recording that is not one is refused before the game starts.
    write(rig.work / "bad.txt", "starspeed-input 1\n5 jump key:a\n");
    EXPECT_EQ(launch(rig.common() + "--replay " + quoted(rig.work / "bad.txt")), 1);
    EXPECT_NE(text_of(starspeed::test_files::temp_root() / "launcher_out.txt").find("bad.txt:2:"),
              std::string::npos);

    // A mark interval is digits only, and a recording over the size limit is refused unread.
    for (const char* bad : {"5x", "-3", "0", "99999999999"})
        EXPECT_EQ(launch(rig.common() + "--record " + quoted(rig.work / "r.txt") +
                         " --mark-every " + bad),
                  2)
            << bad;
    {
        std::ofstream big(rig.work / "big.txt", std::ios::binary);
        big.seekp(static_cast<std::streamoff>(starspeed::input::max_recording_bytes));
        big.put('\n');
    }
    EXPECT_EQ(launch(rig.common() + "--replay " + quoted(rig.work / "big.txt")), 1);
    EXPECT_NE(text_of(starspeed::test_files::temp_root() / "launcher_out.txt").find("larger than"),
              std::string::npos);

    // The files asked for are written down; a run limited to them passes, and one short of a file
    // fails.
    std::set<std::string> asked;
    {
        std::istringstream trace(text_of(rig.work / "trace.txt"));
        for (std::string line; std::getline(trace, line);) {
            const auto tab = line.find('\t');
            ASSERT_NE(tab, std::string::npos) << line;
            if (!line.empty() && line.back() == '\r') // (a text file written on Windows)
                line.pop_back();
            asked.insert(line.substr(tab + 1));
        }
    }
    ASSERT_FALSE(asked.empty());
    std::string all;
    for (const auto& path : asked)
        all += path + "\n";
    write(rig.work / "allow.txt", "# every file this walk asks for\n" + all);
    EXPECT_EQ(launch(rig.common() + "--replay " + quoted(rig.work / "walk.txt") + " --hashes " +
                     quoted(rig.work / "four.txt") + " --allow-files " +
                     quoted(rig.work / "allow.txt")),
              0)
        << text_of(starspeed::test_files::temp_root() / "launcher_out.txt");
    EXPECT_EQ(text_of(rig.work / "four.txt"), one) << "a limit changes nothing it allows";

    const std::string left_out = *asked.begin();
    std::string short_of;
    for (const auto& path : asked)
        if (path != left_out)
            short_of += path + "\n";
    write(rig.work / "short.txt", short_of);
    EXPECT_EQ(launch(rig.common() + "--replay " + quoted(rig.work / "walk.txt") +
                     " --allow-files " + quoted(rig.work / "short.txt") + " --trace-files " +
                     quoted(rig.work / "trace2.txt")),
              3);
    EXPECT_NE(text_of(starspeed::test_files::temp_root() / "launcher_out.txt").find(left_out),
              std::string::npos)
        << "left out: " << left_out
        << "\nsaid: " << text_of(starspeed::test_files::temp_root() / "launcher_out.txt")
        << "\ntrace: " << text_of(rig.work / "trace2.txt");
    EXPECT_NE(text_of(rig.work / "trace2.txt").find("refused\t" + left_out), std::string::npos);

    // A list that does not exist is an error of its own.
    EXPECT_EQ(launch(rig.common() + "--replay " + quoted(rig.work / "walk.txt") +
                     " --allow-files " + quoted(rig.work / "nothing.txt")),
              1);
}

/// `--keys` and `--shot` go on writing a picture, the same one for the same seed.
void keys_still_draw(const char* marker, const char* name) {
    launcher_rig rig;
    if (!rig_for(marker, rig, name))
        GTEST_SKIP() << "STARSPEED_DATA has no directory with " << marker;
    const auto shot = [&](const char* file) {
        return launch(rig.common() + "--keys key:return,key:down --shot " +
                      quoted(rig.work / file));
    };
    ASSERT_EQ(shot("a.png"), 0) << text_of(starspeed::test_files::temp_root() / "launcher_out.txt");
    ASSERT_EQ(shot("b.png"), 0);
    EXPECT_FALSE(text_of(rig.work / "a.png").empty());
    EXPECT_EQ(text_of(rig.work / "a.png"), text_of(rig.work / "b.png"));
    // (The ways of running do not mix.)
    EXPECT_EQ(launch(rig.common() + "--keys key:a --replay x.txt"), 2);
    EXPECT_EQ(launch(rig.common() + "--hashes x.txt"), 2);
    EXPECT_EQ(launch(rig.common() + "--picture-hashes x.txt"), 2);
    EXPECT_EQ(launch(rig.common() + "--record x.txt --shot y.png"), 2);
    EXPECT_EQ(launch(rig.common() + "--mark-every 5"), 2);
}

} // namespace

TEST(launcher, replays_and_limits_the_files_of_the_first_game) {
    replayed_and_limited("lightspd.exe", "starspeed_launcher_1");
}
TEST(launcher, replays_and_limits_the_files_of_the_second_game) {
    replayed_and_limited("HYPER.EXE", "starspeed_launcher_2");
}
TEST(launcher, keys_and_shot_still_draw_the_first_game) {
    keys_still_draw("lightspd.exe", "starspeed_launcher_3");
}
TEST(launcher, keys_and_shot_still_draw_the_second_game) {
    keys_still_draw("HYPER.EXE", "starspeed_launcher_4");
}
