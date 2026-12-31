// A pack may say which pack format it needs: a program that reads only lower formats refuses it
// for that reason first, and a new pack says the format it was made for.
#include "games/common/module/builtin_module.h"
#include "games/original_module_ids.h"
#include "games/wide/pack/pack_manifest.h"
#include "pack/pack_tool.h"
#include "temp_root.h"

#include <filesystem>
#include <fstream>
#include <gtest/gtest.h>
#include <iterator>
#include <string>

namespace {

using namespace starspeed;
namespace fs = std::filesystem;

const std::string head = "id = \"p\"\nname = \"P\"\napi = 1\n";

std::string failure_of(const std::string& text) {
    const auto read = games::pack::read_pack_manifest(text);
    return read ? std::string() : read.error().message;
}

} // namespace

TEST(pack_format, a_pack_for_a_newer_format_is_refused_saying_a_newer_starspeed_is_needed) {
    const std::string next = std::to_string(games::pack::pack_format + 1);
    const auto message = failure_of(head + "format = " + next + "\n");
    EXPECT_NE(message.find("newer starspeed"), std::string::npos) << message;
    EXPECT_NE(message.find("format " + next), std::string::npos) << message;
}

TEST(pack_format, the_format_is_judged_before_a_key_this_program_does_not_know) {
    const std::string next = std::to_string(games::pack::pack_format + 1);
    const auto message = failure_of(head + "format = " + next + "\nbrand_new = 1\n");
    EXPECT_NE(message.find("newer starspeed"), std::string::npos) << message;
    EXPECT_EQ(message.find("nothing called"), std::string::npos) << message;
}

TEST(pack_format, the_format_of_this_program_is_read_and_a_pack_may_leave_it_out) {
    EXPECT_EQ(failure_of(head + "format = " + std::to_string(games::pack::pack_format) + "\n"), "");
    EXPECT_EQ(failure_of(head), "");
}

TEST(pack_format, the_format_a_pack_says_is_kept_and_one_it_leaves_out_is_0) {
    const auto said = games::pack::read_pack_manifest(head + "format = 2\n");
    ASSERT_TRUE(said) << said.error().message;
    EXPECT_EQ(said->format, 2);
    const auto unsaid = games::pack::read_pack_manifest(head);
    ASSERT_TRUE(unsaid) << unsaid.error().message;
    EXPECT_EQ(unsaid->format, 0);
}

TEST(pack_format, a_pack_of_any_format_or_none_is_in_true_colour_unless_it_says_it_is_not) {
    const auto truecolour = [](const std::string& more) {
        const auto read = games::pack::read_pack_manifest(head + more);
        EXPECT_TRUE(read) << read.error().message;
        return read && read->display && read->display->truecolour;
    };
    for (const std::string format : {"", "format = 1\n", "format = 11\n", "format = 12\n"}) {
        EXPECT_TRUE(truecolour(format)) << format;
        EXPECT_TRUE(truecolour(format + "[display]\nwidth = 640\nheight = 360\n")) << format;
        EXPECT_FALSE(truecolour(format + "[display]\ntruecolour = false\n")) << format;
    }
}

TEST(pack_format, a_game_on_an_original_games_module_is_in_true_colour_only_where_it_says_so) {
    const std::string_view modules[] = {"starspeed.lightspeed", "starspeed.hyperspeed",
                                        "starspeed.one"};
    const auto truecolour = [&](std::string_view module, const std::string& more) {
        const auto read = games::pack::read_pack_manifest(
            head + "module = \"" + std::string(module) + "\"\nformat = 12\n" + more, modules);
        EXPECT_TRUE(read) << read.error().message;
        return read && read->display && read->display->truecolour;
    };
    for (const auto original : games::original_module_ids) {
        EXPECT_FALSE(truecolour(original, "")) << original;
        EXPECT_FALSE(truecolour(original, "[display]\nwidth = 640\n")) << original;
        EXPECT_TRUE(truecolour(original, "[display]\ntruecolour = true\n")) << original;
    }
    // (A module of a pack's own is no original game's.)
    EXPECT_TRUE(truecolour("starspeed.one", ""));
}

TEST(pack_format, sprites_came_after_format_2_and_this_program_reads_their_format) {
    // (A starspeed of format 2 reads a pack with sprites without them, saying nothing: a pack with
    // them says the format that brought them, which such a starspeed refuses.)
    EXPECT_GT(games::pack::sprites_format, 2);
    EXPECT_LE(games::pack::sprites_format, games::pack::pack_format);
}

TEST(pack_format, a_format_that_is_not_a_whole_number_from_1_is_refused_naming_format) {
    for (const char* bad : {"0", "-1", "\"1\"", "1.5", "true"}) {
        const auto message = failure_of(head + "format = " + bad + "\n");
        EXPECT_NE(message.find("'format' must be a whole number from 1"), std::string::npos)
            << bad << ": " << message;
    }
}

TEST(pack_format, a_new_pack_says_its_format_and_passes_the_check) {
    const fs::path dir = test_files::temp_root() / "pack_format" / "new-pack";
    fs::remove_all(dir);
    ASSERT_TRUE(tools::pack::scaffold_pack(dir));
    std::ifstream in(dir / "game.toml");
    const std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    EXPECT_NE(text.find("format = " + std::to_string(games::pack::pack_format) + "\n"),
              std::string::npos)
        << text;
    std::string all;
    for (const auto& p : tools::pack::check_pack(dir))
        all += tools::pack::format(p) + "\n";
    EXPECT_EQ(all, "");
}

TEST(pack_format, the_check_reports_a_conversation_opening_a_table_the_pack_lacks) {
    const fs::path dir = test_files::temp_root() / "pack_format" / "table-lacks";
    fs::remove_all(dir);
    fs::create_directories(dir.parent_path());
    fs::copy(fs::path(STARSPEED_SOURCE_DIR) / "tests/fixtures/own_data_pack", dir,
             fs::copy_options::recursive);
    const auto put = [&](const char* file, const std::string& text) {
        fs::create_directories((dir / file).parent_path());
        std::ofstream(dir / file, std::ios::binary) << text;
    };
    put("dialog/talks.json",
        R"([{"cluster": 1, "species": 2, "graph": "sedge", "bin": "words/sedge.json", "pan": "sedge"}])");
    put("dialog/sedge.json",
        R"({"bin": "words/sedge.json", "start": [{"state": "hall"}], "states": {"hall": {"node": 0, "list": [{"text": 0, "target": "hall", "actions": ["trade_special:nonesuch"]}], "choices": [{"target": "$end"}]}}})");
    put("words/sedge.json",
        R"({"labels": ["Trade", "Leave"], "nodes": [{"name": "hall", "prose": "Well met.", "right": ["Leave"]}]})");
    std::string toml;
    {
        std::ifstream in(dir / "game.toml");
        toml.assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
    }
    put("game.toml", toml + "\n[program]\nconversations = \"talks\"\n");
    std::string all;
    for (const auto& p : tools::pack::check_pack(dir))
        all += tools::pack::format(p) + "\n";
    EXPECT_NE(all.find("dialog/sedge.json"), std::string::npos) << all;
    EXPECT_NE(all.find("nonesuch"), std::string::npos) << all;
    EXPECT_NE(all.find("talk_prices.json"), std::string::npos) << all;
}
