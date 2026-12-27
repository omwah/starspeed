/// The files that go with a recording: its start folder put in place with it, the saved games a
/// replay works on a copy of, and what is refused so that nothing of the player's is written over.
#include "../../app/starspeed/recording_files.h"
#include "platform/child_process.h"

#include <chrono>
#include <fstream>
#include <gtest/gtest.h>
#include <iterator>
#include <string>

namespace {

using namespace starspeed;
namespace fs = std::filesystem;

void write(const fs::path& file, const std::string& text) {
    fs::create_directories(file.parent_path());
    std::ofstream(file, std::ios::binary) << text;
}

std::string read(const fs::path& file) {
    std::ifstream in(file, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

class RecordingFiles : public ::testing::Test {
protected:
    void SetUp() override {
        dir = fs::temp_directory_path() /
              ("starspeed-recording-files-" + std::to_string(platform::process_id()) + "-" +
               ::testing::UnitTest::GetInstance()->current_test_info()->name());
        fs::remove_all(dir);
        write(dir / "saves" / "one.sav", "first");
        write(dir / "settings.toml", "mine");
    }
    void TearDown() override { fs::remove_all(dir); }
    fs::path dir;
};

TEST_F(RecordingFiles, TheStartIsPutInPlaceWithTheRecordingAndNotBefore) {
    const auto run = dir / "run.txt";
    {
        launcher::new_recording made;
        ASSERT_TRUE(made.prepare(run, dir / "saves", dir / "settings.toml"));
        ASSERT_TRUE(made.finish("first take"));
    }
    write(launcher::camera_file(run), "a camera");
    write(dir / "saves" / "one.sav", "second");
    {
        launcher::new_recording unfinished;
        ASSERT_TRUE(unfinished.prepare(run, dir / "saves", dir / "settings.toml"));
    }
    // A run that never came to its end leaves the earlier one as it was.
    EXPECT_EQ(read(run), "first take");
    EXPECT_EQ(read(launcher::start_folder(run) / "save" / "one.sav"), "first");
    EXPECT_TRUE(fs::exists(launcher::camera_file(run)));
    EXPECT_FALSE(fs::exists(dir / "run.txt.start.new"));

    launcher::new_recording made;
    ASSERT_TRUE(made.prepare(run, dir / "saves", dir / "settings.toml"));
    const auto moved = made.finish("second take");
    ASSERT_TRUE(moved);
    EXPECT_EQ(read(run), "second take");
    EXPECT_EQ(read(launcher::start_folder(run) / "save" / "one.sav"), "second");
    EXPECT_EQ(read(launcher::start_folder(run) / "settings.toml"), "mine");
    EXPECT_FALSE(fs::exists(dir / "run.txt.start.old"));
    EXPECT_FALSE(fs::exists(launcher::camera_file(run)));
    ASSERT_TRUE(*moved);
    EXPECT_EQ(read(**moved), "a camera");
}

TEST_F(RecordingFiles, SavesAndSettingsInsideTheStartFolderAreRefusedAndKept) {
    const auto run = dir / "run.txt";
    const auto start = launcher::start_folder(run);
    write(start / "save" / "only.sav", "the only one");
    write(start / "settings.toml", "the only settings");
    for (const auto& saves : {start / "save", start, start / "save" / ".." / "save"}) {
        launcher::new_recording made;
        EXPECT_FALSE(made.prepare(run, saves, dir / "settings.toml")) << saves;
    }
    launcher::new_recording made;
    EXPECT_FALSE(made.prepare(run, dir / "saves", start / "settings.toml"));
    EXPECT_EQ(read(start / "save" / "only.sav"), "the only one");
    EXPECT_EQ(read(start / "settings.toml"), "the only settings");
}

TEST_F(RecordingFiles, AReplayWorksOnACopyThatKeepsTheTimes) {
    const auto when = fs::last_write_time(dir / "saves" / "one.sav") - std::chrono::hours(48);
    fs::last_write_time(dir / "saves" / "one.sav", when);
    // (What a killed run left, and a folder of a run still going: this one's.)
    const auto temp = fs::temp_directory_path();
    const auto left = temp / "starspeed-replay-999999999-1";
    const auto going = temp / ("starspeed-replay-" + std::to_string(platform::process_id()) + "-1");
    write(left / "one.sav", "left");
    write(going / "one.sav", "going");
    fs::path copy;
    {
        launcher::start_copy start;
        const auto made = start.make(dir / "saves");
        ASSERT_TRUE(made);
        copy = *made;
        EXPECT_EQ(read(copy / "one.sav"), "first");
        EXPECT_EQ(fs::last_write_time(copy / "one.sav"), when);
        write(copy / "one.sav", "written by the replay");
        EXPECT_FALSE(fs::exists(left));
        EXPECT_TRUE(fs::exists(going));
    }
    EXPECT_FALSE(fs::exists(copy));
    EXPECT_EQ(read(dir / "saves" / "one.sav"), "first");
    fs::remove_all(going);
}

} // namespace
