// `starspeed-pack check` on a pack that gives `rules/ports.json`: what it refuses and warns of.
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

/// A copy of The Long Ebb's files, which give ports, in a folder of this test's.
fs::path copy_of_pack(const std::string& name) {
    const fs::path to = starspeed::test_files::temp_root() / "ports_check" / name;
    fs::remove_all(to);
    fs::create_directories(to.parent_path());
    fs::copy(fs::path(STARSPEED_SOURCE_DIR) / "games/long_ebb", to, fs::copy_options::recursive);
    return to;
}

void write(const fs::path& file, const std::string& text) {
    std::ofstream(file, std::ios::binary) << text;
}

bool has(const std::vector<problem>& found, bool warning, std::string_view what) {
    return std::ranges::any_of(found, [&](const problem& p) {
        return p.warning == warning && format(p).find(what) != std::string::npos;
    });
}

} // namespace

TEST(ports_check, what_is_wrong_with_the_file_is_refused) {
    const auto pack = copy_of_pack("wrong");
    write(pack / "rules/ports.json", R"({"ports": {"harbour.cradle": {}}})");
    EXPECT_TRUE(has(check_pack(pack), false, "No body has this port"));
    write(pack / "rules/ports.json", R"({"ports": {"harbour.dock": {"capture": "hold"}}})");
    EXPECT_TRUE(has(check_pack(pack), false, "Give \"clamp\", which holds the ship"));
    write(pack / "rules/ports.json", R"({"ports": {"harbour.dock": {"camera": "nowhere"}}})");
    EXPECT_TRUE(has(check_pack(pack), false, "'camera' names the view \"nowhere\""));
    for (const char* const board :
         {R"({"room": "cellar"})", R"({"room": "tug_bridge", "entry": "attic"})"}) {
        write(pack / "rules/ports.json",
              R"({"ports": {"harbour.dock": {"capture": "clamp", "board": )" + std::string(board) +
                  "}}}");
        EXPECT_TRUE(has(check_pack(pack), false, "'harbour.dock' 'board'")) << board;
    }
}

TEST(ports_check, a_port_on_a_body_that_is_never_placed_is_warned_of) {
    const auto pack = copy_of_pack("never_placed");
    std::ifstream in(pack / "rules/fight_world.json", std::ios::binary);
    std::string world(std::istreambuf_iterator<char>(in), {});
    in.close();
    const std::string was = "\"scenery_bodies\": 4";
    ASSERT_NE(world.find(was), std::string::npos);
    // (With its worlds and suns in the sky, the station is its only body of scenery.)
    world.replace(world.find(was), was.size(), "\"scenery_bodies\": 0");
    write(pack / "rules/fight_world.json", world);
    const auto found = check_pack(pack);
    EXPECT_TRUE(has(found, true, "has a docking port but is never placed"));
    EXPECT_TRUE(has(found, true, "scenery.second.places.harbour"));
}

TEST(ports_check, a_clamp_whose_push_outruns_the_approach_is_warned_of) {
    const auto pack = copy_of_pack("push_past_approach");
    write(pack / "rules/ports.json",
          R"({"ports": {"harbour.dock": {"capture": "clamp", "approach": 120}}})");
    EXPECT_FALSE(has(check_pack(pack), true, "The push away from this clamp"));
    // (60 speed units for 30 frames is 225 units.)
    write(pack / "rules/ports.json",
          R"({"ports": {"harbour.dock": {"capture": "clamp", "approach": 120,
                                         "release_speed": 60}}})");
    EXPECT_TRUE(has(check_pack(pack), true, "The push away from this clamp goes 225 units"));
}

TEST(ports_check, a_readout_given_no_words_is_warned_of) {
    const auto pack = copy_of_pack("no_readout_words");
    EXPECT_FALSE(has(check_pack(pack), true, "gives it no words"));
    std::ifstream in(pack / "content/fight_words.json", std::ios::binary);
    std::string words(std::istreambuf_iterator<char>(in), {});
    in.close();
    const auto from = words.find("  \"port_readout\": {");
    ASSERT_NE(from, std::string::npos);
    words.erase(from, words.find("},\n", from) + 3 - from);
    write(pack / "content/fight_words.json", words);
    EXPECT_TRUE(has(check_pack(pack), true, "gives it no words"));
}
