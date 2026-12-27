// `starspeed-pack check` on a pack that gives `content/lighting.json`.
#include "pack/pack_tool.h"
#include "temp_root.h"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <gtest/gtest.h>
#include <string>
#include <string_view>
#include <vector>

namespace fs = std::filesystem;
using namespace starspeed::tools::pack;

namespace {

bool has(const std::vector<problem>& found, std::string_view what) {
    return std::ranges::any_of(found, [&](const problem& p) {
        return !p.warning && format(p).find(what) != std::string::npos;
    });
}

} // namespace

TEST(lighting_check, a_pack_with_lighting_says_the_format_that_brought_it) {
    const fs::path pack = starspeed::test_files::temp_root() / "lighting_check" / "pack";
    fs::remove_all(pack);
    fs::create_directories(pack / "content");
    const auto write = [&](const char* file, const std::string& text) {
        std::ofstream(pack / file, std::ios::binary) << text;
    };
    const std::string manifest = "id = \"p\"\nname = \"P\"\napi = 1\n";
    write("content/lighting.json", "{}");
    write("game.toml", manifest + "format = 7\n");
    EXPECT_TRUE(has(check_pack(pack), "needs pack format 8"));
    write("game.toml", manifest + "format = 8\n");
    EXPECT_FALSE(has(check_pack(pack), "needs pack format 8"));
}

TEST(lighting_check, a_part_that_shines_is_a_part_of_a_model_and_no_lamp) {
    const fs::path pack = starspeed::test_files::temp_root() / "lighting_check" / "shine";
    fs::remove_all(pack);
    fs::create_directories(pack.parent_path());
    fs::copy(fs::path(STARSPEED_SOURCE_DIR) / "packs/examples/small-flight", pack,
             fs::copy_options::recursive);
    const auto told = [&](const std::string& looks) {
        std::ofstream(pack / "content/model_looks.json", std::ios::binary) << looks;
        return check_pack(pack);
    };
    auto found = told(R"({"parts": {"courier": {"hull": {"shine": 50}}}})");
    EXPECT_FALSE(has(found, "model_looks.json"));
    found = told(R"({"parts": {"frigate": {"hull": {"shine": 50}}}})");
    EXPECT_TRUE(has(found, "'frigate' is not the name of a model the game has."));
    found = told(R"({"parts": {"ships:courier": {"chrome": {"shine": 50}}}})");
    EXPECT_TRUE(has(found, "the model has no part 'chrome'. The parts of the model that can shine "
                           "are: dark, hull, trim."));
    found = told(R"({"parts": {"courier": {"glass": {"shine": 50}}}})");
    EXPECT_TRUE(has(found, "the part 'glass' is a lamp, which gives light itself and cannot shine."));
}
