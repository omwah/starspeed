// The files of words laid over the built-in English (engine/core/words.h).
#include "core/words.h"

#include <filesystem>
#include <fstream>
#include <gtest/gtest.h>
#include <string>

namespace core = starspeed::core;
namespace fs = std::filesystem;

namespace {

constexpr core::built_in_words test_words[] = {
    {"test_words.two", "{0} and {1}, {0} again, {2} {x} {"},
    {"test_words.many", "{10}{9}"},
};

fs::path folder(const char* name) {
    const auto dir = fs::path(testing::TempDir()) / name;
    fs::remove_all(dir);
    fs::create_directories(dir);
    return dir;
}

} // namespace

TEST(ProgramWords, ValuesArePutInOnceAndOtherBracesStay) {
    core::add_built_in_words(test_words);
    const std::string held = "{1}"; // (a value that looks like a mark is not filled in again)
    EXPECT_EQ(core::tr("test_words.two", {held, 'c'}), "{1} and c, {1} again, {2} {x} {");
    EXPECT_EQ(core::tr("test_words.many", {"", "", "", "", "", "", "", "", "", "b", "a"}), "ab");
}

TEST(ProgramWords, AFileThatCannotBeUsedLeavesTheBuiltInEnglishAndTheOtherFiles) {
    core::add_built_in_words(test_words);
    const auto good = folder("words_good"), bad = folder("words_bad");
    std::ofstream(good / "en.json") << R"({"test_words.two": "changed"})";
    const std::string& before = core::tr("test_words.many");
    for (const char* text :
         {R"({"test_words.many": "x",)", "[]", R"({"test_words.many": "x", "a": 1})"}) {
        std::ofstream(bad / "en.json", std::ios::trunc) << text;
        EXPECT_EQ(core::load_words({bad, good}, "").size(), 1u) << text;
        EXPECT_EQ(core::tr("test_words.many"), "{10}{9}") << text;
        EXPECT_EQ(core::tr("test_words.two"), "changed") << text;
    }
    // (An empty text, and one that begins with a NUL, count as not given.)
    std::ofstream(bad / "en.json", std::ios::trunc)
        << R"({"test_words.many": "", "test_words.two": "\u0000x"})";
    EXPECT_TRUE(core::load_words({bad}, "").empty());
    EXPECT_EQ(core::tr("test_words.many"), "{10}{9}");
    EXPECT_EQ(core::tr("test_words.two").substr(0, 3), "{0}");
    EXPECT_TRUE(core::load_words({}, "").empty());
    EXPECT_EQ(core::tr("test_words.two").substr(0, 3), "{0}");
    EXPECT_EQ(before, "{10}{9}"); // (what was given out stays valid)
}
