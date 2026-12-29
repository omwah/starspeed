// What `starspeed-pack check` says when the cut rectangles and sizes a pack's layouts and scenes
// give do not fit the pictures they are cut from or the places they are drawn in: the trading
// page's sheet, buttons and words, the talk page's button cuts, a speaker's frames and a terrain's
// picture. Each is made by changing one file of an example pack.
#include "content/content.h"
#include "pack/pack_tool.h"
#include "pack_picture_files.h"
#include "temp_root.h"
#include "wide/formats/png_read.h"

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
fs::path copy_of(const std::string& name, const std::string& example = "small-trade") {
    const fs::path to = temp_root() / name;
    fs::remove_all(to);
    fs::copy(source / "packs/examples" / example, to, fs::copy_options::recursive);
    return to;
}

/// A copy of the small-trade example whose speaker of the quay is a flip-book on the game's
/// palette, in the place of the sprite in full colour it ships: for the checks of a flip-book.
fs::path copy_with_flip_book(const std::string& name) {
    const auto pack = copy_of(name);
    for (const char* file : {"quayfolk.json", "quayfolk.png"}) {
        fs::copy_file(source / "tests/fixtures/scenes" / file, pack / "scenes/2d" / file,
                      fs::copy_options::overwrite_existing);
        fs::remove(pack / "sprites" / file);
    }
    return pack;
}

/// A copy of the small-trade example whose trading page is of two pages (its tables, the resources
/// page and the other-table button), as the example's was before it became one page: for the checks
/// of what only that kind of page has.
fs::path copy_of_two_pages(const std::string& name) {
    const auto pack = copy_of(name);
    fs::copy_file(source / "tests/fixtures/layouts/small_trade_two_pages.json",
                  pack / "layouts/trade.json", fs::copy_options::overwrite_existing);
    return pack;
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
    const auto flight = copy_of("cuts_good_flight", "small-flight");
    EXPECT_TRUE(lines_of(flight).empty()) << joined(lines_of(flight));
}

// ---- the trading page

TEST(pack_cuts_check, button_pieces_that_are_not_the_size_of_the_buttons_are_a_warning) {
    const auto pack = copy_of_two_pages("cuts_buttons");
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

TEST(pack_cuts_check, a_cut_reaching_past_the_sheet_is_a_warning_that_does_not_say_to_rescale) {
    const auto pack = copy_of("cuts_past");
    edit(pack, "layouts/trade.json", [](json& in) {
        in["pieces"]["marker"] = {230, 40, 8, 13};
        in["items"]["cuts"][2] = {64, 240, 32, 32};
    });
    const auto lines = lines_of(pack);
    // (the game draws what lies outside the sheet as clear: the rest of the piece is shown)
    EXPECT_TRUE(says(lines, {"warning: layouts/trade.json: pieces.marker: the cut [230, 40, 8, 13] "
                             "reaches past the edge of the sheet pictures/trade_sheet.png (232 by "
                             "250): the game draws what lies outside as clear",
                             "the picture is 232 by 250 and the cuts reach 238 by 272",
                             "change the layout's cuts to the picture's own size, or redraw the "
                             "sheet to the layout's grid"}))
        << joined(lines);
    EXPECT_TRUE(says(lines, {"layouts/trade.json: items.cuts[2]: the cut [64, 240, 32, 32] reaches "
                             "past the edge of the sheet"}))
        << joined(lines);
    // (no size that would shrink the sheet and move every other cut is offered)
    EXPECT_FALSE(says(lines, {"--size"})) << joined(lines);
    EXPECT_TRUE(is_warning(pack, "pieces.marker: the cut"));
    EXPECT_FALSE(has_errors(check_pack(pack)));
    // one row too long is the same
    const auto bar = copy_of("cuts_past_bar");
    edit(bar, "layouts/trade.json", [](json& in) { in["pieces"]["bar"] = {216, 40, 5, 211}; });
    EXPECT_TRUE(is_warning(bar, "pieces.bar: the cut [216, 40, 5, 211] reaches past"));
    EXPECT_FALSE(has_errors(check_pack(bar)));
}

TEST(pack_cuts_check, a_cut_wholly_outside_the_sheet_is_an_error) {
    const auto pack = copy_of("cuts_outside");
    edit(pack, "layouts/trade.json", [](json& in) { in["pieces"]["marker"] = {300, 40, 8, 13}; });
    const auto lines = lines_of(pack);
    EXPECT_TRUE(says(lines, {"layouts/trade.json: pieces.marker: the cut [300, 40, 8, 13] is "
                             "wholly outside the sheet pictures/trade_sheet.png (232 by 250): "
                             "nothing of it is drawn",
                             "the picture is 232 by 250 and the cuts reach 308 by 244"}))
        << joined(lines);
    EXPECT_FALSE(is_warning(pack, "pieces.marker: the cut"));
}

TEST(pack_cuts_check, a_sheet_made_at_another_scale_than_its_cuts_is_told_to_be_scaled) {
    const auto pack = copy_of("cuts_scale");
    // (the cuts reach 221 by 244; the sheet is half of that, in the same proportions)
    resize_picture(pack / "pictures/trade_sheet.png", 110, 122);
    const auto lines = lines_of(pack);
    EXPECT_TRUE(says(lines, {"the picture is 110 by 122 and the cuts reach 221 by 244, the same "
                             "proportions, so it may be the cuts' canvas at another scale",
                             "--size 221x244 --fit stretch"}))
        << joined(lines);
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
    const auto pack = copy_of_two_pages("cuts_label");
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

TEST(pack_cuts_check, an_extra_buttons_area_starts_at_its_picture_not_at_the_faces_corner) {
    const auto pack = copy_of("cuts_extra_offset");
    // (the face puts the picture 8 units in from the corner and the words at the corner: a button
    // of the page has 64 from the corner to its far edge, an extra button 64 from its picture)
    edit(pack, "layouts/trade.json", [](json& in) {
        in["page"]["button_face"] = {
            {"picture", {8, 0}}, {"words", {0, 6}}, {"shadow", {1, 1}}, {"centre", false}};
        in["extra_buttons"] = json::array(
            {{{"label", "Ledger now"}, {"place", {10, 330}}, {"target", "engine_room"}}});
        in["words"]["buttons"][0] = "Ledger now";
    });
    const auto lines = lines_of(pack);
    EXPECT_TRUE(says(lines, {"words.buttons[0]: the label 'Ledger now' is 68 units wide"}))
        << joined(lines);
    EXPECT_FALSE(says(lines, {"extra_buttons[0].label"})) << joined(lines);
}

/// The trading layout of the small trade example made one with the values view: six buttons, the
/// buttons' words and the view's own, laid out so that the third button is narrow and the fourth
/// wide.
void with_values_view(json& in) {
    in.erase("values_view");
    auto& buttons = in["page"]["buttons"];
    json six = json::array();
    const int left[6] = {100, 187, 274, 340, 448, 535};
    const int right[6] = {164, 251, 338, 520, 512, 599};
    for (int i = 0; i < 6; ++i)
        six.push_back({{"area", {left[i], 304, right[i], 328}}, {"number", i}});
    for (int i = 5; i < 9; ++i) {
        auto arrow = buttons[static_cast<std::size_t>(i)];
        arrow["number"] = i + 1;
        six.push_back(arrow);
    }
    buttons = six;
    auto& hits = in["resources"]["hits"];
    json hits18 = json::array();
    for (int i = 0; i < 6; ++i)
        hits18.push_back(six[static_cast<std::size_t>(i)]);
    for (int i = 5; i < 17; ++i) {
        auto row = hits[static_cast<std::size_t>(i)];
        row["number"] = i + 1;
        hits18.push_back(row);
    }
    hits = hits18;
    in["words"]["buttons"] = {"Deal", "Clear", "Engine", "Values", "Leave",  "",
                              "Deal", "Clear", "Other",  "Engine", "Values", "Leave"};
    in["words"]["resource_buttons"] = {"Deal", "Clear", "Values", "Back"};
    in["words"]["value_buttons"] = {"Trade", "Other", "Next", "Back"};
    for (const char* key :
         {"value_trade", "value_resources", "value_other", "value_valued", "value_offered"})
        in["words"][key] = "Values";
    json places = json::array();
    for (int i = 0; i < 8; ++i)
        places.push_back({64 + (i % 2) * 40, 34 + (i / 2) * 18});
    in["values"] = {{"name_clear", {100, 116, 150, 5}},
                    {"clear", {60, 11, 180, 100}},
                    {"panel", {1, 125, 310, 70}},
                    {"inner_clear", {61, 12, 178, 98}},
                    {"lines", json::array()},
                    {"inner_lines", json::array()},
                    {"heading", {{"x", 61}, {"y", 14}, {"width", 178}}},
                    {"other", {{"x", 60}, {"y", 104}, {"width", 180}}},
                    {"valued", {{"x", 60}, {"y", 25}, {"width", 90}}},
                    {"offered", {{"x", 150}, {"y", 25}, {"width", 90}}},
                    {"picture", {0, 2}},
                    {"number", {22, 8}},
                    {"component_valued", places},
                    {"component_offered", places},
                    {"resource_valued", places},
                    {"resource_offered", places}};
}

TEST(pack_cuts_check, the_values_views_words_are_measured_on_the_buttons_they_are_drawn_on) {
    const auto pack = copy_of_two_pages("cuts_values");
    edit(pack, "layouts/trade.json", with_values_view);
    const auto good = lines_of(pack);
    // (a layout with the view is judged with no word out of its button)
    EXPECT_FALSE(says(good, {"words.value_buttons"})) << joined(good);
    EXPECT_FALSE(says(good, {"the label"})) << joined(good);
    // The fourth word is drawn on the third button (the narrow one), not on the fourth.
    edit(pack, "layouts/trade.json", [](json& in) {
        in["words"]["value_buttons"][3] = "Back to the whole of the trading page";
    });
    const auto lines = lines_of(pack);
    EXPECT_TRUE(says(lines, {"words.value_buttons[3]: the label 'Back to the whole of the trading "
                             "page' is",
                             "but its button is 64 wide"}))
        << joined(lines);
}

TEST(pack_cuts_check, the_resources_pages_right_column_does_not_hold_the_held_format) {
    const auto pack = copy_of_two_pages("cuts_resource_column");
    edit(pack, "layouts/trade.json",
         [](json& in) { in["resources"]["right_clear"] = {440, 64, 40, 204}; });
    const auto lines = lines_of(pack);
    EXPECT_FALSE(says(lines, {"words.resource_count"})) << joined(lines);
    // the left list does
    edit(pack, "layouts/trade.json",
         [](json& in) { in["resources"]["left_clear"] = {27, 64, 60, 204}; });
    const auto left = lines_of(pack);
    EXPECT_TRUE(says(left, {"warning: layouts/trade.json: words.resource_count: a row's words ('",
                            "with the widest numbers a row holds"}))
        << joined(left);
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
    EXPECT_TRUE(
        says(lines, {"warning: layouts/talk.json: sprites 'button': is cut 560 by 24",
                     "the corner of each of the choices' places", "places[2, 3, 4] are 560 by 28",
                     "the picture does not fill its place"}))
        << joined(lines);
    EXPECT_TRUE(says(lines, {"sprites 'button_lit': is cut 560 by 24"})) << joined(lines);
    EXPECT_TRUE(
        says(lines, {"sprites 'right_button': is cut 270 by 24",
                     "the corner of each of the buttons' places", "places[5, 6] are 270 by 28"}))
        << joined(lines);
    EXPECT_TRUE(is_warning(pack, "sprites 'button': is cut"));
}

TEST(pack_cuts_check, a_talk_cut_reaching_past_the_picture_is_a_warning_and_one_outside_an_error) {
    const auto pack = copy_of("cuts_talk_outside");
    edit(pack, "layouts/talk.json", [](json& in) { in["sprites"]["button"] = {0, 100, 560, 28}; });
    const auto lines = lines_of(pack);
    EXPECT_TRUE(says(lines, {"warning: layouts/talk.json: sprites 'button': the cut [0, 100, 560, "
                             "28] reaches past the edge of the buttons' picture "
                             "pictures/talk_buttons.png (560 by 116)",
                             "the picture is 560 by 116 and the cuts reach 560 by 128",
                             "change the layout's cuts to the picture's own size"}))
        << joined(lines);
    EXPECT_FALSE(says(lines, {"--size"})) << joined(lines);
    EXPECT_FALSE(has_errors(check_pack(pack)));
    edit(pack, "layouts/talk.json", [](json& in) { in["sprites"]["button"] = {0, 200, 560, 28}; });
    EXPECT_TRUE(says(lines_of(pack), {"layouts/talk.json: sprites 'button': the cut [0, 200, 560, "
                                      "28] is wholly outside the buttons' picture"}));
    EXPECT_FALSE(is_warning(pack, "sprites 'button': the cut"));
}

TEST(pack_cuts_check, the_scroll_sprites_are_drawn_at_the_scroll_places_the_layout_gives) {
    const auto pack = copy_of("cuts_talk_scroll");
    edit(pack, "layouts/talk.json", [](json& in) {
        in["sprites"]["scroll_up"] = {0, 84, 20, 20};
        in["sprites"]["scroll_up_lit"] = {56, 84, 20, 20};
    });
    const auto lines = lines_of(pack);
    EXPECT_TRUE(says(lines, {"sprites 'scroll_up': is cut 20 by 20", "at scroll_up_at"}))
        << joined(lines);
    EXPECT_TRUE(says(lines, {"sprites 'scroll_up_lit': is cut 20 by 20",
                             "from the corner of the scroll-up place"}))
        << joined(lines);
}

TEST(pack_cuts_check, a_label_is_measured_to_the_edge_of_its_buttons_picture) {
    const auto pack = copy_of("cuts_talk_label");
    edit(pack, "layouts/talk.json", [](json& in) {
        in["sprites"]["right_button"] = {0, 56, 200, 28};
        in["sprites"]["right_button_lit"] = {270, 56, 200, 28};
    });
    // a label of 20 capitals fits the 270 units of its place and not the 200 of its picture
    edit(pack, "words/quayfolk.json",
         [](json& in) { in["nodes"][1]["right"][0] = std::string(20, 'W'); });
    const auto lines = lines_of(pack);
    EXPECT_TRUE(
        says(lines, {"sprites 'right_button': is cut 200 by 28", "places[5, 6] are 270 by 28"}))
        << joined(lines);
    EXPECT_TRUE(says(lines, {"warning: words/quayfolk.json:", "the label 'WWWW",
                             "past its button's picture's right edge, 244"}))
        << joined(lines);
    // with the whole of the place cut, the same label is not told
    edit(pack, "layouts/talk.json", [](json& in) {
        in["sprites"]["right_button"] = {0, 56, 270, 28};
        in["sprites"]["right_button_lit"] = {270, 56, 270, 28};
    });
    EXPECT_FALSE(says(lines_of(pack), {"the label 'WWWW"})) << joined(lines_of(pack));
}

// ---- scenes

TEST(pack_cuts_check, a_frame_outside_its_picture_is_an_error_told_once_with_the_fix) {
    const auto pack = copy_with_flip_book("cuts_frame_outside");
    edit(pack, "scenes/2d/quayfolk.json", [](json& in) { in["frames"][3] = {288, 0, 120, 150}; });
    const auto lines = lines_of(pack);
    EXPECT_TRUE(
        says(lines, {"scenes/2d/quayfolk.json: frames[3]: the frame [288, 0, 120, 150] is not "
                     "inside the picture scenes/2d/quayfolk.png (384 by 150)",
                     "the picture is 384 by 150 and the cuts reach 408 by 150",
                     "change the layout's cuts to the picture's own size"}))
        << joined(lines);
    EXPECT_EQ(std::ranges::count_if(lines,
                                    [](const std::string& l) {
                                        return l.find("scenes/2d/quayfolk.json") == 0 ||
                                               l.find(": scenes/2d/quayfolk.json") !=
                                                   std::string::npos;
                                    }),
              1)
        << joined(lines);
    EXPECT_FALSE(is_warning(pack, "frames[3]: the frame"));
}

TEST(pack_cuts_check, frames_that_cover_a_small_part_of_their_picture_are_a_warning) {
    const auto pack = copy_with_flip_book("cuts_frames_small");
    resize_picture(pack / "scenes/2d/quayfolk.png", 2172, 724);
    const auto lines = lines_of(pack);
    EXPECT_TRUE(
        says(lines, {"warning: scenes/2d/quayfolk.json: frames: the frames cover only 3% of the "
                     "picture scenes/2d/quayfolk.png (they reach 384 by 150 of its 2172 by "
                     "724)",
                     "Scale the sheet to 384 by 150", "--size 384x150", "or change the frames"}))
        << joined(lines);
    // exactly twice is not more than twice
    resize_picture(pack / "scenes/2d/quayfolk.png", 768, 300);
    EXPECT_TRUE(lines_of(pack).empty()) << joined(lines_of(pack));
}

TEST(pack_cuts_check, a_frame_that_is_all_clear_or_one_colour_is_a_warning) {
    const auto pack = copy_with_flip_book("cuts_frames_blank");
    auto image = read_picture(pack / "scenes/2d/quayfolk.png");
    for (int y = 0; y < image.height; ++y) {
        for (int x = 288; x < 384; ++x)
            image.pixels[static_cast<std::size_t>(y * image.width + x)] = 0;
        for (int x = 96; x < 192; ++x)
            image.pixels[static_cast<std::size_t>(y * image.width + x)] = 17;
    }
    write_png(pack / "scenes/2d/quayfolk.png", image);
    const auto lines = lines_of(pack);
    EXPECT_TRUE(
        says(lines, {"warning: scenes/2d/quayfolk.json: frames[3]: frame 3 of quayfolk shows "
                     "nothing: it is all clear (entry 0)"}))
        << joined(lines);
    EXPECT_TRUE(
        says(lines, {"warning: scenes/2d/quayfolk.json: frames[1]: frame 1 of quayfolk is all "
                     "one colour (entry 17)"}))
        << joined(lines);
    // the other scene is not told
    EXPECT_FALSE(says(lines, {"wickers"})) << joined(lines);
}

TEST(pack_cuts_check, a_terrain_picture_not_the_size_it_is_drawn_at_is_a_warning) {
    const auto pack = copy_of("cuts_terrain");
    resize_picture(pack / "scenes/2d/quay.png", 1536, 1024);
    const auto lines = lines_of(pack);
    EXPECT_TRUE(says(
        lines, {"warning: scenes/2d/quay.json: picture: scenes/2d/quay.png is 1536 by 1024, but "
                "the scene's 'size' note says 320 by 180, and the talk page's space is "
                "640 by 360 and the scene starts at 0,0 (layouts/talk.json), so only "
                "640 by 360 of the picture is inside the page",
                "--size 320x180"}))
        << joined(lines);
    // a picture the size of the note that lies inside the page is silent, and so is one that
    // fills the page when it has no note
    resize_picture(pack / "scenes/2d/quay.png", 320, 180);
    EXPECT_TRUE(lines_of(pack).empty()) << joined(lines_of(pack));
    edit(pack, "scenes/2d/quay.json", [](json& in) { in.erase("size"); });
    resize_picture(pack / "scenes/2d/quay.png", 640, 360);
    EXPECT_TRUE(lines_of(pack).empty()) << joined(lines_of(pack));
}

TEST(pack_cuts_check, a_terrain_picture_that_differs_from_its_note_only_is_told_by_the_note) {
    const auto pack = copy_of("cuts_terrain_note");
    resize_picture(pack / "scenes/2d/wick.png", 300, 180);
    const auto lines = lines_of(pack);
    EXPECT_TRUE(
        says(lines, {"scenes/2d/wick.json: picture: scenes/2d/wick.png is 300 by 180, but the "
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
    const auto pack = copy_with_flip_book("cuts_tool");
    const auto to = temp_root() / "cuts_tool_out";
    const auto done = run_cuts(pack, to);
    ASSERT_EQ(done.status, 0) << done.err;
    EXPECT_EQ(png_size(to / "trade_pieces_button.png"), (size{128, 48}));
    EXPECT_EQ(png_size(to / "trade_pieces_marker.png"), (size{16, 26}));
    EXPECT_EQ(png_size(to / "trade_items_cuts_0.png"), (size{64, 64}));
    EXPECT_EQ(png_size(to / "talk_button.png"), (size{1120, 56}));
    EXPECT_EQ(png_size(to / "talk_scroll_up.png"), (size{56, 64}));
    EXPECT_EQ(png_size(to / "speaker_quayfolk_0.png"), (size{192, 300}));
    EXPECT_EQ(png_size(to / "speaker_quayfolk_3.png"), (size{192, 300}));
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
    EXPECT_NE(done.out.find("terrain_quay.png: scene quay of scenes/2d/quay.png (320 by 180), is "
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
        in["pieces"]["marker"] = {300, 40, 8, 13};
        in["pieces"]["bar"] = {216, 40, 5, 211};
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
    EXPECT_NE(done.out.find("pieces.marker [300, 40, 8, 13] of pictures/trade_sheet.png (232 by "
                            "250): not drawn: the cut is outside the picture"),
              std::string::npos)
        << done.out;
    EXPECT_FALSE(fs::exists(to / "trade_pieces_marker.png"));
    // one that only reaches past the picture is drawn, its rest clear
    EXPECT_NE(done.out.find("trade_pieces_bar.png: pieces.bar [216, 40, 5, 211] of "
                            "pictures/trade_sheet.png (232 by 250), reaching past the picture"),
              std::string::npos)
        << done.out;
    EXPECT_EQ(png_size(to / "trade_pieces_bar.png"), (size{10, 422}));
    EXPECT_TRUE(fs::exists(to / "trade_pieces_button.png"));
}

TEST(pack_cuts_tool, a_terrain_is_scaled_to_640_wide_and_a_bad_command_line_is_refused) {
    const auto pack = copy_of("cuts_tool_terrain");
    resize_picture(pack / "scenes/2d/quay.png", 1536, 1024);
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

namespace {

TEST(pack_cuts_tool, a_very_tall_terrain_is_kept_within_640_by_640) {
    const auto pack = copy_of("cuts_tool_tall");
    resize_picture(pack / "scenes/2d/quay.png", 4, 3000);
    const auto to = temp_root() / "cuts_tool_tall_out";
    const auto done = run_cuts(pack, to);
    ASSERT_EQ(done.status, 0) << done.err;
    EXPECT_EQ(png_size(to / "terrain_quay.png"), (size{1, 640}));
}

TEST(pack_cuts_tool, a_picture_of_too_many_pixels_is_refused_before_anything_is_written) {
    const auto pack = copy_of("cuts_tool_big");
    resize_picture(pack / "scenes/2d/quay.png", 4100, 4100);
    const auto to = temp_root() / "cuts_tool_big_out";
    const auto done = run_cuts(pack, to);
    EXPECT_EQ(done.status, 2);
    EXPECT_NE(done.err.find("scenes/2d/quay.png: has 16810000 pixels, more than the 16777216"),
              std::string::npos)
        << done.err;
    EXPECT_FALSE(fs::exists(to / "contact.png"));
    EXPECT_FALSE(fs::exists(to / "trade_pieces_button.png"));
}

TEST(pack_cuts_tool, scenes_whose_names_make_one_file_name_get_numbers) {
    const auto pack = copy_of("cuts_tool_names");
    fs::copy_file(pack / "scenes/2d/quay.json", pack / "scenes/2d/qu-ay.json");
    fs::copy_file(pack / "scenes/2d/quay.json", pack / "scenes/2d/qu_ay.json");
    const auto to = temp_root() / "cuts_tool_names_out";
    const auto done = run_cuts(pack, to);
    ASSERT_EQ(done.status, 0) << done.err;
    EXPECT_TRUE(fs::exists(to / "terrain_qu_ay.png"));
    EXPECT_TRUE(fs::exists(to / "terrain_qu_ay_2.png"));
    EXPECT_NE(done.out.find("terrain_qu_ay_2.png: scene qu_ay"), std::string::npos) << done.out;
}

TEST(pack_cuts_tool, a_folder_of_the_pack_is_not_written_into_and_a_scene_cannot_name_outside) {
    const auto pack = copy_of("cuts_tool_folder");
    std::ostringstream out, err;
    for (const char* folder : {"", "pictures", "scenes", "scenes/2d"}) {
        EXPECT_EQ(run({"cuts", pack.string(), (pack / folder).string()}, out, err), 2) << folder;
        EXPECT_NE(err.str().find("is the pack or one of its folders"), std::string::npos)
            << err.str();
    }
    EXPECT_FALSE(fs::exists(pack / "contact.png"));
    EXPECT_FALSE(fs::exists(pack / "scenes/2d/terrain_quay.png"));
    // a picture named with a path is not read
    edit(pack, "scenes/2d/quay.json", [](json& in) { in["picture"] = "../pictures/title.png"; });
    const auto to = temp_root() / "cuts_tool_folder_out";
    const auto done = run_cuts(pack, to);
    ASSERT_EQ(done.status, 0) << done.err;
    EXPECT_FALSE(fs::exists(to / "terrain_quay.png"));
}

TEST(pack_cuts_tool,
     a_button_cut_without_right_hand_sprites_is_compared_with_every_place_it_fills) {
    const auto pack = copy_of("cuts_tool_shared");
    edit(pack, "layouts/talk.json", [](json& in) {
        in["sprites"].erase("right_button");
        in["sprites"].erase("right_button_lit");
    });
    const auto to = temp_root() / "cuts_tool_shared_out";
    const auto done = run_cuts(pack, to);
    ASSERT_EQ(done.status, 0) << done.err;
    // 560 wide against the choices' places, and against the buttons' 270: the same as `check` says
    EXPECT_NE(done.out.find("talk_button.png: sprites.button [0, 0, 560, 28] of "
                            "pictures/talk_buttons.png, is 560 by 28, drawn into the choices' and "
                            "the buttons' places (places) (270 by 28, 560 by 28): sizes differ"),
              std::string::npos)
        << done.out;
    EXPECT_TRUE(
        says(lines_of(pack), {"sprites 'button': is cut 560 by 28", "places[5, 6] are 270 by 28"}));
}

} // namespace
