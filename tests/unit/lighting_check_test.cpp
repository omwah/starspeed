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
