// The pack tool: a good pack and a new one pass, and a pack broken one way at a time fails with the
// right file and place; the provenance ledger's rules; the exit codes; and a new pack starts.
#include "core/sha256.h"
#include "formats/modern/png.h"
#include "pack/pack_tool.h"
#include "run_program.h"
#include "temp_root.h"

#include <algorithm>
#include <array>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <gtest/gtest.h>
#include <iterator>
#include <nlohmann/json.hpp>
#include <sstream>
#include <string>
#include <string_view>
#include <vector>

namespace {

namespace fs = std::filesystem;
using namespace starspeed::tools::pack;
using starspeed::test_files::printed_text;
using starspeed::test_files::run_program;

const fs::path source = STARSPEED_SOURCE_DIR;

std::string text_of(const fs::path& file) {
    std::ifstream in(file, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

void write(const fs::path& file, const std::string& text) {
    fs::create_directories(file.parent_path());
    std::ofstream(file, std::ios::binary) << text;
}

/// A copy of the fixture pack in a folder of this test's, to break.
fs::path copy_of_pack(const std::string& name) {
    const fs::path to = starspeed::test_files::temp_root() / name;
    fs::remove_all(to);
    fs::copy(source / "tests/fixtures/pack", to, fs::copy_options::recursive);
    return to;
}

/// Puts a file of `tests/fixtures/pack_check` in `pack` at `path`.
void put_fixture(const fs::path& pack, const std::string& fixture, const std::string& path) {
    write(pack / path, text_of(source / "tests/fixtures/pack_check" / fixture));
}

/// Whether some problem names `file` and a place that has `place` in it, and says `what`.
bool has_problem(const std::vector<problem>& found, std::string_view file, std::string_view place,
                 std::string_view what) {
    return std::ranges::any_of(found, [&](const problem& p) {
        return p.file == file && p.place.find(place) != std::string::npos &&
               p.what.find(what) != std::string::npos;
    });
}

/// Whether some problem is a warning as `has_problem` has it, not an error of the file.
bool has_warning(const std::vector<problem>& found, std::string_view file, std::string_view place,
                 std::string_view what) {
    return std::ranges::any_of(found, [&](const problem& p) {
        return p.warning && p.file == file && p.place.find(place) != std::string::npos &&
               p.what.find(what) != std::string::npos;
    });
}

std::string all_of(const std::vector<problem>& found) {
    std::string out;
    for (const auto& p : found)
        out += format(p) + "\n";
    return out;
}

/// Replaces every `from` in the file with `to`.
void edit_all(const fs::path& file, const std::string& from, const std::string& to) {
    for (auto text = text_of(file); text.find(from) != std::string::npos; text = text_of(file)) {
        const auto at = text.find(from);
        text.replace(at, from.size(), to);
        write(file, text);
    }
}

/// Replaces the first `from` in the file with `to`.
void edit(const fs::path& file, const std::string& from, const std::string& to) {
    auto text = text_of(file);
    const auto at = text.find(from);
    ASSERT_NE(at, std::string::npos) << from;
    text.replace(at, from.size(), to);
    write(file, text);
}

/// Puts a font picture at `fonts/body.png` of `pack`: cells of 8 by 12, 16 to a row, `glyphs` of
/// them, blank but for the pixels in `inks` (glyph, row, value), as a grey picture or, if `colour`,
/// a colour one with the value as its alpha.
void put_font_picture(const fs::path& pack, int glyphs, bool colour,
                      const std::vector<std::array<int, 3>>& inks) {
    starspeed::content::image image;
    image.width = 8 * 16;
    image.height = 12 * ((glyphs + 15) / 16);
    image.format = colour ? starspeed::content::pixel_format::rgba8
                          : starspeed::content::pixel_format::indexed8;
    image.pixels.assign(static_cast<std::size_t>(image.width * image.height) * (colour ? 4 : 1), 0);
    for (const auto& [glyph, row, value] : inks) {
        const auto at =
            static_cast<std::size_t>((glyph / 16 * 12 + row) * image.width + glyph % 16 * 8 + 3);
        if (colour) {
            image.pixels[at * 4 + 0] = image.pixels[at * 4 + 1] = image.pixels[at * 4 + 2] = 255;
            image.pixels[at * 4 + 3] = static_cast<std::uint8_t>(value);
        } else {
            image.pixels[at] = static_cast<std::uint8_t>(value);
        }
    }
    const auto png = starspeed::formats::encode_png(image);
    ASSERT_TRUE(png);
    write(pack / "fonts/body.png", std::string(png->begin(), png->end()));
}

/// The text of a font's measures in the pack's `fonts/body.json`: two fonts of one picture.
std::string font_measures(int first, int glyphs, int height, int descender, bool soft) {
    const std::string one =
        R"({"atlas": "body.png", "first_char": )" + std::to_string(first) + R"(, "glyphs": )" +
        std::to_string(glyphs) + R"(, "cell_width": 8, "cell_height": 12, "height": )" +
        std::to_string(height) + R"(, "descender": )" + std::to_string(descender) +
        R"(, "spacing": 1, "fixed_width": 7, "soft": )" + (soft ? "1" : "0") + "}";
    return "[" + one + ", " + one + "]";
}

/// The text of the one problem the check finds in `fonts/body.json`, or all of them if not one.
std::string font_problem(const fs::path& pack) {
    const auto found = check_pack(pack);
    return found.size() == 1 ? found[0].what : all_of(found);
}
} // namespace

TEST(pack_tool, the_fixture_pack_passes) {
    const auto found = check_pack(source / "tests/fixtures/pack");
    EXPECT_TRUE(found.empty()) << all_of(found);
}

TEST(pack_tool, a_problem_is_told_as_file_place_what) {
    EXPECT_EQ(format({"menus.json", "page 'a'", "is wrong"}), "menus.json: page 'a': is wrong");
}

TEST(pack_tool, a_pack_the_tool_writes_passes_and_is_not_written_over) {
    const fs::path dir = starspeed::test_files::temp_root() / "scaffold" / "new-pack";
    fs::remove_all(dir.parent_path());
    ASSERT_TRUE(scaffold_pack(dir));
    for (const char* file :
         {"game.toml", "README.md", "clusters/1.json", "fonts/body.json", "fonts/body.png"})
        EXPECT_TRUE(fs::exists(dir / file)) << file;
    // (The scenes' folders, empty.)
    for (const char* folder : {"scenes/2d", "scenes/3d"}) {
        EXPECT_TRUE(fs::is_directory(dir / folder)) << folder;
        EXPECT_TRUE(fs::is_empty(dir / folder)) << folder;
    }
    EXPECT_NE(text_of(dir / "README.md").find("scenes/3d/"), std::string::npos);
    EXPECT_NE(text_of(dir / "game.toml").find("id = \"new-pack\""), std::string::npos);
    const auto found = check_pack(dir);
    EXPECT_TRUE(found.empty()) << all_of(found);
    // (A place with something in it is left as it is.)
    const auto again = scaffold_pack(dir);
    ASSERT_FALSE(again);
    EXPECT_NE(again.error().message.find("not empty"), std::string::npos);
    EXPECT_NE(text_of(dir / "game.toml").find("api = 1"), std::string::npos);
}

TEST(pack_tool, a_key_the_manifest_does_not_know_fails_naming_game_toml) {
    const auto pack = copy_of_pack("bad_key");
    edit(pack / "game.toml", "api = 1", "api = 1\ncolour = \"red\"");
    const auto found = check_pack(pack);
    ASSERT_FALSE(found.empty());
    EXPECT_EQ(found.front().file, "game.toml") << all_of(found);
    EXPECT_NE(all_of(found).find("colour"), std::string::npos);
}

TEST(pack_tool, a_cluster_the_reader_refuses_fails_naming_its_file_and_system) {
    const auto pack = copy_of_pack("bad_cluster");
    edit(pack / "clusters/1.json", "\"kind\": \"home\"", "\"kind\": \"city\"");
    const auto found = check_pack(pack);
    EXPECT_TRUE(has_problem(found, "clusters/1.json", "system 0", "kind")) << all_of(found);
}

TEST(pack_tool, a_pack_that_flies_the_wide_world_passes) {
    const auto pack = copy_of_pack("wide_world_ok");
    put_fixture(pack, "fight_world_ok.json", "rules/fight_world.json");
    const auto found = check_pack(pack);
    EXPECT_TRUE(found.empty()) << all_of(found);
}

TEST(pack_tool, a_wide_world_file_with_a_key_or_a_number_it_refuses_fails_naming_both) {
    const auto pack = copy_of_pack("wide_world_bad");
    put_fixture(pack, "fight_world_bad_key.json", "rules/fight_world.json");
    EXPECT_TRUE(has_problem(check_pack(pack), "rules/fight_world.json", "", "bounciness"));
    put_fixture(pack, "fight_world_bad_range.json", "rules/fight_world.json");
    const auto found = check_pack(pack);
    EXPECT_TRUE(has_problem(found, "rules/fight_world.json", "", "restitution")) << all_of(found);
}

TEST(pack_tool, a_picture_a_sequence_shows_that_is_not_there_fails) {
    const auto pack = copy_of_pack("missing_picture");
    fs::remove(pack / "pictures/title.png");
    const auto found = check_pack(pack);
    EXPECT_TRUE(has_problem(found, "sequences/title.json", "step 2", "no picture 'title'"))
        << all_of(found);
    EXPECT_TRUE(has_problem(found, "menus.json", "main_menu", "no picture 'title'"))
        << all_of(found);
}

TEST(pack_tool, a_picture_that_does_not_decode_fails) {
    const auto pack = copy_of_pack("bad_picture");
    write(pack / "pictures/title.png", "not a picture");
    const auto found = check_pack(pack);
    EXPECT_TRUE(has_problem(found, "pictures/title.png", "(file)", "")) << all_of(found);
}

TEST(pack_tool, a_font_whose_picture_is_missing_fails) {
    const auto pack = copy_of_pack("bad_font");
    fs::remove(pack / "fonts/body.png");
    const auto found = check_pack(pack);
    EXPECT_TRUE(has_problem(found, "fonts/body.json", "", "")) << all_of(found);
}

TEST(pack_tool, a_font_that_draws_tails_below_its_height_fails_naming_the_glyphs_and_rows) {
    // (The fixture's glyphs draw down to row 10 of 12; the game draws only the first `height` rows.)
    const auto pack = copy_of_pack("font_cut_tails");
    edit_all(pack / "fonts/body.json", "\"height\": 11, \"descender\": 1",
             "\"height\": 9, \"descender\": 3");
    const auto found = check_pack(pack);
    EXPECT_TRUE(has_problem(found, "fonts/body.json", "the font of body.png", "'Q' row 9"))
        << all_of(found);
    EXPECT_TRUE(has_problem(found, "fonts/body.json", "", "'_' row 10")) << all_of(found);
    EXPECT_TRUE(has_problem(found, "fonts/body.json", "", "'height' of 9 rows")) << all_of(found);
    EXPECT_TRUE(has_problem(found, "fonts/body.json", "", "the 3 'descender' rows"))
        << all_of(found);
    EXPECT_TRUE(has_problem(found, "fonts/body.json", "",
                            "Set 'height' to 11 and 'descender' to 1 (every glyph is then drawn "
                            "whole and a line is as high as it was, 12 rows)"))
        << all_of(found);
    // (A glyph with no ink below the rows is not named, and the two fonts of the file are one fault.)
    EXPECT_FALSE(has_problem(found, "fonts/body.json", "", "'H' row"));
    EXPECT_FALSE(has_problem(found, "fonts/body.json", "", "'A' row"));
    EXPECT_EQ(found.size(), 1u) << all_of(found);
}

TEST(pack_tool, a_long_list_of_glyphs_is_cut_short_and_the_count_kept) {
    const auto pack = copy_of_pack("font_many_glyphs");
    edit_all(pack / "fonts/body.json", "\"height\": 11, \"descender\": 1",
             "\"height\": 9, \"descender\": 3");
    const auto what = font_problem(pack);
    EXPECT_NE(what.find("20 glyphs have ink below its 'height' of 9 rows"), std::string::npos)
        << what;
    EXPECT_NE(what.find("; '_' row 10"), std::string::npos) << what;
    EXPECT_NE(what.find(" and 8 more. The game draws"), std::string::npos) << what;
}

TEST(pack_tool, a_font_with_no_descender_does_not_speak_of_descender_rows) {
    const auto pack = copy_of_pack("font_no_descender");
    edit_all(pack / "fonts/body.json", "\"height\": 11, \"descender\": 1",
             "\"height\": 9, \"descender\": 0");
    const auto what = font_problem(pack);
    EXPECT_NE(what.find("rows 0-8 here; rows from 9 on ('height' + 'descender') are not even read"),
              std::string::npos)
        << what;
    EXPECT_EQ(what.find("'descender' rows only add"), std::string::npos) << what;
    EXPECT_NE(what.find("Set 'height' to 11 and 'descender' to 0 (every glyph is then drawn whole "
                        "and a line grows from 9 to 11 rows)"),
              std::string::npos)
        << what;
}

TEST(pack_tool, ink_past_height_and_descender_is_told_as_rows_the_game_does_not_read) {
    const auto pack = copy_of_pack("font_past_descender");
    edit_all(pack / "fonts/body.json", "\"height\": 11, \"descender\": 1",
             "\"height\": 9, \"descender\": 1");
    const auto found = check_pack(pack);
    EXPECT_TRUE(has_problem(found, "fonts/body.json", "", "'Q' row 9")) << all_of(found);
    EXPECT_TRUE(has_problem(found, "fonts/body.json", "",
                            "the 1 'descender' rows only add to the height of a line, and rows "
                            "from 10 on ('height' + 'descender') are not even read"))
        << all_of(found);
    // (The line was 10 rows and the suggested numbers make it 11: the message says it grows.)
    EXPECT_TRUE(has_problem(found, "fonts/body.json", "",
                            "Set 'height' to 11 and 'descender' to 0 (every glyph is then drawn "
                            "whole and a line grows from 10 to 11 rows)"))
        << all_of(found);
    EXPECT_FALSE(has_problem(found, "fonts/body.json", "", "as high as it was")) << all_of(found);
}

TEST(pack_tool, a_font_whose_height_reaches_its_lowest_ink_passes_with_or_without_a_descender) {
    const auto pack = copy_of_pack("font_height_ok");
    edit_all(pack / "fonts/body.json", "\"height\": 11, \"descender\": 1",
             "\"height\": 12, \"descender\": 0");
    EXPECT_TRUE(check_pack(pack).empty()) << all_of(check_pack(pack));
    edit_all(pack / "fonts/body.json", "\"height\": 12, \"descender\": 0",
             "\"height\": 11, \"descender\": 0");
    EXPECT_TRUE(check_pack(pack).empty()) << all_of(check_pack(pack));
}

TEST(pack_tool, entries_of_one_picture_with_different_measures_are_told_apart) {
    const auto pack = copy_of_pack("font_entries");
    const auto entry = [](int height, int descender) {
        return R"({"atlas": "body.png", "first_char": 32, "glyphs": 95, "cell_width": 8, )"
               R"("cell_height": 12, "height": )" +
               std::to_string(height) + R"(, "descender": )" + std::to_string(descender) +
               R"(, "spacing": 1, "fixed_width": 7})";
    };
    // (The first font draws its tails whole; the second cuts them.)
    write(pack / "fonts/body.json", "[" + entry(11, 1) + ", " + entry(9, 3) + "]");
    const auto found = check_pack(pack);
    EXPECT_TRUE(has_problem(found, "fonts/body.json",
                            "the font of body.png (entry 2 of 2 in the file)",
                            "'height' of 9 rows"))
        << all_of(found);
    EXPECT_EQ(found.size(), 1u) << all_of(found);
    // (Both cut, differently: a problem for each entry.)
    write(pack / "fonts/body.json", "[" + entry(10, 2) + ", " + entry(9, 3) + "]");
    const auto both = check_pack(pack);
    EXPECT_TRUE(
        has_problem(both, "fonts/body.json", "(entry 1 of 2 in the file)", "'height' of 10 rows"))
        << all_of(both);
    EXPECT_TRUE(
        has_problem(both, "fonts/body.json", "(entry 2 of 2 in the file)", "'height' of 9 rows"))
        << all_of(both);
    EXPECT_EQ(both.size(), 2u) << all_of(both);
}

TEST(pack_tool, a_soft_fonts_faint_ink_below_its_height_counts_and_the_height_covers_it) {
    const auto pack = copy_of_pack("font_soft_palette");
    // (Glyph 71, 'g', has a solid body in row 8, a faint tail of 3 in 16 in row 10 and a pixel of 1
    // in 16 in row 11; glyph 1, '!', a pixel of 2 in 16 in row 9: all under half ink.)
    put_font_picture(pack, 95, false, {{71, 8, 16}, {71, 10, 3}, {71, 11, 1}, {1, 9, 2}});
    write(pack / "fonts/body.json", font_measures(32, 95, 9, 3, true));
    const auto what = font_problem(pack);
    EXPECT_NE(what.find("2 glyphs have ink below its 'height' of 9 rows"), std::string::npos)
        << what;
    EXPECT_NE(what.find("'!' row 9; 'g' rows 10-11. The game draws"), std::string::npos) << what;
    EXPECT_NE(what.find("Set 'height' to 12 and 'descender' to 0 (every glyph is then drawn whole "
                        "and a line is as high as it was, 12 rows)"),
              std::string::npos)
        << what;
    // (With the height to row 11 the faint ink is drawn, and the font passes.)
    write(pack / "fonts/body.json", font_measures(32, 95, 12, 0, true));
    EXPECT_TRUE(check_pack(pack).empty()) << all_of(check_pack(pack));
    // (A font that is not soft draws a pixel that is not blank: the value 3 is ink there too.)
    write(pack / "fonts/body.json", font_measures(32, 95, 9, 3, false));
    EXPECT_NE(font_problem(pack).find("'g' rows 10-11"), std::string::npos) << font_problem(pack);
    // (A blank pixel is no ink in either.)
    put_font_picture(pack, 95, false, {{71, 8, 16}, {71, 10, 0}});
    write(pack / "fonts/body.json", font_measures(32, 95, 9, 3, true));
    EXPECT_TRUE(check_pack(pack).empty()) << all_of(check_pack(pack));
}

TEST(pack_tool, a_soft_fonts_alpha_counts_as_ink_from_the_first_share_of_ink_it_scales_to) {
    const auto pack = copy_of_pack("font_soft_alpha");
    write(pack / "fonts/body.json", font_measures(32, 95, 9, 3, true));
    // (An alpha of 7 in 255 scales to no share of ink in 16 and is not ink; 8 scales to 1, which
    // is.)
    put_font_picture(pack, 95, true, {{71, 8, 255}, {71, 10, 7}});
    EXPECT_TRUE(check_pack(pack).empty()) << all_of(check_pack(pack));
    put_font_picture(pack, 95, true, {{71, 8, 255}, {71, 10, 8}});
    EXPECT_NE(font_problem(pack).find("'g' row 10"), std::string::npos) << font_problem(pack);
}

TEST(pack_tool, glyphs_are_named_by_their_code_when_they_are_the_space_or_past_the_letters) {
    const auto pack = copy_of_pack("font_names");
    // (Codes 31 to 34: a control code, the space, '!' and '"'; the space and the codes from 127
    // have no letter to name them by.)
    put_font_picture(pack, 4, false, {{0, 10, 1}, {1, 10, 1}, {2, 10, 1}, {3, 10, 1}});
    write(pack / "fonts/body.json", font_measures(31, 4, 9, 3, false));
    auto what = font_problem(pack);
    EXPECT_NE(what.find("4 glyphs have ink below its 'height' of 9 rows"), std::string::npos)
        << what;
    EXPECT_NE(what.find("code 31 row 10; ' ' (the space) row 10; '!' row 10; '\"' row 10"),
              std::string::npos)
        << what;
    write(pack / "fonts/body.json", font_measures(126, 4, 9, 3, false));
    what = font_problem(pack);
    EXPECT_NE(what.find("'~' row 10; code 127 row 10; code 128 row 10; code 129 row 10"),
              std::string::npos)
        << what;
}

TEST(pack_tool, the_example_packs_and_the_long_ebb_pack_have_no_glyph_cut) {
    for (const char* dir :
         {"packs/examples/small-trade", "packs/examples/small-flight", "packs/examples/small-rooms",
          "packs/examples/small-outpost", "games/long_ebb"}) {
        auto found = check_pack(source / dir);
        // (Long Ebb's tools' and tests' own tables lie where no run reads them: the folder
        // judgement warns of them, and of the costumes only a room's script names.)
        std::erase_if(found, [](const problem& p) {
            return p.warning &&
                   (p.file == "content/ships.json" || p.file == "content/stations.json" ||
                    p.file == "words/screens.json" || p.file == "sprites/bridge_pilot_2.json" ||
                    p.file == "sprites/bridge_pilot_3.json" ||
                    p.file == "sprites/automaton_porter_loaded.json");
        });
        EXPECT_TRUE(found.empty()) << dir << "\n" << all_of(found);
    }
}

TEST(pack_tool, a_body_font_of_one_font_fails_as_the_game_would_refuse_it) {
    const auto pack = copy_of_pack("one_font");
    write(
        pack / "fonts/body.json",
        R"([{"atlas": "body.png", "first_char": 32, "glyphs": 95, "cell_width": 8, "cell_height": 12, "height": 9, "descender": 3, "spacing": 1, "fixed_width": 7}])");
    const auto found = check_pack(pack);
    EXPECT_TRUE(has_problem(found, "fonts/body.json", "(file)", "must list two fonts"))
        << all_of(found);
}

TEST(pack_tool, a_pack_without_the_body_font_or_a_cluster_fails) {
    const auto pack = copy_of_pack("bare");
    fs::remove(pack / "fonts/body.json");
    fs::remove(pack / "clusters/1.json");
    const auto found = check_pack(pack);
    EXPECT_TRUE(has_problem(found, "fonts/body.json", "(file)", "no 'body' font")) << all_of(found);
    EXPECT_TRUE(has_problem(found, "clusters/1.json", "(file)", "no cluster")) << all_of(found);
}

TEST(pack_tool, a_line_that_starts_a_game_in_a_cluster_the_pack_lacks_fails) {
    const auto pack = copy_of_pack("no_cluster");
    edit(pack / "menus.json", "\"cluster\": 1", "\"cluster\": 7");
    const auto found = check_pack(pack);
    EXPECT_TRUE(has_problem(found, "menus.json", "page 'main_menu', choice 1", "cluster 7"))
        << all_of(found);
}

TEST(pack_tool, a_species_the_pack_does_not_list_fails) {
    const auto pack = copy_of_pack("no_species");
    write(pack / "content/world_names.json", R"({"symbols": [0, 1]})");
    edit(pack / "clusters/1.json", "\"kind\": \"home\"", "\"kind\": \"home\", \"species\": 5");
    const auto found = check_pack(pack);
    EXPECT_TRUE(has_problem(found, "clusters/1.json", "system 0", "species 5")) << all_of(found);
    // (Alpha, Beta and Gamma name species 1, and the list has it.)
    EXPECT_FALSE(has_problem(found, "clusters/1.json", "system 2", "")) << all_of(found);
}

TEST(pack_tool,
     a_pack_whose_list_of_items_cannot_be_read_has_no_trading_page_judged_by_the_originals) {
    const auto pack = copy_of_pack("no_items");
    write(pack / "rules/items.json",
          R"({"items": [{"id": "a"}]})");     // (a list of one item, and no more)
    write(pack / "layouts/trade.json", "{}"); // (wrong for a page of any list)
    const auto found = check_pack(pack);
    // The list that cannot be read is told, and the page is not judged by the originals' 23 items.
    EXPECT_TRUE(has_problem(found, "(pack)", "", "items.json") ||
                has_problem(found, "rules/items.json", "", ""))
        << all_of(found);
    // (The folder judgement warns that `{}` could be any of many layouts; nothing more is told.)
    EXPECT_FALSE(std::ranges::any_of(found, [](const problem& p) {
        return p.file == "layouts/trade.json" && !p.warning;
    })) << all_of(found);
}

TEST(pack_tool, a_sound_the_pack_does_not_have_fails) {
    const auto pack = copy_of_pack("no_sound");
    write(pack / "cues.json",
          R"({"cues": {"effect.menu.move": {"sources": [{"recording": "audio/move.wav"}]}}})");
    edit(pack / "sequences/title.json", "{\"clear\": 0},",
         "{\"clear\": 0}, {\"sound\": \"music.title\"},");
    const auto found = check_pack(pack);
    EXPECT_TRUE(has_problem(found, "cues.json", "effect.menu.move", "audio/move.wav"))
        << all_of(found);
    EXPECT_TRUE(has_problem(found, "sequences/title.json", "step 2", "'music.title' is not a cue"))
        << all_of(found);
}

TEST(pack_tool, text_wider_than_its_place_fails) {
    const auto pack = copy_of_pack("too_wide");
    // (The body font is 7 units to a letter and the menu's lines are 80 across.)
    edit(pack / "menus.json", "\"label\": \"New game\"", "\"label\": \"A new game to play now\"");
    edit(pack / "sequences/credits.json", "\"MADE FOR THE TESTS\", \"x\": 320",
         "\"MADE FOR THE TESTS\", \"x\": 20");
    const auto found = check_pack(pack);
    EXPECT_TRUE(
        has_problem(found, "menus.json", "page 'main_menu', choice 1", "A new game to play now"))
        << all_of(found);
    EXPECT_TRUE(has_problem(found, "sequences/credits.json", "step 2", "stand out of the page"))
        << all_of(found);
    // (The labels that fit are not told of.)
    EXPECT_FALSE(has_problem(found, "menus.json", "choice 4", "")) << all_of(found);
}

TEST(pack_tool, conversation_graphs_are_followed_from_their_start) {
    const auto pack = copy_of_pack("graphs");
    put_fixture(pack, "graph_ok.json", "dialog/ok.json");
    EXPECT_TRUE(check_pack(pack).empty()) << all_of(check_pack(pack));

    put_fixture(pack, "graph_orphan.json", "dialog/orphan.json");
    put_fixture(pack, "graph_no_target.json", "dialog/no_target.json");
    put_fixture(pack, "graph_missing_node.json", "dialog/missing.json");
    put_fixture(pack, "conversation_orphan.json", "dialog/states.json");
    const auto found = check_pack(pack);
    EXPECT_TRUE(has_problem(found, "dialog/orphan.json", "node 'forgotten'", "cannot be reached"))
        << all_of(found);
    EXPECT_TRUE(has_problem(found, "dialog/no_target.json", "node 'greet', choice 1", "no target"))
        << all_of(found);
    EXPECT_TRUE(has_problem(found, "dialog/missing.json", "", "missing node 'gone'"))
        << all_of(found);
    EXPECT_TRUE(has_problem(found, "dialog/states.json", "state 'lost'", "cannot be reached"))
        << all_of(found);
    EXPECT_FALSE(has_problem(found, "dialog/ok.json", "", "")) << all_of(found);
    EXPECT_FALSE(has_problem(found, "dialog/states.json", "state 'greet'", "")) << all_of(found);
}

TEST(pack_tool, a_variable_used_as_text_is_not_used_as_a_number_anywhere) {
    const auto pack = copy_of_pack("text_variables");
    // One conversation sets and tests text; the other copies it, and uses it as a number.
    write(pack / "dialog/words.json", R"({"bin": "words/a.json",
      "start": [{"when": [{"var": "story.rival", "op": "==", "value": "Corvane"}], "state": "a"},
                {"state": "b"}],
      "states": {"a": {"node": 0, "continue": "$end"},
                 "b": {"node": 1, "continue": "$end",
                       "on_enter": [{"var": "story.rival", "set": "Corvane"},
                                    {"var": "story.echo", "copy": "story.rival"},
                                    {"var": "story.n", "set": 2}]}}})");
    EXPECT_TRUE(check_pack(pack).empty()) << all_of(check_pack(pack));
    write(pack / "dialog/numbers.json", R"({"bin": "words/a.json",
      "start": [{"when": [{"var": "story.rival", "op": ">=", "value": 1}], "state": "a"},
                {"state": "b"}],
      "states": {"a": {"node": 0, "continue": "$end",
                       "on_enter": [{"var": "story.echo", "add": 1},
                                    {"var": "story.n2", "copy": "story.rival"},
                                    {"var": "story.n", "copy": "story.rival"}]},
                 "b": {"node": 1, "node_var": "story.rival", "continue": "$end"}}})");
    const auto found = check_pack(pack);
    EXPECT_TRUE(has_problem(found, "dialog/numbers.json", "a start rule",
                            "'story.rival' holds text (dialog/words.json a start rule: a "
                            "condition compares it with a text), and here a condition compares "
                            "it with a number"))
        << all_of(found);
    EXPECT_TRUE(has_problem(found, "dialog/numbers.json", "state 'b'", "'story.rival' holds text"))
        << all_of(found);
    // (A copy between a text and a number is told at the copy, naming where each was found.)
    EXPECT_TRUE(has_problem(found, "dialog/words.json", "state 'b'",
                            "copies 'story.rival', which holds text (dialog/words.json a start "
                            "rule: a condition compares it with a text), to 'story.echo', which "
                            "holds a number (dialog/numbers.json state 'a': an effect adds to it)"))
        << all_of(found);
    // A variable the program keeps compared with a text is told; one set to a text is refused by
    // the reader (it cannot hold text), as is a condition of 'other' and a text 'value'.
    write(pack / "dialog/kept.json", R"({"bin": "words/a.json",
      "start": [{"when": [{"var": "system.3.visited", "op": "==", "value": "yes"},
                          {"var": "score.total", "op": "!=", "value": "x"},
                          {"var": "chart.selected", "op": "==", "value": "x"},
                          {"var": "status.congratulated", "op": "==", "value": "x"}],
                 "state": "a"}],
      "states": {"a": {"node": 0, "continue": "$end"}}})");
    write(pack / "dialog/set_kept.json", R"({"bin": "words/a.json", "start": [{"state": "a"}],
      "states": {"a": {"node": 0, "continue": "$end",
                       "on_enter": [{"var": "species.2.met", "set": "yes"}]}}})");
    write(pack / "dialog/other.json", R"({"bin": "words/a.json",
      "start": [{"when": [{"var": "story.a", "op": "==", "other": "story.b", "value": "x"}],
                 "state": "a"}],
      "states": {"a": {"node": 0, "continue": "$end"}}})");
    const auto kept = check_pack(pack);
    for (const char* name :
         {"system.3.visited", "score.total", "chart.selected", "status.congratulated"})
        EXPECT_TRUE(has_problem(kept, "dialog/kept.json", "a start rule",
                                "'" + std::string(name) +
                                    "' holds a number (the program keeps it as a number), and "
                                    "here a condition compares it with a text"))
            << name << "\n"
            << all_of(kept);
    EXPECT_TRUE(has_problem(kept, "dialog/set_kept.json", "",
                            "'species.2.met' is a variable the program keeps as a whole number: "
                            "it cannot be set to a text"))
        << all_of(kept);
    EXPECT_TRUE(has_problem(kept, "dialog/other.json", "",
                            "'story.a' is compared with 'other' and with a text 'value'"))
        << all_of(kept);
    fs::remove(pack / "dialog/kept.json");
    fs::remove(pack / "dialog/set_kept.json");
    fs::remove(pack / "dialog/other.json");
    EXPECT_TRUE(has_problem(found, "dialog/numbers.json", "state 'a'",
                            "copies 'story.rival', which holds text"))
        << all_of(found);
    // (story.n2 takes the kind of what it is copied from, and is told nothing.)
    EXPECT_FALSE(has_problem(found, "", "", "story.n2")) << all_of(found);
    // A text compared by its order is refused by the reader, naming the variable.
    write(pack / "dialog/numbers.json", R"({"bin": "words/a.json",
      "start": [{"when": [{"var": "story.rival", "op": "<", "value": "D"}], "state": "a"}],
      "states": {"a": {"node": 0, "continue": "$end"}}})");
    EXPECT_TRUE(has_problem(check_pack(pack), "dialog/numbers.json", "",
                            "a text is compared only with == or !="))
        << all_of(check_pack(pack));
}

TEST(pack_tool, what_a_state_that_ends_the_talk_cannot_do_is_a_warning) {
    const auto pack = starspeed::test_files::temp_root() / "end_states";
    fs::remove_all(pack);
    fs::copy(source / "packs/examples/small-trade", pack, fs::copy_options::recursive);
    const auto with = [&](const std::string& file, const std::string& end,
                          const std::string& choice = "{}", const std::string& rules = "[]") {
        write(pack / "dialog" / file, R"({"bin": "words/quayfolk.json", "on_end": )" + rules + R"(,
          "start": [{"state": "a"}],
          "states": {"a": {"node": 0, "choices": [)" +
                                          choice + R"(, {"target": "over"}]},
                     "over": {"end": true, )" +
                                          end + "}}}");
        return check_pack(pack);
    };
    const std::string talk = "dialog/quayfolk.json", over = "state 'over'";
    // What it does as it is entered is done: nothing is said of it.
    auto found = with("quayfolk.json", R"("on_enter": [{"var": "story.n", "set": 1}],
        "actions": ["scene3d_after:x", "room_state:y=1", "trade"])",
                      R"({"target": "$end", "actions": ["trade"]})");
    EXPECT_FALSE(has_warning(found, talk, over, "")) << all_of(found);
    // What is never used, a page another takes the place of, and the page of the choice before it.
    found = with("quayfolk.json",
                 R"("node": 1, "choices": [{"target": "$end", "actions": ["trade"]}])");
    EXPECT_TRUE(has_warning(found, talk, over, "its 'node', 'choices' is never used"))
        << all_of(found);
    found = with("quayfolk.json", R"("actions": ["trade", "signal_colony_ship"])");
    EXPECT_TRUE(has_warning(found, talk, over,
                            "its action 'trade' opens nothing, because 'signal_colony_ship'"))
        << all_of(found);
    found = with("quayfolk.json", R"("actions": ["trade"])",
                 R"({"target": "over", "actions": ["signal_colony_ship"]})");
    EXPECT_TRUE(
        has_warning(found, talk, over,
                    "opens in place of 'signal_colony_ship', which a choice of the state 'a'"))
        << all_of(found);
    found = with("quayfolk.json", R"("actions": ["trade"])", "{}",
                 R"([{"actions": ["signal_colony_ship"]}])");
    EXPECT_TRUE(
        has_warning(found, talk, over, "because a rule of 'on_end' runs 'signal_colony_ship'"))
        << all_of(found);
    found = with("quayfolk.json", R"("actions": ["trade"])", "{}",
                 R"([{"when": [{"var": "story.n", "op": "==", "value": 1}],
                      "actions": ["signal_colony_ship"]}])");
    EXPECT_TRUE(has_warning(found, talk, over, "where the conditions of a rule of 'on_end' hold"))
        << all_of(found);
    // A conversation of a name opens no trade page.
    auto list = nlohmann::json::parse(text_of(pack / "dialog/conversations.json"));
    list.push_back({{"name", "keeper"}, {"graph", "keeper"}, {"bin", "words/quayfolk.json"}});
    write(pack / "dialog/conversations.json", list.dump());
    found = with("keeper.json", R"("actions": ["trade"])");
    EXPECT_TRUE(has_warning(found, "dialog/keeper.json", over,
                            "opens no trade page: the conversation belongs to the name 'keeper'"))
        << all_of(found);
}

TEST(pack_tool, an_index_of_conversations_names_conversations_that_are_there) {
    const auto pack = copy_of_pack("conversation_index");
    put_fixture(pack, "graph_ok.json", "dialog/ok.json");
    write(pack / "dialog/index.json",
          R"([{"cluster": 1, "species": 2, "graph": "ok", "bin": "words/ok.json"}])");
    EXPECT_TRUE(check_pack(pack).empty()) << all_of(check_pack(pack));
    write(pack / "dialog/index.json", R"([{"graph": "gone"}, {"species": 2}, 7, {"graph": "ok"}])");
    const auto found = check_pack(pack);
    EXPECT_TRUE(has_problem(found, "dialog/index.json", "entry 0", "dialog/gone.json"))
        << all_of(found);
    EXPECT_TRUE(has_problem(found, "dialog/index.json", "entry 1", "'graph'")) << all_of(found);
    EXPECT_TRUE(has_problem(found, "dialog/index.json", "entry 2", "not an object"))
        << all_of(found);
    EXPECT_FALSE(has_problem(found, "dialog/index.json", "entry 3", "")) << all_of(found);
}

TEST(pack_tool, a_file_that_is_a_git_lfs_pointer_fails_as_one) {
    const auto pack = copy_of_pack("lfs");
    {
        // (The pointer is written here: a pointer-shaped file in the tree would make the host of
        // the repository look for the file it stands for.)
        std::ofstream out(pack / "pictures/title.png", std::ios::binary | std::ios::trunc);
        out << "version https://git-lfs.github.com/spec/v1\n"
            << "oid sha256:" << std::string(64, 'a') << "\nsize 12345\n";
    }
    const auto found = check_pack(pack);
    EXPECT_TRUE(has_problem(found, "pictures/title.png", "(file)", "LFS pointer, not the file"))
        << all_of(found);
    // (Only that is told of the file, not what the pointer's text is as a picture.)
    EXPECT_EQ(std::ranges::count_if(
                  found, [](const problem& p) { return p.file == "pictures/title.png"; }),
              1)
        << all_of(found);
}

namespace {

/// The ledger of `pack`: every file with its real hash, in the licence and from the generator
/// given.
std::string ledger_for(const fs::path& pack, const std::string& licence,
                       const std::string& generator,
                       const std::string& allowed = "\"CC0-1.0\", \"OFL-1.1\"") {
    std::string out = "[ledger]\nversion = 1\nallowed = [" + allowed + "]\n";
    std::vector<fs::path> files;
    for (const auto& e : fs::recursive_directory_iterator(pack))
        if (e.is_regular_file())
            files.push_back(fs::relative(e.path(), pack));
    std::ranges::sort(files);
    for (const auto& f : files) {
        const std::string data = text_of(pack / f);
        const std::vector<std::uint8_t> bytes(data.begin(), data.end());
        out += "\n[[file]]\npath = \"" + f.generic_string() + "\"\nsha256 = \"" +
               starspeed::core::sha256_hex(bytes) + "\"\nlicence = \"" + licence +
               "\"\ngenerator = \"" + generator + "\"\n";
    }
    return out;
}

} // namespace

TEST(pack_tool, a_ledger_that_lists_every_file_with_its_hash_passes) {
    const auto pack = copy_of_pack("ledger_ok");
    const auto ledger = starspeed::test_files::temp_root() / "ledger_ok.toml";
    write(ledger, ledger_for(pack, "CC0-1.0", "by hand"));
    const auto found = check_provenance(pack, ledger);
    EXPECT_TRUE(found.empty()) << all_of(found);
    // (The ledger may lie in the pack and is not a file it must list.)
    write(pack / "ledger.toml", text_of(ledger));
    EXPECT_TRUE(check_provenance(pack, pack / "ledger.toml").empty());
}

TEST(pack_tool, a_ledger_fails_a_wrong_hash_an_unlisted_file_and_a_listed_file_that_is_missing) {
    const auto pack = copy_of_pack("ledger_files");
    const auto ledger = starspeed::test_files::temp_root() / "ledger_files.toml";
    write(ledger, ledger_for(pack, "CC0-1.0", "by hand"));
    write(pack / "menus.json", "{}"); // changed after the ledger was made
    write(pack / "extra.txt", "not listed");
    fs::remove(pack / "pictures/title.png");
    const auto found = check_provenance(pack, ledger);
    EXPECT_TRUE(has_problem(found, "menus.json", "sha256", "the ledger says")) << all_of(found);
    EXPECT_TRUE(has_problem(found, "extra.txt", "(file)", "not listed")) << all_of(found);
    EXPECT_TRUE(has_problem(found, "pictures/title.png", "(file)", "not there")) << all_of(found);
    EXPECT_FALSE(has_problem(found, "game.toml", "", "")) << all_of(found);
}

TEST(pack_tool, a_ledger_fails_a_licence_it_does_not_allow_and_an_empty_generator) {
    const auto pack = copy_of_pack("ledger_licence");
    const auto ledger = starspeed::test_files::temp_root() / "ledger_licence.toml";
    write(ledger, ledger_for(pack, "CC0-1.0", "by hand", "\"CC0-1.0\""));
    edit(ledger, "licence = \"CC0-1.0\"\ngenerator = \"by hand\"",
         "licence = \"GPL-3.0-only\"\ngenerator = \"\"");
    const auto found = check_provenance(pack, ledger);
    // (The first file of the sorted list, by its name.)
    EXPECT_TRUE(
        has_problem(found, "README", "licence", "'GPL-3.0-only' is not one of the licences"))
        << all_of(found);
    EXPECT_TRUE(has_problem(found, "README", "generator", "says nothing")) << all_of(found);
    EXPECT_EQ(found.size(), 2u) << all_of(found);
}

TEST(pack_tool, a_ledger_of_the_wrong_form_is_refused_naming_the_place) {
    const auto pack = copy_of_pack("ledger_form");
    const auto ledger = starspeed::test_files::temp_root() / "ledger_form.toml";
    write(ledger,
          "[ledger]\nversion = 2\nallowed = []\nextra = 1\n\n[[file]]\npath = "
          "\"../x\"\n\n[[file]]\npath = "
          "\"game.toml\"\nsha256 = \"abc\"\nlicence = \"CC0-1.0\"\ngenerator = \"x\"\nfrom = 1\n");
    const auto found = check_provenance(pack, ledger);
    const std::string name = ledger.generic_string();
    EXPECT_TRUE(has_problem(found, name, "[ledger] version", "must be 1")) << all_of(found);
    EXPECT_TRUE(has_problem(found, name, "[ledger]", "'extra'")) << all_of(found);
    EXPECT_TRUE(has_problem(found, name, "[[file]] 1 path", "inside the pack")) << all_of(found);
    EXPECT_TRUE(has_problem(found, name, "[[file]] 2", "'from'")) << all_of(found);
    EXPECT_TRUE(has_problem(found, "game.toml", "sha256", "64 lower-case")) << all_of(found);
    // (An unreadable ledger, and text that is not TOML.)
    EXPECT_TRUE(has_problem(check_provenance(pack, ledger.parent_path() / "none.toml"),
                            (ledger.parent_path() / "none.toml").generic_string(), "(file)",
                            "cannot be read"));
    write(ledger, "[ledger\n");
    EXPECT_EQ(check_provenance(pack, ledger).size(), 1u);
}

TEST(pack_tool, the_exit_status_is_0_clean_1_for_problems_and_2_for_a_wrong_command_line) {
    const auto run_with = [](std::vector<std::string> args, std::string* out = nullptr) {
        std::ostringstream o, e;
        const int status = run(args, o, e);
        if (out)
            *out = o.str();
        return status;
    };
    const std::string good = (source / "tests/fixtures/pack").string();
    std::string out;
    EXPECT_EQ(run_with({"check", good}, &out), 0);
    EXPECT_TRUE(out.empty());

    const auto bad = copy_of_pack("exit_status");
    edit(bad / "game.toml", "api = 1", "api = 7");
    EXPECT_EQ(run_with({"check", bad.string()}, &out), 1);
    EXPECT_EQ(out.rfind("game.toml: ", 0), 0u) << out;
    EXPECT_EQ(run_with({"check", (bad / "nowhere").string()}), 1);

    const auto ledger = starspeed::test_files::temp_root() / "exit_ledger.toml";
    write(ledger, ledger_for(copy_of_pack("exit_ledger"), "CC0-1.0", "x"));
    EXPECT_EQ(run_with({"check", (starspeed::test_files::temp_root() / "exit_ledger").string(),
                        "--provenance", ledger.string()}),
              0);
    EXPECT_EQ(run_with({"check", good, "--provenance", ledger.string()}), 0); // (the same files)

    EXPECT_EQ(run_with({}), 2);
    EXPECT_EQ(run_with({"frobnicate"}), 2);
    EXPECT_EQ(run_with({"check"}), 2);
    EXPECT_EQ(run_with({"check", good, "--provenance"}), 2);
    EXPECT_EQ(run_with({"check", good, "--other"}), 2);
    EXPECT_EQ(run_with({"new"}), 2);

    const auto made = starspeed::test_files::temp_root() / "exit_new";
    fs::remove_all(made);
    EXPECT_EQ(run_with({"new", made.string()}), 0);
    EXPECT_EQ(run_with({"new", made.string()}), 1); // (it is not empty now)
}

#ifdef STARSPEED_LAUNCHER
namespace {

std::string quoted(const fs::path& p) {
    return "\"" + p.string() + "\"";
}

} // namespace

TEST(pack_tool, a_new_pack_starts_in_the_launcher_and_draws_its_chart) {
    const fs::path work = starspeed::test_files::temp_root() / "launch";
    fs::remove_all(work);
    fs::create_directories(work);
    ASSERT_TRUE(scaffold_pack(work / "game"));
    const auto launch = [&](const char* picture) {
        const std::string command =
            quoted(STARSPEED_LAUNCHER) + " --data " + quoted(work / "game") + " --save-dir " +
            quoted(work / "saves") + " --settings " + quoted(work / "no_settings.toml") +
            " --seed 3 --keys key:return --shot " + quoted(work / picture);
        return run_program(command, work / "out.txt");
    };
    ASSERT_EQ(launch("a.png"), 0) << printed_text(work / "out.txt");
    ASSERT_EQ(launch("b.png"), 0);
    EXPECT_TRUE(fs::is_regular_file(work / "a.png"));
    EXPECT_EQ(text_of(work / "a.png"), text_of(work / "b.png"));
}

TEST(pack_tool, a_pack_of_data_files_alone_plays_in_the_launcher_and_a_bad_file_stops_it) {
    const fs::path work = starspeed::test_files::temp_root() / "launch_own_data";
    fs::remove_all(work);
    fs::create_directories(work);
    const auto play = [&](const fs::path& pack) {
        const std::string command = quoted(STARSPEED_LAUNCHER) + " --data " + quoted(pack) +
                                    " --save-dir " + quoted(work / "saves") + " --settings " +
                                    quoted(work / "no_settings.toml") + " --no-sound --replay " +
                                    quoted(source / "tests/fixtures/own_data_trade.input");
        return run_program(command, work / "out.txt");
    };
    // (The nearest system is Brine, the sedge's: the trade page opens there.)
    ASSERT_EQ(play(source / "tests/fixtures/own_data_pack"), 0) << printed_text(work / "out.txt");
    EXPECT_NE(printed_text(work / "out.txt").find("screen trade"), std::string::npos)
        << printed_text(work / "out.txt");
    // A price for an item the pack lacks stops the launcher, naming the file and the item.
    const fs::path broken = work / "broken";
    fs::copy(source / "tests/fixtures/own_data_pack", broken, fs::copy_options::recursive);
    edit(broken / "prices.json", "\"kelp\": 7", "\"pepper\": 7");
    EXPECT_NE(play(broken), 0);
    const auto said = printed_text(work / "out.txt");
    EXPECT_NE(said.find("prices.json"), std::string::npos) << said;
    EXPECT_NE(said.find("pepper"), std::string::npos) << said;
}
#endif

// A pack that brings its own species, clusters, who is met, prices and rules as files.

namespace {

fs::path copy_of_own_data_pack(const std::string& name) {
    const fs::path to = starspeed::test_files::temp_root() / name;
    fs::remove_all(to);
    fs::copy(source / "tests/fixtures/own_data_pack", to, fs::copy_options::recursive);
    return to;
}

} // namespace

TEST(pack_tool, a_pack_that_brings_its_own_data_files_passes) {
    const auto found = check_pack(source / "tests/fixtures/own_data_pack");
    EXPECT_TRUE(found.empty()) << all_of(found);
}

TEST(pack_tool, a_price_for_an_item_the_pack_does_not_have_fails_naming_the_file_and_the_item) {
    const auto pack = copy_of_own_data_pack("own_data_unknown_item");
    edit(pack / "prices.json", "\"kelp\": 7", "\"pepper\": 7");
    const auto found = check_pack(pack);
    EXPECT_TRUE(has_problem(found, "prices.json", "", "pepper")) << all_of(found);
}

TEST(pack_tool, a_species_file_with_a_key_it_does_not_know_fails_naming_the_file_and_the_key) {
    const auto pack = copy_of_own_data_pack("own_data_bad_species");
    edit(pack / "species.json", "\"hailable\": true", "\"hailing\": true");
    const auto found = check_pack(pack);
    EXPECT_TRUE(has_problem(found, "species.json", "", "hailing")) << all_of(found);
}

TEST(pack_tool, a_talk_price_table_with_a_bad_name_fails_naming_the_file) {
    const auto pack = copy_of_own_data_pack("own_data_bad_table");
    edit(pack / "talk_prices.json", "sedge_cache", "Sedge Cache");
    const auto found = check_pack(pack);
    EXPECT_TRUE(has_problem(found, "talk_prices.json", "", "Sedge Cache")) << all_of(found);
}

TEST(pack_tool, a_game_json_rule_the_program_lacks_fails_naming_the_file_and_the_rule) {
    const auto pack = copy_of_own_data_pack("own_data_bad_rule");
    edit(pack / "game.json", "journeys_must_be_paid", "journeys_are_free");
    const auto found = check_pack(pack);
    EXPECT_TRUE(has_problem(found, "game.json", "", "journeys_are_free")) << all_of(found);
}

TEST(pack_tool, a_system_of_a_species_the_pack_does_not_have_fails_naming_the_cluster) {
    const auto pack = copy_of_own_data_pack("own_data_unknown_species");
    edit(pack / "clusters/1.json", "\"species\": 3", "\"species\": 5");
    const auto found = check_pack(pack);
    EXPECT_TRUE(has_problem(found, "clusters/1.json", "system 2 ('Cairn')", "species 5"))
        << all_of(found);
}

TEST(pack_tool, a_price_row_for_a_species_the_pack_does_not_have_fails_naming_the_species) {
    const auto pack = copy_of_own_data_pack("own_data_price_of_nobody");
    edit(pack / "prices.json", "\"thorn\"", "\"thistle\"");
    const auto found = check_pack(pack);
    EXPECT_NE(all_of(found).find("thistle"), std::string::npos) << all_of(found);
}

TEST(pack_tool, a_pack_without_those_files_is_judged_as_before) {
    const auto pack = copy_of_own_data_pack("own_data_none");
    for (const char* file : {"species.json", "clusters.json", "encounters.json", "prices.json",
                             "talk_prices.json", "game.json"})
        fs::remove(pack / file);
    const auto found = check_pack(pack);
    EXPECT_TRUE(found.empty()) << all_of(found);
}

// Screens the game has but cannot make from what the pack gives, and the data of bundled mods.

namespace {

/// Puts a file of `tests/fixtures/pack_check` in `pack` at `path`, as it is.
void put_fixture_file(const fs::path& pack, const std::string& fixture, const std::string& path) {
    fs::create_directories((pack / path).parent_path());
    fs::copy_file(source / "tests/fixtures/pack_check" / fixture, pack / path,
                  fs::copy_options::overwrite_existing);
}

/// The own-data pack with the ending listed among its subsystems.
fs::path own_data_pack_with_ending(const std::string& name) {
    const auto pack = copy_of_own_data_pack(name);
    edit(pack / "game.toml", "\"talks\"]", "\"talks\", \"ending\"]");
    return pack;
}

} // namespace

TEST(pack_tool, an_ending_layout_without_its_scene_fails_naming_the_scene) {
    const auto pack = own_data_pack_with_ending("screens_ending_no_scene");
    put_fixture_file(pack, "ending_layout.json", "layouts/ending.json");
    put_fixture_file(pack, "small_picture.png", "pictures/ending.png");
    const auto found = check_pack(pack);
    EXPECT_TRUE(
        has_problem(found, "layouts/ending.json", "screen 'ending'", "scenes/2d/ending.json"))
        << all_of(found);
}

TEST(pack_tool, a_listed_ending_with_none_of_its_files_fails_naming_them) {
    const auto pack = own_data_pack_with_ending("screens_ending_none");
    const auto found = check_pack(pack);
    EXPECT_TRUE(has_problem(found, "game.toml", "screen 'ending'", "layouts/ending.json"))
        << all_of(found);
    EXPECT_TRUE(has_problem(found, "game.toml", "screen 'ending'",
                            "leave 'ending' out of 'subsystems'"))
        << all_of(found);
}

TEST(pack_tool, an_ending_that_is_not_listed_needs_none_of_its_files) {
    // (The own-data pack lists its subsystems and leaves the ending out.)
    const auto found = check_pack(copy_of_own_data_pack("screens_ending_left_out"));
    EXPECT_TRUE(found.empty()) << all_of(found);
}

TEST(pack_tool, a_talk_layout_without_its_font_fails_naming_the_font) {
    const auto pack = copy_of_own_data_pack("screens_talk_no_font");
    put_fixture_file(pack, "talk_layout.json", "layouts/talk.json");
    put_fixture_file(pack, "small_picture.png", "pictures/talk_buttons.png");
    const auto found = check_pack(pack);
    EXPECT_TRUE(has_problem(found, "layouts/talk.json", "screen 'talk'", "fonts/talk.json"))
        << all_of(found);
}

TEST(pack_tool, a_bundled_mod_that_adds_a_species_fails_naming_the_mods_file) {
    const auto pack = copy_of_own_data_pack("screens_mod_species");
    edit(pack / "game.toml", "api = 1\n", "api = 1\nmods = [\"mods/extra\"]\n");
    write(pack / "mods/extra/mod.toml",
          "id = \"extra\"\nname = \"Extra\"\nversion = \"1.0.0\"\nkind = \"data\"\napi = 1\n"
          "experimental = true\n");
    write(pack / "mods/extra/species.json",
          "{\"species\": [{\"number\": 9, \"name\": \"ninth\"}]}\n");
    const auto found = check_pack(pack);
    EXPECT_TRUE(has_problem(found, "mods/extra/species.json", "", "species 9")) << all_of(found);
}

// Messages that say where and what to do.

namespace {

/// The own-data pack with `[program] conversations = "conversations"` in its manifest and no
/// `dialog/` folder.
fs::path pack_naming_a_conversations_file(const std::string& name) {
    const auto pack = copy_of_own_data_pack(name);
    write(pack / "game.toml",
          text_of(pack / "game.toml") + "[program]\nconversations = \"conversations\"\n");
    return pack;
}

#ifdef STARSPEED_LAUNCHER
/// The launcher's exit status and what it says when it starts `pack`.
std::pair<int, std::string> launcher_says(const fs::path& pack, const std::string& name) {
    const fs::path work = starspeed::test_files::temp_root() / ("says_" + name);
    fs::remove_all(work);
    fs::create_directories(work);
    const std::string command = "\"" + std::string(STARSPEED_LAUNCHER) + "\" --data \"" +
                                pack.string() + "\" --save-dir \"" + (work / "saves").string() +
                                "\" --settings \"" + (work / "no_settings.toml").string() +
                                "\" --no-sound --seed 3 --keys key:return";
    const int status = run_program(command, work / "out.txt");
    return {status, printed_text(work / "out.txt")};
}
#endif

} // namespace

TEST(pack_tool, a_conversations_file_the_manifest_names_and_the_pack_lacks_fails_naming_it) {
    const auto pack = pack_naming_a_conversations_file("conversations_missing");
    const auto found = check_pack(pack);
    EXPECT_TRUE(has_problem(found, "dialog/conversations.json", "", "[program] conversations"))
        << all_of(found);
    EXPECT_FALSE(has_problem(found, "(pack)", "", "")) << all_of(found);
#ifdef STARSPEED_LAUNCHER
    const auto [status, said] = launcher_says(pack, "conversations_missing");
    EXPECT_NE(status, 0);
    EXPECT_NE(said.find("dialog/conversations.json: there is no such file"), std::string::npos)
        << said;
    EXPECT_NE(said.find("[program] conversations"), std::string::npos) << said;
#endif
}

TEST(pack_tool, a_conversations_file_that_is_not_a_list_fails_saying_what_it_is) {
    const auto pack = pack_naming_a_conversations_file("conversations_object");
    write(pack / "dialog/conversations.json", "{}");
    const auto found = check_pack(pack);
    EXPECT_TRUE(has_problem(found, "dialog/conversations.json", "", "must be a list"))
        << all_of(found);
    EXPECT_TRUE(has_problem(found, "dialog/conversations.json", "", "object")) << all_of(found);
#ifdef STARSPEED_LAUNCHER
    const auto [status, said] = launcher_says(pack, "conversations_object");
    EXPECT_NE(status, 0);
    EXPECT_NE(said.find("dialog/conversations.json: must be a list of conversations"),
              std::string::npos)
        << said;
    EXPECT_NE(said.find("it is an object"), std::string::npos) << said;
#endif
}

TEST(pack_tool, a_conversation_of_another_kind_than_an_object_fails_saying_which) {
#ifdef STARSPEED_LAUNCHER
    const auto pack = pack_naming_a_conversations_file("conversations_number");
    for (const auto& [text, words] :
         {std::pair{"[1]", "conversation 1 of the list must be an object"},
          std::pair{"[{\"species\": \"two\"}]",
                    "conversation 1 of the list must have a whole number as its 'species'"},
          std::pair{"[{\"species\": 2, \"graph\": 5}]",
                    "conversation 1 of the list must have text as its 'graph'"}}) {
        write(pack / "dialog/conversations.json", text);
        const auto [status, said] = launcher_says(pack, "conversations_number");
        EXPECT_NE(status, 0);
        EXPECT_NE(said.find(words), std::string::npos) << said;
    }
#endif
}

TEST(pack_tool, a_conversations_file_that_is_not_json_fails_saying_so) {
    const auto pack = pack_naming_a_conversations_file("conversations_text");
    write(pack / "dialog/conversations.json", "[{\"cluster\": 1,");
    const auto found = check_pack(pack);
    EXPECT_TRUE(has_problem(found, "dialog/conversations.json", "", "is not JSON"))
        << all_of(found);
#ifdef STARSPEED_LAUNCHER
    const auto [status, said] = launcher_says(pack, "conversations_text");
    EXPECT_NE(status, 0);
    EXPECT_NE(said.find("dialog/conversations.json: is not JSON"), std::string::npos) << said;
#endif
}

TEST(pack_tool, symbols_that_are_too_short_for_a_species_say_how_many_entries_it_needs) {
    const auto pack = copy_of_pack("symbols_short");
    write(pack / "content/world_names.json", R"({"symbols": [2]})");
    edit(pack / "clusters/1.json", "\"species\": 1, \"kind\": \"home\"",
         "\"species\": 2, \"kind\": \"home\"");
    const auto found = check_pack(pack);
    const auto it = std::ranges::find_if(found, [](const problem& p) {
        return p.file == "clusters/1.json" && p.place.find("system 0") != std::string::npos;
    });
    ASSERT_NE(it, found.end()) << all_of(found);
    EXPECT_NE(it->what.find("species 2 has no entry in 'symbols'"), std::string::npos) << it->what;
    EXPECT_NE(it->what.find("at least 3 entries"), std::string::npos) << it->what;
    EXPECT_NE(it->what.find("has 1"), std::string::npos) << it->what;
    EXPECT_NE(it->what.find("leave 'symbols' out"), std::string::npos) << it->what;
}

TEST(pack_tool, a_trade_layout_with_the_originals_counts_reports_every_list_at_once) {
    const auto pack = copy_of_own_data_pack("trade_counts");
    write(pack / "layouts/trade.json", text_of(source / "games/long_ebb/layouts/trade.json"));
    const auto found = check_pack(pack);
    const auto has_all = [&](const problem& p) {
        return p.file == "layouts/trade.json" &&
               p.what.find("items.pictures has 23") != std::string::npos &&
               p.what.find("words.items has 23") != std::string::npos &&
               p.what.find("words.about has 23") != std::string::npos &&
               p.what.find("3 items") != std::string::npos;
    };
    EXPECT_EQ(std::ranges::count_if(found, has_all), 1) << all_of(found);
}

// ---- A trading page of one page --------------------------------------------------------------

namespace {

/// A copy of the small-trade example whose trading page is of one page ("one_page"): no second
/// page, other table or values view, four buttons (the deal, the clear, the engine room and the
/// way out), a heading for each family of its items in the colour 224. `family` (if given) is
/// the name its "cargo" family goes by in rules/items.json.
fs::path trade_of_one_page(const std::string& name, const std::string& family = {},
                           const std::string& align = {}) {
    const fs::path to = starspeed::test_files::temp_root() / name;
    fs::remove_all(to);
    fs::copy(source / "packs/examples/small-trade", to, fs::copy_options::recursive);
    auto layout = nlohmann::json::parse(text_of(to / "layouts/trade.json"));
    if (!layout.contains("one_page")) {
        layout["one_page"] = true;
        for (const char* gone : {"tables", "values_view", "resources", "values"})
            layout.erase(gone);
        for (const char* gone : {"resource_title", "resource_buttons", "resource_count"})
            layout["words"].erase(gone);
        layout["words"]["buttons"] = {"Deal", "Clear", "", "Leave"};
        layout["page"]["buttons"].erase(layout["page"]["buttons"].begin() + 3);
        for (std::size_t i = 0; i < layout["page"]["buttons"].size(); ++i)
            layout["page"]["buttons"][i]["number"] = i;
        layout["colours"]["heading"] = 224;
    }
    if (!align.empty())
        layout["heading_align"] = align;
    write(to / "layouts/trade.json", layout.dump(1));
    if (!family.empty())
        edit_all(to / "rules/items.json", "\"cargo\"", "\"" + family + "\"");
    return to;
}

} // namespace

TEST(pack_tool, a_trading_page_of_one_page_passes_the_check) {
    const auto found = check_pack(trade_of_one_page("trade_one_page_good"));
    EXPECT_TRUE(found.empty()) << all_of(found);
}

TEST(pack_tool, a_heading_too_wide_for_a_row_of_a_trading_page_of_one_page_is_warned_of) {
    const auto found =
        check_pack(trade_of_one_page("trade_one_page_wide", "the_whole_cargo_of_the_two_moons"));
    EXPECT_TRUE(has_problem(found, "layouts/trade.json", "family 'the_whole_cargo_of_the_two_moons'",
                            "the heading 'THE WHOLE CARGO OF THE TWO MOONS' is "))
        << all_of(found);
    EXPECT_TRUE(has_problem(found, "layouts/trade.json", "family", "units wide, and a row of a list leaves"))
        << all_of(found);
    EXPECT_FALSE(has_errors(found)) << "a warning, the page is still made: " << all_of(found);
    // The family that fits (ship) is not told of.
    EXPECT_FALSE(has_problem(found, "layouts/trade.json", "family 'ship'", "heading")) << all_of(found);
    // A heading in the middle of the row has the whole row's width: the same name is too wide
    // there too, a shorter one fits (it would not fit from where an item's words start).
    const auto middle = check_pack(trade_of_one_page("trade_one_page_wide_centred",
                                                     "the_whole_cargo_of_the_two_moons", "centre"));
    EXPECT_TRUE(has_problem(middle, "layouts/trade.json", "family 'the_whole_cargo_of_the_two_moons'",
                            "(the row's width)"))
        << all_of(middle);
    const auto short_name = check_pack(trade_of_one_page("trade_one_page_short", "goods"));
    EXPECT_TRUE(short_name.empty()) << all_of(short_name);
}

TEST(pack_tool, a_heading_in_the_colour_of_the_ground_or_of_the_blinking_box_is_warned_of) {
    for (const char* colour : {"background", "panel", "mark", "mark_alternate"}) {
        const auto pack = trade_of_one_page(std::string("trade_one_page_heading_") + colour);
        auto layout = nlohmann::json::parse(text_of(pack / "layouts/trade.json"));
        layout["colours"]["heading"] = layout.at("colours").at(colour);
        write(pack / "layouts/trade.json", layout.dump(1));
        const auto found = check_pack(pack);
        EXPECT_TRUE(has_problem(found, "layouts/trade.json", "colours.heading",
                                std::string("colours.") + colour))
            << colour << ": " << all_of(found);
        EXPECT_FALSE(has_errors(found)) << all_of(found);
    }
}

TEST(pack_tool, a_one_table_with_fewer_places_than_the_rules_allow_is_warned_of) {
    const auto pack = trade_of_one_page("trade_one_page_few_places");
    write(pack / "rules/numbers.json",
          "{\"tank\": 200, \"component_places\": 4, \"resource_places\": 3}");
    const auto found = check_pack(pack);
    EXPECT_TRUE(has_problem(found, "layouts/trade.json", "page.offer", "the rules allow 7 on a side"))
        << all_of(found);
    EXPECT_TRUE(has_problem(found, "layouts/trade.json", "page.request", "the rules allow 7 on a side"))
        << all_of(found);
    // (A table as large as the rules' two together is not told of.)
    write(pack / "rules/numbers.json",
          "{\"tank\": 200, \"component_places\": 3, \"resource_places\": 3}");
    const auto fitting = check_pack(pack);
    EXPECT_TRUE(fitting.empty()) << all_of(fitting);
}

TEST(pack_tool, the_leave_word_of_a_trading_page_of_one_page_is_measured_against_its_button) {
    const auto pack = trade_of_one_page("trade_one_page_leave_word");
    auto layout = nlohmann::json::parse(text_of(pack / "layouts/trade.json"));
    layout["words"]["buttons"][3] = "Leave the quay for good and all";
    write(pack / "layouts/trade.json", layout.dump(1));
    const auto found = check_pack(pack);
    EXPECT_TRUE(has_problem(found, "layouts/trade.json", "words.buttons[3]", "Leave the quay"))
        << all_of(found);
    EXPECT_FALSE(has_errors(found)) << all_of(found);
}

// ---- The buttons a pack adds to the trading page --------------------------------------------

namespace {

/// A copy of the small-trade example (its own trade layout, a space of 640 by 360, no script) whose
/// layout also holds `buttons`, the text of a list of `extra_buttons`.
fs::path trade_with_buttons(const std::string& name, const std::string& buttons) {
    const fs::path to = starspeed::test_files::temp_root() / name;
    fs::remove_all(to);
    fs::copy(source / "packs/examples/small-trade", to, fs::copy_options::recursive);
    auto text = text_of(to / "layouts/trade.json");
    const auto end = text.rfind('}');
    text.insert(end, ", \"extra_buttons\": " + buttons + "\n");
    write(to / "layouts/trade.json", text);
    return to;
}

} // namespace

TEST(pack_tool, buttons_a_trade_layout_adds_that_lie_where_they_can_be_pressed_pass) {
    const auto pack = trade_with_buttons(
        "trade_buttons_good",
        R"([{"label": "CHART", "place": [540, 304], "target": "chart"},
            {"label": "WAGE", "place": [540, 330], "size": [62, 24], "target": "talk"}])");
    const auto found = check_pack(pack);
    EXPECT_TRUE(found.empty()) << all_of(found);
}

TEST(pack_tool, a_button_that_names_no_page_the_game_has_fails_naming_the_file_and_the_place) {
    const auto pack = trade_with_buttons(
        "trade_buttons_page", R"([{"label": "SHOP", "place": [540, 304], "target": "market"}])");
    const auto found = check_pack(pack);
    EXPECT_TRUE(has_problem(found, "layouts/trade.json", "extra_buttons[0].target",
                            "'market' is not a page a button can open"))
        << all_of(found);
}

TEST(pack_tool, a_button_without_words_fails_naming_the_file_and_the_place) {
    const auto pack = trade_with_buttons(
        "trade_buttons_label", R"([{"label": "", "place": [540, 304], "target": "chart"}])");
    EXPECT_TRUE(has_problem(check_pack(pack), "layouts/trade.json", "extra_buttons[0].label",
                            "must not be empty"));
    const auto missing = trade_with_buttons(
        "trade_buttons_nolabel", R"([{"place": [540, 304], "target": "chart"}])");
    EXPECT_TRUE(has_problem(check_pack(missing), "layouts/trade.json", "extra_buttons[0]",
                            "'label' is missing"));
}

TEST(pack_tool, a_button_outside_the_pages_space_is_an_error_with_its_size_and_place) {
    const auto pack = trade_with_buttons(
        "trade_buttons_out", R"([{"label": "CHART", "place": [620, 304], "target": "chart"}])");
    const auto found = check_pack(pack);
    EXPECT_TRUE(has_problem(found, "layouts/trade.json", "extra_buttons[0] ('CHART')",
                            "the button, 64 by 24 at 620,304, is not inside the page's space of 640 by 360"))
        << all_of(found);
    EXPECT_TRUE(has_errors(found));
}

TEST(pack_tool, a_button_over_a_click_area_of_the_page_or_over_another_button_is_an_error) {
    const auto pack = trade_with_buttons(
        "trade_buttons_overlap",
        R"([{"label": "ONE", "place": [140, 310], "target": "chart"},
            {"label": "TWO", "place": [560, 304], "target": "talk"},
            {"label": "THREE", "place": [580, 310], "target": "chart"}])");
    const auto found = check_pack(pack);
    EXPECT_TRUE(has_problem(found, "layouts/trade.json", "extra_buttons[0] ('ONE')",
                            "overlaps a click area of the page's own (button "))
        << all_of(found);
    EXPECT_TRUE(has_problem(found, "layouts/trade.json", "extra_buttons[2] ('THREE')",
                            "overlaps extra_buttons[1] ('TWO')"))
        << all_of(found);
    EXPECT_FALSE(has_problem(found, "layouts/trade.json", "extra_buttons[1]", "overlaps"))
        << all_of(found);
}

TEST(pack_tool, a_button_over_a_row_of_a_list_is_a_warning_naming_the_row_and_one_clear_of_them_is_not) {
    // (The page's buttons are tried before its rows, so a button over a row takes that row's clicks.)
    const auto pack = trade_with_buttons(
        "trade_buttons_over_rows",
        R"([{"label": "ONE", "place": [60, 70], "target": "chart"},
            {"label": "TWO", "place": [500, 100], "target": "talk"},
            {"label": "FREE", "place": [540, 330], "target": "chart"}])");
    const auto found = check_pack(pack);
    EXPECT_TRUE(has_warning(found, "layouts/trade.json", "extra_buttons[0] ('ONE')", "overlaps page.left_rows[0]"))
        << all_of(found);
    EXPECT_TRUE(has_warning(found, "layouts/trade.json", "extra_buttons[1] ('TWO')", "overlaps page.right_rows["))
        << all_of(found);
    EXPECT_FALSE(has_problem(found, "layouts/trade.json", "extra_buttons[2]", "overlaps")) << all_of(found);
    EXPECT_FALSE(has_warning(found, "layouts/trade.json", "extra_buttons[2]", "overlaps")) << all_of(found);
    EXPECT_FALSE(has_errors(found)) << all_of(found);
}

TEST(pack_tool, an_action_no_script_handles_is_a_warning_that_says_whether_there_is_a_script) {
    // small-trade with no script at all (its lamp wheel, the one room its script registers, taken
    // away).
    const auto bare = trade_with_buttons(
        "trade_buttons_action_bare",
        R"([{"label": "HAGGLE", "place": [540, 304], "target": {"action": "haggle"}}])");
    {
        auto manifest = text_of(bare / "game.toml");
        const auto at = manifest.find("script = \"scripts/wheel.lua\"\n");
        ASSERT_NE(at, std::string::npos);
        manifest.erase(at, std::string("script = \"scripts/wheel.lua\"\n").size());
        write(bare / "game.toml", manifest);
        auto talk = text_of(bare / "dialog/quayfolk.json");
        const std::string line =
            ",\n        {\"text\": 4, \"target\": \"hub\", \"actions\": [\"room:lamp_wheel\"]}";
        const auto in_talk = talk.find(line);
        ASSERT_NE(in_talk, std::string::npos);
        talk.erase(in_talk, line.size());
        write(bare / "dialog/quayfolk.json", talk);
        fs::remove_all(bare / "scripts");
        fs::remove_all(bare / "rooms");
    }
    const auto found = check_pack(bare);
    EXPECT_TRUE(has_warning(found, "layouts/trade.json", "extra_buttons[0] ('HAGGLE')",
                            "the pack has no Lua script"))
        << all_of(found);
    EXPECT_FALSE(has_errors(found)) << all_of(found);
    // A pack with a script that does not hear the action: the warning says what to write.
    const auto flying = starspeed::test_files::temp_root() / "trade_buttons_action_script";
    fs::remove_all(flying);
    fs::copy(source / "packs/examples/small-flight", flying, fs::copy_options::recursive);
    write(flying / "layouts/trade_buttons.json",
          R"({"extra_buttons": [{"label": "HAGGLE", "target": {"action": "haggle"}}]})");
    const auto without = check_pack(flying);
    EXPECT_TRUE(has_warning(without, "layouts/trade_buttons.json", "extra_buttons[0] ('HAGGLE')",
                            "no Lua file of the pack handles the action 'haggle'"))
        << all_of(without);
    EXPECT_FALSE(has_errors(without)) << all_of(without);
    // And one that does, in either kind of quotes: nothing is said.
    write(flying / "scripts/haggle.lua",
          "starspeed.on('trade_button', function(e)\n  if e.action == \"haggle\" then end\nend)\n");
    for (const auto& found_again : {check_pack(flying)})
        EXPECT_FALSE(std::ranges::any_of(found_again, [](const problem& p) {
            return p.file == "layouts/trade_buttons.json";
        })) << all_of(found_again);
}

TEST(pack_tool, buttons_for_the_default_page_are_read_and_a_layout_of_the_packs_own_leaves_them_unused) {
    const auto flying = starspeed::test_files::temp_root() / "trade_buttons_default";
    fs::remove_all(flying);
    fs::copy(source / "packs/examples/small-flight", flying, fs::copy_options::recursive);
    // A page and no place: it is the page's to lay out, so a place is refused.
    write(flying / "layouts/trade_buttons.json",
          R"({"extra_buttons": [{"label": "ROOM", "target": "engine_room", "place": [1, 2]}]})");
    EXPECT_TRUE(has_problem(check_pack(flying), "layouts/trade_buttons.json", "extra_buttons[0]",
                            "the default page puts these buttons in a row itself"));
    write(flying / "layouts/trade_buttons.json",
          R"({"extra_buttons": [{"label": "ROOM", "target": "engine_room"}]})");
    const auto good = check_pack(flying);
    EXPECT_TRUE(good.empty()) << all_of(good);
    // The same file beside the pack's own layout is not used: a warning.
    const auto own = trade_with_buttons("trade_buttons_unused", "[]");
    write(own / "layouts/trade_buttons.json",
          R"({"extra_buttons": [{"label": "CHART", "target": "chart"}]})");
    const auto found = check_pack(own);
    EXPECT_TRUE(has_warning(found, "layouts/trade_buttons.json", "(file)", "is not used"))
        << all_of(found);
}

namespace {

/// A copy of an example pack with no sequences, to give some.
fs::path copy_of_example(const std::string& example, const std::string& name) {
    const fs::path to = starspeed::test_files::temp_root() / name;
    fs::remove_all(to);
    fs::copy(source / "packs/examples" / example, to, fs::copy_options::recursive);
    fs::remove_all(to / "benchmarks");
    return to;
}

/// A sequence's file with the keys every one needs and `rest`.
std::string sequence(const std::string& title, const std::string& rest) {
    return R"({"format": 1, "title": ")" + title + R"(", "frames": 600, )" + rest +
           R"(, "expect": [{"tick": 1, "state": "0000000000000000"}]})";
}

} // namespace

TEST(pack_tool, benchmark_sequences_and_a_sets_list_that_are_right_pass) {
    const auto pack = copy_of_example("small-flight", "bench_ok");
    write(pack / "benchmarks/hail.json",
          sequence("Hail", R"("kind": "scene3d", "scene3d": "ashgate_hail", "answers": [1])"));
    write(pack / "benchmarks/fight.json",
          sequence("Fight",
                   R"("kind": "replay", "recording": "fight.input", "fight": {"species": 2})"));
    write(pack / "SET.json",
          R"({"format": 1, "set": "mine", "version": 1, "frozen": false, "files": {}})");
    const auto found = check_pack(pack);
    EXPECT_TRUE(found.empty()) << all_of(found);
}

TEST(pack_tool, a_benchmark_sequence_with_a_wrong_key_or_value_fails) {
    const auto pack = copy_of_example("small-flight", "bench_keys");
    write(pack / "benchmarks/unknown.json",
          sequence("A", R"("kind": "scene3d", "scene3d": "ashgate_hail", "colour": 1)"));
    write(pack / "benchmarks/missing.json", R"({"format": 1, "title": "B", "kind": "scene3d"})");
    write(pack / "benchmarks/range.json",
          sequence("C", R"("kind": "scene3d", "scene3d": "ashgate_hail", "seed": -1)"));
    write(pack / "benchmarks/other.json",
          sequence("D", R"("kind": "scene3d", "scene3d": "ashgate_hail", "entry": "a")"));
    const auto found = check_pack(pack);
    EXPECT_TRUE(has_problem(found, "benchmarks/unknown.json", "", "'colour'")) << all_of(found);
    EXPECT_TRUE(has_problem(found, "benchmarks/missing.json", "", "'frames' is needed"))
        << all_of(found);
    EXPECT_TRUE(has_problem(found, "benchmarks/range.json", "", "'seed'")) << all_of(found);
    EXPECT_TRUE(has_problem(found, "benchmarks/other.json", "", "no 'entry' in a sequence"))
        << all_of(found);
}

TEST(pack_tool, a_benchmark_sequence_of_a_scene_room_or_entry_that_is_not_there_fails) {
    const auto flying = copy_of_example("small-flight", "bench_scene");
    write(flying / "benchmarks/scene.json",
          sequence("A", R"("kind": "scene3d", "scene3d": "no_such_scene")"));
    auto found = check_pack(flying);
    EXPECT_TRUE(has_problem(found, "benchmarks/scene.json", "scene3d", "no_such_scene"))
        << all_of(found);

    const auto rooms = copy_of_example("small-rooms", "bench_room");
    write(rooms / "benchmarks/room.json",
          sequence("B", R"("kind": "room", "room": "no_such_room")"));
    write(rooms / "benchmarks/entry.json",
          sequence("C", R"("kind": "room", "room": "chandlery", "entry": "roof", "answers": [])"));
    write(
        rooms / "benchmarks/good.json",
        sequence("D", R"("kind": "room", "room": "chandlery", "entry": "street", "answers": [])"));
    found = check_pack(rooms);
    EXPECT_TRUE(has_problem(found, "benchmarks/room.json", "room", "no_such_room"))
        << all_of(found);
    EXPECT_TRUE(has_problem(found, "benchmarks/entry.json", "room", "entry 'roof'"))
        << all_of(found);
    EXPECT_EQ(found.size(), 2u) << all_of(found);
}

TEST(pack_tool, a_benchmark_sequence_that_cannot_be_run_as_written_is_told) {
    const auto rooms = copy_of_example("small-rooms", "bench_ask");
    write(rooms / "benchmarks/asks.json", sequence("A", R"("kind": "room", "room": "chandlery")"));
    write(rooms / "benchmarks/late.json",
          R"({"format": 1, "title": "B", "frames": 600, "kind": "room", "room": "chandlery",
              "answers": [], "expect": [{"tick": 90000, "triangles": 0}]})");
    auto found = check_pack(rooms);
    EXPECT_TRUE(has_problem(found, "benchmarks/asks.json", "answers", "can ask the player"))
        << all_of(found);
    EXPECT_TRUE(has_problem(found, "benchmarks/late.json", "expect[0].tick", "ends before it"))
        << all_of(found);

    // (A pack drawn in the original's colours is drawn at its own size alone.)
    const auto plain = copy_of_example("small-flight", "bench_plain");
    {
        std::ifstream in(plain / "game.toml", std::ios::binary);
        std::string text{std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
        const auto at = text.find("truecolour = true");
        ASSERT_NE(at, std::string::npos);
        write(plain / "game.toml", text.replace(at, 17, "truecolour = false"));
    }
    write(plain / "benchmarks/a.json", sequence("A", R"("kind": "scene3d", "scene3d": "x")"));
    found = check_pack(plain);
    EXPECT_TRUE(has_problem(found, "game.toml", "display.truecolour", "cannot be measured"))
        << all_of(found);
}

TEST(pack_tool, a_benchmark_recording_that_is_missing_unreadable_or_short_fails) {
    const auto pack = copy_of_example("small-flight", "bench_recording");
    write(pack / "recordings/bad.input", "starspeed-input 1\n5 jump\n");
    write(pack / "recordings/short.input", "starspeed-input 1\n699 end\n");
    write(pack / "recordings/enough.input", "starspeed-input 1\n700 end\n");
    const auto of = [&](const std::string& name) {
        write(pack / "benchmarks" / (name + ".json"),
              sequence(name, R"("kind": "replay", "recording": ")" + name + R"(.input")"));
    };
    for (const char* name : {"none", "bad", "short", "enough"})
        of(name);
    const auto found = check_pack(pack);
    EXPECT_TRUE(has_problem(found, "benchmarks/none.json", "recording", "has not"))
        << all_of(found);
    EXPECT_TRUE(has_problem(found, "recordings/bad.input", "", "")) << all_of(found);
    EXPECT_TRUE(has_problem(found, "benchmarks/short.json", "recording", "ends at tick 699"))
        << all_of(found);
    EXPECT_EQ(found.size(), 3u) << all_of(found);
}

TEST(pack_tool, a_benchmark_fight_against_a_species_the_game_has_not_fails) {
    const auto pack = copy_of_example("small-flight", "bench_species");
    write(
        pack / "benchmarks/fight.json",
        sequence("A", R"("kind": "replay", "recording": "fight.input", "fight": {"species": 9})"));
    const auto found = check_pack(pack);
    EXPECT_TRUE(has_problem(found, "benchmarks/fight.json", "fight.species", "species 9"))
        << all_of(found);
}

TEST(pack_tool, a_benchmark_sequence_that_cannot_be_judged_is_warned_of) {
    const auto pack = copy_of_example("small-flight", "bench_warnings");
    const std::string scene = R"("format": 1, "kind": "scene3d", "scene3d": "ashgate_hail")";
    write(pack / "benchmarks/a.json", "{" + scene + R"(, "title": "One", "frames": 599})");
    write(pack / "benchmarks/b.json",
          "{" + scene + R"(, "title": "One", "frames": 599, "scored": false})");
    const auto found = check_pack(pack);
    EXPECT_FALSE(has_errors(found)) << all_of(found);
    EXPECT_TRUE(has_problem(found, "benchmarks/a.json", "frames", "not scored")) << all_of(found);
    EXPECT_FALSE(has_problem(found, "benchmarks/b.json", "frames", "not scored")) << all_of(found);
    EXPECT_TRUE(has_problem(found, "benchmarks/a.json", "", "no 'expect'")) << all_of(found);
    EXPECT_TRUE(has_problem(found, "benchmarks/b.json", "title", "benchmarks/a.json"))
        << all_of(found);
}

TEST(pack_tool, the_trading_tables_refusals_are_checked) {
    const auto to = trade_of_one_page("trade_refusals");
    const auto rows = [&](const std::string& item) {
        write(to / "rules/trade_refusals.json",
              R"({"refusals": [{"offered": ["oil"], "refused": [")" + item +
                  R"("], "message": "NO TEA FOR OIL"}]})");
    };
    rows("tea");
    // (Said to be of a format from before the refusals.)
    edit_all(to / "game.toml", "format = 11", "format = 6");
    EXPECT_NE(all_of(check_pack(to)).find("format = 7"), std::string::npos);
    edit_all(to / "game.toml", "format = 6", "format = 11");
    const auto found = check_pack(to);
    EXPECT_TRUE(found.empty()) << all_of(found);
    rows("cocoa");
    EXPECT_NE(all_of(check_pack(to)).find("names \"cocoa\", which is not an item of this game"),
              std::string::npos);
}

TEST(pack_tool, stand_ins_that_are_not_there_are_told_by_their_place) {
    const auto pack = copy_of_pack("stand_ins");
    write(pack / "content/stand_ins.json",
          R"({"pictures": {"systems/none": {"var": "v", "of": ["systems/nowhere"]}},
              "terrains": {"no_terrain": {"var": "v", "of": ["no_other"]}},
              "models": {"no_model": {"var": "v", "of": ["no_mesh"]}}})");
    const auto found = check_pack(pack);
    const std::string file = "content/stand_ins.json";
    EXPECT_TRUE(has_problem(found, file, "pictures.systems/none", "pictures/systems/nowhere.png"))
        << all_of(found);
    EXPECT_TRUE(has_problem(found, file, "terrains.no_terrain", "scenes/2d/no_other.json"))
        << all_of(found);
    EXPECT_TRUE(has_problem(found, file, "models.no_model", "'no_mesh'")) << all_of(found);
}

TEST(pack_tool, a_price_change_of_a_system_that_comes_out_otherwise_is_warned_of) {
    const auto pack = copy_of_example("small-flight", "system_prices_check");
    write(pack / "prices.json",
          R"({"species": {"wardens": {"sells": {"fuel": 2, "cell": 6}, "buys": {"scrap": 5}}},
              "systems": {"Ashgate": {"change": {"sells": {"fuel": -2, "scrap": 1}, "buys": {"scrap": 1}}}}})");
    const auto found = check_pack(pack);
    EXPECT_TRUE(has_warning(found, "prices.json", "systems.Ashgate.change.sells.fuel", "held to 1"))
        << all_of(found);
    EXPECT_TRUE(has_warning(found, "prices.json", "systems.Ashgate.change.sells.scrap",
                            "do not trade 'scrap'"))
        << all_of(found);
    EXPECT_FALSE(has_warning(found, "prices.json", "buys.scrap", "")) << all_of(found);
}

TEST(pack_tool, the_data_files_of_a_pack_on_a_module_of_the_program_are_judged) {
    // (A pack with no more than what is asked about: its other files are not judged here.)
    const fs::path pack = starspeed::test_files::temp_root() / "module_data_check";
    fs::remove_all(pack);
    fs::copy(source / "games/long_ebb", pack, fs::copy_options::recursive);
    write(pack / "encounters.json", R"({"clusters": {"1": {"meet": 1}}})");
    const auto found = check_pack(pack);
    EXPECT_TRUE(std::ranges::any_of(found, [](const problem& p) {
        return !p.warning && p.file == "encounters.json";
    })) << all_of(found);
}

TEST(pack_tool, a_file_the_programs_own_copy_stands_in_for_is_told) {
    const fs::path pack = starspeed::test_files::temp_root() / "module_stand_in_check";
    fs::remove_all(pack);
    fs::copy(source / "games/long_ebb", pack, fs::copy_options::recursive);
    const char* const words = "the program's own copy of it is used";
    EXPECT_FALSE(has_warning(check_pack(pack), "prices.json", "(file)", words));
    fs::remove(pack / "prices.json");
    const auto found = check_pack(pack);
    EXPECT_TRUE(has_warning(found, "prices.json", "(file)", words)) << all_of(found);
    // (With none of them in the pack too.)
    for (const char* file :
         {"species.json", "clusters.json", "encounters.json", "talk_prices.json", "game.json"})
        fs::remove(pack / file);
    const auto none = check_pack(pack);
    EXPECT_TRUE(has_warning(none, "species.json", "(file)", words)) << all_of(none);
}
