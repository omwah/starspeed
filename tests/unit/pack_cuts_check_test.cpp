// What `starspeed-pack check` says when the cut rectangles and sizes a pack's layouts and scenes
// give do not fit the pictures they are cut from or the places they are drawn in: the trading
// page's sheet, buttons and words, the talk page's button cuts, a speaker's frames and a terrain's
// picture. Each is made by changing one file of an example pack.
#include "content/content.h"
#include "formats/modern/png_read.h"
#include "pack/pack_tool.h"
#include "pack_picture_files.h"
#include "temp_root.h"

#include <algorithm>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <functional>
#include <gtest/gtest.h>
#include <iterator>
#include <nlohmann/json.hpp>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

namespace {

namespace fs = std::filesystem;
using nlohmann::json;
using namespace starspeed::tools::pack;
using namespace starspeed::test_files;
namespace content = starspeed::content;

const fs::path source = STARSPEED_SOURCE_DIR;

/// A copy of an example pack to change.
fs::path copy_of(const std::string& name) {
    const fs::path to = temp_root() / name;
    fs::remove_all(to);
    fs::copy(source / "packs/examples/small-trade", to, fs::copy_options::recursive);
    return to;
}

/// Changes the JSON file `file` of `pack` by `change`.
void edit(const fs::path& pack, const std::string& file, const std::function<void(json&)>& change) {
    json in;
    {
        std::ifstream read(pack / file);
        in = json::parse(read);
    }
    change(in);
    std::ofstream(pack / file) << in.dump(1);
}

content::image read_picture(const fs::path& file) {
    std::ifstream in(file, std::ios::binary);
    const std::vector<std::uint8_t> bytes((std::istreambuf_iterator<char>(in)),
                                          std::istreambuf_iterator<char>());
    const auto image = starspeed::formats::decode_png(bytes);
    EXPECT_TRUE(image) << file;
    return image ? *image : content::image{};
}

/// Makes the picture at `file` `width` by `height`, its old pixels in the corner they fit and entry
/// 0 (clear) elsewhere, on its own palette.
void resize_picture(const fs::path& file, int width, int height) {
    const auto old = read_picture(file);
    write_palette_picture(file, width, height, *old.pal, [&](int x, int y) {
        return x < old.width && y < old.height
                   ? static_cast<int>(old.pixels[static_cast<std::size_t>(y * old.width + x)])
                   : 0;
    });
}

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

/// Whether the first problem found that says all of `parts` is a warning (true) or an error.
bool is_warning(const fs::path& pack, const std::string& part) {
    for (const auto& p : check_pack(pack))
        if (format(p).find(part) != std::string::npos)
            return p.warning;
    ADD_FAILURE() << "no line says " << part << "\n" << joined(lines_of(pack));
    return false;
}

TEST(pack_cuts_check, the_examples_say_nothing_of_their_cuts) {
    EXPECT_TRUE(lines_of(copy_of("cuts_good")).empty()) << joined(lines_of(copy_of("cuts_good")));
}

// ---- the trading page

TEST(pack_cuts_check, button_pieces_that_are_not_the_size_of_the_buttons_are_a_warning) {
    const auto pack = copy_of("cuts_buttons");
    edit(pack, "layouts/trade.json", [](json& in) {
        in["pieces"]["button"] = {0, 40, 28, 28};
        in["pieces"]["marked_button"] = {64, 40, 28, 28};
        in["pieces"]["blinked_button"] = {128, 40, 28, 28};
        in["pieces"]["blink_area"] = {2, 2, 24, 24};
    });
    const auto lines = lines_of(pack);
    for (const char* piece : {"pieces.button", "pieces.marked_button", "pieces.blinked_button"})
        EXPECT_TRUE(
            says(lines, {"warning: layouts/trade.json: " + std::string(piece) +
                             ": is 28 by 28, and the game draws it on each button at its "
                             "own size",
                         "page.buttons[1, 4] are 63 by 24; page.buttons[0, 2, 3] are 64 by 24",
                         "a label wider than the picture runs outside it"}))
            << joined(lines);
    // the words wider than the small picture
    EXPECT_TRUE(says(lines, {"warning: layouts/trade.json: words.buttons[1]: the label 'Clear' is",
                             "centred on the picture",
                             "but its button is 63 wide (the click area) and its picture 28 wide",
                             "the label runs outside the button"}))
        << joined(lines);
    EXPECT_TRUE(says(lines, {"words.resource_buttons[2]", "the label 'Back' is"})) << joined(lines);
}

TEST(pack_cuts_check, a_piece_of_the_size_of_the_buttons_within_two_units_is_not_told) {
    const auto pack = copy_of("cuts_slack");
    edit(pack, "layouts/trade.json", [](json& in) {
        in["pieces"]["button"] = {0, 40, 62, 22};
        in["pieces"]["marked_button"] = {64, 40, 62, 22};
        in["pieces"]["blinked_button"] = {128, 40, 62, 22};
        in["pieces"]["blink_area"] = {2, 2, 58, 18};
    });
    EXPECT_TRUE(lines_of(pack).empty()) << joined(lines_of(pack));
}

TEST(pack_cuts_check, a_piece_or_item_picture_outside_the_sheet_is_an_error) {
    const auto pack = copy_of("cuts_outside");
    edit(pack, "layouts/trade.json", [](json& in) {
        in["pieces"]["marker"] = {230, 40, 8, 13};
        in["items"]["cuts"][2] = {64, 240, 32, 32};
    });
    const auto lines = lines_of(pack);
    EXPECT_TRUE(says(lines, {"layouts/trade.json: pieces.marker: the cut [230, 40, 8, 13] is not "
                             "inside the sheet pictures/trade_sheet.png (232 by 250)",
                             "starspeed-pack picture <in.png> pictures/trade_sheet.png --palette",
                             "--size 238x272", "or change the cut"}))
        << joined(lines);
    EXPECT_TRUE(says(lines, {"layouts/trade.json: items.cuts[2]: the cut [64, 240, 32, 32] is not "
                             "inside the sheet"}))
        << joined(lines);
    EXPECT_FALSE(is_warning(pack, "pieces.marker: the cut"));
}

TEST(pack_cuts_check, a_sheet_much_larger_than_what_is_cut_from_it_is_a_warning) {
    const auto pack = copy_of("cuts_sheet");
    resize_picture(pack / "pictures/trade_sheet.png", 928, 1000);
    const auto lines = lines_of(pack);
    EXPECT_TRUE(says(lines, {"warning: layouts/trade.json: pictures.sheet: the cuts reach only "
                             "221 by 244 of the sheet pictures/trade_sheet.png (928 by 1000, 5% of "
                             "it)",
                             "--size 221x244", "or change the cuts"}))
        << joined(lines);
    // twice what the cuts reach is not more than twice
    resize_picture(pack / "pictures/trade_sheet.png", 442, 488);
    EXPECT_TRUE(lines_of(pack).empty()) << joined(lines_of(pack));
}

TEST(pack_cuts_check, a_button_word_wider_than_its_button_is_a_warning) {
    const auto pack = copy_of("cuts_label");
    edit(pack, "layouts/trade.json", [](json& in) {
        in["words"]["buttons"][0] = "Deal with everything on the table";
        in["words"]["resource_buttons"][2] = "Back to the components";
    });
    const auto lines = lines_of(pack);
    EXPECT_TRUE(says(lines, {"warning: layouts/trade.json: words.buttons[0]: the label 'Deal with "
                             "everything on the table' is",
                             "units wide in the buttons' font ('body', 1), centred on the picture",
                             "but its button is 64 wide (the click area) and its picture 64 wide"}))
        << joined(lines);
    EXPECT_TRUE(says(lines, {"words.resource_buttons[2]", "'Back to the components'"}))
        << joined(lines);
    // a word that fits is not told
    EXPECT_FALSE(says(lines, {"'Clear'"})) << joined(lines);
}

TEST(pack_cuts_check, an_extra_button_label_is_measured_against_the_button) {
    const auto pack = copy_of("cuts_extra");
    edit(pack, "layouts/trade.json", [](json& in) {
        in["extra_buttons"] = json::array({{{"label", "Open the ship's engine room"},
                                            {"place", {10, 200}},
                                            {"target", "engine_room"}}});
    });
    const auto lines = lines_of(pack);
    EXPECT_TRUE(says(lines, {"extra_buttons[0].label: the label 'Open the ship's engine room' is"}))
        << joined(lines);
}

TEST(pack_cuts_check, a_row_or_caption_word_wider_than_its_place_is_a_warning) {
    const auto pack = copy_of("cuts_rows");
    edit(pack, "layouts/trade.json", [](json& in) {
        in["words"]["count"] = "%2d held in the hold of the ship %2d";
        in["words"]["about"][0] = std::string(120, 'W');
    });
    const auto lines = lines_of(pack);
    EXPECT_TRUE(
        says(lines, {"warning: layouts/trade.json: words.count: a row's words ('",
                     "held in the hold of the ship",
                     "in the labels' font ('body', 1), and the row has", "to its far edge"}))
        << joined(lines);
    EXPECT_TRUE(says(lines, {"warning: layouts/trade.json: words.about[0]: 'WWWW",
                             "the caption it is said in is 480 wide (page.caption.width)"}))
        << joined(lines);
}

// ---- the talk page

TEST(pack_cuts_check, a_button_cut_not_the_size_of_its_places_is_a_warning) {
    const auto pack = copy_of("cuts_talk");
    edit(pack, "layouts/talk.json", [](json& in) {
        in["sprites"]["button"] = {0, 6, 560, 24};
        in["sprites"]["button_lit"] = {0, 34, 560, 24};
        in["sprites"]["right_button"] = {0, 56, 270, 24};
    });
    const auto lines = lines_of(pack);
    EXPECT_TRUE(says(lines, {"warning: layouts/talk.json: sprites 'button': is cut 560 by 24",
                             "the corner of the choices' places", "places[2, 3, 4] are 560 by 28",
                             "the picture does not fill its place"}))
        << joined(lines);
    EXPECT_TRUE(says(lines, {"sprites 'button_lit': is cut 560 by 24"})) << joined(lines);
    EXPECT_TRUE(says(lines, {"sprites 'right_button': is cut 270 by 24",
                             "the corner of the buttons' places", "places[5, 6] are 270 by 28"}))
        << joined(lines);
    EXPECT_TRUE(is_warning(pack, "sprites 'button': is cut"));
}

TEST(pack_cuts_check, a_talk_cut_outside_the_buttons_picture_is_an_error) {
    const auto pack = copy_of("cuts_talk_outside");
    edit(pack, "layouts/talk.json", [](json& in) { in["sprites"]["button"] = {0, 100, 560, 28}; });
    const auto lines = lines_of(pack);
    EXPECT_TRUE(
        says(lines, {"layouts/talk.json: sprites 'button': the cut [0, 100, 560, 28] is not "
                     "inside the buttons' picture pictures/talk_buttons.png (560 by 116)",
                     "--size 560x128"}))
        << joined(lines);
    EXPECT_FALSE(is_warning(pack, "sprites 'button': the cut"));
}

TEST(pack_cuts_check, a_label_is_measured_to_the_edge_of_its_buttons_picture) {
    const auto pack = copy_of("cuts_talk_label");
    edit(pack, "layouts/talk.json", [](json& in) {
        in["sprites"]["button"] = {0, 0, 300, 28};
        in["sprites"]["button_lit"] = {0, 28, 300, 28};
    });
    const auto lines = lines_of(pack);
    EXPECT_TRUE(
        says(lines, {"sprites 'button': is cut 300 by 28", "places[2, 3, 4] are 560 by 28"}))
        << joined(lines);
}

// ---- scenes

TEST(pack_cuts_check, a_frame_outside_its_picture_is_an_error_told_once_with_the_fix) {
    const auto pack = copy_of("cuts_frame_outside");
    edit(pack, "scenes/quayfolk.json", [](json& in) { in["frames"][3] = {288, 0, 120, 150}; });
    const auto lines = lines_of(pack);
    EXPECT_TRUE(says(lines, {"scenes/quayfolk.json: frames[3]: the frame [288, 0, 120, 150] is not "
                             "inside the picture scenes/quayfolk.png (384 by 150)",
                             "--size 408x150"}))
        << joined(lines);
    EXPECT_EQ(std::ranges::count_if(lines,
                                    [](const std::string& l) {
                                        return l.find("scenes/quayfolk.json") == 0 ||
                                               l.find(": scenes/quayfolk.json") !=
                                                   std::string::npos;
                                    }),
              1)
        << joined(lines);
    EXPECT_FALSE(is_warning(pack, "frames[3]: the frame"));
}

TEST(pack_cuts_check, frames_that_cover_a_small_part_of_their_picture_are_a_warning) {
    const auto pack = copy_of("cuts_frames_small");
    resize_picture(pack / "scenes/quayfolk.png", 2172, 724);
    const auto lines = lines_of(pack);
    EXPECT_TRUE(
        says(lines, {"warning: scenes/quayfolk.json: frames: the frames cover only 3% of the "
                     "picture scenes/quayfolk.png (they reach 384 by 150 of its 2172 by "
                     "724)",
                     "Scale the sheet to 384 by 150", "--size 384x150", "or change the frames"}))
        << joined(lines);
    // exactly twice is not more than twice
    resize_picture(pack / "scenes/quayfolk.png", 768, 300);
    EXPECT_TRUE(lines_of(pack).empty()) << joined(lines_of(pack));
}

TEST(pack_cuts_check, a_frame_that_is_all_clear_or_one_colour_is_a_warning) {
    const auto pack = copy_of("cuts_frames_blank");
    auto image = read_picture(pack / "scenes/quayfolk.png");
    for (int y = 0; y < image.height; ++y) {
        for (int x = 288; x < 384; ++x)
            image.pixels[static_cast<std::size_t>(y * image.width + x)] = 0;
        for (int x = 96; x < 192; ++x)
            image.pixels[static_cast<std::size_t>(y * image.width + x)] = 17;
    }
    write_png(pack / "scenes/quayfolk.png", image);
    const auto lines = lines_of(pack);
    EXPECT_TRUE(says(lines, {"warning: scenes/quayfolk.json: frames[3]: frame 3 of quayfolk shows "
                             "nothing: it is all clear (entry 0)"}))
        << joined(lines);
    EXPECT_TRUE(says(lines, {"warning: scenes/quayfolk.json: frames[1]: frame 1 of quayfolk is all "
                             "one colour (entry 17)"}))
        << joined(lines);
    // the other scene is not told
    EXPECT_FALSE(says(lines, {"wickers"})) << joined(lines);
}

TEST(pack_cuts_check, a_terrain_picture_not_the_size_it_is_drawn_at_is_a_warning) {
    const auto pack = copy_of("cuts_terrain");
    resize_picture(pack / "scenes/quay.png", 1536, 1024);
    const auto lines = lines_of(pack);
    EXPECT_TRUE(
        says(lines, {"warning: scenes/quay.json: picture: scenes/quay.png is 1536 by 1024, but "
                     "the scene's 'size' note says 320 by 180, and the talk page's space is "
                     "640 by 360 and the scene starts at 0,0 (layouts/talk.json), so only "
                     "640 by 360 of the picture is inside the page",
                     "--size 320x180"}))
        << joined(lines);
    // a picture the size of the note that lies inside the page is silent, and so is one that
    // fills the page when it has no note
    resize_picture(pack / "scenes/quay.png", 320, 180);
    EXPECT_TRUE(lines_of(pack).empty()) << joined(lines_of(pack));
    edit(pack, "scenes/quay.json", [](json& in) { in.erase("size"); });
    resize_picture(pack / "scenes/quay.png", 640, 360);
    EXPECT_TRUE(lines_of(pack).empty()) << joined(lines_of(pack));
}

TEST(pack_cuts_check, a_terrain_picture_that_differs_from_its_note_only_is_told_by_the_note) {
    const auto pack = copy_of("cuts_terrain_note");
    resize_picture(pack / "scenes/wick.png", 300, 180);
    const auto lines = lines_of(pack);
    EXPECT_TRUE(says(lines, {"scenes/wick.json: picture: scenes/wick.png is 300 by 180, but the "
                             "scene's 'size' note says 320 by 180:",
                             "--size 320x180"}))
        << joined(lines);
    EXPECT_TRUE(says(lines, {"leaving the rest of the scene clear"})) << joined(lines);
    EXPECT_FALSE(says(lines, {"cutting off"})) << joined(lines);
}

} // namespace

// ---- `starspeed-pack cuts`

namespace {

/// What `starspeed-pack cuts` prints (and its status) for `pack`, with the files written to `to`.
struct cuts_run {
    int status;
    std::string out, err;
};

cuts_run run_cuts(const fs::path& pack, const fs::path& to) {
    fs::remove_all(to);
    std::ostringstream out, err;
    const int status = run({"cuts", pack.string(), to.string()}, out, err);
    return {status, out.str(), err.str()};
}

using size = std::pair<int, int>;

/// The size of the PNG at `file`, 0 by 0 if it is not there.
size png_size(const fs::path& file) {
    if (!fs::exists(file))
        return {0, 0};
    const auto image = read_picture(file);
    return {image.width, image.height};
}

TEST(pack_cuts_tool, it_writes_every_cut_scaled_up_with_a_contact_sheet_and_a_line_for_each) {
    const auto pack = copy_of("cuts_tool");
    const auto to = temp_root() / "cuts_tool_out";
    const auto done = run_cuts(pack, to);
    ASSERT_EQ(done.status, 0) << done.err;
    EXPECT_EQ(png_size(to / "trade_pieces_button.png"), (size{128, 48}));
    EXPECT_EQ(png_size(to / "trade_pieces_marker.png"), (size{16, 26}));
    EXPECT_EQ(png_size(to / "trade_items_cuts_0.png"), (size{64, 64}));
    EXPECT_EQ(png_size(to / "talk_button.png"), (size{1120, 56}));
    EXPECT_EQ(png_size(to / "talk_scroll_up.png"), (size{56, 64}));
    EXPECT_EQ(png_size(to / "speaker_quayfolk_0.png"), (size{192, 300}));
    EXPECT_EQ(png_size(to / "speaker_wickers_3.png"), (size{192, 300}));
    EXPECT_EQ(png_size(to / "terrain_quay.png"), (size{640, 360}));
    const auto contact = png_size(to / "contact.png");
    EXPECT_GE(contact.first, 1280);
    EXPECT_GT(contact.second, 300);
    EXPECT_NE(done.out.find("trade_pieces_button.png: pieces.button [0, 40, 64, 24] of "
                            "pictures/trade_sheet.png, is 64 by 24, drawn into the page's buttons "
                            "(page.buttons, extra_buttons) (63 by 24, 64 by 24): sizes agree"),
              std::string::npos)
        << done.out;
    EXPECT_NE(done.out.find("talk_button.png: sprites.button [0, 0, 560, 28] of "
                            "pictures/talk_buttons.png, is 560 by 28, drawn into the choices' "
                            "places (places) (560 by 28): sizes agree"),
              std::string::npos)
        << done.out;
    EXPECT_NE(done.out.find("terrain_quay.png: scene quay of scenes/quay.png (320 by 180), is "
                            "320 by 180, drawn into the scene's 'size' note and the talk page's "
                            "space from the scene's corner (320 by 180): sizes agree"),
              std::string::npos)
        << done.out;
    EXPECT_NE(done.out.find("pieces.marker [200, 40, 8, 13] of pictures/trade_sheet.png, drawn at "
                            "its own size"),
              std::string::npos)
        << done.out;
    EXPECT_NE(done.out.find("contact.png: "), std::string::npos) << done.out;
}

TEST(pack_cuts_tool, a_cut_that_is_not_the_size_of_its_place_is_told_and_one_outside_not_drawn) {
    const auto pack = copy_of("cuts_tool_bad");
    edit(pack, "layouts/trade.json", [](json& in) {
        in["pieces"]["button"] = {0, 40, 28, 28};
        in["pieces"]["marker"] = {230, 40, 8, 13};
    });
    edit(pack, "layouts/talk.json", [](json& in) { in["sprites"]["button"] = {0, 6, 560, 24}; });
    const auto to = temp_root() / "cuts_tool_bad_out";
    const auto done = run_cuts(pack, to);
    ASSERT_EQ(done.status, 0) << done.err;
    EXPECT_NE(done.out.find("trade_pieces_button.png: pieces.button [0, 40, 28, 28] of "
                            "pictures/trade_sheet.png, is 28 by 28, drawn into the page's buttons"),
              std::string::npos)
        << done.out;
    EXPECT_NE(done.out.find("(63 by 24, 64 by 24): sizes differ"), std::string::npos) << done.out;
    EXPECT_NE(done.out.find("talk_button.png: sprites.button [0, 6, 560, 24]"), std::string::npos)
        << done.out;
    EXPECT_NE(done.out.find("pieces.marker [230, 40, 8, 13] of pictures/trade_sheet.png (232 by "
                            "250): not drawn: the cut is not inside the picture"),
              std::string::npos)
        << done.out;
    EXPECT_FALSE(fs::exists(to / "trade_pieces_marker.png"));
    EXPECT_TRUE(fs::exists(to / "trade_pieces_button.png"));
}

TEST(pack_cuts_tool, a_terrain_is_scaled_to_640_wide_and_a_bad_command_line_is_refused) {
    const auto pack = copy_of("cuts_tool_terrain");
    resize_picture(pack / "scenes/quay.png", 1536, 1024);
    const auto to = temp_root() / "cuts_tool_terrain_out";
    const auto done = run_cuts(pack, to);
    ASSERT_EQ(done.status, 0) << done.err;
    EXPECT_EQ(png_size(to / "terrain_quay.png"), (size{640, 427}));
    EXPECT_NE(done.out.find("is 1536 by 1024, drawn into the scene's 'size' note and the talk "
                            "page's space from the scene's corner (320 by 180): sizes differ"),
              std::string::npos)
        << done.out;
    std::ostringstream out, err;
    EXPECT_EQ(run({"cuts", pack.string()}, out, err), 2);
    EXPECT_EQ(run({"cuts", (pack / "nothing").string(), to.string()}, out, err), 1);
    EXPECT_NE(err.str().find("is not a directory"), std::string::npos) << err.str();
}

} // namespace
