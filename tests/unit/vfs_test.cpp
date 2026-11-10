#include "vfs/vfs.h"

#include <filesystem>
#include <fstream>
#include <gtest/gtest.h>

using namespace starspeed::vfs;

namespace {
std::string as_text(const bytes& b) {
    return {b.begin(), b.end()};
}
} // namespace

TEST(vfs_path, normalises) {
    EXPECT_EQ(normalise_path("LIGHTSPD.EXE"), "lightspd.exe");
    EXPECT_EQ(normalise_path("\\Data\\.\\Pics//A.PIC"), "data/pics/a.pic");
    EXPECT_EQ(normalise_path("/x/"), "x");
    EXPECT_EQ(normalise_path(""), "");
}

TEST(vfs, lookups_are_case_insensitive) {
    auto mem = std::make_unique<memory_source>();
    mem->add("LIGHTSPD.EXE", "exe");
    vfs v;
    v.mount("game", std::move(mem));
    EXPECT_TRUE(v.exists("lightspd.exe"));
    EXPECT_TRUE(v.exists("Lightspd.Exe"));
    EXPECT_EQ(as_text(*v.read("LightSpd.exe")), "exe");
    EXPECT_FALSE(v.exists("other"));
    EXPECT_EQ(v.read("other").error().code, starspeed::core::errc::not_found);
}

TEST(vfs, later_mounts_shadow_earlier_ones) {
    auto game = std::make_unique<memory_source>();
    game->add("a.txt", "game");
    game->add("b.txt", "game");
    auto mod = std::make_unique<memory_source>();
    mod->add("A.TXT", "mod");
    vfs v;
    v.mount("game", std::move(game));
    v.mount("mod", std::move(mod));
    EXPECT_EQ(as_text(*v.read("a.txt")), "mod");
    EXPECT_EQ(as_text(*v.read("b.txt")), "game");
    EXPECT_EQ(v.origin("a.txt"), "mod");
    EXPECT_EQ(v.origin("b.txt"), "game");
    EXPECT_EQ(v.origin("c.txt"), "");
    EXPECT_EQ(v.list(), (std::vector<std::string>{"a.txt", "b.txt"}));
}

TEST(directory_source, reads_real_files_case_insensitively) {
    namespace fs = std::filesystem;
    const fs::path dir = fs::temp_directory_path() / "starspeed_vfs_test";
    fs::remove_all(dir);
    fs::create_directories(dir / "Sub");
    {
        std::ofstream(dir / "HELLO.TXT", std::ios::binary) << "hi";
    }
    {
        std::ofstream(dir / "Sub" / "Deep.Bin", std::ios::binary) << "deep";
    }

    auto src = directory_source::open(dir);
    ASSERT_TRUE(src) << src.error().message;
    vfs v;
    v.mount("dir", std::move(*src));
    EXPECT_EQ(as_text(*v.read("hello.txt")), "hi");
    EXPECT_EQ(as_text(*v.read("SUB/deep.bin")), "deep");
    EXPECT_EQ(v.list(), (std::vector<std::string>{"hello.txt", "sub/deep.bin"}));
    fs::remove_all(dir);
}

TEST(directory_source, reports_a_missing_directory) {
    auto src = directory_source::open("/definitely/not/here");
    ASSERT_FALSE(src);
    EXPECT_EQ(src.error().code, starspeed::core::errc::not_found);
}
