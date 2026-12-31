// What `starspeed-pack check` says of the looks of a pack's forms (layouts/controls/ and
// layouts/control_skins/, which the scripts' pages of the kind "form" name): each made by changing
// one file of the example pack small-trade, whose order book is such a page.
#include "content/content.h"
#include "formats/modern/png.h"
#include "pack/pack_tool.h"
#include "pack_picture_files.h"
#include "temp_root.h"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <gtest/gtest.h>
#include <iterator>
#include <string>
#include <string_view>
#include <vector>

namespace {

namespace fs = std::filesystem;
using namespace starspeed::tools::pack;

fs::path copy_of(const std::string& name) {
    const fs::path to = starspeed::test_files::temp_root() / ("form_check_" + name);
    fs::remove_all(to);
    fs::copy(fs::path(STARSPEED_SOURCE_DIR) / "packs/examples/small-trade", to,
             fs::copy_options::recursive);
    return to;
}

void change(const fs::path& file, const std::string& from, const std::string& to) {
    std::ifstream in(file, std::ios::binary);
    std::string text{std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
    in.close();
    const auto at = text.find(from);
    ASSERT_NE(at, std::string::npos) << from;
    text.replace(at, from.size(), to);
    std::ofstream(file, std::ios::binary) << text;
}

/// Writes a picture in full colour, all of one colour.
void write_full_colour(const fs::path& file, int width, int height) {
    starspeed::content::image image;
    image.width = width, image.height = height;
    image.format = starspeed::content::pixel_format::rgba8;
    for (int i = 0; i < width * height; ++i)
        for (const int byte : {200, 40, 30, 255})
            image.pixels.push_back(static_cast<std::uint8_t>(byte));
    const auto png = starspeed::formats::encode_png(image);
    ASSERT_TRUE(png);
    std::ofstream(file, std::ios::binary)
        .write(reinterpret_cast<const char*>(png->data()),
               static_cast<std::streamsize>(png->size()));
}

std::string all_of(const std::vector<problem>& found) {
    std::string out;
    for (const auto& p : found)
        out += format(p) + "\n";
    return out;
}

const problem* told(const std::vector<problem>& found, std::string_view what) {
    const auto p = std::ranges::find_if(
        found, [&](const problem& p) { return format(p).find(what) != std::string::npos; });
    return p == found.end() ? nullptr : &*p;
}

} // namespace

TEST(pack_form_check, a_look_that_cannot_be_read_is_an_error_naming_the_file) {
    const auto pack = copy_of("unread");
    const auto look = pack / "layouts/controls/order_book.json";
    change(look, R"("skin")", R"("scheme": "mauve", "skin")");
    auto found = check_pack(pack);
    const auto* p = told(found, "there is no colour scheme called 'mauve'");
    ASSERT_NE(p, nullptr) << all_of(found);
    EXPECT_FALSE(p->warning);
    EXPECT_EQ(p->file, "layouts/controls/order_book.json");
    change(look, R"("scheme": "mauve")", R"("controls": [])");
    found = check_pack(pack);
    EXPECT_NE(told(found, "'controls'"), nullptr) << all_of(found);
}

TEST(pack_form_check, a_look_nothing_names_is_a_warning) {
    const auto pack = copy_of("files");
    fs::copy_file(pack / "layouts/controls/order_book.json",
                  pack / "layouts/controls/spare_book.json");
    fs::copy_file(pack / "layouts/control_skins/pictures.json",
                  pack / "layouts/control_skins/spare.json");
    const auto found = check_pack(pack);
    const auto* p = told(found, "no script names this look");
    ASSERT_NE(p, nullptr) << all_of(found);
    EXPECT_TRUE(p->warning);
    EXPECT_EQ(p->file, "layouts/controls/spare_book.json");
    p = told(found, "no page has this look");
    ASSERT_NE(p, nullptr) << all_of(found);
    EXPECT_TRUE(p->warning);
    EXPECT_EQ(p->file, "layouts/control_skins/spare.json");
}

TEST(pack_form_check, a_form_in_a_pack_of_an_older_format_is_an_error) {
    const auto pack = copy_of("format");
    change(pack / "game.toml", "format = 11", "format = 6");
    const auto found = check_pack(pack);
    EXPECT_NE(told(found, "pack format 7 brought: say format = 7"), nullptr) << all_of(found);
}

TEST(pack_form_check, a_skin_only_a_script_names_is_read_and_so_is_one_nothing_names) {
    const auto pack = copy_of("skin");
    std::ofstream(pack / "layouts/control_skins/scripted.json") << R"({"row": 3})";
    std::ofstream(pack / "layouts/control_skins/unused.json") << R"({"pad": 99})";
    std::ofstream(pack / "scripts/wheel.lua", std::ios::app) << "\n-- skin = 'scripted'\n";
    const auto found = check_pack(pack);
    for (const std::string name : {"scripted", "unused"}) {
        const auto* p = told(found, "layouts/control_skins/" + name + ".json: '");
        ASSERT_NE(p, nullptr) << name << "\n" << all_of(found);
        EXPECT_FALSE(p->warning);
    }
}

TEST(pack_form_check, a_picture_a_form_cannot_show_is_a_warning_with_its_line) {
    const auto pack = copy_of("pictures");
    std::ofstream(pack / "scripts/pages.lua") << R"(-- {picture = "commented"}
--[[ {picture = "in_a_block"} ]]
local note = "-- not a comment"
ss.page("p", function() return {kind = "form", palette = "frame", items = {
  {picture = "frame"}, {picture = "nowhere"}, {picture = "face_" .. note},
}} end)
)";
    const auto found = check_pack(pack);
    const auto* const p = told(found, "pictures/nowhere.png");
    ASSERT_NE(p, nullptr) << all_of(found);
    EXPECT_TRUE(p->warning);
    EXPECT_EQ(p->file, "scripts/pages.lua");
    EXPECT_EQ(p->place, "line 5");
    for (const auto* const other : {"commented", "in_a_block", "face_", "names pictures/frame.png"})
        EXPECT_EQ(told(found, other), nullptr) << other << "\n" << all_of(found);
}

TEST(pack_form_check, a_skins_picture_in_full_colour_needs_a_game_that_draws_it) {
    const auto pack = copy_of("view");
    std::ofstream(pack / "layouts/control_skins/full.json")
        << R"({"backdrop": "frame", "full_colour": "frame_full"})";
    std::ofstream(pack / "scripts/wheel.lua", std::ios::app) << "\n-- skin = 'full'\n";
    auto found = check_pack(pack);
    const auto* p = told(found, "pictures/frame_full.png");
    ASSERT_NE(p, nullptr) << all_of(found);
    write_full_colour(pack / "pictures/frame_full.png", 640, 360);
    found = check_pack(pack);
    for (const auto& one : found)
        EXPECT_NE(one.file, "layouts/control_skins/full.json") << format(one);
    change(pack / "game.toml", "format = 11", "format = 10");
    found = check_pack(pack);
    EXPECT_NE(told(found, "names a picture in full colour ('full_colour')"), nullptr)
        << all_of(found);
}

TEST(pack_form_check, a_skins_part_in_full_colour_is_read_and_needs_the_pack_format) {
    const auto pack = copy_of("part");
    write_full_colour(pack / "pictures/buttons_full.png", 64, 24);
    const auto skin = [&pack](const std::string& tint) {
        std::ofstream(pack / "layouts/control_skins/full.json")
            << R"({"looks": {"button": {"normal": {"picture": "buttons_full",
                   "cut": [0, 0, 64, 24], "border": 4, "tint": )" +
                   tint + "}}}}";
    };
    std::ofstream(pack / "scripts/wheel.lua", std::ios::app) << "\n-- skin = 'full'\n";
    skin(R"("button")");
    auto found = check_pack(pack);
    for (const auto& one : found)
        EXPECT_NE(one.file, "layouts/control_skins/full.json") << format(one);
    skin(R"({"216": "panel"})");
    found = check_pack(pack);
    EXPECT_NE(told(found, "'tint' is one colour"), nullptr) << all_of(found);
    skin("[10, 20, 30]");
    change(pack / "game.toml", "format = 11", "format = 10");
    found = check_pack(pack);
    EXPECT_NE(told(found, "layouts/control_skins/full.json names pictures/buttons_full.png"),
              nullptr)
        << all_of(found);
}

TEST(pack_own_colours, check_tells_of_one_that_gets_no_entry_and_of_an_older_format) {
    const auto pack = copy_of("own_colours");
    std::ofstream(pack / "colours.json") << R"({"named_colours": {"gold": [240, 201, 61]}})";
    fs::create_directories(pack / "sequences");
    const auto text = R"({"steps": [{"clear": 0}, {"picture": "all"},
                          {"text": "A", "colour": "gold"}, {"input": 0}]})";
    std::ofstream(pack / "sequences/tinted.json") << text;
    const auto told = [&](std::string_view file, std::string_view what) {
        for (const auto& p : check_pack(pack))
            if (p.file == file && format(p).find(what) != std::string::npos)
                return true;
        return false;
    };
    const auto picture = [&](int used) {
        starspeed::test_files::write_palette_picture(
            pack / "pictures/all.png", 20, 20, starspeed::test_files::spread_palette(),
            [used](int x, int y) { return (y * 20 + x) % used; });
    };
    picture(256);
    // (In true colour it needs none.)
    EXPECT_FALSE(told("sequences/tinted.json", "gold"));
    change(pack / "game.toml", "truecolour = true", "truecolour = false");
    EXPECT_TRUE(told("sequences/tinted.json", "gold"));
    picture(200);
    EXPECT_FALSE(told("sequences/tinted.json", "gold"));
    std::ofstream(pack / "sequences/tinted.json")
        << R"({"steps": [{"text": "A", "colour": "tin"}, {"input": 0}]})";
    EXPECT_TRUE(told("sequences/tinted.json", "tin"));
}

TEST(pack_own_colours, check_tells_of_an_older_format_for_a_forms_look_too) {
    const auto pack = copy_of("own_look");
    const auto look = pack / "layouts/controls/order_book.json";
    change(look, R"("skin")", R"("theme": {"button": [240, 201, 61]}, "skin")");
    std::string manifest;
    {
        std::ifstream in(pack / "game.toml", std::ios::binary);
        manifest.assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
    }
    const auto at = manifest.find("\nformat = ");
    ASSERT_NE(at, std::string::npos);
    const auto with = [&](const char* format) {
        auto text = manifest;
        text.replace(at + 1, text.find('\n', at + 1) - at - 1, std::string("format = ") + format);
        std::ofstream(pack / "game.toml", std::ios::binary) << text;
        const auto found = check_pack(pack);
        return told(found, "gives a colour as red, green and blue") != nullptr;
    };
    EXPECT_TRUE(with("10"));
    EXPECT_FALSE(with("11"));
}

TEST(pack_own_colours, check_tells_of_a_skins_that_gets_no_entry_but_not_in_true_colour) {
    const auto pack = copy_of("own_skin");
    starspeed::test_files::write_palette_picture(pack / "pictures/all.png", 20, 20,
                                                 starspeed::test_files::spread_palette(),
                                                 [](int x, int y) { return (y * 20 + x) % 256; });
    std::ofstream(pack / "layouts/controls/full.json")
        << R"({"palette": "all", "theme": {"panel": [240, 201, 61]},
               "skin": {"looks": {"button": {"normal": {"picture": "all", "cut": [0, 0, 20, 20],
                                                        "border": 4}}}}})";
    const char* const what = "[240, 201, 61] can get no palette entry";
    auto found = check_pack(pack);
    EXPECT_EQ(told(found, what), nullptr) << all_of(found);
    change(pack / "game.toml", "truecolour = true", "truecolour = false");
    found = check_pack(pack);
    const auto* const p = told(found, what);
    ASSERT_NE(p, nullptr) << all_of(found);
    EXPECT_EQ(p->file, "layouts/controls/full.json");
}

TEST(pack_own_colours, check_tells_of_those_of_the_layouts_of_the_games_pages) {
    const auto pack = copy_of("own_page_colours");
    std::ofstream(pack / "colours.json") << R"({"named_colours": {"gold": [240, 201, 61]}})";
    fs::create_directories(pack / "layouts");
    const auto told = [&](std::string_view what) {
        for (const auto& p : check_pack(pack))
            if ((p.file == "layouts/chart.json" || p.file == "game.toml") &&
                format(p).find(what) != std::string::npos)
                return true;
        return false;
    };
    const auto text = [&](std::string_view colour) {
        std::ofstream(pack / "layouts/chart.json")
            << R"({"map": {"picture": "all", "help_colour": )" << colour << "}}";
    };
    const auto picture = [&](int used) {
        starspeed::test_files::write_palette_picture(
            pack / "pictures/all.png", 320, 200, starspeed::test_files::spread_palette(),
            [used](int x, int y) { return (y * 320 + x) % used; });
    };
    picture(256);
    text(R"("gold")");
    EXPECT_FALSE(told("gold"));
    change(pack / "game.toml", "truecolour = true", "truecolour = false");
    EXPECT_TRUE(told("gold"));
    picture(200);
    EXPECT_FALSE(told("gold"));
    change(pack / "game.toml", "format = 11", "format = 10");
    EXPECT_TRUE(told("layouts/chart.json gives a colour as red, green and blue"));
    text("12");
    EXPECT_FALSE(told("layouts/chart.json gives a colour as red, green and blue"));
    text(R"("tin")");
    EXPECT_TRUE(told("tin"));
}
