// What `starspeed-pack check` says of a picture that a screen cannot draw because it is full
// colour (not an 8-bit palette PNG), of palettes that differ between pictures, and of pictures
// much larger than the space they are drawn in. Each is made by changing one picture of an example
// pack.
#include "pack/pack_tool.h"
#include "pack/palettes.h"
#include "pack_picture_files.h"
#include "run_program.h"
#include "temp_root.h"
#include "wide/formats/png_read.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <functional>
#include <gtest/gtest.h>
#include <iterator>
#include <nlohmann/json.hpp>
#include <regex>
#include <string>
#include <vector>

namespace {

namespace fs = std::filesystem;
using namespace starspeed::tools::pack;
using namespace starspeed::test_files;
namespace content = starspeed::content;

const fs::path source = STARSPEED_SOURCE_DIR;

/// A copy of an example pack to change.
fs::path copy_of(const std::string& example, const std::string& name) {
    const fs::path to = temp_root() / name;
    fs::remove_all(to);
    fs::copy(source / "packs/examples" / example, to, fs::copy_options::recursive);
    return to;
}

content::image read_picture(const fs::path& file) {
    std::ifstream in(file, std::ios::binary);
    const std::vector<std::uint8_t> bytes((std::istreambuf_iterator<char>(in)),
                                          std::istreambuf_iterator<char>());
    const auto image = starspeed::formats::decode_png(bytes);
    EXPECT_TRUE(image) << file;
    return image ? *image : content::image{};
}

/// Makes the picture at `file` full colour, as large as it was or as `width` by `height`.
void make_full_colour(const fs::path& file, int width = 0, int height = 0) {
    const auto old = read_picture(file);
    write_rgba_picture(file, width > 0 ? width : old.width, height > 0 ? height : old.height,
                       [](int x, int y) { return std::array<int, 4>{x % 256, y % 256, 90, 255}; });
}

/// Makes the picture at `file` a palette picture of `width` by `height` on its own palette.
void make_palette_picture(const fs::path& file, int width, int height) {
    const auto old = read_picture(file);
    write_palette_picture(file, width, height, *old.pal,
                          [](int x, int y) { return 1 + (x + y) % 60; });
}

/// The lines `check` prints for the pack in `dir`.
std::vector<std::string> lines_of(const fs::path& dir) {
    std::vector<std::string> out;
    for (const auto& p : check_pack(dir))
        out.push_back(format(p));
    return out;
}

std::string joined(const std::vector<std::string>& lines) {
    std::string out;
    for (const auto& l : lines)
        out += l + "\n";
    return out;
}

/// Whether one line says all of `parts`.
bool says(const std::vector<std::string>& lines, const std::vector<std::string>& parts) {
    return std::ranges::any_of(lines, [&](const std::string& l) {
        return std::ranges::all_of(
            parts, [&](const std::string& p) { return l.find(p) != std::string::npos; });
    });
}

TEST(pack_picture_check, the_examples_say_nothing_of_pictures) {
    EXPECT_TRUE(lines_of(copy_of("small-trade", "pcheck_trade")).empty());
    EXPECT_TRUE(lines_of(copy_of("small-flight", "pcheck_flight")).empty());
}

TEST(pack_picture_check, a_full_colour_menu_background_is_told_with_what_it_does_to_the_colours) {
    const auto pack = copy_of("small-trade", "pcheck_menu");
    make_full_colour(pack / "pictures/title.png");
    const auto lines = lines_of(pack);
    EXPECT_TRUE(says(lines, {"menus.json: page 'main_menu'",
                             "the background 'title' (pictures/title.png) is a "
                             "full-colour picture",
                             "palette entries of its background's palette",
                             "whatever colours the last screen left",
                             "starspeed-pack picture <in.png> "
                             "pictures/title.png --palette"}))
        << joined(lines);
}

TEST(pack_picture_check, the_sheet_of_a_blows_sprites_may_be_in_full_colour_and_is_checked) {
    const auto pack = copy_of("small-flight", "pcheck_blow");
    const auto effects = pack / "rules/fight_effects.json";
    auto rules = nlohmann::json::parse(std::ifstream(effects));
    rules["sheet"] = "blows";
    rules["dealt"]["bolt"]["hull"]["picture"] = "spark";
    std::ofstream(effects) << rules.dump(1);
    EXPECT_TRUE(says(lines_of(pack), {"rules/fight_effects.json", "pictures/blows.png"}));
    write_rgba_picture(pack / "pictures/blows.png", 16, 8,
                       [](int x, int y) { return std::array<int, 4>{x * 9, y * 9, 90, x * 16}; });
    EXPECT_TRUE(says(lines_of(pack), {"there is no pictures/blows.cuts.json"}));
    const auto cuts = [&pack](const std::string& name, int width) {
        std::ofstream(pack / "pictures/blows.cuts.json")
            << R"({"cuts": {"a": [0, 0, )" << width << R"(, 8]}, "strips": {")" << name
            << R"(": {"frames": ["a"], "centre": [4, 4]}}})";
    };
    cuts("spark", 99);
    EXPECT_TRUE(says(lines_of(pack), {"cut a lies outside the picture"}));
    cuts("glow", 8);
    EXPECT_TRUE(says(lines_of(pack), {"strip spark"}));
    cuts("spark", 8);
    EXPECT_TRUE(lines_of(pack).empty()) << joined(lines_of(pack));
    std::ifstream in(pack / "game.toml");
    std::string manifest((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    in.close();
    manifest.replace(manifest.find("\nformat = 11"), 12, "\nformat = 10");
    std::ofstream(pack / "game.toml") << manifest;
    EXPECT_TRUE(says(lines_of(pack), {"game.toml", "pictures/blows.png", "Say format = 11"}));
}

TEST(pack_picture_check, an_ending_may_be_in_full_colour_and_is_checked) {
    const auto pack = copy_of("small-trade", "pcheck_ending");
    make_full_colour(pack / "pictures/ending.png");
    make_full_colour(pack / "scenes/2d/ending_picture.png");
    EXPECT_TRUE(lines_of(pack).empty()) << joined(lines_of(pack));
    const auto size = read_picture(pack / "pictures/ending.png");
    fs::copy_file(pack / "pictures/ending.png", pack / "pictures/ending_glow.png");
    EXPECT_TRUE(lines_of(pack).empty()) << joined(lines_of(pack));
    make_full_colour(pack / "pictures/ending_glow.png", size.width / 2, size.height);
    EXPECT_TRUE(says(lines_of(pack), {"layouts/ending.json", "pictures/ending_glow.png"}))
        << joined(lines_of(pack));
    fs::remove(pack / "pictures/ending_glow.png");
    // A scene an outcome names.
    const auto file = pack / "layouts/ending.json";
    auto layout = nlohmann::json::parse(std::ifstream(file));
    layout["outcomes"][0]["scene"] = "dawn";
    std::ofstream(file) << layout.dump(1);
    EXPECT_TRUE(says(lines_of(pack), {"layouts/ending.json", "outcome 0", "scenes/2d/dawn.json"}))
        << joined(lines_of(pack));
    fs::copy_file(pack / "scenes/2d/ending.json", pack / "scenes/2d/dawn.json");
    EXPECT_TRUE(lines_of(pack).empty()) << joined(lines_of(pack));
    std::ifstream in(pack / "game.toml");
    std::string manifest((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    in.close();
    manifest.replace(manifest.find("truecolour = true"), 17, "truecolour = false");
    std::ofstream(pack / "game.toml") << manifest;
    const std::vector<std::string> nearest{"layouts/ending.json", "warning", "pictures/ending.png"};
    EXPECT_FALSE(says(lines_of(pack), nearest))
        << "its sprites are in full colour, so it is drawn so: " << joined(lines_of(pack));
    const auto colours = *read_picture(pack / "pictures/title.png").pal;
    for (const auto& sprite : fs::directory_iterator(pack / "sprites"))
        if (sprite.path().extension() == ".png") {
            const auto sheet = read_picture(sprite.path());
            write_palette_picture(sprite.path(), sheet.width, sheet.height, colours,
                                  [](int, int) { return 1; });
        }
    EXPECT_TRUE(says(lines_of(pack), nearest)) << joined(lines_of(pack));
    manifest.replace(manifest.find("\nformat = 11"), 12, "\nformat = 10");
    std::ofstream(pack / "game.toml") << manifest;
    EXPECT_TRUE(says(lines_of(pack), {"game.toml", "pictures/ending.png", "Say format = 11"}))
        << joined(lines_of(pack));
}

TEST(pack_picture_check, an_ending_in_full_colour_in_a_pack_with_no_palette_is_a_warning) {
    const auto pack = copy_of("small-trade", "pcheck_ending_palette");
    make_full_colour(pack / "pictures/ending.png");
    make_full_colour(pack / "pictures/title.png");
    EXPECT_TRUE(says(lines_of(pack),
                     {"layouts/ending.json", "warning", "pictures/ending.png", "colours.json"}))
        << joined(lines_of(pack));
}

TEST(pack_picture_check, a_picture_in_full_colour_over_a_menu_is_told_when_it_cannot_be_shown) {
    EXPECT_TRUE(lines_of(copy_of("small-rooms", "pcheck_rooms")).empty());
    const auto pack = copy_of("small-rooms", "pcheck_view");
    fs::copy_file(pack / "pictures/title.png", pack / "pictures/title_full.png",
                  fs::copy_options::overwrite_existing);
    fs::remove(pack / "pictures/pause_full.png");
    const auto lines = lines_of(pack);
    EXPECT_TRUE(says(lines, {"menus.json: page 'main_menu'", "'full_colour' names",
                             "pictures/title_full.png", "is a palette picture",
                             "It must be an RGB or RGBA PNG"}))
        << joined(lines);
    EXPECT_TRUE(says(lines, {"layouts/window_pages.json", "there is no picture 'pause_full'"}))
        << joined(lines);
}

TEST(pack_picture_check, a_full_colour_system_picture_is_told_for_the_page_that_would_show_none) {
    const auto pack = copy_of("small-trade", "pcheck_system");
    make_full_colour(pack / "pictures/systems/quay.png");
    const auto lines = lines_of(pack);
    EXPECT_TRUE(says(lines, {"pictures/systems/quay.png: (file): is a full-colour picture",
                             "the system page draws only palette pictures", "Quay",
                             "starspeed-pack picture"}))
        << joined(lines);
}

TEST(pack_picture_check, a_full_colour_chart_map_is_told_as_the_list_being_drawn) {
    const auto pack = copy_of("small-trade", "pcheck_chart");
    make_full_colour(pack / "pictures/chart_table.png");
    const auto lines = lines_of(pack);
    EXPECT_TRUE(says(lines, {"layouts/chart.json: map: cannot be drawn: the picture 'chart_table' "
                             "(pictures/chart_table.png) is a full-colour picture, and the map is "
                             "drawn only on a palette picture",
                             "the list draws instead (convert the picture"}))
        << joined(lines);
    // and a map mode says it can never draw
    const auto both = copy_of("small-trade", "pcheck_chart_mode");
    make_full_colour(both / "pictures/chart_table.png");
    auto layout = nlohmann::json::parse(std::ifstream(both / "layouts/chart.json"));
    layout["mode"] = "map";
    std::ofstream(both / "layouts/chart.json") << layout.dump(1);
    const auto mode_lines = lines_of(both);
    EXPECT_TRUE(says(mode_lines, {"layouts/chart.json: mode: \"map\" can never draw: the picture "
                                  "'chart_table'",
                                  "is a full-colour picture"}))
        << joined(mode_lines);
}

/// Makes the picture at `file` a grey 8-bit picture (no palette) as large as it was.
void make_grey(const fs::path& file) {
    const auto old = read_picture(file);
    content::image grey;
    grey.width = old.width;
    grey.height = old.height;
    grey.format = content::pixel_format::indexed8;
    for (int y = 0; y < old.height; ++y)
        for (int x = 0; x < old.width; ++x)
            grey.pixels.push_back(static_cast<std::uint8_t>(1 + (x + y) % 200));
    write_png(file, grey);
}

TEST(pack_picture_check, a_grey_8_bit_chart_map_or_system_picture_is_drawn_by_the_game_and_not_told) {
    // (The game draws any 8-bit picture there, the grey values as the entries of the page's palette.)
    const auto pack = copy_of("small-trade", "pcheck_grey");
    make_grey(pack / "pictures/chart_table.png");
    make_grey(pack / "pictures/systems/quay.png");
    auto layout = nlohmann::json::parse(std::ifstream(pack / "layouts/chart.json"));
    layout["mode"] = "map";
    std::ofstream(pack / "layouts/chart.json") << layout.dump(1);
    const auto lines = lines_of(pack);
    EXPECT_FALSE(says(lines, {"chart_table"})) << joined(lines);
    EXPECT_FALSE(says(lines, {"can never draw"})) << joined(lines);
    EXPECT_FALSE(says(lines, {"quay.png"})) << joined(lines);
    // (A full-colour one is still told, as the tests above have it.)
    make_full_colour(pack / "pictures/chart_table.png");
    make_full_colour(pack / "pictures/systems/quay.png");
    const auto told = lines_of(pack);
    EXPECT_TRUE(says(told, {"layouts/chart.json", "can never draw", "is a full-colour picture"}))
        << joined(told);
    EXPECT_TRUE(says(told, {"pictures/systems/quay.png", "is a full-colour picture"})) << joined(told);
}

TEST(pack_picture_check, a_scene_file_that_is_not_there_is_still_told_as_missing) {
    const auto pack = copy_of("small-trade", "pcheck_noscene");
    fs::remove(pack / "scenes/2d/ending.json");
    const auto lines = lines_of(pack);
    EXPECT_TRUE(says(lines, {"there is no scenes/2d/ending.json, the ending's scene"}))
        << joined(lines);
}

TEST(pack_picture_check, a_full_colour_engine_room_backdrop_is_told_and_does_not_cascade) {
    const auto pack = copy_of("small-flight", "pcheck_room");
    make_full_colour(pack / "pictures/room_back.png");
    const auto lines = lines_of(pack);
    EXPECT_TRUE(says(lines, {"layouts/engine_room.json",
                             "the backdrop 'room_back' "
                             "(pictures/room_back.png) is a full-colour picture",
                             "must be an 8-bit palette PNG"}))
        << joined(lines);
    // (the menus' settings are no fault of the pack because its content could not be read whole)
    EXPECT_FALSE(says(lines, {"cannot show the settings"})) << joined(lines);
    EXPECT_FALSE(says(lines, {"has no colours of its own"})) << joined(lines);
}

TEST(pack_picture_check, a_full_colour_speaker_sheet_is_told_and_a_terrain_is_not) {
    const auto pack = copy_of("small-trade", "pcheck_sheets");
    // (A flip-book, which is a palette picture, in the place of the sprite the example ships.)
    for (const char* file : {"quayfolk.json", "quayfolk.png"})
        fs::copy_file(source / "tests/fixtures/scenes" / file, pack / "scenes/2d" / file,
                      fs::copy_options::overwrite_existing);
    make_full_colour(pack / "scenes/2d/quayfolk.png");
    make_full_colour(pack / "scenes/2d/quay.png");
    const auto lines = lines_of(pack);
    EXPECT_TRUE(says(lines, {"scenes/2d/quayfolk.json", "'picture' must be a palette picture",
                             "'quayfolk.png' is a full-colour picture"}))
        << joined(lines);
    EXPECT_FALSE(says(lines, {"scenes/2d/quay.json"})) << joined(lines);
}

TEST(pack_picture_check, a_lit_button_in_full_colour_without_the_colour_that_flashes_is_told) {
    const auto pack = copy_of("small-trade", "pcheck_flash");
    make_full_colour(pack / "pictures/talk_buttons.png");
    EXPECT_FALSE(says(lines_of(pack), {"choice_colour"})) << joined(lines_of(pack));
    // (The same buttons in one colour that is far from it.)
    auto buttons = read_picture(pack / "pictures/talk_buttons.png");
    ASSERT_EQ(buttons.format, content::pixel_format::rgba8);
    for (std::size_t i = 0; i < buttons.pixels.size(); i += 4)
        buttons.pixels[i] = 10, buttons.pixels[i + 1] = 200, buttons.pixels[i + 2] = 10;
    write_png(pack / "pictures/talk_buttons.png", buttons);
    EXPECT_TRUE(says(lines_of(pack), {"choice_colour", "'button_lit'"})) << joined(lines_of(pack));
}

TEST(pack_picture_check, a_terrains_sprite_is_one_the_game_shows_and_needs_the_pack_format) {
    const auto pack = copy_of("small-trade", "pcheck_moving");
    for (const char* end : {".json", ".png"})
        fs::copy_file(pack / "sprites" / (std::string("quayfolk") + end),
                      pack / "sprites" / (std::string("fire") + end));
    EXPECT_TRUE(says(lines_of(pack), {"sprites/fire.json"})) << "(no scene names it)";
    std::ofstream(pack / "scenes/2d/quay.json")
        << R"({"kind": "terrain", "picture": "quay.png",)"
        << R"( "sprites": [{"sprite": "fire", "at": [9, 9]}]})";
    EXPECT_FALSE(says(lines_of(pack), {"sprites/fire.json"})) << joined(lines_of(pack));
    std::ofstream(pack / "scenes/2d/quay.json")
        << R"({"kind": "terrain", "picture": "quay.png",)"
        << R"( "sprites": [{"sprite": "smoke", "at": [9, 9]}]})";
    EXPECT_TRUE(says(lines_of(pack), {"scenes/2d/quay.json", "'smoke' cannot be read"}))
        << joined(lines_of(pack));
}

TEST(pack_picture_check, a_scene_the_conversations_name_that_is_not_there_is_told) {
    const auto pack = copy_of("small-trade", "pcheck_nopan");
    fs::remove(pack / "scenes/2d/wickers.json");
    const auto lines = lines_of(pack);
    EXPECT_TRUE(
        says(lines, {"dialog/conversations.json", "'pan' names scenes/2d/wickers.json, which is "
                                                  "not there"}))
        << joined(lines);
}

TEST(pack_picture_check, a_picture_on_another_palette_than_the_menus_is_a_warning) {
    const auto pack = copy_of("small-trade", "pcheck_palette");
    auto other = read_picture(pack / "pictures/systems/wick.png");
    ASSERT_TRUE(other.pal);
    for (std::size_t i = 216; i < 240; ++i)
        other.pal->colors[i] = {1, 2, 3};
    write_png(pack / "pictures/systems/wick.png", other);
    const auto found = check_pack(pack);
    ASSERT_EQ(found.size(), 1u) << joined(lines_of(pack));
    EXPECT_TRUE(found[0].warning);
    EXPECT_FALSE(has_errors(found));
    EXPECT_EQ(found[0].file, "pictures/systems/wick.png");
    const auto line = format(found[0]);
    EXPECT_NE(
        line.find("its palette differs from the pack's (that of pictures/title.png, behind the "
                  "menus) in entries 216-239"),
        std::string::npos)
        << line;
    EXPECT_NE(line.find("starspeed-pack picture <in.png> pictures/systems/wick.png --palette "
                        "pictures/title.png"),
              std::string::npos)
        << line;
}

/// The menu background of `pack`, with `count` pixels (the first ones) naming `entry` and its
/// palette's colour for that entry set to `colour`.
void put_entry_in_background(const fs::path& pack, int entry, int count,
                             const content::rgb& colour) {
    auto title = read_picture(pack / "pictures/title.png");
    ASSERT_TRUE(title.pal);
    title.pal->colors[static_cast<std::size_t>(entry)] = colour;
    for (int i = 0; i < count; ++i)
        title.pixels[static_cast<std::size_t>(i)] = static_cast<std::uint8_t>(entry);
    write_png(pack / "pictures/title.png", title);
}

TEST(pack_picture_check, a_menu_picture_that_names_the_toolkits_entries_is_a_warning_once_a_place) {
    const auto pack = copy_of("small-trade", "pcheck_toolkit");
    put_entry_in_background(pack, 249, 500, {2, 4, 12});
    const auto found = check_pack(pack);
    // one for the menu page and one for the sequence, which names the picture twice
    ASSERT_EQ(found.size(), 2u) << joined(lines_of(pack));
    for (const auto& problem : found)
        EXPECT_TRUE(problem.warning);
    const auto line = format(found[0]);
    EXPECT_NE(line.find("warning: menus.json: page 'main_menu': pictures/title.png names the entry "
                        "249 (500 pixels)"),
              std::string::npos)
        << line;
    EXPECT_NE(line.find("the entries 240 to 255 are the toolkit's own colours"), std::string::npos)
        << line;
    EXPECT_NE(line.find("starspeed-pack picture <in.png> pictures/title.png --palette "
                        "pictures/title.png --size 640x360 --entries 1-239"),
              std::string::npos)
        << line;
    EXPECT_EQ(found[1].file, "sequences/title.json");
}

TEST(pack_picture_check, a_menu_picture_entry_that_is_the_toolkits_own_colour_is_not_told) {
    const auto pack = copy_of("small-trade", "pcheck_toolkit_same");
    put_entry_in_background(pack, 249, 500, {255, 255, 255}); // (the toolkit's entry 249)
    // (the other pictures now differ from the menus' palette in that entry, which is another
    // warning; it is not the toolkit's)
    EXPECT_EQ(joined(lines_of(pack)).find("toolkit's own colours"), std::string::npos)
        << joined(lines_of(pack));
}

TEST(pack_picture_check, a_picture_a_menu_does_not_draw_may_name_the_toolkits_entries) {
    const auto pack = copy_of("small-trade", "pcheck_toolkit_elsewhere");
    auto wick = read_picture(pack / "pictures/systems/wick.png");
    ASSERT_TRUE(wick.pal);
    wick.pal->colors[249] = {2, 4, 12};
    for (int i = 0; i < 300; ++i)
        wick.pixels[static_cast<std::size_t>(i)] = 249;
    write_png(pack / "pictures/systems/wick.png", wick);
    EXPECT_TRUE(lines_of(pack).empty()) << joined(lines_of(pack));
}

TEST(pack_picture_check, a_background_more_than_twice_its_space_is_a_warning) {
    const auto pack = copy_of("small-trade", "pcheck_big");
    make_palette_picture(pack / "pictures/title.png", 1300, 400);
    const auto found = check_pack(pack);
    ASSERT_EQ(found.size(), 1u) << joined(lines_of(pack));
    EXPECT_TRUE(found[0].warning);
    const auto line = format(found[0]);
    EXPECT_NE(line.find("warning: menus.json: page 'main_menu': pictures/title.png is 1300 by 400, "
                        "more than twice the space it is drawn in (640 by 360)"),
              std::string::npos)
        << line;
    EXPECT_NE(line.find("--size 640x360"), std::string::npos) << line;
    // twice the space is not more than twice
    make_palette_picture(pack / "pictures/title.png", 1280, 720);
    EXPECT_TRUE(lines_of(pack).empty()) << joined(lines_of(pack));
}

TEST(pack_picture_check, a_talk_button_cut_more_than_twice_the_page_is_a_warning) {
    const auto pack = copy_of("small-trade", "pcheck_cut");
    auto layout = nlohmann::json::parse(std::ifstream(pack / "layouts/talk.json"));
    ASSERT_TRUE(layout.contains("space"));
    const int across = layout["space"][0].get<int>();
    make_palette_picture(pack / "pictures/talk_buttons.png", 3 * across, 400);
    layout["sprites"]["button"] = {0, 0, 2 * across + 1, 40};
    std::ofstream(pack / "layouts/talk.json") << layout.dump(1);
    const auto lines = lines_of(pack);
    EXPECT_TRUE(says(lines, {"warning: layouts/talk.json: sprites 'button': is cut " +
                                 std::to_string(2 * across + 1) + " by 40",
                             "more than twice the page's space"}))
        << joined(lines);
}

} // namespace

#ifdef STARSPEED_LAUNCHER

namespace {

/// What the game prints on `--walk` of the pack in `pack` (its output and its stderr together).
std::string walk_output(const fs::path& pack) {
    const fs::path work = temp_root() / "pcheck_walk_run";
    fs::remove_all(work);
    fs::create_directories(work);
    const std::string command = "\"" + std::string(STARSPEED_LAUNCHER) + "\" --data \"" +
                                pack.string() + "\" --save-dir \"" + (work / "saves").string() +
                                "\" --settings \"" + (work / "no_settings.toml").string() +
                                "\" --no-sound --seed 3 --walk";
    // (Its exit status is not asked: what it printed is.)
    starspeed::test_files::run_program(command, work / "out.txt");
    return starspeed::test_files::printed_text(work / "out.txt");
}

/// How many times `part` is in `text`.
int times(const std::string& text, const std::string& part) {
    int n = 0;
    for (auto at = text.find(part); at != std::string::npos; at = text.find(part, at + 1))
        ++n;
    return n;
}

TEST(pack_picture_check,
     a_picture_in_full_colour_on_the_chart_in_the_room_or_the_cockpit_is_judged) {
    const auto pack = copy_of("small-flight", "pcheck_views");
    const auto name_view = [&pack](const std::string& file, const std::string& key) {
        std::ifstream in(pack / file);
        auto text = std::string(std::istreambuf_iterator<char>(in), {});
        in.close();
        const auto at = text.find(key);
        ASSERT_NE(at, std::string::npos) << file;
        text.insert(at, "\"full_colour\": \"view\", ");
        std::ofstream(pack / file) << text;
    };
    name_view("content/cockpit.json", R"("picture": "cockpit")");
    name_view("layouts/chart.json", R"("picture": "chart_table")");
    name_view("layouts/engine_room.json", R"("backdrop": "room_back")");
    const std::vector<std::string> files{"content/cockpit.json", "layouts/chart.json",
                                         "layouts/engine_room.json"};
    auto lines = lines_of(pack);
    for (const auto& file : files)
        EXPECT_TRUE(says(lines, {file, "pictures/view.png"})) << file << "\n" << joined(lines);
    write_rgba_picture(pack / "pictures/view.png", 1280, 720,
                       [](int x, int y) { return std::array<int, 4>{x % 256, y % 256, 90, 255}; });
    EXPECT_TRUE(lines_of(pack).empty()) << joined(lines_of(pack));
}

/// Changes a JSON file of a pack.
void change_json(const fs::path& file, const std::function<void(nlohmann::json&)>& change) {
    auto in = nlohmann::json::parse(std::ifstream(file));
    change(in);
    std::ofstream(file) << in.dump(1);
}

/// A copy of `small-flight` whose cockpit has a dial, a craft's panel and a missile's.
fs::path pack_with_dials(const std::string& name) {
    const auto pack = copy_of("small-flight", name);
    for (const char* picture : {"dial", "craft", "missile"})
        fs::copy_file(pack / "pictures/cockpit.png",
                      pack / "pictures" / (std::string(picture) + ".png"));
    change_json(pack / "content/cockpit.json",
                [](nlohmann::json& in) { in["bracket_picture"] = "missile"; });
    change_json(pack / "layouts/cockpit.json", [](nlohmann::json& in) {
        in["dials"] = nlohmann::json::parse(R"([{"kind": "gauge", "at": [300, 280],
            "picture": "dial", "frame": [16, 16], "face": [0, 0], "source": "power", "full": 100,
            "needles": {"count": 4, "columns": 4, "cut": [0, 16]}}])");
        in["crafts"] = nlohmann::json::parse(R"([{"craft": 0, "panel": "craft"}])");
    });
    return pack;
}

/// The pack at `pack` says `format = 12`, and draws in full colour.
void say_full_colour(const fs::path& pack) {
    std::stringstream text;
    text << std::ifstream(pack / "game.toml").rdbuf();
    auto toml = std::regex_replace(text.str(), std::regex("(^|\n)format = \\d+"), "$1format = 12");
    if (!toml.contains("truecolour = true"))
        toml = std::regex_replace(toml, std::regex("\\[display\\]\n"),
                                  "[display]\ntruecolour = true\n");
    std::ofstream(pack / "game.toml") << toml;
}

TEST(pack_picture_check, a_cockpits_part_in_full_colour_needs_its_format_and_the_game_is_played) {
    EXPECT_TRUE(lines_of(pack_with_dials("pcheck_dials")).empty())
        << joined(lines_of(pack_with_dials("pcheck_dials")));
    const std::vector<std::array<std::string, 2>> parts{{"cockpit", "content/cockpit.json"},
                                                        {"missile", "content/cockpit.json"},
                                                        {"dial", "layouts/cockpit.json"},
                                                        {"craft", "layouts/cockpit.json"}};
    for (const auto& [picture, file] : parts) {
        const auto pack = pack_with_dials("pcheck_dials_" + picture);
        make_full_colour(pack / "pictures" / (picture + ".png"));
        const auto lines = lines_of(pack);
        EXPECT_TRUE(says(lines, {"game.toml", "format = 12", file, "pictures/" + picture + ".png"}))
            << joined(lines);
        say_full_colour(pack);
        EXPECT_TRUE(lines_of(pack).empty()) << joined(lines_of(pack));
        const auto said = walk_output(pack);
        EXPECT_NE(said.find("walk: "), std::string::npos) << said;
    }
}

TEST(pack_picture_check, a_3d_scenes_own_cockpit_in_full_colour_is_taken) {
    const auto pack = pack_with_dials("pcheck_scene_cockpit");
    for (const char* own : {"seat", "seat_dial"})
        fs::copy_file(pack / "pictures/dial.png", pack / "pictures" / (std::string(own) + ".png"));
    fs::create_directories(pack / "layouts/cockpits");
    fs::copy_file(pack / "layouts/cockpit.json", pack / "layouts/cockpits/seat.json");
    change_json(pack / "layouts/cockpits/seat.json",
                [](nlohmann::json& in) { in["dials"][0]["picture"] = "seat_dial"; });
    change_json(pack / "scenes/3d/ashgate_hail.json", [](nlohmann::json& in) {
        in["cockpits"]["seat"]["layout"] = "seat";
        in["cockpits"]["seat"]["picture"] = "seat";
    });
    make_full_colour(pack / "pictures/seat.png");
    make_full_colour(pack / "pictures/seat_dial.png");
    EXPECT_TRUE(says(lines_of(pack), {"format = 12"})) << joined(lines_of(pack));
    say_full_colour(pack);
    const auto lines = lines_of(pack);
    EXPECT_FALSE(says(lines, {"seat_dial.png"})) << joined(lines);
    EXPECT_FALSE(says(lines, {"error"})) << joined(lines);
}

TEST(pack_picture_check, a_trading_page_with_no_palette_is_refused_and_one_with_a_palette_is_not) {
    const auto pack = copy_of("small-trade", "pcheck_trade_colours");
    make_full_colour(pack / "pictures/trade_back.png");
    EXPECT_TRUE(lines_of(pack).empty()) << joined(lines_of(pack));
    make_full_colour(pack / "pictures/trade_sheet.png");
    const auto lines = lines_of(pack);
    EXPECT_TRUE(
        says(lines, {"layouts/trade.json", "pictures/trade_back.png", "pictures/trade_sheet.png"}))
        << joined(lines);
    const auto said = walk_output(pack);
    EXPECT_NE(said.find("pictures/trade_sheet.png"), std::string::npos) << said;
    EXPECT_EQ(said.find("walk: "), std::string::npos) << said;
}

TEST(pack_picture_check, a_packs_colours_file_is_checked_and_its_pictures_are_held_to_it) {
    const auto pack = copy_of("small-flight", "pcheck_colours");
    const auto title = read_picture(pack / "pictures/title.png");
    const auto now = title.pal->colors[20];
    const auto write_colours = [&pack](const std::string& gold) {
        std::ofstream(pack / "colours.json") << "{\"named_colours\": {\"gold\": " << gold << "}}";
    };
    const auto with_entry = [](int r, int g, int b) {
        return nlohmann::json({{"rgb", {r, g, b}}, {"entry", 20}}).dump();
    };
    // The colour the pictures have there already, and one with no entry, change nothing.
    write_colours(with_entry(now.r, now.g, now.b));
    EXPECT_TRUE(lines_of(pack).empty()) << joined(lines_of(pack));
    write_colours("[1, 2, 3]");
    EXPECT_TRUE(lines_of(pack).empty()) << joined(lines_of(pack));
    // Another is told of each picture that has the old one, and the pack tool brings one onto it.
    write_colours(with_entry(now.r ^ 255, now.g, now.b));
    EXPECT_TRUE(says(lines_of(pack), {"warning: pictures/title.png", "colours.json", "entries 20"}))
        << joined(lines_of(pack));
    const auto pal = read_palette(pack / "colours.json");
    ASSERT_TRUE(pal) << pal.error().message;
    EXPECT_EQ(pal->colors[20].r, now.r ^ 255);
    EXPECT_EQ(pal->colors[21], title.pal->colors[21]);
    // A bad file stops the check's reading and the game.
    write_colours("[1, 2]");
    EXPECT_TRUE(says(lines_of(pack), {"colours.json", "'gold'"})) << joined(lines_of(pack));
    EXPECT_EQ(walk_output(pack).find("walk: "), std::string::npos);
}

TEST(pack_picture_notes,
     a_picture_the_game_leaves_out_is_said_once_on_stderr_and_a_good_pack_says_nothing) {
    const auto good = walk_output(copy_of("small-trade", "pnote_good"));
    EXPECT_NE(good.find("walk: "), std::string::npos) << "the walk was not run\n" << good;
    EXPECT_EQ(good.find("palette picture"), std::string::npos) << good;
    const auto pack = copy_of("small-trade", "pnote_walk");
    make_full_colour(pack / "pictures/title.png");
    make_full_colour(pack / "pictures/systems/quay.png");
    make_full_colour(pack / "pictures/chart_table.png");
    const auto said = walk_output(pack);
    EXPECT_EQ(times(said, "the menu's background pictures/title.png is a full-colour picture"), 1)
        << said;
    EXPECT_EQ(
        times(said, "the system page's picture pictures/systems/quay.png is a full-colour picture"),
        1)
        << said;
    EXPECT_EQ(times(said, "the chart's map pictures/chart_table.png is a full-colour picture"), 1)
        << said;
}

TEST(pack_picture_notes, an_ending_that_cannot_be_made_is_said_once_with_the_readers_words) {
    const auto pack = copy_of("small-trade", "pnote_ending");
    fs::copy_file(pack / "pictures/ending.png", pack / "pictures/ending_glow.png");
    make_full_colour(pack / "pictures/ending_glow.png", 8, 8);
    const auto said = walk_output(pack);
    EXPECT_EQ(times(said, "the planet's glow (pictures/ending_glow.png) is 8 by 8"), 1) << said;
    // (One that is right is made, its pictures in full colour.)
    make_full_colour(pack / "pictures/ending.png");
    make_full_colour(pack / "scenes/2d/ending_picture.png");
    fs::remove(pack / "pictures/ending_glow.png");
    const auto made = walk_output(pack);
    EXPECT_EQ(times(made, "the ending cannot be made"), 0) << made;
}

} // namespace

#endif
