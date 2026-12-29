// `starspeed-pack check` on a pack that gives `layouts/cinematic.json`: what it reads, refuses and
// warns of, and that a pack without the file is told nothing.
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

const fs::path example = fs::path(STARSPEED_SOURCE_DIR) / "packs/examples/small-flight";

/// A copy of the example flying pack in a folder of this test's.
fs::path copy_of_example(const std::string& name) {
    const fs::path to = starspeed::test_files::temp_root() / "cinematic_check" / name;
    fs::remove_all(to);
    fs::create_directories(to.parent_path());
    fs::copy(example, to, fs::copy_options::recursive);
    // (Its fights' effects need more of rules/fight_world.json than these tests write.)
    fs::remove(to / "rules/fight_effects.json");
    return to;
}

void write(const fs::path& file, const std::string& text) {
    fs::create_directories(file.parent_path());
    std::ofstream(file, std::ios::binary) << text;
}

/// The problems of the pack that are about the cinematic file.
std::vector<problem> about_cinematic(const std::vector<problem>& found) {
    std::vector<problem> out;
    for (const auto& p : found)
        if (p.file == "layouts/cinematic.json")
            out.push_back(p);
    return out;
}

bool has(const std::vector<problem>& found, bool warning, std::string_view place,
         std::string_view what) {
    return std::ranges::any_of(found, [&](const problem& p) {
        return p.warning == warning && p.place.find(place) != std::string::npos &&
               p.what.find(what) != std::string::npos;
    });
}

const char* const one_view = R"({"views": [{"id": "bow", "at": [720, 1104, 360],
                                              "look_at": [0, 96, 24]}]})";

/// Makes the copy's fights wide (as the example's are; a test may have made them narrow).
void make_wide(const fs::path& pack) {
    write(pack / "rules/fight_world.json", R"({"world": "wide"})");
}

/// Takes the copy's fights out of the wide world: it no longer says which world they are flown in
/// (a pack may name no other).
void make_not_wide(const fs::path& pack) {
    fs::remove(pack / "rules/fight_world.json");
}

} // namespace

TEST(cinematic_check, a_pack_without_the_file_is_told_nothing_of_it) {
    const auto pack = copy_of_example("none");
    EXPECT_TRUE(about_cinematic(check_pack(pack)).empty());
    EXPECT_FALSE(fs::exists(pack / "layouts/cinematic.json"));
}

TEST(cinematic_check, views_in_a_pack_whose_fights_are_not_wide_are_refused) {
    const auto pack = copy_of_example("narrow");
    make_not_wide(pack);
    write(pack / "layouts/cinematic.json", one_view);
    const auto found = check_pack(pack);
    EXPECT_TRUE(has(found, false, "views",
                    "only a game whose fights are in the wide world has views; "
                    "rules/fight_world.json must say \"world\": \"wide\""));
}

TEST(cinematic_check, a_pack_that_names_the_original_games_world_is_refused_naming_the_file) {
    const auto pack = copy_of_example("named_narrow");
    write(pack / "rules/fight_world.json", R"({"world": "narrow"})");
    const auto found = check_pack(pack);
    EXPECT_TRUE(std::ranges::any_of(found, [](const problem& p) {
        return !p.warning && p.file == "rules/fight_world.json" &&
               p.what.find("a game made of files flies its fights in the wide world only") !=
                   std::string::npos;
    }));
}

TEST(cinematic_check, a_file_that_is_wrong_is_told_with_its_place) {
    const auto pack = copy_of_example("wrong");
    make_wide(pack);
    write(pack / "layouts/cinematic.json",
          R"({"views": [{"id": "bow", "at": [0, 0, 1], "fov": 500}]})");
    const auto found = check_pack(pack);
    EXPECT_TRUE(has(found, false, "views[0]", "'fov' must be a whole number from 20 to 120"))
        << format(found.empty() ? problem{} : found.front());
    for (const auto& p : found) {
        if (p.file == "layouts/cinematic.json") {
            EXPECT_FALSE(p.warning);
        }
    }
}

TEST(cinematic_check, text_that_is_not_json_is_told_with_its_line) {
    const auto pack = copy_of_example("not_json");
    make_wide(pack);
    write(pack / "layouts/cinematic.json", "{\n \"views\": [\n  {\"id\": \"a\" \"at\": 1}\n ]\n}");
    const auto found = about_cinematic(check_pack(pack));
    ASSERT_FALSE(found.empty());
    EXPECT_NE(found.front().what.find("is not JSON"), std::string::npos) << found.front().what;
    EXPECT_NE(found.front().what.find("line 3"), std::string::npos) << found.front().what;
}

TEST(cinematic_check, a_view_for_craft_in_a_game_that_launches_none_is_refused) {
    const auto pack = copy_of_example("no_craft");
    make_wide(pack);
    fs::remove(pack / "rules/fight_shape.json"); // (a game gives its launched craft there)
    write(pack / "layouts/cinematic.json",
          R"({"views": [{"id": "hornet", "for": "craft", "at": [0, -300, 90]}]})");
    const auto found = check_pack(pack);
    EXPECT_TRUE(has(found, false, "views[0]", "'for' is \"craft\" and the game launches no craft"));
}

TEST(cinematic_check, a_good_file_in_a_wide_pack_has_nothing_said_of_it) {
    const auto pack = copy_of_example("good");
    make_wide(pack);
    write(pack / "layouts/cinematic.json", one_view);
    EXPECT_TRUE(about_cinematic(check_pack(pack)).empty());
}

TEST(cinematic_check, what_a_file_allows_but_probably_does_not_mean_is_warned_of) {
    const auto pack = copy_of_example("warned");
    make_wide(pack);
    write(pack / "layouts/cinematic.json", R"({"views": [
        {"id": "bow", "at": [0, 0, 0]},
        {"id": "far", "at": [30000, 0, 0], "look_at": [1, 0, 0]}]})");
    const auto found = about_cinematic(check_pack(pack));
    EXPECT_TRUE(has(found, true, "views[0]", "'at' and 'look_at' are the same point"));
    EXPECT_TRUE(has(found, true, "views[1]", "a few pixels across"));
    for (const auto& p : found)
        EXPECT_TRUE(p.warning) << format(p);
}
