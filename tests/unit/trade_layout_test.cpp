// The trading page laid out by its record: the record's reader, a page whose every element is
// moved, and a page at 1280x720 drawn, steered and hit at its own places.
#include "games/common/pack/pack_content.h"
#include "games/common/pack/withheld_screens.h"
#include "games/common/present/presentation.h"
#include "games/common/screens/trade_page.h"
#include "games/common/screens/trade_page_record.h"
#include "games/common/session.h"
#include "games/common/trade/trade.h"
#include "games/common/trade/trade_components.h"
#include "games/common/ui/ui.h"
#include "render/indexed_renderer.h"
#include "render/two_plane_renderer.h"
#include "vfs/vfs.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <fstream>
#include <functional>
#include <gtest/gtest.h>
#include <memory>
#include <nlohmann/json.hpp>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace {

using namespace starspeed;
using games::screens::trade_page;
using games::screens::trade_page_layout;
using nlohmann::json;

/// A font whose every glyph is a block, four wide and six high.
content::font block_font() {
    content::font f;
    f.first_char = 32;
    f.glyph_count = 95;
    f.height = 5;
    f.descender = 1;
    f.spacing = 1;
    f.fixed_width = 4;
    f.row_bytes = 1;
    for (int c = 0; c < 95; ++c)
        f.glyphs.push_back(std::vector<std::uint8_t>(6, 0xF0));
    return f;
}

/// A layout of the test's own, at 320x200 times `sx` across and `sy` down: every place and size is
/// scaled (the pieces of the sheet are not, being pictures). Its sheet is `test_sheet()`.
trade_page_layout test_layout(int sx = 1, int sy = 1) {
    const auto X = [sx](int v) { return v * sx; };
    const auto Y = [sy](int v) { return v * sy; };
    const auto rect = [&](int x, int y, int w, int h) {
        return render::rect{X(x), Y(y), X(w), Y(h)};
    };
    const auto place = [&](int x, int y) { return games::screens::trade_page_place{X(x), Y(y)}; };
    const auto cut = [&](int x0, int y0, int x1, int y1) {
        return games::screens::trade_page_cut{X(x0), Y(y0), X(x1), Y(y1)};
    };
    const auto segment = [&](int x0, int y0, int x1, int y1) {
        return trade_page_layout::segment{X(x0), Y(y0), X(x1), Y(y1)};
    };
    const auto centred = [&](int x, int y, int w) {
        return trade_page_layout::centred{X(x), Y(y), X(w)};
    };
    trade_page_layout l;
    l.space = {320 * sx, 200 * sy,
               sx == sy ? core::layout_space::pixel_shape::tall
                        : core::layout_space::pixel_shape::square};
    l.sheet = "sheet";
    l.backdrop = "backdrop";
    l.label_font = {"body", 0};
    l.button_font = {"body", 1};
    l.colours = {.background = 0,
                 .text = 2,
                 .scroll_bar = 4,
                 .shadow = 8,
                 .button_text = 15,
                 .mark = 0xc,
                 .mark_alternate = 0xbe,
                 .panel = 0x16,
                 .value_even = 0xe,
                 .value_short = 5,
                 .value_over = 6};
    l.pieces.button = {0, 0, 34, 18};
    l.pieces.marked_button = {0, 20, 34, 18};
    l.pieces.blink_area = {1, 1, 31, 15};
    l.pieces.marker = {40, 0, 12, 7};
    l.pieces.bar = {60, 0, 9, 104};
    for (int i = 0; i < 23; ++i) {
        l.item_cuts.push_back({80 + (i % 8) * 20, (i / 8) * 20, 16, 16});
        l.item_picture.push_back(i);
    }
    l.backdrop_at = place(0, 0);
    l.title = place(2, 2);
    l.species = place(200, 2);
    l.heading_lines = {segment(2, 9, 60, 9), segment(200, 9, 300, 9)};
    l.list_rows = 6;
    l.left_list = {
        .clear = rect(0, 10, 30, 100), .bar_at = place(36, 11), .scroll = rect(38, 18, 5, 90)};
    l.right_list = {
        .clear = rect(250, 10, 30, 100), .bar_at = place(236, 11), .scroll = rect(238, 18, 5, 90)};
    l.list_text = place(23, 5);
    l.table_line = segment(150, 11, 150, 110);
    for (int i = 0; i < 6; ++i) {
        l.buttons.push_back(
            {cut(10 + 90 * (i % 3), 128 + 24 * (i / 3), 44 + 90 * (i % 3), 146 + 24 * (i / 3)), i});
        l.left_slots.push_back(cut(2, 12 + 16 * i, 24, 12 + 16 * i + 15));
        l.right_slots.push_back(cut(252, 12 + 16 * i, 274, 12 + 16 * i + 15));
    }
    l.buttons.push_back({cut(46, 10, 56, 17), 6});
    l.buttons.push_back({cut(46, 100, 56, 107), 7});
    l.buttons.push_back({cut(226, 10, 236, 17), 8});
    l.buttons.push_back({cut(226, 100, 236, 107), 9});
    for (int shown = 2; shown <= 6; ++shown)
        for (int from = 0; from < 6; ++from)
            for (int way = 0; way < 4; ++way)
                l.button_moves.push_back(static_cast<std::uint8_t>(
                    from >= shown
                        ? 0
                        : (way % 2 == 1 ? (from + 1) % shown : (from + shown - 1) % shown) + 1));
    l.face = {.picture = {-1, -1}, .words = place(9, 4), .shadow = {1, 1}};
    l.mark = {-1, -1, X(19), Y(16)};
    l.caption = centred(0, 116, 300);
    for (int i = 0; i < 12; ++i) {
        l.offer_slots.push_back(place(64 + (i % 4) * 20, 14 + (i / 4) * 20));
        l.request_slots.push_back(place(154 + (i % 4) * 20, 14 + (i / 4) * 20));
    }
    l.value_bar = {.clear = rect(1, 110, 300, 8),
                   .frame = cut(10, 111, 300, 117),
                   .marker_y = Y(111),
                   .marker_places = {},
                   .light = {X(2), Y(113), X(9), Y(3)}};
    for (int k = 0; k < 13; ++k)
        l.value_bar.marker_places.push_back(X(14 + 22 * k));
    auto& r = l.resources;
    r.clear = rect(1, 1, 300, 105);
    r.panel = rect(1, 125, 310, 70);
    r.title = place(2, 2);
    r.species = place(200, 2);
    r.lines = {segment(2, 9, 60, 9), segment(200, 9, 300, 9), segment(150, 11, 150, 105)};
    r.left_clear = rect(0, 10, 30, 100);
    r.right_clear = rect(250, 10, 30, 100);
    r.text = place(24, 6);
    r.rows = 4;
    r.hit = place(20, 17);
    for (int i = 0; i < 6; ++i)
        r.hits.push_back(l.buttons[static_cast<std::size_t>(i)]);
    for (int i = 0; i < 4; ++i) {
        r.left_slots.push_back(place(4, 14 + 22 * i));
        r.right_slots.push_back(place(252, 14 + 22 * i));
        r.hits.push_back({cut(4, 14 + 22 * i, 24, 31 + 22 * i), 6 + i});
    }
    for (int i = 0; i < 4; ++i)
        r.hits.push_back({cut(252, 14 + 22 * i, 272, 31 + 22 * i), 10 + i});
    for (int i = 0; i < 8; ++i) {
        r.offer_slots.push_back(place(64 + (i % 4) * 20, 70 + (i / 4) * 20));
        r.request_slots.push_back(place(154 + (i % 4) * 20, 70 + (i / 4) * 20));
    }
    auto& v = l.values;
    v.name_clear = rect(100, 116, 150, 5);
    v.clear = rect(60, 11, 180, 100);
    v.panel = rect(1, 125, 310, 70);
    v.inner_clear = rect(61, 12, 178, 98);
    v.lines = {segment(60, 11, 240, 11), segment(240, 11, 240, 111), segment(240, 111, 60, 111),
               segment(60, 111, 60, 11)};
    v.inner_lines = {segment(150, 24, 150, 100), segment(64, 32, 236, 32)};
    v.heading = centred(61, 14, 178);
    v.other = centred(60, 104, 180);
    v.valued = centred(60, 25, 90);
    v.offered = centred(150, 25, 90);
    v.picture = place(0, 2);
    v.number = place(22, 8);
    for (int i = 0; i < 8; ++i) {
        v.component_valued.push_back(place(64 + (i % 2) * 40, 34 + (i / 2) * 18));
        v.component_offered.push_back(place(154 + (i % 2) * 40, 34 + (i / 2) * 18));
    }
    for (int i = 0; i < 4; ++i) {
        v.resource_valued.push_back(place(66, 36 + i * 16));
        v.resource_offered.push_back(place(156, 36 + i * 16));
    }
    return l;
}

/// The test's sheet: each piece a colour of its own (the marked button with the mark's colours in
/// it, for the blink), each item's picture another.
std::shared_ptr<const content::image> test_sheet() {
    auto sheet = std::make_shared<content::image>();
    sheet->width = 256, sheet->height = 128;
    sheet->pixels.assign(256 * 128, 0);
    const auto fill = [&](const render::rect& r, int colour) {
        for (int y = r.y; y < r.y + r.h; ++y)
            for (int x = r.x; x < r.x + r.w; ++x)
                sheet->pixels[static_cast<std::size_t>(y * 256 + x)] =
                    static_cast<std::uint8_t>(colour);
    };
    fill({0, 0, 34, 18}, 30);
    fill({0, 20, 34, 18}, 31);
    fill({4, 24, 10, 4}, 0xc);
    fill({16, 24, 10, 4}, 0xbe);
    fill({0, 40, 34, 18}, 35);
    fill({40, 0, 12, 7}, 32);
    fill({60, 0, 9, 104}, 33);
    for (int i = 0; i < 23; ++i)
        fill({80 + (i % 8) * 20, (i / 8) * 20, 16, 16}, 40 + i);
    return sheet;
}

trade_page::assets test_assets(trade_page_layout layout) {
    trade_page::assets a;
    a.sheet = test_sheet();
    auto backdrop = std::make_shared<content::image>();
    backdrop->width = backdrop->height = 8;
    backdrop->pixels.assign(64, 9);
    a.backdrop = backdrop;
    a.label_font = a.button_font = block_font();
    a.layout = std::move(layout);
    for (int i = 0; i < 12; ++i)
        a.labels.push_back("B" + std::to_string(i));
    a.resource_labels = {"R0", "R1", "R2", "R3"};
    a.value_labels = {"V0", "V1", "V2", "V3"};
    a.value_trade_words = " TRADE", a.value_other = "OTHER", a.value_resource_words = " RES";
    a.value_valued = "VALUED", a.value_offered = "OFFERED";
    a.title = "TITLE", a.resource_title = "RTITLE";
    a.count_format = "%d", a.price_format = "%d", a.resource_count_format = "%2d";
    for (int i = 0; i < 23; ++i)
        a.item_names.push_back("ITEM" + std::to_string(i));
    return a;
}

/// The record as a pack writes it.
json record_json(const trade_page::assets& a) {
    const auto& l = a.layout;
    const auto rect = [](const render::rect& r) { return json::array({r.x, r.y, r.w, r.h}); };
    const auto place = [](const games::screens::trade_page_place& p) {
        return json::array({p.x, p.y});
    };
    const auto corners = [](const auto& c) { return json::array({c.x0, c.y0, c.x1, c.y1}); };
    const auto places = [&](const auto& list) {
        json out = json::array();
        for (const auto& p : list)
            out.push_back(place(p));
        return out;
    };
    const auto many = [&](const auto& list) {
        json out = json::array();
        for (const auto& c : list)
            out.push_back(corners(c));
        return out;
    };
    const auto buttons = [&](const auto& list) {
        json out = json::array();
        for (const auto& b : list)
            out.push_back({{"area", corners(b.area)}, {"number", b.number}});
        return out;
    };
    const auto centred = [](const trade_page_layout::centred& c) {
        return json{{"x", c.x}, {"y", c.y}, {"width", c.width}};
    };
    const auto column = [&](const trade_page_layout::list_column& c) {
        return json{{"clear", rect(c.clear)}, {"bar", place(c.bar_at)}, {"scroll", rect(c.scroll)}};
    };
    json cuts = json::array();
    for (const auto& c : l.item_cuts)
        cuts.push_back(rect(c));
    const auto& k = l.colours;
    json out{{"space", {l.space.width, l.space.height}},
             {"shape", l.space.shape == core::layout_space::pixel_shape::tall ? "tall" : "square"},
             {"pictures", {{"sheet", l.sheet}, {"backdrop", l.backdrop}}},
             {"fonts",
              {{"labels", {{"name", l.label_font.name}, {"index", l.label_font.index}}},
               {"buttons", {{"name", l.button_font.name}, {"index", l.button_font.index}}}}},
             {"colours",
              {{"background", k.background},
               {"text", k.text},
               {"scroll_bar", k.scroll_bar},
               {"shadow", k.shadow},
               {"button_text", k.button_text},
               {"mark", k.mark},
               {"mark_alternate", k.mark_alternate},
               {"panel", k.panel},
               {"value_even", k.value_even},
               {"value_short", k.value_short},
               {"value_over", k.value_over}}},
             {"pieces",
              {{"button", rect(l.pieces.button)},
               {"marked_button", rect(l.pieces.marked_button)},
               {"blink_area", rect(l.pieces.blink_area)},
               {"marker", rect(l.pieces.marker)},
               {"bar", rect(l.pieces.bar)}}},
             {"items", {{"cuts", cuts}, {"pictures", l.item_picture}}},
             {"page",
              {{"backdrop", place(l.backdrop_at)},
               {"title", place(l.title)},
               {"species", place(l.species)},
               {"heading_lines", many(l.heading_lines)},
               {"rows", l.list_rows},
               {"left_list", column(l.left_list)},
               {"right_list", column(l.right_list)},
               {"left_rows", many(l.left_slots)},
               {"right_rows", many(l.right_slots)},
               {"list_text", place(l.list_text)},
               {"offer", places(l.offer_slots)},
               {"request", places(l.request_slots)},
               {"table_line", corners(l.table_line)},
               {"buttons", buttons(l.buttons)},
               {"button_moves", l.button_moves},
               {"button_face",
                {{"picture", place(l.face.picture)},
                 {"words", place(l.face.words)},
                 {"shadow", place(l.face.shadow)}}},
               {"mark", corners(l.mark)},
               {"caption", centred(l.caption)}}},
             {"value_bar",
              {{"clear", rect(l.value_bar.clear)},
               {"frame", corners(l.value_bar.frame)},
               {"marker_y", l.value_bar.marker_y},
               {"marker_places", l.value_bar.marker_places},
               {"light", rect(l.value_bar.light)}}},
             {"resources",
              {{"clear", rect(l.resources.clear)},
               {"panel", rect(l.resources.panel)},
               {"title", place(l.resources.title)},
               {"species", place(l.resources.species)},
               {"lines", many(l.resources.lines)},
               {"left_clear", rect(l.resources.left_clear)},
               {"right_clear", rect(l.resources.right_clear)},
               {"text", place(l.resources.text)},
               {"rows", l.resources.rows},
               {"hit", place(l.resources.hit)},
               {"left", places(l.resources.left_slots)},
               {"right", places(l.resources.right_slots)},
               {"offer", places(l.resources.offer_slots)},
               {"request", places(l.resources.request_slots)},
               {"hits", buttons(l.resources.hits)}}},
             {"values",
              {{"name_clear", rect(l.values.name_clear)},
               {"clear", rect(l.values.clear)},
               {"panel", rect(l.values.panel)},
               {"inner_clear", rect(l.values.inner_clear)},
               {"lines", many(l.values.lines)},
               {"inner_lines", many(l.values.inner_lines)},
               {"heading", centred(l.values.heading)},
               {"other", centred(l.values.other)},
               {"valued", centred(l.values.valued)},
               {"offered", centred(l.values.offered)},
               {"picture", place(l.values.picture)},
               {"number", place(l.values.number)},
               {"component_valued", places(l.values.component_valued)},
               {"component_offered", places(l.values.component_offered)},
               {"resource_valued", places(l.values.resource_valued)},
               {"resource_offered", places(l.values.resource_offered)}}},
             {"words",
              {{"title", a.title},
               {"resource_title", a.resource_title},
               {"buttons", a.labels},
               {"resource_buttons", a.resource_labels},
               {"value_buttons", a.value_labels},
               {"value_trade", a.value_trade_words},
               {"value_resources", a.value_resource_words},
               {"value_other", a.value_other},
               {"value_valued", a.value_valued},
               {"value_offered", a.value_offered},
               {"count", a.count_format},
               {"price", a.price_format},
               {"resource_count", a.resource_count_format},
               {"items", a.item_names}}}};
    if (l.pieces.blinked_button)
        out["pieces"]["blinked_button"] = rect(*l.pieces.blinked_button);
    return out;
}

} // namespace

// ---- The record's reader -------------------------------------------------------------------

TEST(trade_page_record, reads_back_what_a_pack_writes) {
    auto a = test_assets(test_layout());
    a.layout.pieces.blinked_button = render::rect{0, 40, 34, 18};
    a.layout.space = {1280, 720, core::layout_space::pixel_shape::square};
    const auto text = record_json(a).dump();
    const auto read = games::screens::read_trade_page_record(text, "layouts/trade.json");
    ASSERT_TRUE(read) << read.error().message;
    // Written again, it is the same.
    auto again = *read;
    EXPECT_EQ(record_json(again), record_json(a));
    EXPECT_EQ(read->layout.space, a.layout.space);
    ASSERT_TRUE(read->layout.pieces.blinked_button);
    EXPECT_EQ(*read->layout.pieces.blinked_button, (render::rect{0, 40, 34, 18}));
    EXPECT_EQ(read->layout.sheet, "sheet");
    EXPECT_EQ(read->item_names.size(), 23u);
}

TEST(trade_page_record, refuses_what_it_does_not_know_naming_the_file_and_the_place) {
    const auto good = record_json(test_assets(test_layout()));
    const auto refused = [&](const std::function<void(json&)>& change, const std::string& said) {
        auto j = good;
        change(j);
        const auto read = games::screens::read_trade_page_record(j.dump(), "layouts/trade.json");
        if (read)
            return ::testing::AssertionFailure() << "accepted";
        if (read.error().message.find("layouts/trade.json: ") != 0 ||
            read.error().message.find(said) == std::string::npos)
            return ::testing::AssertionFailure() << read.error().message;
        return ::testing::AssertionSuccess();
    };
    EXPECT_TRUE(refused([](json& j) { j["page"]["tilte"] = json::array({1, 2}); },
                        "page: there is nothing called 'tilte'"));
    EXPECT_TRUE(refused([](json& j) { j["extra"] = 1; }, "there is nothing called 'extra'"));
    EXPECT_TRUE(refused([](json& j) { j["page"].erase("caption"); }, "page: 'caption' is missing"));
    EXPECT_TRUE(
        refused([](json& j) { j["page"]["title"] = "here"; }, "page.title: must be a list of 2"));
    EXPECT_TRUE(refused([](json& j) { j["page"]["title"][1] = 1.5; },
                        "page.title[1]: must be a whole number"));
    EXPECT_TRUE(refused([](json& j) { j["page"]["left_rows"][2][0] = 5000; },
                        "page.left_rows[2][0]: must be a whole number from -4096 to 4096"));
    EXPECT_TRUE(refused([](json& j) { j["colours"]["text"] = 256; },
                        "colours.text: must be a whole number from 0 to 255"));
    EXPECT_TRUE(refused([](json& j) { j["value_bar"]["marker_places"].erase(0); },
                        "value_bar.marker_places: must be a list of 13"));
    EXPECT_TRUE(refused([](json& j) { j["page"]["rows"] = 7; },
                        "page.left_rows: must be a list of 7 to 64"));
    EXPECT_TRUE(refused([](json& j) { j["resources"]["hits"].erase(0); },
                        "resources.hits: must be a list of 14"));
    EXPECT_TRUE(refused([](json& j) { j["items"]["pictures"][0] = 23; },
                        "items.pictures[0]: must be a whole number from 0 to 22"));
    EXPECT_TRUE(refused([](json& j) { j["pictures"]["sheet"] = "../sheet"; },
                        "pictures.sheet: must be a plain name"));
    EXPECT_TRUE(refused([](json& j) { j["space"] = json::array({8, 200}); },
                        "space[0]: must be a whole number from 16 to 4096"));
    EXPECT_TRUE(
        refused([](json& j) { j["shape"] = "round"; }, "shape: must be \"tall\" or \"square\""));
    EXPECT_TRUE(refused([](json& j) { j["words"]["items"].erase(0); },
                        "words.items: must be a list of 23"));
    EXPECT_TRUE(refused([](json& j) { j["page"]["button_moves"][0] = 7; },
                        "page.button_moves[0]: must be a whole number from 0 to 6"));
    EXPECT_TRUE(refused([](json& j) { j["fonts"]["labels"]["size"] = 3; },
                        "fonts.labels: there is nothing called 'size'"));
    const auto bad = games::screens::read_trade_page_record("{", "layouts/trade.json");
    ASSERT_FALSE(bad);
    EXPECT_EQ(bad.error().message, "layouts/trade.json: is not JSON");
}

TEST(trade_page_record, a_pack_gives_its_trading_page_and_the_catalogue_wants_prices_too) {
    const auto a = test_assets(test_layout());
    vfs::vfs files;
    auto pack = std::make_unique<vfs::memory_source>();
    pack->add("layouts/trade.json", record_json(a).dump());
    files.mount("pack", std::move(pack));
    const auto content = games::pack::read_pack_content(files);
    ASSERT_TRUE(content) << content.error().message;
    const auto& page = (*content)->trading().page;
    ASSERT_TRUE(page);
    EXPECT_EQ(record_json(page->page), record_json(a));
    // (a pack has no species' prices yet, so it cannot trade)
    EXPECT_FALSE(games::pack::content_makes(**content, "trade"));
    // A pack without the file has no trading page.
    vfs::vfs none;
    none.mount("pack", std::make_unique<vfs::memory_source>());
    const auto without = games::pack::read_pack_content(none);
    ASSERT_TRUE(without);
    EXPECT_FALSE((*without)->trading().page);
    // A bad one stops the pack, naming the file and the place.
    auto j = record_json(a);
    j["values"]["picture"] = json::array({1});
    vfs::vfs bad;
    auto broken = std::make_unique<vfs::memory_source>();
    broken->add("layouts/trade.json", j.dump());
    bad.mount("pack", std::move(broken));
    const auto refused = games::pack::read_pack_content(bad);
    ASSERT_FALSE(refused);
    EXPECT_EQ(refused.error().message, "layouts/trade.json: values.picture: must be a list of 2");
}

namespace {

/// Each key `in` has is among the properties its schema node names, and each it needs is there;
/// and so on down (a `$ref` within the file followed).
void expect_schema_names(const json& schema, const json& node, const json& in,
                         const std::string& at) {
    const json* n = &node;
    while (n->contains("$ref")) {
        const auto ref = n->at("$ref").get<std::string>();
        ASSERT_EQ(ref.rfind("#/$defs/", 0), 0u) << at;
        n = &schema.at("$defs").at(ref.substr(8));
    }
    if (in.is_object()) {
        ASSERT_TRUE(n->contains("properties")) << at;
        for (const auto& [key, value] : in.items()) {
            ASSERT_TRUE(n->at("properties").contains(key))
                << at << "." << key << " is not in the schema";
            expect_schema_names(schema, n->at("properties").at(key), value, at + "." + key);
        }
        if (n->contains("required"))
            for (const auto& key : n->at("required"))
                EXPECT_TRUE(in.contains(key.get<std::string>())) << at << " needs " << key;
    } else if (in.is_array() && n->contains("items")) {
        for (const auto& item : in)
            expect_schema_names(schema, n->at("items"), item, at + "[]");
    }
}

} // namespace

TEST(trade_page_record, the_schema_names_every_key_the_reader_knows) {
    std::ifstream file(std::string(STARSPEED_SOURCE_DIR) +
                       "/docs/modding/schemas/trade_layout.schema.json");
    const auto schema = json::parse(file);
    auto a = test_assets(test_layout());
    a.layout.pieces.blinked_button = render::rect{0, 40, 34, 18};
    expect_schema_names(schema, schema, record_json(a), "");
    // And what the schema needs is what the reader needs: without any of it, the record is refused.
    const auto good = record_json(a);
    for (const auto& key : schema.at("required")) {
        auto j = good;
        j.erase(key.get<std::string>());
        EXPECT_FALSE(games::screens::read_trade_page_record(j.dump(), "t")) << key;
    }
}
