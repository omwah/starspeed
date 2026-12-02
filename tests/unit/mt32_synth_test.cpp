#include "audio/mt32_roms.h"
#include "audio/mt32_synth.h"
#include "temp_root.h"

#include <filesystem>
#include <fstream>
#include <gtest/gtest.h>

using namespace starspeed::audio;
namespace fs = std::filesystem;

namespace {

std::vector<mt32_rom_file> roms(std::initializer_list<const char*> ids) {
    std::vector<mt32_rom_file> out;
    for (const char* id : ids)
        out.push_back({fs::path("/roms") / id, id});
    return out;
}

} // namespace

TEST(mt32_roms, prefers_the_first_generations_newest) {
    const auto set = choose_mt32_roms(
        roms({"ctrl_cm32l_1_02", "pcm_cm32l", "ctrl_mt32_2_07", "ctrl_mt32_1_04", "ctrl_mt32_1_07", "pcm_mt32"}));
    ASSERT_TRUE(set);
    EXPECT_EQ(set->name, "ctrl_mt32_1_07, pcm_mt32");
    EXPECT_EQ(set->control, (std::vector<fs::path>{"/roms/ctrl_mt32_1_07"}));
    EXPECT_EQ(set->pcm, (std::vector<fs::path>{"/roms/pcm_mt32"}));
}

TEST(mt32_roms, puts_halves_together) {
    const auto set = choose_mt32_roms(roms({"ctrl_mt32_1_07_b", "pcm_mt32_h", "ctrl_mt32_1_07_a", "pcm_mt32_l"}));
    ASSERT_TRUE(set);
    EXPECT_EQ(set->control, (std::vector<fs::path>{"/roms/ctrl_mt32_1_07_a", "/roms/ctrl_mt32_1_07_b"}));
    EXPECT_EQ(set->pcm, (std::vector<fs::path>{"/roms/pcm_mt32_l", "/roms/pcm_mt32_h"}));
}

TEST(mt32_roms, a_cm32l_takes_its_own_samples) {
    EXPECT_FALSE(choose_mt32_roms(roms({"ctrl_cm32l_1_02", "pcm_mt32"})));
    const auto whole = choose_mt32_roms(roms({"ctrl_cm32l_1_02", "pcm_mt32", "pcm_cm32l"}));
    ASSERT_TRUE(whole);
    EXPECT_EQ(whole->pcm, (std::vector<fs::path>{"/roms/pcm_cm32l"}));
    const auto halves = choose_mt32_roms(roms({"ctrl_cm32l_1_02", "pcm_mt32", "pcm_cm32l_h"}));
    ASSERT_TRUE(halves);
    EXPECT_EQ(halves->pcm, (std::vector<fs::path>{"/roms/pcm_mt32", "/roms/pcm_cm32l_h"}));
}

TEST(mt32_roms, an_incomplete_set_is_none) {
    EXPECT_FALSE(choose_mt32_roms({}));
    EXPECT_FALSE(choose_mt32_roms(roms({"ctrl_mt32_1_07"})));
    EXPECT_FALSE(choose_mt32_roms(roms({"pcm_mt32"})));
    EXPECT_FALSE(choose_mt32_roms(roms({"ctrl_mt32_1_07_a", "pcm_mt32"})));
}

TEST(mt32_roms, files_that_are_no_roms_are_passed_over) {
    const auto dir = starspeed::test_files::temp_root() / "starspeed_mt32_roms_test";
    fs::remove_all(dir);
    fs::create_directories(dir / "inner");
    std::ofstream(dir / "MT32_CONTROL.ROM") << std::string(65536, 'x');
    std::ofstream(dir / "inner" / "notes.txt") << "not a ROM";
    EXPECT_TRUE(scan_mt32_roms(dir).empty());
    EXPECT_TRUE(scan_mt32_roms(dir / "absent").empty());
    fs::remove_all(dir);
}

TEST(mt32_roms, the_first_folder_with_a_set_is_used) {
    EXPECT_FALSE(find_mt32_roms(std::vector<fs::path>{}));
    EXPECT_FALSE(find_mt32_roms(std::vector<fs::path>{"", starspeed::test_files::temp_root() /
                                                              "starspeed_no_such_folder"}));
}

TEST(mt32_synth, does_not_start_without_roms) {
    std::string error;
    EXPECT_EQ(mt32_synth::create({}, 44100, error), nullptr);
    EXPECT_FALSE(error.empty());
}
