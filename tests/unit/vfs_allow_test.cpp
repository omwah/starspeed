// The file system's list of the files a run may read (see `vfs::allow_only`).
#include "vfs/vfs.h"

#include <gtest/gtest.h>
#include <memory>
#include <string>
#include <vector>

using namespace starspeed::vfs;

namespace {

/// A file system of three files, two of them under a folder.
vfs three_files() {
    auto mem = std::make_unique<memory_source>();
    mem->add("a.txt", "a");
    mem->add("data/b.txt", "b");
    mem->add("data/deep/c.txt", "c");
    vfs v;
    v.mount("mem", std::move(mem));
    return v;
}

} // namespace

TEST(vfs_allow_only, reads_what_is_named_and_refuses_the_rest) {
    auto v = three_files();
    EXPECT_TRUE(v.allowed("anything")) << "nothing is limited until asked";
    v.allow_only({"A.TXT", "data/deep/"});
    EXPECT_TRUE(v.read("a.txt"));
    EXPECT_TRUE(v.read("DATA/deep/c.txt")) << "a folder's files, in any depth and case";
    const auto refused = v.read("data/b.txt");
    ASSERT_FALSE(refused);
    EXPECT_NE(refused.error().message.find("data/b.txt"), std::string::npos);
    EXPECT_EQ(v.refused(), (std::vector<std::string>{"data/b.txt"}));
    EXPECT_FALSE(v.read_layers("data/b.txt"));
    EXPECT_EQ(v.refused().size(), 2u);
}

TEST(vfs_allow_only, refuses_a_file_nobody_has_as_well_as_one_that_exists) {
    auto v = three_files();
    v.allow_only({"a.txt", "maybe.txt"});
    const auto missing = v.read("nowhere.txt");
    ASSERT_FALSE(missing);
    EXPECT_EQ(v.refused(), (std::vector<std::string>{"nowhere.txt"}))
        << "a failed open is a request too";
    // (A file that is named but absent is only absent.)
    const auto optional = v.read("maybe.txt");
    ASSERT_FALSE(optional);
    EXPECT_EQ(optional.error().code, starspeed::core::errc::not_found);
    EXPECT_EQ(v.refused().size(), 1u);
}

TEST(vfs_allow_only, a_folder_is_not_a_file_with_the_same_start) {
    auto v = three_files();
    v.allow_only({"data/"});
    EXPECT_FALSE(v.allowed("data"));
    EXPECT_FALSE(v.allowed("database/x"));
    EXPECT_TRUE(v.allowed("data/x"));
    v.allow_only({});
    EXPECT_FALSE(v.read("a.txt")) << "an empty list allows nothing";
}

TEST(vfs_allow_only, writes_refusals_into_the_log_and_can_be_removed) {
    auto v = three_files();
    std::vector<file_read> log;
    v.log_reads(&log);
    v.allow_only({"a.txt"});
    v.read("a.txt");
    v.read("data/b.txt");
    ASSERT_EQ(log.size(), 2u);
    EXPECT_FALSE(log[0].denied);
    EXPECT_EQ(log[0].origin, "mem");
    EXPECT_TRUE(log[1].denied);
    EXPECT_EQ(log[1].path, "data/b.txt");
    v.allow_all();
    EXPECT_TRUE(v.read("data/b.txt"));
    v.log_reads(nullptr);
}

TEST(vfs_allow_only, does_not_limit_asking_whether_a_file_is_there) {
    auto v = three_files();
    v.allow_only({"a.txt"});
    EXPECT_TRUE(v.exists("data/b.txt"));
    EXPECT_EQ(v.origin("data/b.txt"), "mem");
    EXPECT_TRUE(v.refused().empty());
}
