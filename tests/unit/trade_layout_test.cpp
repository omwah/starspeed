// The trading page laid out by its record: the record's reader, a page whose every element is
// moved, and a page at 1280x720 drawn, steered and hit at its own places.
#include "games/common/present/presentation.h"
#include "games/common/screens/trade_page.h"
#include "games/common/screens/trade_page_record.h"
#include "games/common/session.h"
#include "games/common/trade/trade.h"
#include "games/common/trade/trade_components.h"
#include "games/common/ui/colour_places.h"
#include "games/common/ui/ui.h"
#include "games/wide/pack/pack_content.h"
#include "games/wide/pack/withheld_screens.h"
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
#include <span>
#include <string>
#include <string_view>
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
                        : (way == 1 || way == 2 ? (from + 1) % shown : (from + shown - 1) % shown) +
                              1));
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
    fill({32, 24, 1, 4}, 0xc); // (at the edges of the area the blink swaps in)
    fill({4, 36, 4, 1}, 0xbe);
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
    for (std::size_t i = 0; i < (a.layout.one_page ? 1 : 2) * a.layout.page_buttons(); ++i)
        a.labels.push_back("B" + std::to_string(i));
    a.resource_labels = {"R0", "R1", "R2", "R3"};
    a.value_labels = {"V0", "V1", "V2", "V3"};
    if (!a.layout.values_view)
        a.resource_labels.pop_back(), a.value_labels.clear();
    a.value_trade_words = " TRADE", a.value_other = "OTHER", a.value_resource_words = " RES";
    a.value_valued = "VALUED", a.value_offered = "OFFERED";
    a.title = "TITLE", a.resource_title = "RTITLE";
    a.count_format = "%d", a.price_format = "%d", a.resource_count_format = "%2d";
    for (std::size_t i = 0; i < a.layout.item_picture.size(); ++i)
        a.item_names.push_back("ITEM" + std::to_string(i));
    if (a.layout.unwanted)
        a.unwanted_count_format = "%d no", a.not_bought = "NOT BOUGHT";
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
    if (l.tables != std::vector<std::string>{"components", "resources"})
        out["tables"] = l.tables;
    if (l.unwanted) {
        out["unwanted"] = {{"ramp", l.unwanted->ramp}, {"text", l.unwanted->text}};
        out["words"]["unwanted_count"] = a.unwanted_count_format;
        out["words"]["not_bought"] = a.not_bought;
    }
    if (l.table_takes_back)
        out["take_back"] = true;
    if (l.arrows) {
        out["scroll_arrows"] = {{"arrow", l.arrows->arrow}, {"dim", l.arrows->dim}};
        if (l.arrows->fill >= 0)
            out["scroll_arrows"]["fill"] = l.arrows->fill;
        if (l.arrows->outline >= 0)
            out["scroll_arrows"]["outline"] = l.arrows->outline;
    }
    if (!l.extra_buttons.empty()) {
        out["extra_buttons"] = json::array();
        for (const auto& e : l.extra_buttons) {
            json b{{"label", e.label},
                   {"place", e.at ? json::array({e.at->x, e.at->y}) : json::array({0, 0})},
                   {"target", e.page.empty() ? json{{"action", e.action}} : json(e.page)}};
            if (e.size)
                b["size"] = json::array({e.size->x, e.size->y});
            out["extra_buttons"].push_back(b);
        }
    }
    if (!a.item_about.empty())
        out["words"]["about"] = a.item_about;
    if (!l.values_view) {
        out["values_view"] = false;
        out.erase("values");
        for (const char* key : {"value_buttons", "value_trade", "value_resources", "value_other",
                                "value_valued", "value_offered"})
            out["words"].erase(key);
    }
    if (l.one_page) {
        // (A page of one page has no second page: no tables, resources page or words for one.)
        out["one_page"] = true;
        out["colours"]["heading"] = l.one_page->heading;
        if (l.one_page->centred)
            out["heading_align"] = "centre";
        if (l.one_page->table_tile > 0)
            out["table_tile"] = l.one_page->table_tile;
        out.erase("tables");
        out.erase("resources");
        for (const char* key : {"resource_title", "resource_buttons", "resource_count"})
            out["words"].erase(key);
    }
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

TEST(trade_page_record, a_page_may_say_why_a_deal_is_refused_and_otherwise_says_nothing) {
    const auto good = record_json(test_assets(test_layout()));
    const auto plain = games::screens::read_trade_page_record(good.dump(), "layouts/trade.json");
    ASSERT_TRUE(plain) << plain.error().message;
    EXPECT_FALSE(plain->refusals) << "a page with no refusals says nothing of one";
    auto with = good;
    with["words"]["refusals"] = {{"nothing", "A"},         {"nothing_asked", "B"},
                                 {"nothing_offered", "C"}, {"not_enough", "D"},
                                 {"too_much", "E"},        {"no_use", "F"}};
    const auto read = games::screens::read_trade_page_record(with.dump(), "layouts/trade.json");
    ASSERT_TRUE(read) << read.error().message;
    ASSERT_TRUE(read->refusals);
    EXPECT_EQ(read->refusals->not_enough, "D");
    EXPECT_EQ(read->refusals->too_much, "E");
    EXPECT_EQ(read->refusals->no_use, "F");
    auto missing = with;
    missing["words"]["refusals"].erase("too_much");
    const auto bad = games::screens::read_trade_page_record(missing.dump(), "layouts/trade.json");
    ASSERT_FALSE(bad);
    EXPECT_NE(bad.error().message.find("words.refusals: 'too_much' is missing"), std::string::npos)
        << bad.error().message;
    auto odd = with;
    odd["words"]["refusals"]["rude"] = "x";
    EXPECT_FALSE(games::screens::read_trade_page_record(odd.dump(), "layouts/trade.json"));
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
                        "colours.text: 'text' must be a colour"));
    EXPECT_TRUE(refused([](json& j) { j["value_bar"]["marker_places"].erase(0); },
                        "value_bar.marker_places: must have an odd number of places"));
    EXPECT_TRUE(refused(
        [](json& j) {
            j["value_bar"]["marker_places"].push_back(1);
            j["value_bar"]["marker_places"].push_back(2);
        },
        "value_bar.marker_places: must be a list of 3 to 13"));
    EXPECT_TRUE(refused([](json& j) { j["page"]["rows"] = 7; },
                        "page.left_rows: must be a list of 7 to 64"));
    EXPECT_TRUE(refused([](json& j) { j["resources"]["hits"].erase(0); },
                        "resources.hits: must be a list of 14"));
    EXPECT_TRUE(refused(
        [](json& j) { j["items"]["pictures"][0] = 23; },
        "items.pictures[0]: is 23, and items.cuts has only 23 cuts (a picture is from 0 to 22)"));
    auto plain = good;
    plain["items"]["unpictured"] = 22;
    EXPECT_TRUE(games::screens::read_trade_page_record(plain.dump(), "layouts/trade.json"));
    // An item that names an outline of it has that one's cut in place of the usual one.
    plain["items"]["pictures"][3] = plain["items"]["pictures"][4] = 22;
    plain["items"]["outlines"] = {{"round", 21}, {"square", 22}};
    auto outlined = games::screens::read_trade_page_record(plain.dump(), "layouts/trade.json");
    ASSERT_TRUE(outlined) << outlined.error().message;
    auto items = games::trade::item_table::original()->items();
    items[3].outline = items[5].outline = "round";
    const auto usual = outlined->layout.item_picture;
    EXPECT_EQ(games::screens::take_trade_outlines(outlined->layout,
                                                  *games::trade::item_table::make(items)),
              "");
    EXPECT_EQ(outlined->layout.item_picture[3], 21);
    EXPECT_EQ(outlined->layout.item_picture[4], 22);
    EXPECT_EQ(outlined->layout.item_picture[5], usual[5]);
    items[3].outline = "star";
    EXPECT_NE(games::screens::take_trade_outlines(outlined->layout,
                                                  *games::trade::item_table::make(items))
                  .find("has none of that name. It has: round, square"),
              std::string::npos);
    EXPECT_TRUE(refused([](json& j) { j["items"]["outlines"] = {{"round", 1}}; },
                        "in a record with 'unpictured'"));
    EXPECT_TRUE(refused([](json& j) { j["items"]["unpictured"] = 23; },
                        "items.unpictured: must be a whole number from 0 to 22"));
    EXPECT_TRUE(refused([](json& j) { j["pictures"]["sheet"] = "../sheet"; },
                        "pictures.sheet: must be a plain name"));
    EXPECT_TRUE(refused([](json& j) { j["space"] = json::array({8, 200}); },
                        "space[0]: must be a whole number from 16 to 4096"));
    EXPECT_TRUE(
        refused([](json& j) { j["shape"] = "round"; }, "shape: must be \"tall\" or \"square\""));
    EXPECT_TRUE(refused([](json& j) { j["words"]["items"].erase(0); },
                        "the game has 23 items (rules/items.json), and these lists need one entry "
                        "for each, but words.items has 22"));
    EXPECT_TRUE(refused([](json& j) { j["page"]["button_moves"][0] = 7; },
                        "page.button_moves[0]: must be a whole number from 0 to 6"));
    EXPECT_TRUE(refused([](json& j) { j["fonts"]["labels"]["size"] = 3; },
                        "fonts.labels: there is nothing called 'size'"));
    const auto bad = games::screens::read_trade_page_record("{", "layouts/trade.json");
    ASSERT_FALSE(bad);
    EXPECT_EQ(bad.error().message,
              "layouts/trade.json: is not JSON (line 1, column 1, syntax error while parsing "
              "object key - unexpected end of input; expected string literal, near `{`)");
}

TEST(trade_page_record, refuses_a_number_past_what_64_bits_hold_rather_than_wrapping_it) {
    // 18446744073709551615 read as a signed 64-bit number is -1, which the place allows.
    auto text = record_json(test_assets(test_layout())).dump();
    auto j = record_json(test_assets(test_layout()));
    j["page"]["left_rows"][2][0] = -1;
    ASSERT_TRUE(games::screens::read_trade_page_record(j.dump(), "layouts/trade.json"));
    j["page"]["left_rows"][2][0] = 12345;
    text = j.dump();
    const auto at = text.find("12345");
    ASSERT_NE(at, std::string::npos);
    text.replace(at, 5, "18446744073709551615");
    const auto read = games::screens::read_trade_page_record(text, "layouts/trade.json");
    ASSERT_FALSE(read);
    EXPECT_EQ(read.error().message, "layouts/trade.json: page.left_rows[2][0]: must be a whole "
                                    "number from -4096 to 4096");
}

TEST(trade_page_record, refuses_a_number_padded_past_32_places_naming_the_place) {
    const auto good = record_json(test_assets(test_layout()));
    for (const char* key : {"count", "price", "resource_count"}) {
        for (const char* format : {"%33d", "%999999999d", "%0099999999999999999999d"}) {
            auto j = good;
            j["words"][key] = format;
            const auto read =
                games::screens::read_trade_page_record(j.dump(), "layouts/trade.json");
            ASSERT_FALSE(read) << key << " " << format;
            EXPECT_EQ(read.error().message, std::string("layouts/trade.json: words.") + key +
                                                ": a number is padded to at most 32 places");
        }
        auto j = good;
        j["words"][key] = "%32d of %02d";
        EXPECT_TRUE(games::screens::read_trade_page_record(j.dump(), "layouts/trade.json")) << key;
    }
}

TEST(trade_page_record, a_number_is_padded_to_at_most_32_places_however_it_is_written) {
    using games::screens::fill_trade_format;
    EXPECT_EQ(fill_trade_format("%d and %2d", 7, 3), "7 and  3");
    EXPECT_EQ(fill_trade_format("%02d", 4, 0), "04");
    EXPECT_EQ(fill_trade_format("%32d", 5, 0), std::string(31, ' ') + "5");
    EXPECT_EQ(fill_trade_format("%999999999d", 5, 0), std::string(31, ' ') + "5");
    EXPECT_EQ(fill_trade_format("%099999999999999999999d", 5, 0), std::string(31, '0') + "5");
}

TEST(trade_page_record, a_pack_gives_its_trading_page_and_the_catalogue_makes_it) {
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
    // (a pack's species trade at the rows of its `prices.json`, which the campaign lays over the
    // one row the content gives: the page makes the screen)
    EXPECT_EQ((*content)->trading().prices.size(), 1u);
    EXPECT_TRUE(games::pack::content_makes(**content, "trade"));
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
    EXPECT_EQ(refused.error().message,
              "layouts/trade.json: values.picture: must be a list of 2; it has 1");
}

namespace {

/// Each key `in` has is among the properties its schema node names, and each it needs is there;
/// and so on down (a `$ref` within the file followed).
void expect_schema_names(const json& schema, const json& node, const json& in,
                         const std::string& at) {
    const json* n = &node;
    while (n->contains("$ref")) {
        const auto ref = n->at("$ref").get<std::string>();
        if (ref == "sequence.schema.json#/$defs/colour")
            return;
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
        if (n->contains("required")) {
            for (const auto& key : n->at("required"))
                EXPECT_TRUE(in.contains(key.get<std::string>())) << at << " needs " << key;
        }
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
    a.layout.unwanted = trade_page_layout::unwanted_look{{200, 201}, 9};
    a.unwanted_count_format = "%d", a.not_bought = "NO";
    a.layout.table_takes_back = true;
    a.layout.arrows = trade_page_layout::arrow_look{200, 201, 202};
    a.layout.extra_buttons = {{"ROOM", "engine_room", "", games::screens::trade_page_place{250, 130}, {}},
                              {"HAGGLE", "", "haggle", games::screens::trade_page_place{250, 152},
                               games::screens::trade_page_place{40, 20}}};
    a.item_about.assign(a.item_names.size(), "ABOUT");
    auto record = record_json(a);
    record["items"]["unpictured"] = 0;
    expect_schema_names(schema, schema, record, "");
    // And what the schema needs is what the reader needs: without any of it, the record is refused.
    const auto good = record_json(a);
    for (const auto& key : schema.at("required")) {
        auto j = good;
        j.erase(key.get<std::string>());
        EXPECT_FALSE(games::screens::read_trade_page_record(j.dump(), "t")) << key;
    }
}

// ---- No fixed place remains ----------------------------------------------------------------

namespace {

/// A renderer that writes down what it is asked to draw, and where.
class recorder final : public render::renderer {
public:
    struct call {
        char kind = 0; ///< 'c'lear, 'l'ine, 'r'ectangle, 's'prite, 't'ext, 'p'oint
        int a = 0, b = 0, c = 0, d = 0;
        int colour = -1;
        std::string what; ///< the words, or the sprite's size and pixels
        friend bool operator==(const call&, const call&) = default;
    };
    std::vector<call> calls;

    render::page_id create_page() override { return 1; }
    void destroy_page(render::page_id) override {}
    void clear(render::page_id, const render::ink& c) override {
        calls.push_back({'c', 0, 0, 0, 0, c.entry(), {}});
    }
    void show(render::page_id) override {}
    void swap_with_screen(render::page_id) override {}
    void set_palette(int, std::span<const content::rgb>) override {}
    const content::palette& palette() const override { return palette_; }
    render::color_index get_pixel(render::page_id, int, int) const override { return 0; }
    void plot(const render::view&, const render::pen& p, int x, int y) override {
        calls.push_back({'p', x, y, 0, 0, p.color.entry(), {}});
    }
    void line(const render::view&, const render::pen& p, int x0, int y0, int x1, int y1) override {
        calls.push_back({'l', x0, y0, x1, y1, p.color.entry(), {}});
    }
    void fill_spans(const render::view&, const render::ink&, int, int,
                    std::span<const std::uint16_t>, std::span<const std::uint16_t>) override {}
    void fill_rect(const render::view&, const render::pen& p, const render::rect& r) override {
        calls.push_back({'r', r.x, r.y, r.w, r.h, p.color.entry(), {}});
    }
    void replace_color(const render::view&, const render::rect&, const render::ink&,
                       const render::ink&) override {}
    void copy_rect(const render::view&, int, int, int, int, const render::view&, int,
                   int) override {}
    std::optional<render::rect> draw_sprite(const render::view&, int x, int y,
                                            const content::image& sprite) override {
        calls.push_back({'s', x, y, sprite.width, sprite.height, -1,
                         std::string(sprite.pixels.begin(), sprite.pixels.end())});
        return std::nullopt;
    }
    std::optional<render::rect> draw_sprite_scaled(const render::view& v, int x, int y, int, int,
                                                   const content::image& sprite) override {
        return draw_sprite(v, x, y, sprite);
    }
    int draw_text(const render::view&, const content::font& font, render::text_style& style, int x,
                  int y, std::string_view text, unsigned) override {
        calls.push_back({'t', x, y, 0, 0, style.fg.entry(), std::string(text)});
        return x + text_width(font, text);
    }
    int text_width(const content::font&, std::string_view text) const override {
        return 5 * static_cast<int>(text.size());
    }
    const content::image& screen_image() override { return image_; }
    content::image snapshot() override { return image_; }

private:
    content::palette palette_{};
    content::image image_;
};

/// The call moved by `by`.
recorder::call shifted(recorder::call c, std::pair<int, int> by) {
    c.a += by.first, c.b += by.second;
    if (c.kind == 'l')
        c.c += by.first, c.d += by.second;
    return c;
}

/// One element of the layout and how to move it: by (dx, dy) for a place (it returns how far what
/// it places moves), or a change of a size, a piece of the sheet or a colour (it returns nothing).
struct element {
    std::string name;
    std::function<std::optional<std::pair<int, int>>(trade_page_layout&, int dx, int dy)> move;
    bool drawn = true; ///< false: only hit-tested
};

std::vector<element> elements() {
    using L = trade_page_layout;
    std::vector<element> out;
    const auto by = [](int dx, int dy) {
        return std::optional<std::pair<int, int>>(std::pair{dx, dy});
    };
    const auto place = [&](const std::string& name,
                           std::function<games::screens::trade_page_place&(L&)> get,
                           bool drawn = true) {
        out.push_back({name,
                       [get, by](L& l, int dx, int dy) {
                           auto& p = get(l);
                           p.x += dx, p.y += dy;
                           return by(dx, dy);
                       },
                       drawn});
    };
    const auto corners = [&](const std::string& name,
                             std::function<games::screens::trade_page_cut&(L&)> get,
                             bool drawn = true) {
        out.push_back({name,
                       [get, by](L& l, int dx, int dy) {
                           auto& c = get(l);
                           c.x0 += dx, c.y0 += dy, c.x1 += dx, c.y1 += dy;
                           return by(dx, dy);
                       },
                       drawn});
    };
    const auto segment = [&](const std::string& name, std::function<L::segment&(L&)> get) {
        out.push_back({name, [get, by](L& l, int dx, int dy) {
                           auto& c = get(l);
                           c.x0 += dx, c.y0 += dy, c.x1 += dx, c.y1 += dy;
                           return by(dx, dy);
                       }});
    };
    // A rectangle is two elements: where it is, and its size.
    const auto rect = [&](const std::string& name, std::function<render::rect&(L&)> get,
                          bool content = false) {
        out.push_back({name + " at", [get, by, content](L& l, int dx, int dy) {
                           auto& r = get(l);
                           r.x += dx, r.y += dy;
                           return content ? std::nullopt : by(dx, dy);
                       }});
        out.push_back({name + " size", [get](L& l, int dx, int dy) {
                           auto& r = get(l);
                           r.w += dx, r.h += dy;
                           return std::optional<std::pair<int, int>>();
                       }});
    };
    const auto centred = [&](const std::string& name, std::function<L::centred&(L&)> get) {
        out.push_back({name + " at", [get, by](L& l, int dx, int dy) {
                           auto& c = get(l);
                           c.x += dx, c.y += dy;
                           return by(dx, dy);
                       }});
        out.push_back({name + " width", [get](L& l, int dx, int) {
                           get(l).width += 2 * dx + 1; // (odd, so the centring moves)
                           return std::optional<std::pair<int, int>>();
                       }});
    };
    const auto colour = [&](const std::string& name, std::function<int&(L&)> get) {
        out.push_back({"colour " + name, [get](L& l, int dx, int) {
                           get(l) = (get(l) + dx + 100) % 256;
                           return std::optional<std::pair<int, int>>();
                       }});
    };
    const auto each_place =
        [&](const std::string& name,
            std::function<std::vector<games::screens::trade_page_place>&(L&)> list, std::size_t n) {
            for (std::size_t i = 0; i < n; ++i)
                place(name + "[" + std::to_string(i) + "]",
                      [list, i](L& l) -> games::screens::trade_page_place& { return list(l)[i]; });
        };
    const auto each_segment = [&](const std::string& name,
                                  std::function<std::vector<L::segment>&(L&)> list, std::size_t n) {
        for (std::size_t i = 0; i < n; ++i)
            segment(name + "[" + std::to_string(i) + "]",
                    [list, i](L& l) -> L::segment& { return list(l)[i]; });
    };
    const L base = test_layout();

    colour("background", [](L& l) -> int& { return l.colours.background; });
    colour("text", [](L& l) -> int& { return l.colours.text; });
    colour("scroll_bar", [](L& l) -> int& { return l.colours.scroll_bar; });
    colour("shadow", [](L& l) -> int& { return l.colours.shadow; });
    colour("button_text", [](L& l) -> int& { return l.colours.button_text; });
    colour("mark", [](L& l) -> int& { return l.colours.mark; });
    colour("mark_alternate", [](L& l) -> int& { return l.colours.mark_alternate; });
    colour("panel", [](L& l) -> int& { return l.colours.panel; });
    colour("value_even", [](L& l) -> int& { return l.colours.value_even; });
    colour("value_short", [](L& l) -> int& { return l.colours.value_short; });
    colour("value_over", [](L& l) -> int& { return l.colours.value_over; });
    rect("piece button", [](L& l) -> render::rect& { return l.pieces.button; }, true);
    rect("piece marked button", [](L& l) -> render::rect& { return l.pieces.marked_button; }, true);
    rect("piece blink area", [](L& l) -> render::rect& { return l.pieces.blink_area; }, true);
    rect("piece marker", [](L& l) -> render::rect& { return l.pieces.marker; }, true);
    rect("piece bar", [](L& l) -> render::rect& { return l.pieces.bar; }, true);
    out.push_back({"piece blinked button", [](L& l, int dx, int dy) {
                       l.pieces.blinked_button = render::rect{dx, 40 + dy % 4, 34, 18};
                       return std::optional<std::pair<int, int>>();
                   }});
    for (std::size_t i = 0; i < base.item_cuts.size(); ++i)
        rect(
            "item cut " + std::to_string(i), [i](L& l) -> render::rect& { return l.item_cuts[i]; },
            true);
    for (std::size_t i = 0; i < base.item_picture.size(); ++i)
        out.push_back({"item picture " + std::to_string(i), [i](L& l, int, int) {
                           l.item_picture[i] = (l.item_picture[i] + 1) % 23;
                           return std::optional<std::pair<int, int>>();
                       }});

    place("backdrop", [](L& l) -> games::screens::trade_page_place& { return l.backdrop_at; });
    place("title", [](L& l) -> games::screens::trade_page_place& { return l.title; });
    place("species", [](L& l) -> games::screens::trade_page_place& { return l.species; });
    each_segment(
        "heading line", [](L& l) -> std::vector<L::segment>& { return l.heading_lines; },
        base.heading_lines.size());
    for (const auto& [name, column] :
         {std::pair{"left", &L::left_list}, std::pair{"right", &L::right_list}}) {
        rect(std::string(name) + " list clear",
             [column](L& l) -> render::rect& { return (l.*column).clear; });
        place(std::string(name) + " list bar",
              [column](L& l) -> games::screens::trade_page_place& { return (l.*column).bar_at; });
        rect(std::string(name) + " list scroll",
             [column](L& l) -> render::rect& { return (l.*column).scroll; });
    }
    for (std::size_t i = 0; i < base.left_slots.size(); ++i)
        corners("left row " + std::to_string(i),
                [i](L& l) -> games::screens::trade_page_cut& { return l.left_slots[i]; });
    for (std::size_t i = 0; i < base.right_slots.size(); ++i)
        corners("right row " + std::to_string(i),
                [i](L& l) -> games::screens::trade_page_cut& { return l.right_slots[i]; });
    place("list text", [](L& l) -> games::screens::trade_page_place& { return l.list_text; });
    each_place(
        "offer",
        [](L& l) -> std::vector<games::screens::trade_page_place>& { return l.offer_slots; },
        base.offer_slots.size());
    each_place(
        "request",
        [](L& l) -> std::vector<games::screens::trade_page_place>& { return l.request_slots; },
        base.request_slots.size());
    segment("table line", [](L& l) -> L::segment& { return l.table_line; });
    for (std::size_t i = 0; i < base.buttons.size(); ++i)
        corners(
            "button " + std::to_string(i),
            [i](L& l) -> games::screens::trade_page_cut& { return l.buttons[i].area; },
            i < 6); // (the scroll arrows are not drawn: the backdrop has them)
    place("button picture",
          [](L& l) -> games::screens::trade_page_place& { return l.face.picture; });
    place("button words", [](L& l) -> games::screens::trade_page_place& { return l.face.words; });
    place("button shadow", [](L& l) -> games::screens::trade_page_place& { return l.face.shadow; });
    corners("mark", [](L& l) -> games::screens::trade_page_cut& { return l.mark; });
    centred("caption", [](L& l) -> L::centred& { return l.caption; });

    rect("value bar clear", [](L& l) -> render::rect& { return l.value_bar.clear; });
    corners("value bar frame",
            [](L& l) -> games::screens::trade_page_cut& { return l.value_bar.frame; });
    out.push_back({"value marker y", [by](L& l, int, int dy) {
                       l.value_bar.marker_y += dy;
                       return by(0, dy);
                   }});
    for (std::size_t k = 0; k < base.value_bar.marker_places.size(); ++k)
        out.push_back({"marker place " + std::to_string(k), [k, by](L& l, int dx, int) {
                           l.value_bar.marker_places[k] += dx;
                           return by(dx, 0);
                       }});
    rect("value light", [](L& l) -> render::rect& { return l.value_bar.light; });

    using R = L::resources_layout;
    const auto res = [](L& l) -> R& { return l.resources; };
    rect("resources clear", [res](L& l) -> render::rect& { return res(l).clear; });
    rect("resources panel", [res](L& l) -> render::rect& { return res(l).panel; });
    place("resources title",
          [res](L& l) -> games::screens::trade_page_place& { return res(l).title; });
    place("resources species",
          [res](L& l) -> games::screens::trade_page_place& { return res(l).species; });
    each_segment(
        "resources line", [res](L& l) -> std::vector<L::segment>& { return res(l).lines; },
        base.resources.lines.size());
    rect("resources left clear", [res](L& l) -> render::rect& { return res(l).left_clear; });
    rect("resources right clear", [res](L& l) -> render::rect& { return res(l).right_clear; });
    place("resources text",
          [res](L& l) -> games::screens::trade_page_place& { return res(l).text; });
    place(
        "resources hit size",
        [res](L& l) -> games::screens::trade_page_place& { return res(l).hit; }, false);
    each_place(
        "resources left",
        [res](L& l) -> std::vector<games::screens::trade_page_place>& { return res(l).left_slots; },
        4);
    each_place(
        "resources right",
        [res](L& l) -> std::vector<games::screens::trade_page_place>& {
            return res(l).right_slots;
        },
        4);
    each_place(
        "resources offer",
        [res](L& l) -> std::vector<games::screens::trade_page_place>& {
            return res(l).offer_slots;
        },
        8);
    each_place(
        "resources request",
        [res](L& l) -> std::vector<games::screens::trade_page_place>& {
            return res(l).request_slots;
        },
        8);
    for (std::size_t i = 0; i < base.resources.hits.size(); ++i)
        corners(
            "resources hit " + std::to_string(i),
            [i](L& l) -> games::screens::trade_page_cut& { return l.resources.hits[i].area; },
            i >= 6); // (the buttons' areas only stop a click from reaching a row)

    using V = L::values_layout;
    const auto val = [](L& l) -> V& { return l.values; };
    rect("values name clear", [val](L& l) -> render::rect& { return val(l).name_clear; });
    rect("values clear", [val](L& l) -> render::rect& { return val(l).clear; });
    rect("values panel", [val](L& l) -> render::rect& { return val(l).panel; });
    rect("values inner clear", [val](L& l) -> render::rect& { return val(l).inner_clear; });
    each_segment(
        "values line", [val](L& l) -> std::vector<L::segment>& { return val(l).lines; },
        base.values.lines.size());
    each_segment(
        "values inner line", [val](L& l) -> std::vector<L::segment>& { return val(l).inner_lines; },
        base.values.inner_lines.size());
    centred("values heading", [val](L& l) -> L::centred& { return val(l).heading; });
    centred("values other", [val](L& l) -> L::centred& { return val(l).other; });
    centred("values valued", [val](L& l) -> L::centred& { return val(l).valued; });
    centred("values offered", [val](L& l) -> L::centred& { return val(l).offered; });
    place("values picture",
          [val](L& l) -> games::screens::trade_page_place& { return val(l).picture; });
    place("values number",
          [val](L& l) -> games::screens::trade_page_place& { return val(l).number; });
    each_place(
        "values component valued",
        [val](L& l) -> std::vector<games::screens::trade_page_place>& {
            return val(l).component_valued;
        },
        8);
    each_place(
        "values component offered",
        [val](L& l) -> std::vector<games::screens::trade_page_place>& {
            return val(l).component_offered;
        },
        8);
    each_place(
        "values resource valued",
        [val](L& l) -> std::vector<games::screens::trade_page_place>& {
            return val(l).resource_valued;
        },
        4);
    each_place(
        "values resource offered",
        [val](L& l) -> std::vector<games::screens::trade_page_place>& {
            return val(l).resource_offered;
        },
        4);
    return out;
}

/// Element `k`'s offset: different for each, odd both ways, and none the same as another's.
std::pair<int, int> offset_of(std::size_t k) {
    return {1 + 2 * static_cast<int>(k % 19), 1 + 2 * static_cast<int>(k / 19)};
}

/// The test layout with every element moved by its own offset.
trade_page_layout moved_layout() {
    auto l = test_layout();
    const auto all = elements();
    for (std::size_t k = 0; k < all.size(); ++k)
        all[k].move(l, offset_of(k).first, offset_of(k).second);
    return l;
}

/// What the species trades in for the tests: everything, at 1 a unit.
games::trade::price_row everything() {
    games::trade::price_row p;
    for (int i = 0; i < games::trade::item_count; ++i) {
        p.sells[static_cast<std::size_t>(i)] = 1;
        p.buys[static_cast<std::size_t>(i)] = i == games::trade::fuel_item ? 0 : 1;
    }
    return p;
}

games::trade::holdings lots() {
    games::trade::holdings h;
    std::fill(h.components.begin(), h.components.end(), 20);
    std::fill(h.resources.begin(), h.resources.end(), 20);
    return h;
}

/// The page's states the tests draw: every view, every row marked, the blink, the value marker at
/// each of its places.
struct scene {
    games::trade::price_row prices = everything(), valued;
    std::vector<std::unique_ptr<games::trade::session>> sessions;
    std::vector<trade_page::state> states;

    scene() {
        for (int i = 0; i < 8; ++i)
            valued.buys[static_cast<std::size_t>(i)] = 2,
            valued.sells[static_cast<std::size_t>(i)] = 1;
        for (int i = games::trade::first_resource; i < games::trade::item_count; ++i)
            valued.buys[static_cast<std::size_t>(i)] = 1,
            valued.sells[static_cast<std::size_t>(i)] = 1;
        auto& full =
            *sessions.emplace_back(std::make_unique<games::trade::session>(prices, lots(), 100));
        const auto left = trade_page::left_items(full), right = trade_page::right_items(full);
        for (std::size_t i = 0; i < 12; ++i) {
            full.offer(left[i % left.size()]);
            full.request(right[i % right.size()]);
        }
        for (int i = 0; i < 8; ++i) {
            full.offer(games::trade::first_resource + i % 4);
            full.request(games::trade::first_resource + i % 4);
        }
        trade_page::state st;
        st.session = &full;
        st.species_name = "SPECIES";
        st.caption = "CAPTION";
        st.deals_in_resources = true;
        for (int i = 0; i < 6; ++i) {
            st.hovered_left = st.hovered_right = i;
            st.selected_button = i;
            st.box_alternate = i % 2 == 1;
            st.left_offset = i == 3 ? 1 : 0;
            st.right_offset = i == 4 ? 2 : 0;
            states.push_back(st);
        }
        // The lists scrolled to their ends: every item's picture is shown.
        st.left_offset = static_cast<int>(left.size()) - 6;
        st.right_offset = static_cast<int>(right.size()) - 6;
        states.push_back(st);
        st.left_offset = st.right_offset = 6;
        states.push_back(st);
        st.left_offset = st.right_offset = 0;
        st.deals_in_resources = false;
        st.hovered_left = st.hovered_right = -1;
        st.selected_button = -1;
        states.push_back(st);
        st.resources = true;
        for (int i = 0; i < 4; ++i) {
            st.hovered_left = st.hovered_right = i;
            st.selected_button = i;
            st.box_alternate = i % 2 == 1;
            states.push_back(st);
        }
        st.resources = false;
        st.hovered_left = st.hovered_right = -1;
        for (const bool of_resources : {false, true}) {
            st.values = trade_page::values_view{"SPECIES", &valued, of_resources};
            states.push_back(st);
        }
        st.values.reset();
        // The value marker at each place: offered less, the same (or nothing) and more.
        for (int d = -7; d <= 7; ++d) {
            auto& s = *sessions.emplace_back(
                std::make_unique<games::trade::session>(prices, lots(), 100));
            for (int k = 0; k < -d; ++k)
                s.offer(k);
            for (int k = 0; k < d; ++k)
                s.request(k);
            st.session = &s;
            states.push_back(st);
        }
    }
};

std::vector<recorder::call> record(const trade_page_layout& layout, const scene& s) {
    const trade_page page(test_assets(layout));
    recorder r;
    for (const auto& st : s.states)
        page.draw(r, st);
    return r.calls;
}

/// Where a pointer goes to click in the middle of corners.
std::pair<int, int> middle(const games::screens::trade_page_cut& c) {
    return {(c.x0 + c.x1) / 2, (c.y0 + c.y1) / 2};
}
bool inside(const games::screens::trade_page_cut& c, std::pair<int, int> p) {
    return c.x0 < p.first && p.first < c.x1 && c.y0 < p.second && p.second < c.y1;
}

/// The page as a screen in a session, with a presentation of `k` pixels to a unit.
class trade_run {
public:
    trade_run(trade_page_layout layout, const games::trade::price_row& prices, int k = 1,
              games::trade::holdings goods = lots(),
              const std::function<void(trade_page::assets&)>& change = {})
        : drawing_(k), cargo_{std::move(goods), 100, 10} {
        auto assets = test_assets(std::move(layout));
        // (Each colour of the page is one of its own in the picture, red the colour's number. The
        // palette is read when the page is made, and `pixels_in`, which most tests end in, reads the
        // colours back from it: so every run is given it, though a test that does not draw ignores it.)
        for (std::size_t i = 0; i < 256; ++i)
            assets.palette.colors[i] = {static_cast<std::uint8_t>(i), 7, 99};
        if (change)
            change(assets);
        page_ = std::make_shared<const trade_page>(std::move(assets));
        session_ = std::make_unique<games::session>(block_font(), games::ui::default_bindings(),
                                                    content::font{}, k > 1 ? &drawing_ : nullptr);
        auto screen = std::make_unique<games::screens::original_trade_screen>(
            page_, "SPECIES", prices, cargo_, [this](const games::trade::deal&) {
                ++deals;
                if (told)
                    told();
            });
        screen_ = screen.get();
        session_->screens().push(std::move(screen));
        session_->tick();
        session_->draw();
    }
    /// A left click at `at` (in units).
    void click(std::pair<int, int> at) {
        const int k = drawing_.k;
        session_->feed({input::input_event::kind::pointer, {}, false, at.first * k, at.second * k});
        session_->tick();
        session_->tap("mouse:left");
        session_->tick();
        session_->draw();
    }
    void key(const char* code) {
        session_->tap(code);
        session_->tick();
        session_->draw();
    }
    /// A notch of the mouse's wheel: pressed and let go before the tick, as the platform gives it.
    void notch(const char* code) {
        session_->feed({input::input_event::kind::button, code, true, 0, 0});
        session_->feed({input::input_event::kind::button, code, false, 0, 0});
        session_->tick();
        session_->draw();
    }
    /// Notches of the wheel and a left click in one tick.
    void notch_and_click(const char* code) {
        session_->feed({input::input_event::kind::button, code, true, 0, 0});
        session_->feed({input::input_event::kind::button, code, false, 0, 0});
        press_here();
    }
    /// A left click where the pointer already is.
    void press_here() {
        session_->tap("mouse:left");
        session_->tick();
        session_->draw();
    }
    /// The pointer moved to `at` (in units) from somewhere else.
    void point(std::pair<int, int> at) {
        const int k = drawing_.k;
        for (const auto& to : {std::pair{1, 1}, at}) {
            session_->feed(
                {input::input_event::kind::pointer, {}, false, to.first * k, to.second * k});
            session_->tick();
        }
        session_->draw();
    }
    /// How many pixels of the page as drawn, over an area (in units, the end included), are of
    /// the palette entry `colour`.
    int pixels_in(const games::screens::trade_page_cut& a, int colour) {
        const int k = drawing_.k;
        const auto& picture = session_->draw();
        int found = 0;
        for (int y = a.y0; y <= a.y1; ++y)
            for (int x = a.x0; x <= a.x1; ++x) {
                const auto at = static_cast<std::size_t>(y * k) *
                                    static_cast<std::size_t>(picture.width) +
                                static_cast<std::size_t>(x * k);
                if (picture.format == content::pixel_format::indexed8)
                    found += picture.pixels[at] == colour;
                else
                    found += picture.pixels[at * 4] == colour &&
                             picture.pixels[at * 4 + 1] == 7 && picture.pixels[at * 4 + 2] == 99;
            }
        return found;
    }
    /// What the page's extra buttons do: open a page (asked for by name, none made here) or tell an action.
    void ways(const games::screens::trade_extra_ways& w) { screen_->set_extra_ways(w); }
    std::string caption() const { return screen_->caption(); }
    void set_refusals(games::trade::refusal_rule rule) { screen_->set_refusals(std::move(rule)); }
    bool up() { return session_->screens().top() == screen_; }
    const games::trade::session& trade() const { return screen_->session(); }
    const std::string& said() const { return screen_->said(); }
    games::trade::ship_cargo& cargo() { return cargo_; }
    std::vector<int> rows(bool resources = false) const { return screen_->player_rows(resources); }
    std::vector<games::screens::trade_line> player_lines() const { return screen_->player_lines(); }
    std::vector<games::screens::trade_line> species_lines() const {
        return screen_->species_lines();
    }
    const trade_page& page() const { return *page_; }
    games::session& session() { return *session_; }
    int deals = 0;
    std::function<void()> told; ///< what is done as a deal is told, if anything

private:
    /// Pictures of `k` pixels to a unit, on the two-plane renderer.
    struct presentation final : games::present::presentation {
        explicit presentation(int per_unit) : k(per_unit) {}
        std::unique_ptr<render::renderer> make_renderer() override {
            return std::make_unique<render::two_plane_renderer>(k);
        }
        int pixels_per_unit(const core::layout_space&) const override { return k; }
        std::unique_ptr<games::present::model_painter>
        make_painter(const games::space3d::trig&) override {
            return nullptr;
        }
        int k = 1;
    } drawing_;
    games::trade::ship_cargo cargo_;
    std::shared_ptr<const trade_page> page_;
    std::unique_ptr<games::session> session_;
    games::screens::original_trade_screen* screen_ = nullptr;
};

/// Clicks each row, button, arrow and resources area of `layout` at its place, and sees it taken.
void expect_hit_where_laid_out(const trade_page_layout& layout, int k) {
    const auto prices = everything();
    {
        trade_run run(layout, prices, k);
        const auto left = trade_page::left_items(run.trade()),
                   right = trade_page::right_items(run.trade());
        ASSERT_GE(left.size(), 7u);
        ASSERT_GE(right.size(), 7u);
        const auto c = games::trade::category::components;
        for (std::size_t i = 0; i < 6; ++i) {
            run.click(middle(layout.left_slots[i]));
            ASSERT_FALSE(run.trade().offered(c).empty()) << "left row " << i;
            EXPECT_EQ(run.trade().offered(c).back(), left[i]) << "left row " << i;
            run.click(middle(layout.right_slots[i]));
            ASSERT_FALSE(run.trade().requested(c).empty()) << "right row " << i;
            EXPECT_EQ(run.trade().requested(c).back(), right[i]) << "right row " << i;
        }
        // The cancel button clears the table; then the arrows scroll the left list a row and back.
        run.click(middle(layout.buttons[1].area));
        EXPECT_TRUE(run.trade().offered(c).empty());
        run.click(middle(layout.buttons[7].area));
        run.click(middle(layout.left_slots[0]));
        ASSERT_EQ(run.trade().offered(c).size(), 1u);
        EXPECT_EQ(run.trade().offered(c).back(), left[1]) << "the down arrow scrolled the list";
        run.click(middle(layout.buttons[6].area));
        run.click(middle(layout.left_slots[0]));
        EXPECT_EQ(run.trade().offered(c).back(), left[0]) << "the up arrow scrolled it back";
        run.click(middle(layout.buttons[9].area));
        run.click(middle(layout.right_slots[0]));
        EXPECT_EQ(run.trade().requested(c).back(), right[1]) << "the right list's down arrow";
        run.click(middle(layout.buttons[8].area));
        // Accept settles the deal; the sixth button (leave) closes the page.
        run.click(middle(layout.buttons[0].area));
        EXPECT_EQ(run.deals, 1);
        run.click(middle(layout.buttons[5].area));
        EXPECT_FALSE(run.up());
    }
    {
        // The resources page: its button, then its rows by their click areas.
        trade_run run(layout, prices, k);
        const auto r = games::trade::category::resources;
        run.click(middle(layout.buttons[2].area));
        const auto left = trade_page::resource_items(run.trade(), false);
        const auto right = trade_page::resource_items(run.trade(), true);
        for (std::size_t i = 0; i < 4; ++i) {
            run.click(middle(layout.resources.hits[6 + i].area));
            ASSERT_FALSE(run.trade().offered(r).empty()) << "resources row " << i;
            EXPECT_EQ(run.trade().offered(r).back(), left[i]);
            run.click(middle(layout.resources.hits[10 + i].area));
            ASSERT_FALSE(run.trade().requested(r).empty()) << "resources row " << i;
            EXPECT_EQ(run.trade().requested(r).back(), right[i]);
        }
    }
    {
        // Without click areas, a resources row is its place and the hit size.
        auto without = layout;
        without.resources.hits.clear();
        trade_run run(without, prices, k);
        const auto r = games::trade::category::resources;
        run.click(middle(layout.buttons[2].area));
        const auto left = trade_page::resource_items(run.trade(), false);
        for (std::size_t i = 0; i < 4; ++i) {
            const auto& at = without.resources.left_slots[i];
            run.click({at.x + without.resources.hit.x - 2, at.y + without.resources.hit.y - 2});
            ASSERT_EQ(run.trade().offered(r).size(), i + 1) << "resources row " << i;
            EXPECT_EQ(run.trade().offered(r).back(), left[i]);
        }
    }
}

} // namespace

TEST(trade_layout, every_element_is_drawn_from_the_record) {
    const scene s;
    const auto base = record(test_layout(), s);
    const auto all = elements();
    ASSERT_GT(all.size(), 150u);
    for (std::size_t k = 0; k < all.size(); ++k) {
        auto l = test_layout();
        const auto [dx, dy] = offset_of(k);
        const auto expected = all[k].move(l, dx, dy);
        const auto moved = record(l, s);
        ASSERT_EQ(moved.size(), base.size()) << all[k].name;
        int changed = 0;
        for (std::size_t i = 0; i < base.size(); ++i) {
            if (moved[i] == base[i])
                continue;
            ++changed;
            if (expected) {
                EXPECT_EQ(moved[i], shifted(base[i], *expected))
                    << all[k].name << ": call " << i << " (" << base[i].kind
                    << ") is not moved by it alone";
            }
        }
        if (all[k].drawn)
            EXPECT_GT(changed, 0) << all[k].name << " is not drawn from the record";
        else
            EXPECT_EQ(changed, 0) << all[k].name;
    }
}

TEST(trade_layout, with_every_element_moved_nothing_is_drawn_where_it_was) {
    const scene s;
    const auto base = record(test_layout(), s);
    const auto moved = record(moved_layout(), s);
    ASSERT_EQ(moved.size(), base.size());
    for (std::size_t i = 0; i < base.size(); ++i) {
        if (base[i].kind == 'c')
            continue;
        EXPECT_TRUE(moved[i].a != base[i].a || moved[i].b != base[i].b)
            << "call " << i << " (" << base[i].kind << ")";
        if (base[i].kind == 'l') {
            EXPECT_TRUE(moved[i].c != base[i].c || moved[i].d != base[i].d) << "call " << i;
        }
    }
}

TEST(trade_layout, with_every_element_moved_each_is_hit_at_its_new_place) {
    const auto layout = moved_layout();
    expect_hit_where_laid_out(layout, 1);
    // A click where a row was, and where no row or button is now, takes nothing.
    const auto prices = everything();
    trade_run run(layout, prices);
    const auto base = test_layout();
    int tried = 0;
    for (std::size_t i = 0; i < 6; ++i) {
        const auto at = middle(base.left_slots[i]);
        bool taken = false;
        for (std::size_t j = 0; j < 6; ++j)
            taken = taken || inside(layout.left_slots[j], at) || inside(layout.right_slots[j], at);
        for (const auto& b : layout.buttons)
            taken = taken || inside(b.area, at);
        if (taken)
            continue;
        ++tried;
        run.click(at);
        EXPECT_TRUE(run.trade().offered(games::trade::category::components).empty())
            << "left row " << i << "'s old place";
    }
    EXPECT_GT(tried, 0);
}

// ---- Another size ---------------------------------------------------------------------------

namespace {

/// The test layout four times across and three times down, in a space of 1280x720.
trade_page_layout layout_1280() {
    auto l = test_layout(4, 3);
    l.space = {1280, 720, core::layout_space::pixel_shape::square};
    return l;
}

/// The page's main view at 1280x720: each piece where its layout puts it, past 320x200 too.
void expect_main_view(const trade_page_layout& l, const std::function<int(int, int)>& at) {
    games::trade::session session(everything(), lots(), 100);
    const auto left = trade_page::left_items(session), right = trade_page::right_items(session);
    EXPECT_EQ(at(l.backdrop_at.x + 1, l.backdrop_at.y + 1), 9) << "the backdrop";
    const auto& b = l.buttons[0].area;
    EXPECT_EQ(at(b.x0 + 2, b.y0 + 2), 30) << "a button";
    EXPECT_EQ(at(l.left_slots[0].x0 + 2, l.left_slots[0].y0 + 2), 40 + left[0])
        << "the left list's first row";
    EXPECT_EQ(at(l.right_slots[5].x0 + 2, l.right_slots[5].y0 + 2), 40 + right[5])
        << "the right list's sixth row";
    EXPECT_EQ(at(l.left_list.bar_at.x + 1, l.left_list.bar_at.y + 2), 33)
        << "the left scroll bar's picture";
    EXPECT_EQ(at(l.value_bar.marker_places[6] + 1, l.value_bar.marker_y + 1), 32)
        << "the value marker";
    EXPECT_EQ(at(l.title.x, l.title.y), l.colours.text) << "the title";
    EXPECT_EQ(at(l.species.x, l.species.y), l.colours.text) << "the species' name, past 320";
    EXPECT_EQ(at(l.table_line.x0, l.table_line.y0 + 5), l.colours.text) << "the table's line";
}

} // namespace

TEST(trade_layout, a_page_of_1280_by_720_is_drawn_at_its_places_on_both_renderers) {
    const auto l = layout_1280();
    const trade_page page(test_assets(l));
    games::trade::session session(everything(), lots(), 100);
    trade_page::state st;
    st.session = &session;
    st.species_name = "SPECIES";
    st.deals_in_resources = true;
    render::indexed_renderer one(l.space);
    page.draw(one, st);
    ASSERT_EQ(one.width(), 1280);
    expect_main_view(
        l, [&](int x, int y) { return one.pixels(0)[static_cast<std::size_t>(y * 1280 + x)]; });
    render::two_plane_renderer two(2, l.space);
    page.draw(two, st);
    const auto indices = two.indices(0);
    ASSERT_EQ(indices.size(), std::size_t{2560} * 1440);
    expect_main_view(
        l, [&](int x, int y) { return indices[static_cast<std::size_t>(2 * y * 2560 + 2 * x)]; });
    // Both draw the same picture, a unit to a block of pixels.
    for (int y = 0; y < 720; y += 7)
        for (int x = 0; x < 1280; x += 5)
            ASSERT_EQ(indices[static_cast<std::size_t>((2 * y + 1) * 2560 + 2 * x + 1)],
                      one.pixels(0)[static_cast<std::size_t>(y * 1280 + x)])
                << x << "," << y;
}

TEST(trade_layout,
     a_page_of_1280_by_720_is_hit_where_it_is_laid_out_with_the_pointer_and_the_keys) {
    const auto l = layout_1280();
    for (const int k : {1, 2}) {
        SCOPED_TRACE(k);
        expect_hit_where_laid_out(l, k);
        // The session gives the screen its space, and the pointer in its units.
        trade_run run(l, everything(), k);
        EXPECT_EQ(run.session().draw().width, 1280 * k);
        // The keys: down the left list, choose; to the buttons, right to the second (cancel), press
        // it.
        const auto c = games::trade::category::components;
        const auto left = trade_page::left_items(run.trade());
        run.key("key:down");
        run.key("key:return");
        ASSERT_EQ(run.trade().offered(c).size(), 1u);
        EXPECT_EQ(run.trade().offered(c).back(), left[1]);
        run.key("key:space");
        run.key("key:right");
        run.key("key:return");
        EXPECT_TRUE(run.trade().offered(c).empty()) << "the keys pressed the second button";
        // The keys walk the list past its rows: it scrolls by the layout's rows.
        run.key("key:space");
        for (int i = 0; i < 7; ++i)
            run.key("key:down");
        run.key("key:return");
        EXPECT_EQ(run.trade().offered(c).back(), left[7]);
        run.click(middle(l.left_slots[5]));
        EXPECT_EQ(run.trade().offered(c).back(), left[7])
            << "the list scrolled two rows to show the eighth";
    }
}

// ---- What the page takes from the game's list of items and its own record ----------------------

namespace {

/// A game's list of nine items: three fitted parts (the third the currency), a tank's contents, and
/// two carried goods, in the families "parts" and "goods".
std::shared_ptr<const games::trade::item_table> nine_items() {
    using games::trade::item_kind;
    auto made = games::trade::item_table::make({{"hull", "parts", "", item_kind::fitted, false},
                                                {"drive", "parts", "", item_kind::fitted, false},
                                                {"coin", "parts", "", item_kind::fitted, true},
                                                {"fuel", "parts", "", item_kind::tank, false},
                                                {"ore", "goods", "", item_kind::carried, false},
                                                {"water", "goods", "", item_kind::carried, false},
                                                {"spare", "parts", "", item_kind::fitted, false},
                                                {"gas", "goods", "", item_kind::carried, false},
                                                {"ice", "goods", "", item_kind::carried, false}});
    return std::make_shared<const games::trade::item_table>(std::move(*made));
}

/// The test layout for nine items: nine pictures, the tables named for the game's families.
trade_page_layout nine_item_layout() {
    auto l = test_layout();
    l.item_picture.resize(9);
    l.tables = {"parts", "goods"};
    return l;
}

/// The test layout as a page of five buttons without the values view: the button for the values
/// (the fifth of the six) goes, and with it the words and the click area.
trade_page_layout layout_without_values() {
    auto l = test_layout();
    l.values_view = false;
    l.buttons.erase(l.buttons.begin() + 4);
    l.resources.hits.erase(l.resources.hits.begin() + 4);
    return l;
}

} // namespace

TEST(trade_page_record, a_page_without_the_values_view_has_five_buttons_and_leaves_its_record_out) {
    auto a = test_assets(layout_without_values());
    ASSERT_EQ(a.layout.page_buttons(), 5u);
    ASSERT_EQ(a.labels.size(), 10u);
    ASSERT_EQ(a.resource_labels.size(), 3u);
    const auto good = record_json(a);
    EXPECT_FALSE(good.contains("values"));
    EXPECT_FALSE(good["words"].contains("value_buttons"));
    const auto read = games::screens::read_trade_page_record(good.dump(), "layouts/trade.json");
    ASSERT_TRUE(read) << read.error().message;
    EXPECT_FALSE(read->layout.values_view);
    EXPECT_EQ(read->layout.buttons.size(), 9u);
    EXPECT_EQ(record_json(*read), good);
    // The record that names the values view is refused, and so is the one that leaves it out and
    // still has it.
    const auto refused = [&](const std::function<void(json&)>& change, const std::string& said) {
        auto j = good;
        change(j);
        const auto bad = games::screens::read_trade_page_record(j.dump(), "layouts/trade.json");
        if (bad)
            return ::testing::AssertionFailure() << "accepted";
        if (bad.error().message.find(said) == std::string::npos)
            return ::testing::AssertionFailure() << bad.error().message;
        return ::testing::AssertionSuccess();
    };
    EXPECT_TRUE(
        refused([](json& j) { j["values"] = json::object(); }, "there is nothing called 'values'"));
    EXPECT_TRUE(
        refused([](json& j) { j["words"]["value_buttons"] = json::array({"a", "b", "c", "d"}); },
                "words: there is nothing called 'value_buttons'"));
    EXPECT_TRUE(refused([](json& j) { j["page"]["buttons"].push_back(j["page"]["buttons"][0]); },
                        "page.buttons: must be a list of 9"));
    EXPECT_TRUE(refused([](json& j) { j["words"]["buttons"].push_back("x"); },
                        "words.buttons: must be a list of 10"));
    EXPECT_TRUE(refused([](json& j) { j["words"]["resource_buttons"].push_back("x"); },
                        "words.resource_buttons: must be a list of 3"));
    EXPECT_TRUE(
        refused([](json& j) { j["resources"]["hits"].push_back(j["resources"]["hits"][0]); },
                "resources.hits: must be a list of 13"));
    EXPECT_TRUE(
        refused([](json& j) { j["values_view"] = "no"; }, "values_view: must be true or false"));
    // A page with the view (the default) needs its record, and says so.
    auto with = record_json(test_assets(test_layout()));
    EXPECT_FALSE(with.contains("values_view"));
    with["values_view"] = true;
    EXPECT_TRUE(games::screens::read_trade_page_record(with.dump(), "layouts/trade.json"));
    with.erase("values");
    EXPECT_FALSE(games::screens::read_trade_page_record(with.dump(), "layouts/trade.json"));
}

TEST(trade_page_record, a_page_names_its_tables_by_family_and_has_fewer_marker_places) {
    auto j = record_json(test_assets(test_layout()));
    const auto read = [&](const json& record) {
        return games::screens::read_trade_page_record(record.dump(), "layouts/trade.json");
    };
    EXPECT_EQ(read(j)->layout.tables, (std::vector<std::string>{"components", "resources"}));
    j["tables"] = json::array({"parts", "goods"});
    EXPECT_EQ(read(j)->layout.tables, (std::vector<std::string>{"parts", "goods"}));
    j["tables"] = json::array({"parts"});
    EXPECT_EQ(read(j)->layout.tables, (std::vector<std::string>{"parts"}));
    for (const auto& [tables, said] : std::vector<std::pair<json, std::string>>{
             {json::array(), "tables: must be a list of 1 to 2"},
             {json::array({"a", "b", "c"}), "tables: must be a list of 1 to 2"},
             {json::array({"a", "a"}), "tables[1]: names the family of the table before it"},
             {json::array({"a b"}), "tables[0]: must be a plain name"},
             {json("parts"), "tables: must be a list of 1 to 2"}}) {
        auto bad = j;
        bad["tables"] = tables;
        const auto refused = read(bad);
        ASSERT_FALSE(refused) << tables.dump();
        EXPECT_NE(refused.error().message.find(said), std::string::npos) << refused.error().message;
    }
    // The places of the value marker: an odd number from 3 to 13.
    for (const std::size_t places : {3u, 5u, 9u, 11u, 13u}) {
        auto fewer = j;
        fewer["value_bar"]["marker_places"] = json::array();
        for (std::size_t k = 0; k < places; ++k)
            fewer["value_bar"]["marker_places"].push_back(10 + 20 * static_cast<int>(k));
        const auto got = read(fewer);
        ASSERT_TRUE(got) << places << ": " << got.error().message;
        EXPECT_EQ(got->layout.value_bar.marker_places.size(), places);
        EXPECT_EQ(got->layout.marker_reach(), places / 2);
    }
    for (const std::size_t places : {2u, 4u, 12u}) {
        auto fewer = j;
        fewer["value_bar"]["marker_places"] = json::array();
        for (std::size_t k = 0; k < places; ++k)
            fewer["value_bar"]["marker_places"].push_back(10 + 20 * static_cast<int>(k));
        EXPECT_FALSE(read(fewer)) << places;
    }
    auto none = j;
    none["value_bar"]["marker_places"] = json::array({1, 2});
    EXPECT_FALSE(read(none));
}

TEST(trade_page_record, the_originals_page_and_the_default_record_are_todays) {
    const trade_page_layout l;
    EXPECT_TRUE(l.values_view);
    EXPECT_EQ(l.tables, (std::vector<std::string>{"components", "resources"}));
    EXPECT_EQ(l.page_buttons(), 6u);
    const auto original = test_layout();
    EXPECT_EQ(original.value_bar.marker_places.size(), 13u);
    EXPECT_EQ(original.marker_reach(), 6u);
    EXPECT_EQ(original.buttons.size(), 10u);
    using action = trade_page::button_action;
    // The buttons of the original page, in the order the original has them.
    EXPECT_EQ(trade_page::button_actions(false, true, true),
              (std::vector<action>{action::deal, action::clear, action::other_table,
                                   action::engine_room, action::values, action::leave}));
    EXPECT_EQ(trade_page::button_actions(false, false, true),
              (std::vector<action>{action::deal, action::clear, action::engine_room, action::values,
                                   action::leave}));
    EXPECT_EQ(trade_page::button_actions(true, true, true),
              (std::vector<action>{action::deal, action::clear, action::values, action::back}));
    // Without the values view the page has one button less in each.
    EXPECT_EQ(trade_page::button_actions(false, true, false),
              (std::vector<action>{action::deal, action::clear, action::other_table,
                                   action::engine_room, action::leave}));
    EXPECT_EQ(
        trade_page::button_actions(false, false, false),
        (std::vector<action>{action::deal, action::clear, action::engine_room, action::leave}));
    EXPECT_EQ(trade_page::button_actions(true, true, false),
              (std::vector<action>{action::deal, action::clear, action::back}));
}

TEST(trade_layout, a_page_without_the_values_view_plays_with_five_buttons) {
    const auto l = layout_without_values();
    trade_run run(l, everything());
    const auto c = games::trade::category::components;
    // Items on the table, then the second button clears them.
    run.click(middle(l.left_slots[0]));
    ASSERT_FALSE(run.trade().offered(c).empty());
    run.click(middle(l.buttons[1].area));
    EXPECT_TRUE(run.trade().offered(c).empty());
    // The third is the other table (the resources page has three buttons: deal, clear, back).
    run.click(middle(l.buttons[2].area));
    run.click(middle(l.buttons[2].area)); // back
    run.click(middle(l.buttons[3].area)); // the engine room (none to open here)
    EXPECT_TRUE(run.up());
    // The fifth is the way out, and where the sixth was there is no button.
    run.click(middle(l.buttons[4].area));
    EXPECT_FALSE(run.up());
}

TEST(trade_layout, with_the_values_view_the_fifth_button_still_opens_it_and_the_sixth_leaves) {
    const auto l = test_layout();
    trade_run run(l, everything());
    run.click(middle(l.buttons[4].area)); // the values
    EXPECT_TRUE(run.up());
    run.click(middle(l.buttons[2].area)); // (the view's third button closes it)
    EXPECT_TRUE(run.up());
    run.click(middle(l.buttons[5].area));
    EXPECT_FALSE(run.up());
}

TEST(trade_layout, a_marker_of_nine_places_goes_the_nine_places_and_no_further) {
    auto l = test_layout();
    l.value_bar.marker_places.resize(9);
    ASSERT_EQ(l.marker_reach(), 4u);
    const trade_page page(test_assets(l));
    const auto marker_at = [&](const games::trade::session& session, int place) {
        trade_page::state st;
        st.session = &session;
        st.species_name = "SPECIES";
        render::indexed_renderer r(l.space);
        page.draw(r, st);
        return r.pixels(0)[static_cast<std::size_t>(
            (l.value_bar.marker_y + 1) * l.space.width +
            l.value_bar.marker_places[static_cast<std::size_t>(place)] + 1)];
    };
    games::trade::session even(everything(), lots(), 100);
    EXPECT_EQ(marker_at(even, 4), 32) << "the middle place, for what is even";
    // Six items asked for and none offered: the marker goes as far as it may, the ninth place.
    games::trade::session asked(everything(), lots(), 100);
    for (int i = 0; i < 6; ++i)
        ASSERT_EQ(asked.request(i), games::trade::status::ok);
    EXPECT_EQ(marker_at(asked, 8), 32) << "the last place";
    // And the other way: six offered, none asked for.
    games::trade::session offered(everything(), lots(), 100);
    for (int i = 0; i < 6; ++i)
        ASSERT_EQ(offered.offer(i), games::trade::status::ok);
    EXPECT_EQ(marker_at(offered, 0), 32) << "the first place";
}

TEST(trade_layout, a_game_with_nine_items_is_traded_on_a_page_of_nine_pictures) {
    const auto items = nine_items();
    const auto l = nine_item_layout();
    games::trade::price_row row(items->size());
    for (std::size_t i = 0; i < row.sells.size(); ++i)
        row.sells[i] = 1, row.buys[i] = 1;
    row.buys[3] = 0; // (the tank's contents is not bought)
    games::trade::holdings held(items);
    std::fill(held.components.begin(), held.components.end(), 5);
    std::fill(held.resources.begin(), held.resources.end(), 5);
    trade_run run(l, row, 1, held);
    const auto& session = run.trade();
    // The lists are of the game's own: the parts (not the tank's contents) on the left, those and
    // the tank's contents on the right.
    EXPECT_EQ(trade_page::left_items(session), (std::vector<int>{0, 1, 2, 6}));
    EXPECT_EQ(trade_page::right_items(session), (std::vector<int>{0, 1, 2, 3, 6}));
    EXPECT_EQ(trade_page::resource_items(session, false), (std::vector<int>{4, 5, 7, 8}));
    EXPECT_TRUE(trade_page::trades_resources(row, *items));
    const auto c = games::trade::category::components, r = games::trade::category::resources;
    run.click(middle(l.left_slots[3])); // the fourth row: item 6
    EXPECT_EQ(session.offered(c), (std::vector<int>{6}));
    run.click(middle(
        l.right_slots[3])); // the tank's contents (the fuel is asked for: the tank is below full)
    EXPECT_EQ(session.requested(c), (std::vector<int>{3}));
    // The resources page lists the carried goods.
    run.click(middle(l.buttons[2].area));
    run.click(middle(l.resources.hits[6].area)); // the first row of the left list: item 4
    EXPECT_EQ(session.offered(r), (std::vector<int>{4}));
    run.click(middle(l.resources.hits[6 + 4 + 2].area)); // the third row of the right list: item 7
    EXPECT_EQ(session.requested(r), (std::vector<int>{7}));
    // A deal in the resources: what was asked for comes into the hold by the game's own places.
    run.click(middle(l.resources.hits[0].area));
    EXPECT_EQ(run.deals, 1);
    EXPECT_EQ(session.committed().count(4), 4);
    EXPECT_EQ(session.committed().count(7), 6);
    EXPECT_EQ(session.committed().resources, (std::vector<std::int32_t>{4, 5, 6, 5}));
}

TEST(trade_page_record, the_record_gives_a_picture_and_a_name_for_each_item_the_game_has) {
    const auto l = nine_item_layout();
    auto a = test_assets(l);
    ASSERT_EQ(a.item_names.size(), 9u);
    const auto record = record_json(a);
    const auto nine =
        games::screens::read_trade_page_record(record.dump(), "layouts/trade.json", 9);
    ASSERT_TRUE(nine) << nine.error().message;
    EXPECT_EQ(nine->layout.item_picture.size(), 9u);
    EXPECT_EQ(nine->item_names.size(), 9u);
    EXPECT_EQ(nine->layout.tables, (std::vector<std::string>{"parts", "goods"}));
    // The same record for the originals' list of 23 is refused, naming the list, and so is theirs
    // for nine.
    const auto wrong = games::screens::read_trade_page_record(record.dump(), "layouts/trade.json");
    ASSERT_FALSE(wrong);
    EXPECT_NE(wrong.error().message.find("the game has 23 items"), std::string::npos)
        << wrong.error().message;
    EXPECT_NE(wrong.error().message.find("items.pictures has 9"), std::string::npos)
        << wrong.error().message;
    const auto original = record_json(test_assets(test_layout()));
    const auto too_many =
        games::screens::read_trade_page_record(original.dump(), "layouts/trade.json", 9);
    ASSERT_FALSE(too_many);
    EXPECT_NE(too_many.error().message.find("the game has 9 items"), std::string::npos);
    EXPECT_NE(too_many.error().message.find("items.pictures has 23"), std::string::npos);
    // Pictures are cuts, as many as the record gives.
    auto cut_past = record;
    cut_past["items"]["pictures"][0] = 23;
    EXPECT_FALSE(games::screens::read_trade_page_record(cut_past.dump(), "layouts/trade.json", 9));
}

TEST(trade_page_record, a_picture_index_past_the_cuts_names_the_index_and_the_cuts) {
    auto record = record_json(test_assets(nine_item_layout()));
    record["items"]["cuts"] = json::array({json::array({0, 0, 4, 4}), json::array({4, 0, 4, 4})});
    for (auto& picture : record["items"]["pictures"])
        picture = 1;
    ASSERT_TRUE(games::screens::read_trade_page_record(record.dump(), "layouts/trade.json", 9));
    record["items"]["pictures"][3] = 5;
    const auto read =
        games::screens::read_trade_page_record(record.dump(), "layouts/trade.json", 9);
    ASSERT_FALSE(read);
    const auto& said = read.error().message;
    EXPECT_NE(said.find("items.pictures[3]"), std::string::npos) << said;
    EXPECT_NE(said.find('5'), std::string::npos) << said;
    EXPECT_NE(said.find("2 cuts"), std::string::npos) << said;
}

TEST(trade_page_record, every_per_item_list_of_the_wrong_length_is_told_with_its_length) {
    auto record = record_json(test_assets(nine_item_layout()));
    record["items"]["pictures"].push_back(0);
    record["words"]["items"].push_back("extra");
    record["words"]["about"] = json::array({"a", "b"});
    const auto read =
        games::screens::read_trade_page_record(record.dump(), "layouts/trade.json", 9);
    ASSERT_FALSE(read);
    const auto& said = read.error().message;
    EXPECT_NE(said.find("the game has 9 items"), std::string::npos) << said;
    EXPECT_NE(said.find("items.pictures has 10"), std::string::npos) << said;
    EXPECT_NE(said.find("words.items has 10"), std::string::npos) << said;
    EXPECT_NE(said.find("words.about has 2"), std::string::npos) << said;
}

TEST(trade_page_record, a_list_that_is_not_a_list_is_told_as_such) {
    auto record = record_json(test_assets(nine_item_layout()));
    record["words"]["items"] = "nine";
    const auto read =
        games::screens::read_trade_page_record(record.dump(), "layouts/trade.json", 9);
    ASSERT_FALSE(read);
    EXPECT_NE(read.error().message.find("words.items is not a list"), std::string::npos)
        << read.error().message;
}

TEST(trade_page_record, the_tables_of_the_page_must_fit_the_families_of_the_items) {
    const auto problem = [](const trade_page_layout& l, const games::trade::item_table& items) {
        return games::screens::trade_page_items_problem(l, items);
    };
    // The original games' list on the original page, and the game's on its own.
    EXPECT_EQ(problem(test_layout(), *games::trade::item_table::original()), "");
    EXPECT_EQ(problem(nine_item_layout(), *nine_items()), "");
    // The game's families the page does not name.
    const auto unnamed = problem(test_layout(), *nine_items());
    EXPECT_NE(unnamed.find("item 'hull' (family 'parts') is on no table of the page"),
              std::string::npos)
        << unnamed;
    // Every such item is told, not the first alone.
    EXPECT_NE(unnamed.find("item 'drive' (family 'parts') is on no table"), std::string::npos)
        << unnamed;
    EXPECT_NE(unnamed.find("item 'ice' (family 'goods') is on no table"), std::string::npos)
        << unnamed;
    // Goods on the first table, or parts on the second.
    auto swapped = nine_item_layout();
    swapped.tables = {"goods", "parts"};
    const auto goods_first = problem(swapped, *nine_items());
    EXPECT_NE(goods_first.find("belong on the first table"), std::string::npos) << goods_first;
    auto items =
        games::trade::item_table::make({{"a", "one", "", games::trade::item_kind::fitted, false},
                                        {"b", "one", "", games::trade::item_kind::carried, false}});
    ASSERT_TRUE(items);
    auto one_table = test_layout();
    one_table.tables = {"one"};
    EXPECT_NE(problem(one_table, *items).find("belong on the second table"), std::string::npos);
    auto parts_only =
        games::trade::item_table::make({{"a", "one", "", games::trade::item_kind::fitted, false}});
    ASSERT_TRUE(parts_only);
    EXPECT_EQ(problem(one_table, *parts_only), "");
}

// ---- Goods a species does not buy, greyed ------------------------------------------------------

namespace {

/// Everything sold, and of what the ship holds only the items 2 and 4 (and the first resource)
/// bought.
games::trade::price_row few_bought() {
    auto p = everything();
    std::fill(p.buys.begin(), p.buys.end(), 0);
    p.buys[2] = p.buys[4] = 1;
    p.buys[games::trade::first_resource] = 1;
    return p;
}

trade_page_layout greying_layout() {
    auto l = test_layout();
    l.unwanted = trade_page_layout::unwanted_look{{200, 201, 202}, 9};
    return l;
}

} // namespace

TEST(trade_page_record, a_page_may_grey_what_is_not_bought_and_otherwise_leaves_it_out) {
    const auto plain = record_json(test_assets(test_layout()));
    const auto without = games::screens::read_trade_page_record(plain.dump(), "t");
    ASSERT_TRUE(without) << without.error().message;
    EXPECT_FALSE(without->layout.unwanted);
    const auto with = record_json(test_assets(greying_layout()));
    const auto read = games::screens::read_trade_page_record(with.dump(), "t");
    ASSERT_TRUE(read) << read.error().message;
    ASSERT_TRUE(read->layout.unwanted);
    EXPECT_EQ(read->layout.unwanted->ramp, (std::vector<int>{200, 201, 202}));
    EXPECT_EQ(read->layout.unwanted->text, 9);
    EXPECT_EQ(read->not_bought, "NOT BOUGHT");
    EXPECT_EQ(record_json(*read), with);
    // The two words may be left out; the look needs its keys, and its words need the look.
    auto bare = with;
    bare["words"].erase("unwanted_count");
    bare["words"].erase("not_bought");
    EXPECT_TRUE(games::screens::read_trade_page_record(bare.dump(), "t"));
    for (const auto& change : std::vector<std::function<void(json&)>>{
             [](json& j) { j["unwanted"].erase("ramp"); },
             [](json& j) { j["unwanted"].erase("text"); },
             [](json& j) { j["unwanted"]["ramp"] = json::array(); },
             [](json& j) { j["unwanted"]["ramp"] = {300}; },
             [](json& j) { j["unwanted"]["rude"] = 1; }, [](json& j) { j.erase("unwanted"); }}) {
        auto j = with;
        change(j);
        EXPECT_FALSE(games::screens::read_trade_page_record(j.dump(), "t")) << j["unwanted"];
    }
}

TEST(trade_layout, with_greying_what_is_not_bought_is_listed_after_what_is_and_is_not_offered) {
    const auto c = games::trade::category::components;
    {
        trade_run plain(test_layout(), few_bought());
        EXPECT_EQ(plain.rows(), (std::vector<int>{2, 4})) << "left out without the record's key";
    }
    const auto l = greying_layout();
    trade_run run(l, few_bought());
    const auto rows = run.rows();
    ASSERT_EQ(rows.size(), 18u) << "every item held";
    EXPECT_EQ(rows[0], 2);
    EXPECT_EQ(rows[1], 4);
    EXPECT_EQ(rows[2], 0);
    EXPECT_EQ(rows[3], 1);
    EXPECT_EQ(rows[4], 3);
    run.click(middle(l.left_slots[2]));
    EXPECT_TRUE(run.trade().offered(c).empty()) << "a greyed row is not offered by a click";
    EXPECT_EQ(run.said(), "NOT BOUGHT");
    run.click(middle(l.left_slots[1]));
    EXPECT_EQ(run.trade().offered(c), (std::vector<int>{4}));
    EXPECT_EQ(run.said(), "");
    // Nor by the keys.
    run.key("key:down");
    run.key("key:down");
    run.key("key:return");
    EXPECT_EQ(run.trade().offered(c), (std::vector<int>{4}));
    EXPECT_EQ(run.said(), "NOT BOUGHT");
    // The resources' list is in the same order.
    const int first = games::trade::first_resource;
    EXPECT_EQ(run.rows(true), (std::vector<int>{first, first + 1, first + 2, first + 3}));
}

TEST(trade_layout, a_greyed_row_is_drawn_in_the_grey_entries_with_its_own_words) {
    const auto l = greying_layout();
    auto a = test_assets(l);
    a.palette.colors[200] = {10, 10, 10};
    a.palette.colors[40 + 0] = {0, 0, 0};       // (the first item's picture, dark)
    a.palette.colors[40 + 1] = {255, 255, 255}; // (the second's, light)
    const trade_page page(std::move(a));
    games::trade::session session(few_bought(), lots(), 100);
    trade_page::state st;
    st.session = &session;
    st.species_name = "SPECIES";
    render::indexed_renderer r(l.space);
    page.draw(r, st);
    const auto at = [&](int x, int y) {
        return r.pixels(0)[static_cast<std::size_t>(y * l.space.width + x)];
    };
    const auto& wanted = l.left_slots[0];
    EXPECT_EQ(at(wanted.x0 + 2, wanted.y0 + 2), 40 + 2) << "what is bought is drawn as it is";
    EXPECT_EQ(at(wanted.x0 + l.list_text.x, wanted.y0 + l.list_text.y), l.colours.text);
    const auto& dark = l.left_slots[2];
    const auto& light = l.left_slots[3];
    EXPECT_EQ(at(dark.x0 + 2, dark.y0 + 2), 200) << "the dark picture takes the first grey";
    EXPECT_EQ(at(light.x0 + 2, light.y0 + 2), 202) << "the light one the last";
    EXPECT_EQ(at(dark.x0 + l.list_text.x, dark.y0 + l.list_text.y), 9);
}

// ---- Taking an entry back off the table --------------------------------------------------------

namespace {

trade_page_layout taking_layout() {
    auto l = test_layout();
    l.table_takes_back = true;
    return l;
}

/// The middle of the item's picture (16 by 16 on the test's sheet) at a place of the table.
std::pair<int, int> on_table(const games::screens::trade_page_place& p) {
    return {p.x + 8, p.y + 8};
}

} // namespace

TEST(trade_page_record, a_page_may_let_the_table_give_entries_back) {
    const auto with = record_json(test_assets(taking_layout()));
    const auto read = games::screens::read_trade_page_record(with.dump(), "t");
    ASSERT_TRUE(read) << read.error().message;
    EXPECT_TRUE(read->layout.table_takes_back);
    EXPECT_EQ(record_json(*read), with);
    const auto plain =
        games::screens::read_trade_page_record(record_json(test_assets(test_layout())).dump(), "t");
    ASSERT_TRUE(plain) << plain.error().message;
    EXPECT_FALSE(plain->layout.table_takes_back);
    auto bad = with;
    bad["take_back"] = 1;
    EXPECT_FALSE(games::screens::read_trade_page_record(bad.dump(), "t"));
}

TEST(trade_layout, a_click_on_an_entry_of_the_table_takes_one_unit_back) {
    const auto l = taking_layout();
    trade_run run(l, everything());
    const auto c = games::trade::category::components;
    run.click(middle(l.left_slots[0]));
    run.click(middle(l.left_slots[0]));
    run.click(middle(l.left_slots[1]));
    run.click(middle(l.right_slots[2]));
    run.click(middle(l.right_slots[3]));
    ASSERT_EQ(run.trade().offered(c), (std::vector<int>{0, 0, 1}));
    ASSERT_EQ(run.trade().requested(c), (std::vector<int>{2, 3}));
    run.click(on_table(l.offer_slots[1]));
    EXPECT_EQ(run.trade().offered(c), (std::vector<int>{0, 1})) << "one unit of the two";
    EXPECT_EQ(run.trade().offered_value(c), 2);
    EXPECT_EQ(run.trade().available(0), 19) << "and it is held again";
    run.click(on_table(l.offer_slots[2]));
    EXPECT_EQ(run.trade().offered(c), (std::vector<int>{0, 1})) << "an empty place has nothing";
    run.click(on_table(l.request_slots[0]));
    EXPECT_EQ(run.trade().requested(c), (std::vector<int>{3})) << "the species' side too";
    EXPECT_EQ(run.trade().requested_value(c), 1);
    // The resources page's table.
    run.click(middle(l.buttons[2].area));
    const auto r = games::trade::category::resources;
    const auto first_row = l.page_buttons();
    run.click(middle(l.resources.hits[first_row].area));
    run.click(
        middle(l.resources.hits[first_row + static_cast<std::size_t>(l.resources.rows)].area));
    ASSERT_EQ(run.trade().offered(r).size(), 1u);
    ASSERT_EQ(run.trade().requested(r).size(), 1u);
    run.click(on_table(l.resources.offer_slots[0]));
    EXPECT_TRUE(run.trade().offered(r).empty());
    run.click(on_table(l.resources.request_slots[0]));
    EXPECT_TRUE(run.trade().requested(r).empty());
    EXPECT_EQ(run.trade().offered(c), (std::vector<int>{0, 1})) << "the other table is left alone";
}

TEST(trade_layout, without_the_key_a_click_on_the_table_takes_nothing_back) {
    const auto l = test_layout();
    trade_run run(l, everything());
    const auto c = games::trade::category::components;
    run.click(middle(l.left_slots[0]));
    run.click(middle(l.right_slots[2]));
    run.click(on_table(l.offer_slots[0]));
    run.click(on_table(l.request_slots[0]));
    EXPECT_EQ(run.trade().offered(c), (std::vector<int>{0}));
    EXPECT_EQ(run.trade().requested(c), (std::vector<int>{2}));
}

TEST(trade_layout, the_keys_walk_from_a_list_onto_the_table_and_take_entries_back) {
    const auto l = taking_layout();
    trade_run run(l, everything());
    const auto c = games::trade::category::components;
    run.key("key:return"); // the first item
    run.key("key:down");
    run.key("key:return"); // and the second
    ASSERT_EQ(run.trade().offered(c), (std::vector<int>{0, 1}));
    run.key("key:right"); // onto the offer
    run.key("key:down");
    run.key("key:return");
    EXPECT_EQ(run.trade().offered(c), (std::vector<int>{0})) << "the second entry came off";
    run.key("key:return");
    EXPECT_TRUE(run.trade().offered(c).empty());
    // With the offer empty the keys are at the player's list again, where they were.
    run.key("key:return");
    EXPECT_EQ(run.trade().offered(c), (std::vector<int>{1}));
    run.key("key:right"); // the offer
    run.key("key:right"); // nothing asked: on to the species' list
    run.key("key:return");
    ASSERT_EQ(run.trade().requested(c), (std::vector<int>{0}));
    run.key("key:left"); // the request
    run.key("key:return");
    EXPECT_TRUE(run.trade().requested(c).empty());
    EXPECT_EQ(run.trade().offered(c), (std::vector<int>{1}));
    run.key("key:return"); // back at the species' list
    EXPECT_EQ(run.trade().requested(c), (std::vector<int>{0}));
}

// ---- Scrolling the lists ------------------------------------------------------------------------

namespace {

constexpr int arrow_lit = 200, arrow_dim = 201, arrow_back = 202, arrow_edge = 203;

trade_page_layout arrowed_layout() {
    auto l = test_layout();
    l.arrows = trade_page_layout::arrow_look{arrow_lit, arrow_dim, arrow_back};
    return l;
}

/// The item in the first row of a list: the one the page names when the pointer comes to it
/// (the test's items are named ITEM and their number). Nothing is put on the table, which would
/// have to be cleared, and clearing it sends the lists back to their tops.
int top_of(trade_run& run, const trade_page_layout& l, bool theirs) {
    run.point(middle((theirs ? l.right_slots : l.left_slots)[0]));
    const auto name = run.caption();
    return name.starts_with("ITEM") ? std::stoi(name.substr(4)) : -1;
}

/// How many pixels of an area are drawn in `colour`.
int pixels_of(const trade_page& page, const games::trade::price_row& prices,
              const games::trade::holdings& held, int left_offset,
              const games::screens::trade_page_cut& at, int colour, bool resources = false) {
    const auto& l = page.data().layout;
    games::trade::session session(prices, held, 100);
    trade_page::state st;
    st.session = &session;
    st.species_name = "SPECIES";
    st.left_offset = left_offset;
    st.resources = resources;
    render::indexed_renderer r(l.space);
    page.draw(r, st);
    int found = 0;
    for (int y = at.y0; y <= at.y1; ++y)
        for (int x = at.x0; x <= at.x1; ++x)
            found += r.pixels(0)[static_cast<std::size_t>(y * l.space.width + x)] == colour;
    return found;
}

/// A species that trades the first four components only, so that no list is longer than its rows.
games::trade::price_row only_four() {
    games::trade::price_row p;
    for (int i = 0; i < 4; ++i)
        p.sells[static_cast<std::size_t>(i)] = p.buys[static_cast<std::size_t>(i)] = 1;
    return p;
}

} // namespace

TEST(trade_page_record, a_page_may_show_its_lists_scroll_arrows) {
    const auto with = record_json(test_assets(arrowed_layout()));
    const auto read = games::screens::read_trade_page_record(with.dump(), "t");
    ASSERT_TRUE(read) << read.error().message;
    ASSERT_TRUE(read->layout.arrows);
    EXPECT_EQ(read->layout.arrows->arrow, arrow_lit);
    EXPECT_EQ(read->layout.arrows->dim, arrow_dim);
    EXPECT_EQ(read->layout.arrows->fill, arrow_back);
    EXPECT_EQ(record_json(*read), with);
    auto bare = with;
    bare["scroll_arrows"].erase("fill");
    const auto unfilled = games::screens::read_trade_page_record(bare.dump(), "t");
    ASSERT_TRUE(unfilled) << unfilled.error().message;
    EXPECT_EQ(unfilled->layout.arrows->fill, -1);
    const auto plain =
        games::screens::read_trade_page_record(record_json(test_assets(test_layout())).dump(), "t");
    ASSERT_TRUE(plain) << plain.error().message;
    EXPECT_FALSE(plain->layout.arrows);
    for (const auto& change :
         std::vector<std::function<void(json&)>>{[](json& j) { j["scroll_arrows"].erase("arrow"); },
                                                 [](json& j) { j["scroll_arrows"].erase("dim"); },
                                                 [](json& j) { j["scroll_arrows"]["fill"] = 300; },
                                                 [](json& j) { j["scroll_arrows"]["size"] = 1; },
                                                 [](json& j) { j["scroll_arrows"] = true; }}) {
        auto j = with;
        change(j);
        EXPECT_FALSE(games::screens::read_trade_page_record(j.dump(), "t")) << j["scroll_arrows"];
    }
}

TEST(trade_page_record, a_page_may_outline_its_scroll_arrows_with_a_colour) {
    auto l = arrowed_layout();
    l.arrows->outline = arrow_edge;
    const auto with = record_json(test_assets(l));
    ASSERT_EQ(with.at("scroll_arrows").at("outline"), arrow_edge);
    const auto read = games::screens::read_trade_page_record(with.dump(), "t");
    ASSERT_TRUE(read) << read.error().message;
    ASSERT_TRUE(read->layout.arrows);
    EXPECT_EQ(read->layout.arrows->outline, arrow_edge);
    EXPECT_EQ(record_json(*read), with);
    // Without the key there is none, and the other values are as they were.
    const auto plain = games::screens::read_trade_page_record(
        record_json(test_assets(arrowed_layout())).dump(), "t");
    ASSERT_TRUE(plain) << plain.error().message;
    EXPECT_EQ(plain->layout.arrows->outline, -1);
    EXPECT_EQ(plain->layout.arrows->fill, arrow_back);
    // The edges of a palette entry are allowed; past them, or of another kind, it is refused.
    for (const int colour : {0, 255}) {
        auto j = with;
        j["scroll_arrows"]["outline"] = colour;
        const auto edge = games::screens::read_trade_page_record(j.dump(), "t");
        ASSERT_TRUE(edge) << colour << ": " << edge.error().message;
        EXPECT_EQ(edge->layout.arrows->outline, colour);
    }
    for (const auto& bad : {json(256), json(-1), json(1.5), json(true), json::array()}) {
        auto j = with;
        j["scroll_arrows"]["outline"] = bad;
        const auto refused = games::screens::read_trade_page_record(j.dump(), "t");
        ASSERT_FALSE(refused) << bad;
        EXPECT_NE(refused.error().message.find("scroll_arrows.outline"), std::string::npos)
            << refused.error().message;
    }
}

TEST(trade_layout, a_scroll_arrow_with_an_outline_has_it_round_its_head_and_without_it_none) {
    auto l = arrowed_layout();
    l.arrows->outline = arrow_edge;
    const trade_page outlined(test_assets(l));
    const trade_page plain(test_assets(arrowed_layout()));
    const auto prices = everything();
    const auto held = lots();
    // (The outline reaches a unit past the head: count over the area and a margin of two.)
    const auto around = [](games::screens::trade_page_cut a) {
        return games::screens::trade_page_cut{a.x0 - 2, a.y0 - 2, a.x1 + 2, a.y1 + 2};
    };
    for (const std::size_t k : {6u, 7u, 8u, 9u}) {
        const auto area = around(l.buttons[k].area);
        // A list with more than its rows: at the top the up arrow is dim, the down arrow lit; both
        // have the outline, and the heads are drawn over it, not under.
        EXPECT_GT(pixels_of(outlined, prices, held, 0, area, arrow_edge), 4) << k;
        EXPECT_EQ(pixels_of(plain, prices, held, 0, area, arrow_edge), 0) << k;
        EXPECT_EQ(pixels_of(outlined, prices, held, 0, area, arrow_lit) +
                      pixels_of(outlined, prices, held, 0, area, arrow_dim),
                  pixels_of(plain, prices, held, 0, area, arrow_lit) +
                      pixels_of(plain, prices, held, 0, area, arrow_dim))
            << k << ": the head is as large with the outline as without";
        // A list that fits has no arrows, so no outline either.
        EXPECT_EQ(pixels_of(outlined, only_four(), held, 0, area, arrow_edge), 0) << k;
    }
    // Round the up arrow's head the outline is a ring: it is on the rows above the head, below it
    // and to each side of its widest row, none of it inside the head.
    const auto up = l.buttons[6].area;
    games::trade::session session(prices, held, 100);
    trade_page::state st;
    st.session = &session;
    st.species_name = "SPECIES";
    render::indexed_renderer r(l.space);
    outlined.draw(r, st);
    const auto at = [&](int x, int y) {
        return r.pixels(0)[static_cast<std::size_t>(y * l.space.width + x)];
    };
    int head_top = -1, head_bottom = -1, edge_top = -1, edge_bottom = -1;
    for (int y = up.y0 - 2; y <= up.y1 + 2; ++y)
        for (int x = up.x0 - 2; x <= up.x1 + 2; ++x) {
            if (at(x, y) == arrow_dim) {
                head_top = head_top < 0 ? y : head_top;
                head_bottom = y;
            }
            if (at(x, y) == arrow_edge) {
                edge_top = edge_top < 0 ? y : edge_top;
                edge_bottom = y;
            }
        }
    ASSERT_GE(head_top, 0);
    EXPECT_EQ(edge_top, head_top - 1) << "a unit above the head";
    EXPECT_EQ(edge_bottom, head_bottom + 1) << "a unit below the head";
}

TEST(trade_layout, the_wheel_over_a_list_scrolls_it_a_row_a_notch_and_no_other) {
    const auto l = arrowed_layout();
    trade_run run(l, everything());
    const auto left = trade_page::left_items(run.trade()),
               right = trade_page::right_items(run.trade());
    ASSERT_GT(left.size(), 7u);
    ASSERT_GT(right.size(), 7u);
    // Away from both lists the wheel does nothing.
    run.point({150, 150});
    run.notch("mouse:wheel_down");
    EXPECT_EQ(top_of(run, l, false), left[0]);
    EXPECT_EQ(top_of(run, l, true), right[0]);
    // Over the player's list: two rows down, then one up; the species' list is left alone.
    run.point(middle(l.left_slots[2]));
    run.notch("mouse:wheel_down");
    run.notch("mouse:wheel_down");
    EXPECT_EQ(top_of(run, l, false), left[2]);
    EXPECT_EQ(top_of(run, l, true), right[0]);
    run.point(middle(l.left_slots[2]));
    run.notch("mouse:wheel_up");
    EXPECT_EQ(top_of(run, l, false), left[1]);
    // Over its arrow and its scroll bar too, and no further than the top.
    run.point(middle(l.buttons[6].area));
    run.notch("mouse:wheel_up");
    run.notch("mouse:wheel_up");
    EXPECT_EQ(top_of(run, l, false), left[0]);
    run.point({l.left_list.scroll.x + 1, l.left_list.scroll.y + 20});
    run.notch("mouse:wheel_down");
    EXPECT_EQ(top_of(run, l, false), left[1]);
    // The species' list, to its end and no further.
    run.point(middle(l.right_slots[2]));
    for (std::size_t i = 0; i < right.size() + 3; ++i)
        run.notch("mouse:wheel_down");
    EXPECT_EQ(top_of(run, l, true), right[right.size() - 6]);
    run.point(middle(l.right_slots[2]));
    run.notch("mouse:wheel_up");
    EXPECT_EQ(top_of(run, l, true), right[right.size() - 7]) << "one notch back from the end";
    // The row the pointer is on is the one marked after the list has moved under it.
    run.point(middle(l.left_slots[0]));
    const auto before = run.caption();
    run.notch("mouse:wheel_down");
    EXPECT_NE(run.caption(), before);
}

TEST(trade_layout, the_wheel_scrolls_a_list_whose_arrows_are_in_the_picture_too) {
    const auto l = test_layout();
    trade_run run(l, everything());
    const auto left = trade_page::left_items(run.trade());
    run.point(middle(l.left_slots[2]));
    run.notch("mouse:wheel_down");
    EXPECT_EQ(top_of(run, l, false), left[1]);
    run.point(middle(l.left_slots[2]));
    run.notch("mouse:wheel_up");
    EXPECT_EQ(top_of(run, l, false), left[0]);
}

TEST(trade_layout, a_click_in_the_tick_of_a_notch_takes_the_row_last_drawn_there) {
    for (const auto& l : {test_layout(), arrowed_layout()}) {
        trade_run run(l, everything());
        const auto left = trade_page::left_items(run.trade());
        run.point(middle(l.left_slots[2]));
        run.notch_and_click("mouse:wheel_down");
        const auto& offered = run.trade().offered(games::trade::category::components);
        ASSERT_EQ(offered.size(), 1u);
        EXPECT_EQ(offered.back(), left[2]);
        EXPECT_EQ(top_of(run, l, false), left[0]);
    }
}

TEST(trade_layout, the_wheel_and_an_arrow_work_after_the_keys_and_the_keys_after_them) {
    const auto l = arrowed_layout();
    const auto c = games::trade::category::components;
    trade_run run(l, everything());
    const auto left = trade_page::left_items(run.trade());
    // The keys walk past the sixth row and the list follows.
    for (int i = 0; i < 7; ++i)
        run.key("key:down");
    run.key("key:return");
    ASSERT_EQ(run.trade().offered(c).back(), left[7]);
    // The wheel then has the list: it is not drawn back to the keys' cursor.
    run.point(middle(l.left_slots[0]));
    run.notch("mouse:wheel_up");
    run.notch("mouse:wheel_up");
    EXPECT_EQ(top_of(run, l, false), left[0]);
    // The keys go on from their cursor, and the list comes back to it.
    run.key("key:down");
    run.key("key:return");
    EXPECT_EQ(run.trade().offered(c).back(), left[8]);
    // An arrow clicked where the pointer rests, the keys having been used last, scrolls all the
    // same and puts nothing on the table.
    run.point(middle(l.buttons[7].area));
    run.key("key:up");
    const auto on_table = run.trade().offered(c);
    run.press_here();
    EXPECT_EQ(run.trade().offered(c), on_table);
    EXPECT_EQ(top_of(run, l, false), left[4]) << "the list was at the fourth row, and moved one";
}

TEST(trade_layout, a_list_longer_than_its_rows_has_its_arrows_and_no_other_does) {
    const auto l = arrowed_layout();
    const trade_page page(test_assets(l));
    const auto prices = everything();
    const auto held = lots();
    const auto& up = l.buttons[6].area;
    const auto& down = l.buttons[7].area;
    // At the top the up arrow is dim and the down arrow lit; scrolled, both are lit.
    EXPECT_GT(pixels_of(page, prices, held, 0, up, arrow_dim), 4);
    EXPECT_EQ(pixels_of(page, prices, held, 0, up, arrow_lit), 0);
    EXPECT_GT(pixels_of(page, prices, held, 0, down, arrow_lit), 4);
    EXPECT_GT(pixels_of(page, prices, held, 1, up, arrow_lit), 4);
    EXPECT_GT(pixels_of(page, prices, held, 0, up, arrow_back), 4);
    // The species' list has its own.
    EXPECT_GT(pixels_of(page, prices, held, 0, l.buttons[9].area, arrow_lit), 4);
    // Lists that fit have none, nor the area behind one; nor does the page of the goods.
    for (std::size_t k = 6; k < 10; ++k)
        for (const int colour : {arrow_lit, arrow_dim, arrow_back})
            EXPECT_EQ(pixels_of(page, only_four(), held, 0, l.buttons[k].area, colour), 0) << k;
    EXPECT_EQ(pixels_of(page, prices, held, 0, down, arrow_lit, true), 0);
    // Without the key nothing is drawn.
    const trade_page plain(test_assets(test_layout()));
    EXPECT_EQ(pixels_of(plain, prices, held, 0, down, arrow_lit), 0);
}

// ---- A line about the item marked --------------------------------------------------------------

namespace {

/// A line for each item but the fourth, which has none.
void with_lines(trade_page::assets& a) {
    for (std::size_t i = 0; i < a.item_names.size(); ++i)
        a.item_about.push_back(i == 3 ? "" : "ABOUT" + std::to_string(i));
    a.refusals = trade_page::assets::refusal_words{"BARE", "ASK", "GIVE", "MORE", "LESS", "NONE"};
}

} // namespace

TEST(trade_page_record, a_page_may_give_a_line_about_each_item) {
    auto a = test_assets(test_layout());
    const auto plain = games::screens::read_trade_page_record(record_json(a).dump(), "t");
    ASSERT_TRUE(plain) << plain.error().message;
    EXPECT_TRUE(plain->item_about.empty());
    a.item_about.assign(a.item_names.size(), "A line.");
    const auto with = record_json(a);
    const auto read = games::screens::read_trade_page_record(with.dump(), "t");
    ASSERT_TRUE(read) << read.error().message;
    EXPECT_EQ(read->item_about, a.item_about);
    auto bad = with;
    bad["words"]["about"].erase(0);
    const auto refused = games::screens::read_trade_page_record(bad.dump(), "t");
    ASSERT_FALSE(refused) << "a line for each item";
    EXPECT_NE(refused.error().message.find("words.about"), std::string::npos);
}

TEST(trade_layout, the_item_marked_is_told_of_by_its_line_and_what_is_said_goes_before_it) {
    auto l = taking_layout();
    l.unwanted = trade_page_layout::unwanted_look{{200}, 9};
    auto prices = everything();
    prices.buys[5] = 0; // (listed last, greyed)
    games::trade::holdings few;
    few.components[0] = few.components[1] = few.components[3] = few.components[5] = 2;
    few.resources[0] = 2;
    trade_run run(l, prices, 1, few, with_lines);
    run.point(middle(l.left_slots[1]));
    EXPECT_EQ(run.caption(), "ABOUT1") << "pointed at in the player's list";
    run.point(middle(l.left_slots[2]));
    EXPECT_EQ(run.caption(), "ITEM3") << "an item with no line is named";
    run.point(middle(l.right_slots[2]));
    EXPECT_EQ(run.caption(), "ABOUT2") << "in the species' list";
    run.key("key:down");
    EXPECT_EQ(run.caption(), "ABOUT1") << "selected by the keys";
    run.click(middle(l.left_slots[0]));
    run.point(on_table(l.offer_slots[0]));
    EXPECT_EQ(run.caption(), "ABOUT0") << "on the table";
    run.click(middle(l.buttons[0].area)); // a deal with nothing asked
    EXPECT_EQ(run.caption(), "ASK");
    run.point(middle(l.left_slots[3]));
    EXPECT_EQ(run.caption(), "ABOUT5") << "a greyed item is told of too";
    run.click(middle(l.left_slots[3]));
    EXPECT_EQ(run.caption(), "NOT BOUGHT");
    run.click(middle(l.buttons[2].area)); // the resources
    run.point(middle(l.resources.hits[l.page_buttons()].area));
    EXPECT_EQ(run.caption(), "ABOUT" + std::to_string(games::trade::first_resource));
}

// ---- Buttons a pack adds to the page --------------------------------------------------------

namespace {

/// The test page with two buttons of the pack's, in the free corner at the right: one opens a page, one
/// runs an action (and is larger than the button's picture).
trade_page_layout extra_layout() {
    auto l = test_layout();
    l.extra_buttons = {{"ROOM", "engine_room", "", games::screens::trade_page_place{250, 130}, {}},
                       {"HAGGLE", "", "haggle", games::screens::trade_page_place{250, 152},
                        games::screens::trade_page_place{40, 20}}};
    return l;
}

} // namespace

TEST(trade_page_record, a_page_may_add_buttons_and_the_reader_gives_back_what_was_written) {
    const auto with = record_json(test_assets(extra_layout()));
    const auto read = games::screens::read_trade_page_record(with.dump(), "t");
    ASSERT_TRUE(read) << read.error().message;
    ASSERT_EQ(read->layout.extra_buttons.size(), 2u);
    const auto& first = read->layout.extra_buttons[0];
    EXPECT_EQ(first.label, "ROOM");
    EXPECT_EQ(first.page, "engine_room");
    EXPECT_TRUE(first.action.empty());
    ASSERT_TRUE(first.at);
    EXPECT_EQ(first.at->x, 250);
    EXPECT_FALSE(first.size);
    const auto& second = read->layout.extra_buttons[1];
    EXPECT_TRUE(second.page.empty());
    EXPECT_EQ(second.action, "haggle");
    ASSERT_TRUE(second.size);
    EXPECT_EQ(second.size->y, 20);
    EXPECT_EQ(record_json(*read), with);
    // A page that adds none has none.
    const auto plain =
        games::screens::read_trade_page_record(record_json(test_assets(test_layout())).dump(), "t");
    ASSERT_TRUE(plain) << plain.error().message;
    EXPECT_TRUE(plain->layout.extra_buttons.empty());
    // The pages' shorter names are the catalogue's.
    auto j = with;
    j["extra_buttons"][0]["target"] = "system";
    j["extra_buttons"][1]["target"] = "status";
    const auto named = games::screens::read_trade_page_record(j.dump(), "t");
    ASSERT_TRUE(named) << named.error().message;
    EXPECT_EQ(named->layout.extra_buttons[0].page, "system_view");
    EXPECT_EQ(named->layout.extra_buttons[1].page, "status_page");
}

TEST(trade_page_record, a_button_a_page_adds_is_refused_with_the_place_and_what_is_wrong) {
    const auto good = record_json(test_assets(extra_layout()));
    const auto refused = [&](const std::function<void(json&)>& change) {
        auto j = good;
        change(j);
        const auto read = games::screens::read_trade_page_record(j.dump(), "layouts/trade.json");
        return read ? std::string("(read)") : read.error().message;
    };
    const auto has = [&](const std::function<void(json&)>& change, const std::string& words) {
        const auto said = refused(change);
        EXPECT_NE(said.find(words), std::string::npos) << said;
    };
    has([](json& j) { j["extra_buttons"][0]["target"] = "market"; },
        "extra_buttons[0].target: 'market' is not a page a button can open");
    has([](json& j) { j["extra_buttons"][1].erase("label"); }, "extra_buttons[1]: 'label' is missing");
    has([](json& j) { j["extra_buttons"][1].erase("target"); }, "extra_buttons[1]: 'target' is missing");
    has([](json& j) { j["extra_buttons"][1].erase("place"); }, "extra_buttons[1]: 'place' is missing");
    has([](json& j) { j["extra_buttons"][0]["label"] = ""; }, "extra_buttons[0].label: must not be empty");
    has([](json& j) { j["extra_buttons"][0]["size"] = json::array({0, 5}); }, "extra_buttons[0].size");
    has([](json& j) { j["extra_buttons"][0]["target"] = 3; }, "extra_buttons[0].target");
    has([](json& j) { j["extra_buttons"][1]["target"] = {{"action", "no good"}}; },
        "extra_buttons[1].target.action: must be a plain name");
    has([](json& j) { j["extra_buttons"][1]["target"] = {{"act", "x"}}; }, "extra_buttons[1].target");
    has([](json& j) { j["extra_buttons"][0]["colour"] = 3; }, "extra_buttons[0]");
    has([](json& j) { j["extra_buttons"] = 4; }, "extra_buttons");
    has(
        [](json& j) {
            for (int i = 0; i < 5; ++i)
                j["extra_buttons"].push_back(j["extra_buttons"][0]);
        },
        "extra_buttons: must be a list of 0 to 6; it has 7");
    // (Each message names the file.)
    EXPECT_EQ(refused([](json& j) { j["extra_buttons"][0]["target"] = "market"; }).rfind("layouts/trade.json: ", 0),
              0u);
}

TEST(trade_layout, an_extra_button_is_drawn_with_its_words_on_both_pages_and_not_in_the_values_view) {
    const scene s;
    const trade_page page(test_assets(extra_layout()));
    const auto said = [&](std::size_t state, const char* words) {
        recorder r;
        page.draw(r, s.states[state]);
        return std::ranges::any_of(r.calls, [&](const recorder::call& c) { return c.kind == 't' && c.what == words; });
    };
    // (The scene's states: 0 is the components page, 9 the resources page, 13 the values view.)
    EXPECT_TRUE(said(0, "ROOM"));
    EXPECT_TRUE(said(0, "HAGGLE"));
    EXPECT_TRUE(said(9, "ROOM"));
    EXPECT_TRUE(said(9, "HAGGLE"));
    EXPECT_FALSE(said(13, "ROOM"));
    EXPECT_FALSE(said(13, "HAGGLE"));
    // A page that adds none draws neither.
    const trade_page plain(test_assets(test_layout()));
    recorder r;
    plain.draw(r, s.states[0]);
    EXPECT_FALSE(std::ranges::any_of(r.calls, [](const recorder::call& c) { return c.what == "ROOM"; }));
}

TEST(trade_layout, the_values_view_over_the_resources_page_draws_no_extra_button_either) {
    const scene s;
    const trade_page page(test_assets(extra_layout()));
    const auto said = [&](const trade_page::state& state, const char* words) {
        recorder r;
        page.draw(r, state);
        return std::ranges::any_of(r.calls, [&](const recorder::call& c) { return c.kind == 't' && c.what == words; });
    };
    // (The resources page, with and without the values view lying over it.)
    auto over = s.states[13];
    ASSERT_TRUE(over.values.has_value());
    over.resources = true;
    EXPECT_FALSE(said(over, "ROOM"));
    EXPECT_FALSE(said(over, "HAGGLE"));
    EXPECT_TRUE(said(s.states[9], "ROOM"));
    EXPECT_TRUE(said(s.states[9], "HAGGLE"));
}

TEST(trade_layout, the_pointer_and_a_click_reach_an_extra_button_by_its_area_alone) {
    const auto l = extra_layout();
    trade_run run(l, everything());
    std::vector<std::string> pages, actions;
    run.ways({[&](const std::string& page) -> std::unique_ptr<games::ui::screen> {
                  pages.push_back(page);
                  return nullptr;
              },
              [&](const std::string& action) { actions.push_back(action); }});
    // The first: the picture's size (34 by 18) from its place; the second: its own size (40 by 20).
    run.click({250 + 17, 130 + 9});
    EXPECT_EQ(pages, (std::vector<std::string>{"engine_room"}));
    EXPECT_TRUE(actions.empty());
    run.click({250 + 36, 130 + 9}); // (past the first's right edge)
    EXPECT_EQ(pages.size(), 1u);
    run.click({250 + 37, 152 + 15}); // (inside the second, though outside a picture's size)
    EXPECT_EQ(actions, (std::vector<std::string>{"haggle"}));
    EXPECT_EQ(pages.size(), 1u);
    // Pointing alone presses nothing; and the page's own buttons still work.
    run.point({250 + 5, 152 + 5});
    EXPECT_EQ(actions.size(), 1u);
    run.click(middle(l.buttons[1].area));
    EXPECT_EQ(actions.size(), 1u);
    EXPECT_TRUE(run.up());
    // On the other page they are there too.
    run.click(middle(l.buttons[2].area));
    run.click({250 + 37, 152 + 15});
    EXPECT_EQ(actions.size(), 2u);
}

namespace {

/// A page that is left with Back.
class backing_page final : public games::ui::screen {
public:
    std::string_view name() const override { return "backing"; }
    games::ui::screen_action update(games::ui::screen_context& ctx) override {
        return ctx.input.pressed("ui.back") ? games::ui::screen_action::pop() : games::ui::screen_action::none();
    }
    void draw(games::ui::screen_context&) override {}
};

/// One left row offered, one right row asked for, and the deal accepted.
void deal_one(trade_run& run, const trade_page_layout& l) {
    run.click(middle(l.left_slots[0]));
    run.click(middle(l.right_slots[0]));
    run.click(middle(l.buttons[0].area));
}

} // namespace

TEST(trade_layout, an_action_a_button_tells_that_changes_the_tank_is_not_undone_by_the_next_deal) {
    const auto l = extra_layout();
    trade_run run(l, everything());
    ASSERT_EQ(run.trade().fuel_level(), 100);
    run.ways({{}, [&](const std::string&) { run.cargo().fuel = 5; }});
    run.click({250 + 37, 152 + 15});
    EXPECT_EQ(run.trade().fuel_level(), 5);
    deal_one(run, l);
    ASSERT_EQ(run.deals, 1);
    EXPECT_EQ(run.cargo().fuel, 5);
}

TEST(trade_layout, what_is_added_to_the_hold_as_a_deal_is_told_is_not_undone_by_the_next_deal) {
    const auto l = extra_layout();
    trade_run run(l, everything());
    const int part = 7, stuff = games::trade::first_resource + 3; // (neither is in the deals)
    run.told = [&] {
        if (run.deals != 1)
            return;
        run.cargo().goods.add(part, 3);
        run.cargo().goods.add(stuff, 2);
        run.cargo().fuel = 5;
    };
    deal_one(run, l);
    ASSERT_EQ(run.deals, 1);
    EXPECT_EQ(run.trade().committed().count(part), 23) << "the page does not know what was added";
    EXPECT_EQ(run.trade().fuel_level(), 5);
    deal_one(run, l);
    ASSERT_EQ(run.deals, 2);
    EXPECT_EQ(run.cargo().goods.count(part), 23) << "the next deal lost it";
    EXPECT_EQ(run.cargo().goods.count(stuff), 22) << "the next deal lost it";
    EXPECT_EQ(run.cargo().fuel, 5);
}

TEST(trade_layout, a_page_a_button_opens_that_changes_the_tank_is_not_undone_by_the_next_deal) {
    const auto l = extra_layout();
    trade_run run(l, everything());
    run.ways({[&](const std::string&) -> std::unique_ptr<games::ui::screen> {
                  run.cargo().fuel = 5; // (what the page does while it is up)
                  return std::make_unique<backing_page>();
              },
              {}});
    run.click({250 + 17, 130 + 9});
    EXPECT_FALSE(run.up());
    run.key("key:escape");
    EXPECT_TRUE(run.up());
    run.session().tick(); // (the page takes the ship's holdings when it is next run)
    EXPECT_EQ(run.trade().fuel_level(), 5);
    deal_one(run, l);
    ASSERT_EQ(run.deals, 1);
    EXPECT_EQ(run.cargo().fuel, 5);
}

TEST(trade_layout, the_keys_go_from_the_way_out_to_the_extra_buttons_and_back) {
    const auto l = extra_layout();
    trade_run run(l, everything());
    std::vector<std::string> actions;
    run.ways({{}, [&](const std::string& action) { actions.push_back(action); }});
    run.key("key:space"); // (to the buttons: the first is marked)
    // Right goes along the page's six buttons, then the way out (the last) goes on to the extras.
    for (int i = 0; i < 5; ++i)
        run.key("key:right");
    for (int i = 0; i < 2; ++i)
        run.key("key:right"); // (the first extra, then the second)
    run.key("key:return");
    EXPECT_EQ(actions, (std::vector<std::string>{"haggle"}));
    run.key("key:right"); // (the last: stays)
    run.key("key:return");
    EXPECT_EQ(actions.size(), 2u);
    run.key("key:left"); // (the first extra, a page: nothing to open it here)
    run.key("key:return");
    EXPECT_EQ(actions.size(), 2u);
    run.key("key:left"); // (the way out)
    run.key("key:return");
    EXPECT_FALSE(run.up());
}

TEST(trade_layout, a_page_without_extra_buttons_has_the_keys_as_they_were) {
    const auto l = test_layout();
    trade_run run(l, everything());
    run.key("key:space");
    for (int i = 0; i < 6; ++i)
        run.key("key:right"); // (round the six buttons to the first: the deal, which does nothing with an empty table)
    EXPECT_TRUE(run.up());
    run.key("key:left"); // (the way out)
    run.key("key:return");
    EXPECT_FALSE(run.up());
}

// ---- A page of one page --------------------------------------------------------------------

namespace {

constexpr int heading_colour = 210;

/// A game's list of fourteen items in three families, in this order: eight parts of "ship", two of
/// "tools" and four carried goods of "cargo".
std::shared_ptr<const games::trade::item_table> three_families() {
    using games::trade::item_kind;
    std::vector<games::trade::item> list;
    for (int i = 0; i < 8; ++i)
        list.push_back({"part" + std::to_string(i), "ship", "", item_kind::fitted, false});
    for (int i = 0; i < 2; ++i)
        list.push_back({"tool" + std::to_string(i), "tools", "", item_kind::fitted, false});
    for (int i = 0; i < 4; ++i)
        list.push_back({"good" + std::to_string(i), "cargo", "", item_kind::carried, false});
    auto made = games::trade::item_table::make(std::move(list));
    return std::make_shared<const games::trade::item_table>(std::move(*made));
}

/// The test layout as a page of one page for those fourteen items: the buttons the deal, the
/// clear, the engine room and the way out, the arrows after them, entries of the table that give
/// back.
trade_page_layout one_page_layout() {
    auto l = test_layout();
    l.one_page = trade_page_layout::one_page_look{heading_colour, false};
    l.values_view = false;
    l.buttons.erase(l.buttons.begin() + 4, l.buttons.begin() + 6);
    for (std::size_t i = 0; i < l.buttons.size(); ++i)
        l.buttons[i].number = static_cast<int>(i);
    l.item_cuts.resize(14);
    l.item_picture.resize(14);
    l.arrows = trade_page_layout::arrow_look{arrow_lit, arrow_dim, -1, -1};
    l.table_takes_back = true;
    return l;
}

/// Every item of the three families traded at 1 by the species.
games::trade::price_row traded_at_one() {
    games::trade::price_row p(14);
    std::fill(p.sells.begin(), p.sells.end(), 1);
    std::fill(p.buys.begin(), p.buys.end(), 1);
    return p;
}

/// The player's hold: every item `held` times.
games::trade::holdings held_times(int held) {
    games::trade::holdings h(three_families());
    for (int i = 0; i < 14; ++i)
        h.add(i, held);
    return h;
}

/// The words the page names item `i` with.
std::string item_word(int i) {
    return "ITEM" + std::to_string(i);
}

/// What a list's lines say: a heading's words, or an item's name.
std::vector<std::string> said_by(const std::vector<games::screens::trade_line>& lines) {
    std::vector<std::string> out;
    for (const auto& line : lines)
        out.push_back(line.item < 0 ? line.words : item_word(line.item));
    return out;
}

/// The area of a row of a list, widened to the right to take in the words of an item or heading.
games::screens::trade_page_cut row_band(const games::screens::trade_page_cut& slot) {
    return {slot.x0, slot.y0, slot.x1 + 60, slot.y1};
}

/// The area a table entry's picture is drawn in.
games::screens::trade_page_cut picture_at(const games::screens::trade_page_place& p) {
    return {p.x, p.y, p.x + 15, p.y + 15};
}

} // namespace

TEST(trade_page_record, a_page_may_be_one_page_and_is_then_read_without_a_second_page) {
    auto a = test_assets(one_page_layout());
    ASSERT_EQ(a.layout.page_buttons(), 4u);
    ASSERT_EQ(a.labels.size(), 4u) << "one set of words, for the four buttons";
    const auto good = record_json(a);
    EXPECT_FALSE(good.contains("resources"));
    EXPECT_FALSE(good.contains("tables"));
    EXPECT_FALSE(good.at("words").contains("resource_buttons"));
    const auto read = games::screens::read_trade_page_record(good.dump(), "layouts/trade.json", 14);
    ASSERT_TRUE(read) << read.error().message;
    ASSERT_TRUE(read->layout.one_page);
    EXPECT_EQ(read->layout.one_page->heading, heading_colour);
    EXPECT_FALSE(read->layout.one_page->centred);
    EXPECT_FALSE(read->layout.values_view);
    EXPECT_EQ(read->layout.buttons.size(), 8u) << "four buttons and the four arrows";
    EXPECT_EQ(read->labels.size(), 4u);
    EXPECT_EQ(record_json(*read), good);
    // Headings in the middle of the row.
    auto centred = good;
    centred["heading_align"] = "centre";
    const auto middle_read =
        games::screens::read_trade_page_record(centred.dump(), "layouts/trade.json", 14);
    ASSERT_TRUE(middle_read) << middle_read.error().message;
    EXPECT_TRUE(middle_read->layout.one_page->centred);
    EXPECT_EQ(record_json(*middle_read), centred);
    // A page without the key, or with it false, is the page it was, with two pages.
    const auto two = record_json(test_assets(test_layout()));
    EXPECT_FALSE(two.contains("one_page"));
    const auto two_read = games::screens::read_trade_page_record(two.dump(), "t");
    ASSERT_TRUE(two_read) << two_read.error().message;
    EXPECT_FALSE(two_read->layout.one_page);
    EXPECT_EQ(two_read->layout.page_buttons(), 6u);
    auto off = two;
    off["one_page"] = false;
    const auto off_read = games::screens::read_trade_page_record(off.dump(), "t");
    ASSERT_TRUE(off_read) << off_read.error().message;
    EXPECT_FALSE(off_read->layout.one_page);
    EXPECT_EQ(record_json(*off_read), two);
    // What makes no sense with it is refused, naming the place.
    const auto refused = [&](const json& base, const std::function<void(json&)>& change,
                             const std::string& said, std::size_t items) {
        auto j = base;
        change(j);
        const auto bad =
            games::screens::read_trade_page_record(j.dump(), "layouts/trade.json", items);
        if (bad)
            return ::testing::AssertionFailure() << "accepted: " << said;
        if (bad.error().message.find(said) == std::string::npos)
            return ::testing::AssertionFailure() << bad.error().message << " (not: " << said << ")";
        return ::testing::AssertionSuccess();
    };
    const auto one = [&](const std::function<void(json&)>& change, const std::string& said) {
        return refused(good, change, said, 14);
    };
    EXPECT_TRUE(one([](json& j) { j["one_page"] = 1; }, "one_page: must be true or false"));
    EXPECT_TRUE(
        one([](json& j) { j["values_view"] = true; }, "values_view: a page of one page"));
    EXPECT_TRUE(one([](json& j) { j["tables"] = json::array({"a", "b"}); },
                    "tables: a page of one page"));
    EXPECT_TRUE(one([](json& j) { j["resources"] = json::object(); },
                    "resources: a page of one page"));
    EXPECT_TRUE(one([](json& j) { j["values"] = json::object(); }, "values: a page of one page"));
    EXPECT_TRUE(one([](json& j) { j["words"]["resource_title"] = "R"; },
                    "words.resource_title: a page of one page"));
    EXPECT_TRUE(one([](json& j) { j["words"]["resource_count"] = "%d"; },
                    "words.resource_count: a page of one page"));
    EXPECT_TRUE(one([](json& j) { j["colours"].erase("heading"); }, "'heading' is missing"));
    EXPECT_TRUE(one([](json& j) { j["colours"]["heading"] = 256; }, "colours.heading"));
    EXPECT_TRUE(one([](json& j) { j["colours"]["heading"] = true; }, "colours.heading"));
    EXPECT_TRUE(one([](json& j) { j["heading_align"] = "right"; }, "heading_align: must be"));
    EXPECT_TRUE(one([](json& j) { j["heading_align"] = 3; }, "heading_align"));
    // The two pages' number of buttons is too many for it, in the click areas and the words.
    EXPECT_TRUE(one([](json& j) { j["page"]["buttons"].push_back(j["page"]["buttons"][0]); },
                    "page.buttons: must be a list of 8"));
    EXPECT_TRUE(one([](json& j) { j["words"]["buttons"].push_back("B"); },
                    "words.buttons: must be a list of 4"));
    // The size of the table's pictures: a whole number from 16 to 512, read and written back.
    auto tiled = good;
    tiled["table_tile"] = 40;
    const auto tiled_read =
        games::screens::read_trade_page_record(tiled.dump(), "layouts/trade.json", 14);
    ASSERT_TRUE(tiled_read) << tiled_read.error().message;
    EXPECT_EQ(tiled_read->layout.one_page->table_tile, 40);
    EXPECT_EQ(record_json(*tiled_read), tiled);
    EXPECT_EQ(read->layout.one_page->table_tile, 0) << "left out: as the pictures are";
    for (const auto& bad : {json(15), json(513), json("big"), json(20.5), json(true)})
        EXPECT_TRUE(one([&](json& j) { j["table_tile"] = bad; }, "table_tile")) << bad;
    // The keys of the one page mean nothing to a page of two.
    EXPECT_TRUE(refused(two, [](json& j) { j["table_tile"] = 40; },
                        "there is nothing called 'table_tile'", 23));
    EXPECT_TRUE(refused(two, [](json& j) { j["heading_align"] = "left"; },
                        "there is nothing called 'heading_align'", 23));
    EXPECT_TRUE(refused(two, [](json& j) { j["colours"]["heading"] = 3; },
                        "there is nothing called 'heading'", 23));
}

TEST(trade_page_record, a_page_of_one_page_puts_no_item_on_no_table) {
    // (Every family is listed, so the tables of a page of two pages are not asked for.)
    auto l = one_page_layout();
    const auto items = three_families();
    EXPECT_EQ(games::screens::trade_page_items_problem(l, *items), "");
    l.one_page.reset();
    EXPECT_NE(games::screens::trade_page_items_problem(l, *items), "")
        << "a page of two pages still asks that each item is on a table";
}

TEST(trade_page_record, the_schema_names_every_key_of_a_page_of_one_page) {
    std::ifstream file(std::string(STARSPEED_SOURCE_DIR) +
                       "/docs/modding/schemas/trade_layout.schema.json");
    const auto schema = json::parse(file);
    auto a = test_assets(one_page_layout());
    a.layout.one_page->centred = true;
    const auto good = record_json(a);
    expect_schema_names(schema, schema, good, "");
    // What the schema needs is what the reader needs: without any of it, the record is refused.
    for (const auto& key : schema.at("required")) {
        auto j = good;
        j.erase(key.get<std::string>());
        EXPECT_FALSE(games::screens::read_trade_page_record(j.dump(), "t", 14)) << key;
        EXPECT_NE(key, "resources") << "a page of one page has no resources record";
    }
    EXPECT_TRUE(schema.at("properties").contains("one_page"));
    EXPECT_TRUE(schema.at("properties").contains("heading_align"));
    EXPECT_TRUE(schema.at("properties").contains("table_tile"));
}

TEST(trade_layout, a_page_of_one_page_lists_every_family_under_a_heading_in_each_list) {
    const auto l = one_page_layout();
    // The player holds every item but the last two goods; the species sells two of the parts and
    // all the goods.
    auto held = held_times(2);
    held.add(12, -2);
    held.add(13, -2);
    auto prices = traded_at_one();
    for (int i = 2; i < 10; ++i)
        prices.sells[static_cast<std::size_t>(i)] = 0;
    trade_run run(l, prices, 1, held);
    EXPECT_EQ(said_by(run.player_lines()),
              (std::vector<std::string>{"SHIP", "ITEM0", "ITEM1", "ITEM2", "ITEM3", "ITEM4",
                                        "ITEM5", "ITEM6", "ITEM7", "TOOLS", "ITEM8", "ITEM9",
                                        "CARGO", "ITEM10", "ITEM11"}));
    EXPECT_EQ(said_by(run.species_lines()),
              (std::vector<std::string>{"SHIP", "ITEM0", "ITEM1", "CARGO", "ITEM10", "ITEM11",
                                        "ITEM12", "ITEM13"}))
        << "a family with no rows has no heading";
    // Drawn: the first row of each list is its heading in the heading colour, the second an item.
    for (const auto* slots : {&l.left_slots, &l.right_slots}) {
        EXPECT_GT(run.pixels_in(row_band((*slots)[0]), heading_colour), 10);
        EXPECT_EQ(run.pixels_in(row_band((*slots)[1]), heading_colour), 0);
    }
    // The heading stands where the words of an item's row do, not at the row's corner.
    const auto& first = l.left_slots[0];
    EXPECT_EQ(run.pixels_in({first.x0, first.y0, first.x0 + l.list_text.x - 1, first.y1},
                            heading_colour),
              0);
    // Only the items are in the rows the player's list gives, by the kind of item.
    EXPECT_EQ(run.rows(false), (std::vector<int>{0, 1, 2, 3, 4, 5, 6, 7, 8, 9}));
    EXPECT_EQ(run.rows(true), (std::vector<int>{10, 11}));
}

TEST(trade_layout, a_heading_may_stand_in_the_middle_of_its_row) {
    auto l = one_page_layout();
    trade_run left(l, traded_at_one(), 1, held_times(3));
    l.one_page->centred = true;
    trade_run middle_of_row(l, traded_at_one(), 1, held_times(3));
    const auto& slot = l.left_slots[0];
    const games::screens::trade_page_cut at_text{slot.x0 + l.list_text.x, slot.y0,
                                                 slot.x0 + l.list_text.x + 9, slot.y1};
    EXPECT_GT(left.pixels_in(at_text, heading_colour), 3) << "from where an item's words start";
    EXPECT_EQ(middle_of_row.pixels_in(at_text, heading_colour), 0);
    EXPECT_GT(middle_of_row.pixels_in(row_band(slot), heading_colour), 10);
}

TEST(trade_layout, a_page_of_one_page_has_no_other_button_drawn_or_reached) {
    const auto l = one_page_layout();
    trade_run run(l, traded_at_one(), 1, held_times(3));
    // Four buttons are drawn, of the button picture (colour 30), and the two places the page of
    // two pages has for its fifth and sixth are bare (the background colour all over).
    for (std::size_t b = 0; b < 4; ++b)
        EXPECT_GT(run.pixels_in(l.buttons[b].area, 30), 100) << b;
    const std::vector<games::screens::trade_page_cut> where_the_others_were{
        {100, 152, 134, 170}, {190, 152, 224, 170}};
    for (const auto& gone : where_the_others_were) {
        EXPECT_EQ(run.pixels_in(gone, 30), 0);
        EXPECT_EQ(run.pixels_in(gone, 31), 0);
        EXPECT_EQ(run.pixels_in(gone, 0), (gone.x1 - gone.x0 + 1) * (gone.y1 - gone.y0 + 1))
            << "nothing is drawn there";
        run.click(middle(gone)); // (no click area: nothing happens)
        EXPECT_TRUE(run.up());
        EXPECT_EQ(run.deals, 0);
    }
    // The keys walk the four buttons and no more: each is marked in turn, round to the first.
    run.key("key:space");
    std::vector<bool> seen(4, false);
    for (int step = 0; step < 9; ++step) {
        for (std::size_t b = 0; b < 4; ++b)
            if (run.pixels_in(l.buttons[b].area, 31) > 100)
                seen[b] = true;
        for (const auto& gone : where_the_others_were)
            EXPECT_EQ(run.pixels_in(gone, 31), 0) << "no mark where the page has no button";
        run.key("key:right");
    }
    EXPECT_EQ(seen, (std::vector<bool>(4, true)));
    // The third button is the engine room (this run has none to go to) and the fourth the way out.
    run.click(middle(l.buttons[2].area));
    EXPECT_TRUE(run.up());
    run.click(middle(l.buttons[3].area));
    EXPECT_FALSE(run.up());
}

TEST(trade_layout, the_keys_the_wheel_and_the_pointer_pass_over_the_headings_of_a_page_of_one_page) {
    const auto l = one_page_layout();
    const auto c = games::trade::category::components;
    trade_run run(l, traded_at_one(), 1, held_times(3));
    // The page opens on the first item, not the heading over it.
    run.key("key:return");
    EXPECT_EQ(run.trade().offered(c), (std::vector<int>{0}));
    run.key("key:down");
    run.key("key:return");
    EXPECT_EQ(run.trade().offered(c), (std::vector<int>{0, 1}));
    // Down from item 1 to item 7, then past the heading TOOLS to item 8, and back up past it.
    for (int i = 0; i < 6; ++i)
        run.key("key:down");
    run.key("key:return");
    EXPECT_EQ(run.trade().offered(c), (std::vector<int>{0, 1, 7}));
    run.key("key:down");
    run.key("key:return");
    EXPECT_EQ(run.trade().offered(c), (std::vector<int>{0, 1, 7, 8})) << "down passes TOOLS";
    run.key("key:up");
    run.key("key:return");
    EXPECT_EQ(run.trade().offered(c), (std::vector<int>{0, 1, 7, 8, 7})) << "and up passes it";
    // Up from the top stays on the first item: the heading over it is not a place to be.
    for (int i = 0; i < 12; ++i)
        run.key("key:up");
    run.key("key:return");
    EXPECT_EQ(run.trade().offered(c).back(), 0);
    EXPECT_EQ(run.trade().offered(c).size(), 6u);
    // The pointer on a heading's row marks nothing and puts nothing on the table.
    // (The pointer is moved there first: a click with the pointer not moved is the keys'.)
    run.point(middle(l.left_slots[0]));
    run.click(middle(l.left_slots[0]));
    EXPECT_EQ(run.trade().offered(c).size(), 6u);
    run.point(middle(l.right_slots[0]));
    run.click(middle(l.right_slots[0]));
    EXPECT_TRUE(run.trade().requested(c).empty());
    EXPECT_EQ(run.said(), "");
    run.point(middle(l.left_slots[2]));
    EXPECT_EQ(run.caption(), item_word(1));
    run.point(middle(l.left_slots[0]));
    EXPECT_NE(run.caption(), "SHIP") << "a heading is not named as an item";
    // The wheel moves the list a line, a heading going off the top like a row.
    run.point(middle(l.left_slots[3]));
    run.notch("mouse:wheel_down");
    EXPECT_EQ(run.pixels_in(row_band(l.left_slots[0]), heading_colour), 0)
        << "the first heading has gone";
    run.point(middle(l.left_slots[3]));
    EXPECT_EQ(run.caption(), item_word(3)) << "the list moved a line, the third row now item 3";
    for (int i = 0; i < 4; ++i)
        run.notch("mouse:wheel_down");
    // Lines 5 to 10: ITEM4, 5, 6, 7, TOOLS, ITEM8: the heading is in the fifth row.
    EXPECT_GT(run.pixels_in(row_band(l.left_slots[4]), heading_colour), 10);
    const auto before = run.trade().offered(c).size();
    run.click(middle(l.left_slots[4]));
    EXPECT_EQ(run.trade().offered(c).size(), before) << "a click on a heading puts nothing down";
    run.click(middle(l.left_slots[5]));
    EXPECT_EQ(run.trade().offered(c).back(), 8);
}

TEST(trade_layout, one_table_takes_items_of_any_family_and_one_deal_settles_them) {
    const auto l = one_page_layout();
    const auto c = games::trade::category::components;
    const auto r = games::trade::category::resources;
    trade_run run(l, traded_at_one(), 1, held_times(3));
    ASSERT_TRUE(run.trade().one_table());
    ASSERT_EQ(run.player_lines().size(), 17u);
    // Offer a part, then the last good (the end of the list: its last row), and ask for a good
    // (the species' list at its end) and a part.
    run.click(middle(l.left_slots[1]));
    EXPECT_EQ(run.trade().offered(c), (std::vector<int>{0}));
    for (int i = 0; i < 12; ++i)
        run.notch("mouse:wheel_down");
    run.click(middle(l.left_slots[5]));
    EXPECT_EQ(run.trade().offered(r), (std::vector<int>{13})) << "the last good";
    run.point(middle(l.right_slots[2]));
    for (int i = 0; i < 12; ++i)
        run.notch("mouse:wheel_down");
    run.click(middle(l.right_slots[2])); // (the lines 11 to 16: ITEM9, CARGO, ITEM10, 11, 12, 13)
    EXPECT_EQ(run.trade().requested(r), (std::vector<int>{10}));
    for (int i = 0; i < 12; ++i)
        run.notch("mouse:wheel_up");
    run.click(middle(l.right_slots[2]));
    EXPECT_EQ(run.trade().requested(c), (std::vector<int>{1}));
    // Both kinds are on the one table, the parts first, drawn at its places in that order.
    EXPECT_GT(run.pixels_in(picture_at(l.offer_slots[0]), 40 + 0), 100);
    EXPECT_GT(run.pixels_in(picture_at(l.offer_slots[1]), 40 + 13), 100);
    EXPECT_GT(run.pixels_in(picture_at(l.request_slots[0]), 40 + 1), 100);
    EXPECT_GT(run.pixels_in(picture_at(l.request_slots[1]), 40 + 10), 100);
    // Two offered, two asked, at one each: either kind's call gives the one total.
    EXPECT_EQ(run.trade().offered_value(c), 2);
    EXPECT_EQ(run.trade().offered_value(r), 2);
    EXPECT_EQ(run.trade().requested_value(c), 2);
    run.click(middle(l.buttons[0].area));
    EXPECT_EQ(run.deals, 1);
    for (const auto kind : {c, r}) {
        EXPECT_TRUE(run.trade().offered(kind).empty());
        EXPECT_TRUE(run.trade().requested(kind).empty());
    }
    const auto& held = run.cargo().goods;
    EXPECT_EQ(held.count(0), 2);
    EXPECT_EQ(held.count(13), 2);
    EXPECT_EQ(held.count(1), 4);
    EXPECT_EQ(held.count(10), 4);
    // A part for a good, in one deal.
    run.point(middle(l.left_slots[0]));
    for (int i = 0; i < 12; ++i)
        run.notch("mouse:wheel_up");
    run.click(middle(l.left_slots[1]));
    run.point(middle(l.right_slots[0]));
    for (int i = 0; i < 12; ++i)
        run.notch("mouse:wheel_down");
    run.click(middle(l.right_slots[5]));
    ASSERT_EQ(run.trade().requested(r).size(), 1u);
    run.click(middle(l.buttons[0].area));
    EXPECT_EQ(run.deals, 2);
    EXPECT_EQ(run.cargo().goods.count(0), 1);
    EXPECT_EQ(run.cargo().goods.count(13), 3);
}

TEST(trade_layout, an_entry_of_either_kind_is_taken_back_off_the_one_table) {
    const auto l = one_page_layout();
    const auto c = games::trade::category::components;
    const auto r = games::trade::category::resources;
    trade_run run(l, traded_at_one(), 1, held_times(3));
    run.click(middle(l.left_slots[1])); // (a part)
    for (int i = 0; i < 12; ++i)
        run.notch("mouse:wheel_down");
    run.click(middle(l.left_slots[5])); // (the last good)
    run.click(middle(l.left_slots[4])); // (the one before it)
    ASSERT_EQ(run.trade().offered(c), (std::vector<int>{0}));
    ASSERT_EQ(run.trade().offered(r), (std::vector<int>{13, 12}));
    // The third entry of the table (the second good) goes back with a click on its picture.
    run.click(on_table(l.offer_slots[2]));
    EXPECT_EQ(run.trade().offered(r), (std::vector<int>{13}));
    run.click(on_table(l.offer_slots[0]));
    EXPECT_TRUE(run.trade().offered(c).empty());
    EXPECT_EQ(run.trade().offered(r), (std::vector<int>{13}));
    run.click(on_table(l.offer_slots[0]));
    EXPECT_TRUE(run.trade().offered(r).empty());
}

TEST(trade_layout, the_table_of_a_page_of_one_page_has_the_places_the_layout_draws) {
    auto l = one_page_layout();
    l.offer_slots.resize(3);
    trade_run run(l, traded_at_one(), 1, held_times(3));
    const auto c = games::trade::category::components;
    const auto r = games::trade::category::resources;
    for (int i = 0; i < 3; ++i)
        run.click(middle(l.left_slots[1 + i]));
    EXPECT_EQ(run.trade().offered(c).size(), 3u);
    // A fourth, of the other kind, would have no place on the page: it is refused.
    for (int i = 0; i < 12; ++i)
        run.notch("mouse:wheel_down");
    run.click(middle(l.left_slots[5]));
    EXPECT_TRUE(run.trade().offered(r).empty());
}

TEST(trade_layout, the_pictures_of_the_table_of_a_page_of_one_page_are_drawn_at_the_tile_size) {
    auto l = one_page_layout();
    l.one_page->table_tile = 8; // (the pictures are 16 by 16)
    trade_run run(l, traded_at_one(), 1, held_times(3));
    run.click(middle(l.left_slots[1]));
    const auto c = games::trade::category::components;
    ASSERT_EQ(run.trade().offered(c).size(), 1u);
    const auto& slot = l.offer_slots[0];
    const auto& page = run.page();
    // Over the tile it is hit, past the tile (still inside the picture's own size) it is not, and
    // a click there leaves the item on the table.
    EXPECT_EQ(page.table_hit(run.trade(), false, false, slot.x + 4, slot.y + 4), 0);
    EXPECT_EQ(page.table_hit(run.trade(), false, false, slot.x + 7, slot.y + 7), 0);
    EXPECT_EQ(page.table_hit(run.trade(), false, false, slot.x + 8, slot.y + 4), -1);
    EXPECT_EQ(page.table_hit(run.trade(), false, false, slot.x + 12, slot.y + 12), -1);
    run.click({slot.x + 12, slot.y + 12});
    EXPECT_EQ(run.trade().offered(c).size(), 1u);
    run.click({slot.x + 4, slot.y + 4});
    EXPECT_TRUE(run.trade().offered(c).empty()) << "a click on the tile takes it back";
    // Without a tile size the whole 16 by 16 picture is the place.
    auto whole = one_page_layout();
    trade_run full(whole, traded_at_one(), 1, held_times(3));
    full.click(middle(whole.left_slots[1]));
    EXPECT_EQ(full.page().table_hit(full.trade(), false, false, whole.offer_slots[0].x + 12,
                                    whole.offer_slots[0].y + 12),
              0);
}

TEST(trade_layout, an_arrow_whose_head_fills_its_area_has_no_outline_outside_it) {
    // A head as tall as its area, with an outline and a fill: the outline stays in the area (the
    // fill's edge), it does not run one unit past.
    auto l = arrowed_layout();
    l.arrows->outline = arrow_edge;
    // (Areas two units across and high: the head is a row as wide as the area.)
    for (const std::size_t k : {6u, 7u, 8u, 9u})
        l.buttons[k].area = {l.buttons[k].area.x0, l.buttons[k].area.y0, l.buttons[k].area.x0 + 1,
                             l.buttons[k].area.y0 + 1};
    const trade_page outlined(test_assets(l));
    const auto prices = everything();
    const auto held = lots();
    for (const std::size_t k : {6u, 7u, 8u, 9u}) {
        const auto& area = l.buttons[k].area;
        const games::screens::trade_page_cut above{area.x0 - 2, area.y0 - 2, area.x1 + 2, area.y0 - 1},
            below{area.x0 - 2, area.y1 + 1, area.x1 + 2, area.y1 + 2},
            left{area.x0 - 2, area.y0 - 2, area.x0 - 1, area.y1 + 2},
            right{area.x1 + 1, area.y0 - 2, area.x1 + 2, area.y1 + 2};
        for (const auto& outside : {above, below, left, right})
            EXPECT_EQ(pixels_of(outlined, prices, held, 0, outside, arrow_edge), 0) << k;
    }
}

TEST(trade_layout, a_long_list_of_a_page_of_one_page_scrolls_with_its_headings_in_it) {
    const auto l = one_page_layout();
    const auto c = games::trade::category::components;
    trade_run run(l, traded_at_one(), 1, held_times(3));
    ASSERT_EQ(run.player_lines().size(), 17u) << "fourteen items and three headings, in six rows";
    const auto heading_in = [&](std::size_t row) {
        return run.pixels_in(row_band(l.left_slots[row]), heading_colour) > 10;
    };
    EXPECT_TRUE(heading_in(0));
    // The arrows: at the top the up arrow is dim, the down arrow lit.
    EXPECT_GT(run.pixels_in(l.buttons[4].area, arrow_dim), 4);
    EXPECT_GT(run.pixels_in(l.buttons[5].area, arrow_lit), 4);
    // Walking down with the keys offers each part in turn, the headings going by.
    for (int step = 0; step < 10; ++step) {
        run.key("key:return");
        EXPECT_EQ(run.trade().offered(c).back(), step) << step;
        run.key("key:down");
    }
    EXPECT_FALSE(heading_in(0)) << "the list has scrolled with the walk";
    // Down to the last good, past the CARGO heading: nothing more below.
    for (int i = 0; i < 4; ++i)
        run.key("key:down");
    EXPECT_GT(run.pixels_in(l.buttons[5].area, arrow_dim), 4) << "nothing more below";
    EXPECT_GT(run.pixels_in(l.buttons[4].area, arrow_lit), 4);
    // The arrow over the list takes it back to its top, with the first heading.
    for (int i = 0; i < 11; ++i)
        run.click(middle(l.buttons[4].area));
    EXPECT_TRUE(heading_in(0));
    EXPECT_GT(run.pixels_in(l.buttons[4].area, arrow_dim), 4);
}

TEST(trade_layout, a_page_of_two_pages_is_as_it_was_beside_a_page_of_one_page) {
    // (Every other test of this file is of a page of two pages and passes as written; this holds
    // the one fact the key is about.)
    const auto two = test_layout();
    EXPECT_FALSE(two.one_page);
    EXPECT_EQ(two.page_buttons(), 6u);
    trade_run run(two, everything());
    EXPECT_FALSE(run.trade().one_table()) << "two tables, two deals";
    const auto& panel = two.resources.panel;
    const games::screens::trade_page_cut under{panel.x, panel.y, panel.x + panel.w - 1,
                                               panel.y + panel.h - 1};
    EXPECT_EQ(run.pixels_in(under, 0x16), 0);
    run.click(middle(two.buttons[2].area)); // the other table
    EXPECT_GT(run.pixels_in(under, 0x16), 0) << "the resources page comes up";
}

TEST(trade_layout, a_page_of_one_page_greys_what_is_refused_and_bars_the_deal) {
    const auto l = one_page_layout();
    trade_run run(l, traded_at_one(), 1, held_times(2));
    // While part 0 is offered the species will not give good 13.
    const std::vector<games::trade::refusal_row> rows{{{0}, {13}, "NOT FOR PLATE"}};
    run.set_refusals([rows](const std::vector<int>& offered, const std::vector<int>&) {
        return games::trade::refusals_by(rows, offered);
    });
    // The keys walk to the last good of the species' list, and ask for it.
    run.key("key:right");
    for (int i = 0; i < 20; ++i)
        run.key("key:down");
    run.key("key:return");
    ASSERT_EQ(run.trade().requested(games::trade::category::resources), std::vector<int>{13});
    // Now part 0 is offered: the good on the table is refused.
    // (Past what is asked for, on the table, to the player's list.)
    run.key("key:left");
    run.key("key:left");
    run.key("key:return");
    ASSERT_EQ(run.trade().offered(games::trade::category::components), std::vector<int>{0});
    EXPECT_EQ(run.said(), "NOT FOR PLATE");
    // Its row is still listed, and choosing it says why and asks for no more.
    for (int i = 0; i < 3; ++i) // (past the two sides of the table)
        run.key("key:right");
    run.key("key:return");
    EXPECT_EQ(run.said(), "NOT FOR PLATE");
    EXPECT_EQ(run.trade().requested(games::trade::category::resources).size(), 1u);
    run.click(middle(l.buttons[0].area));
    EXPECT_EQ(run.deals, 0);
    EXPECT_EQ(run.said(), "NOT FOR PLATE");
    run.point(middle(l.buttons[0].area));
    EXPECT_EQ(run.caption(), "NOT FOR PLATE");
    // Taking the refused good off the table lifts the bar.
    run.click(middle(picture_at(l.request_slots[0])));
    EXPECT_EQ(run.trade().refusal_on_table(), nullptr);
}

TEST(trade_layout, colours_of_no_entry_are_read_and_drawn_over_the_pages_pictures_as_they_were) {
    const content::rgb gold{240, 201, 61}, rust{151, 71, 41};
    const games::ui::colour_names names{{"gold", gold}};
    const auto given = test_assets(test_layout());
    auto j = record_json(given);
    j["colours"]["text"] = "gold";
    j["colours"]["background"] = {rust.r, rust.g, rust.b};
    const auto read = games::screens::read_trade_page_record(j.dump(), "x.json", 23, &names);
    ASSERT_TRUE(read) << read.error().message;
    j["colours"]["text"] = "tin";
    EXPECT_FALSE(games::screens::read_trade_page_record(j.dump(), "x.json", 23, &names));
    auto a = given;
    a.layout.colours = read->layout.colours;
    auto backdrop = std::make_shared<content::image>(*a.backdrop);
    backdrop->pal.emplace();
    for (int i = 0; i < 256; ++i)
        backdrop->pal->colors[static_cast<std::size_t>(i)] = {static_cast<std::uint8_t>(i), 3, 5};
    a.backdrop = backdrop;
    a.palette = *backdrop->pal;
    const auto& l = a.layout;
    const trade_page page(a);
    games::trade::session session(everything(), lots(), 100);
    trade_page::state st;
    st.session = &session;
    st.species_name = "SPECIES";
    render::indexed_renderer r(l.space);
    r.set_palette(0, page.palette().colors);
    page.draw(r, st);
    const auto& shown = r.screen_image();
    const auto at = [&](int x, int y) {
        return shown.pal->colors[shown.pixels[static_cast<std::size_t>(y * shown.width + x)]];
    };
    EXPECT_EQ(at(l.title.x, l.title.y), gold);
    EXPECT_EQ(at(l.backdrop_at.x + 1, l.backdrop_at.y + 1), backdrop->pal->colors[9]);
    EXPECT_EQ(at(l.buttons[0].area.x0 + 2, l.buttons[0].area.y0 + 2), backdrop->pal->colors[30]);
}
