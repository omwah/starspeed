// The file of a pack's colours (`colours.json`): what is read and refused, and the game's palette
// made of it, of the picture behind the menus and of the built-in set.
#include "games/wide/pack/pack_content.h"
#include "games/wide/supply/pack_colours.h"
#include "games/wide/supply/pack_palette.h"
#include "pack_picture_files.h"
#include "temp_root.h"
#include "vfs/vfs.h"

#include <filesystem>
#include <fstream>
#include <gtest/gtest.h>
#include <string>
#include <utility>

namespace {

using namespace starspeed;
namespace fs = std::filesystem;
namespace supply = games::supply;

/// A pack with the file of colours `colours` (none: ""), and a picture behind its menus on
/// `spread_palette` where `menu` says so.
struct small_pack {
    fs::path dir;
    vfs::vfs files;
    small_pack(const std::string& name, const std::string& colours, bool menu)
        : dir(test_files::temp_root() / "pack_colours" / name) {
        fs::remove_all(dir);
        fs::create_directories(dir);
        if (!colours.empty())
            std::ofstream(dir / "colours.json") << colours;
        if (menu) {
            std::ofstream(dir / "menus.json") << R"({"pages": {"main": {"background": "title"}}})";
            test_files::write_palette_picture(dir / "pictures/title.png", 4, 4,
                                              test_files::spread_palette(),
                                              [](int, int) { return 5; });
        }
        files.mount("pack", std::move(*vfs::directory_source::open(dir)));
    }
};

content::rgb entry(const supply::game_palette& pal, int at) {
    return pal.colours.colors[static_cast<std::size_t>(at)];
}

TEST(pack_colours, a_colour_is_three_numbers_alone_or_with_an_entry) {
    const auto read = supply::read_pack_colours(
        R"({"named_colours": {"gold": [240, 200, 60], "ink": {"rgb": [1, 2, 3], "entry": 17},
                        "plain": {"rgb": [4, 5, 6]}, "ink_2": {"rgb": [1, 2, 3], "entry": 17}}})",
        "colours.json");
    ASSERT_TRUE(read) << read.error().message;
    ASSERT_TRUE(read->find("gold"));
    EXPECT_EQ(read->find("gold")->colour, (content::rgb{240, 200, 60}));
    EXPECT_FALSE(read->find("gold")->entry);
    EXPECT_EQ(read->find("ink")->entry, 17);
    EXPECT_FALSE(read->find("plain")->entry);
    EXPECT_EQ(read->find("silver"), nullptr);
}

TEST(pack_colours, a_bad_file_is_refused_naming_the_colour) {
    const std::pair<const char*, const char*> bad[] = {
        {R"({"named_colours": )", ""},
        {R"([])", ""},
        {R"({"named_colours": {}, "more": 1})", ""},
        {R"({"named_colours": {"gold": [1, 2]}})", "'gold'"},
        {R"({"named_colours": {"gold": [1, 2, 256]}})", "'gold'"},
        {R"({"named_colours": {"gold": [1, 2, -1]}})", "'gold'"},
        {R"({"named_colours": {"gold": [1, 2, 3.5]}})", "'gold'"},
        {R"({"named_colours": {"gold": {"entry": 3}}})", "'gold'"},
        {R"({"named_colours": {"gold": {"rgb": [1, 2, 3], "entry": 0}}})", "'gold'"},
        {R"({"named_colours": {"gold": {"rgb": [1, 2, 3], "entry": 256}}})", "'gold'"},
        {R"({"named_colours": {"gold": {"rgb": [1, 2, 3], "place": 6}}})", "'gold'"},
        {R"({"named_colours": {"7": [1, 2, 3]}})", "'7'"},
        {R"({"named_colours": {"gold": [1, 2, 3], "gold": [4, 5, 6]}})", "'gold'"},
        {R"({"named_colours": {"gold": {"rgb": [1, 2, 3], "entry": 9},
                         "rust": {"rgb": [4, 5, 6], "entry": 9}}})",
         "'rust'"}};
    for (const auto& [text, place] : bad) {
        const auto read = supply::read_pack_colours(text, "colours.json");
        ASSERT_FALSE(read) << text;
        EXPECT_TRUE(read.error().message.starts_with("colours.json")) << read.error().message;
        EXPECT_NE(read.error().message.find(place), std::string::npos) << read.error().message;
    }
}

TEST(pack_colours, a_pack_without_the_file_has_the_menu_pictures_palette_or_none) {
    const small_pack with("menu_only", "", true), without("nothing", "", false);
    const auto pal = supply::game_palette_in(with.files);
    ASSERT_TRUE(pal && *pal);
    EXPECT_EQ((*pal)->colours.colors, test_files::spread_palette().colors);
    EXPECT_TRUE((*pal)->stated.all());
    const auto none = supply::game_palette_in(without.files);
    ASSERT_TRUE(none);
    EXPECT_FALSE(*none);
}

TEST(pack_colours, the_file_goes_over_the_menu_pictures_palette) {
    const small_pack pack(
        "over_menu",
        R"({"named_colours": {"gold": {"rgb": [240, 200, 60], "entry": 20}, "there": [30, 225, 210],
                        "new": [9, 9, 9]}})",
        true);
    const auto pal = supply::game_palette_in(pack.files);
    ASSERT_TRUE(pal && *pal);
    auto wanted = test_files::spread_palette();
    wanted.colors[20] = {240, 200, 60};
    EXPECT_EQ((*pal)->colours.colors, wanted.colors);
    EXPECT_EQ((*pal)->named.at("gold"), 20);
    EXPECT_EQ((*pal)->named.at("there"), 30);
    // (The pack's pictures may use any entry: a colour not among them takes none away.)
    EXPECT_FALSE((*pal)->named.contains("new"));
}

TEST(pack_colours, with_no_menu_picture_every_colour_has_an_entry_over_the_built_in_set) {
    const small_pack pack(
        "alone",
        R"({"named_colours": {"one": [9, 9, 9], "two": [8, 8, 8], "one_again": [9, 9, 9],
                        "white": [255, 255, 255], "gold": {"rgb": [240, 201, 60], "entry": 239}}})",
        false);
    const auto pal = supply::game_palette_in(pack.files);
    ASSERT_TRUE(pal && *pal);
    const auto& named = (*pal)->named;
    ASSERT_EQ(named.size(), 5u);
    EXPECT_EQ(named.at("gold"), 239);
    EXPECT_EQ(entry(**pal, named.at("one")), (content::rgb{9, 9, 9}));
    EXPECT_EQ(entry(**pal, named.at("two")), (content::rgb{8, 8, 8}));
    EXPECT_EQ(entry(**pal, named.at("white")), (content::rgb{255, 255, 255}));
    EXPECT_NE(named.at("one"), named.at("two"));
    EXPECT_EQ(named.at("one"), named.at("one_again"));
    // (Only what the file gives a place is the pack's to hold a picture to.)
    EXPECT_EQ((*pal)->stated.count(), 1u);
    EXPECT_EQ(supply::differing_entries(test_files::spread_palette(), **pal),
              (std::vector<std::pair<int, int>>{{239, 239}}));
}

TEST(pack_colours,
     a_talks_terrain_in_full_colour_has_them_and_its_sprites_where_the_file_says_none) {
    const auto terrain_of = [](const std::string& name, const std::string& colours) {
        const small_pack pack(name, colours, false);
        fs::create_directories(pack.dir / "scenes/2d");
        std::ofstream(pack.dir / "scenes/2d/hall.json")
            << R"({"kind": "terrain", "picture": "hall.png", "sprites": [{"sprite": "fire", "at": [0, 0]}]})";
        content::image hall;
        hall.width = hall.height = 4, hall.format = content::pixel_format::rgba8;
        hall.pixels.assign(64, 255);
        test_files::write_png(pack.dir / "scenes/2d/hall.png", hall);
        fs::create_directories(pack.dir / "sprites");
        std::ofstream(pack.dir / "sprites/fire.json")
            << R"({"format": 1, "sheet": "fire.png", "frames": [{"cut": [0, 0, 4, 4], "ticks": 3}],
                   "tags": {"idle": {"from": 0, "to": 0}}})";
        test_files::write_palette_picture(pack.dir / "sprites/fire.png", 4, 4,
                                          test_files::spread_palette(),
                                          [](int, int) { return 30; });
        vfs::vfs files;
        files.mount("pack", std::move(*vfs::directory_source::open(pack.dir)));
        const auto content = games::pack::open_pack_content(files);
        const auto terrain = content->terrain("hall");
        EXPECT_TRUE(terrain && terrain->pal) << content->terrain_fault("hall");
        return terrain && terrain->pal ? *terrain->pal : content::palette{};
    };
    const auto fire = test_files::spread_palette();
    const auto& built_in = supply::built_in_palette();
    const auto stated =
        terrain_of("talk", R"({"named_colours": {"gold": {"rgb": [240, 200, 60], "entry": 20}}})");
    EXPECT_EQ(stated.colors[20], (content::rgb{240, 200, 60}));
    EXPECT_EQ(stated.colors[30], fire.colors[30]);
    EXPECT_EQ(stated.colors[250], built_in.colors[250]);
    // (A pack that says no colours at all.)
    const auto none = terrain_of("talk_without", "");
    EXPECT_EQ(none.colors[30], fire.colors[30]);
    EXPECT_EQ(none.colors[250], built_in.colors[250]);
}

TEST(pack_colours, more_colours_than_the_palette_holds_are_read_and_the_last_have_no_entry) {
    std::string colours;
    for (int i = 0; i < 400; ++i)
        colours += (i ? ", " : "") +
                   ("\"c" + std::to_string(i) + "\": [" + std::to_string(i % 256)) + ", " +
                   std::to_string(i / 256) + ", 7]";
    const small_pack pack("many", "{\"named_colours\": {" + colours + "}}", false);
    const auto pal = supply::game_palette_in(pack.files);
    ASSERT_TRUE(pal && *pal);
    EXPECT_TRUE((*pal)->named.contains("c0"));
    EXPECT_FALSE((*pal)->named.contains("c399"));
    for (const auto& [name, at] : (*pal)->named) {
        const int i = std::stoi(name.substr(1));
        EXPECT_EQ(entry(**pal, at), (content::rgb{static_cast<std::uint8_t>(i % 256),
                                                  static_cast<std::uint8_t>(i / 256), 7}));
    }
}

TEST(pack_colours, a_pack_with_a_bad_file_is_not_read) {
    const small_pack pack("bad", R"({"named_colours": {"gold": [1]}})", false);
    const auto content = games::pack::read_pack_content(pack.files);
    ASSERT_FALSE(content);
    EXPECT_TRUE(content.error().message.starts_with("colours.json 'gold'"))
        << content.error().message;
    EXPECT_FALSE(supply::game_palette_in(pack.files));
}

} // namespace
