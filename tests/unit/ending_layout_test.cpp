// The ending takes every place, colour and fade from its layout record: a record that moves each
// thing moves it, one for another size lays the ending out there, and a pack's record is read
// strictly.
#include "formats/modern/png.h"
#include "games/common/campaign/ending_layout.h"
#include "games/common/campaign/ending_screen.h"
#include "games/common/campaign/ending_text.h"
#include "games/common/campaign/screen_parts.h"
#include "games/common/session.h"
#include "games/common/space3d/computed_tables.h"
#include "games/common/ui/colour_places.h"
#include "games/common/ui/ui.h"
#include "games/dos16/supply/original_ending_layout.h"
#include "games/wide/pack/pack_content.h"
#include "games/wide/pack/withheld_screens.h"
#include "games/wide/supply/flipbook_scene.h"
#include "render/indexed_renderer.h"
#include "render/two_plane_renderer.h"
#include "vfs/vfs.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <fstream>
#include <functional>
#include <gtest/gtest.h>
#include <memory>
#include <nlohmann/json.hpp>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

using namespace starspeed;
using namespace starspeed::games;
using common::ending_layout;
using common::ending_screen;
using phase = ending_screen::phase;

namespace {

constexpr std::uint8_t scene_ink = 7, planet_ink = 9, star_ink = 200;

/// Letters as solid blocks four units wide and five down (a space is blank), so that words'
/// ink starts exactly where they are put.
content::font block_font() {
    content::font f;
    f.first_char = ' ';
    f.glyph_count = 96;
    f.height = 5;
    f.fixed_width = 4;
    for (int g = 0; g < f.glyph_count; ++g)
        f.glyphs.push_back(std::vector<std::uint8_t>(5, g == 0 ? 0 : 0xF0));
    return f;
}

/// A scene whose one actor shows a 3 by 2 sprite at (`x`, `y`) of its picture for 80 steps.
std::shared_ptr<formats::pan_file> scene_at(int x, int y) {
    auto pan = std::make_shared<formats::pan_file>();
    core::byte_vector& p = pan->control;
    const auto push = [&](int v) {
        p.push_back(0x05), p.push_back(0);
        p.push_back(static_cast<std::uint8_t>(v)), p.push_back(static_cast<std::uint8_t>(v >> 8));
    };
    for (const int v :
         {100, 1, -1, x, y, 255, 0}) // script, actor, parent (none), x, y, rate, not clear
        push(v);
    p.push_back(0x00); // spawn
    push(80);
    p.push_back(0x02); // wait
    p.push_back(0x15); // end
    p.resize(100, 0);
    p.push_back(0x00), p.push_back(1); // show cel 1
    p.push_back(0x08);                 // and again
    pan->cel_table[1] = 1;
    content::image sprite;
    sprite.width = 3, sprite.height = 2;
    sprite.pixels.assign(6, scene_ink);
    pan->sprites.push_back(sprite);
    pan->sprite_four_bit.push_back(false);
    return pan;
}

/// Twenty words of four letters: 396 units of the block font, more than 320.
std::string long_paragraph() {
    std::string out = "WORD";
    for (int i = 1; i < 20; ++i)
        out += " WORD";
    return out;
}

/// The ending with words over its scene and closing words, laid out by `l`.
ending_screen::assets assets_for(const ending_layout& l) {
    ending_screen::assets a;
    a.scene = scene_at(5, 6);
    a.palette_picture.pal = content::palette{};
    a.palette_picture.pal->colors.fill({160, 160, 160}); // (40 of 63 in each)
    a.planet.width = 5, a.planet.height = 4;
    a.planet.pixels.assign(20, planet_ink);
    a.font = a.title_font = block_font();
    a.page.paragraphs = {long_paragraph(), "DDDD"};
    a.page.prompt = "PRESS";
    a.page.narration = "NNNN";
    a.page.closing_title = "TTTT";
    a.page.closing_line = "LLLL";
    a.math = std::make_shared<const flight::flight_math>(space3d::computed_sine_table());
    a.star_tables.colours = {star_ink, star_ink, star_ink, star_ink, star_ink};
    a.layout = l;
    return a;
}

/// The fades of the test: a gradient over 40..50 and over 60..63.
std::vector<common::ending_fade> test_fades() {
    return {{{0, 0, 0}, {63, 0, 0}, 40, 50}, {{0, 0, 0}, {0, 0, 63}, 60, 63}};
}

/// The originals' record, with the test's fades.
ending_layout original() {
    auto l = supply::original_ending_layout(test_fades());
    for (auto& outcome : l.outcomes)
        outcome.passes = {std::vector<int>{0}, std::vector<int>{1}};
    return l;
}

/// The originals' record with every place moved by a different amount, none a multiple of another,
/// and other colours.
ending_layout moved() {
    auto l = original();
    l.text_colour = 77;
    l.text_shade = {21, 50, 33};
    l.stars.centre = {159 + 13, 99 + 7};
    l.scene = {11, 5};
    l.page.at = {17, 23};
    l.narration.at = {29, 20 + 3};
    l.closing_title = {0x5F + 31, 1 + 19};
    l.closing_line = {37, 0xBE - 41};
    l.planet.x = 0x28 + 43;
    l.planet.start_y = 0x7D + 6;
    l.planet.stop_y = 1 + 53;
    l.planet.gone_y = -200 + 59;
    l.glow_first = 0x61, l.glow_last = 0x6B;
    return l;
}

/// Where the units of `colour` are in a picture of `width` (none: nullopt).
struct box {
    int left = 0, top = 0, right = 0, bottom = 0;
};
std::optional<box> bounds(const std::vector<std::uint8_t>& pixels, int width, std::uint8_t colour) {
    std::optional<box> b;
    for (std::size_t i = 0; i < pixels.size(); ++i) {
        if (pixels[i] != colour)
            continue;
        const int x = static_cast<int>(i) % width, y = static_cast<int>(i) / width;
        if (!b)
            b = box{x, y, x, y};
        b->left = std::min(b->left, x), b->right = std::max(b->right, x);
        b->top = std::min(b->top, y), b->bottom = std::max(b->bottom, y);
    }
    return b;
}

/// The ending in a session, ticked to phases and drawn on its own renderer.
struct run {
    games::session session{block_font(), games::ui::default_bindings()};
    ending_screen* screen = nullptr;

    explicit run(const ending_layout& l, core::shared_rng chance = core::shared_rng(7))
        : run(assets_for(l), std::move(chance)) {}
    /// The ending made from `a`.
    run(ending_screen::assets a, core::shared_rng chance) {
        const auto l = a.layout;
        auto made = std::make_unique<ending_screen>(std::move(a), std::move(chance));
        screen = made.get();
        session.screens().push(std::make_unique<ending_screen>(assets_for(l), core::shared_rng(1)));
        session.screens().push(std::move(made));
    }
    /// Ticks until the phase is `wanted` (a key at every page or closing wait), at most `limit`
    /// ticks.
    bool until(phase wanted, int limit = 20000) {
        for (int i = 0; i < limit && screen->current() != wanted; ++i)
            if (screen->current() == phase::page_wait || screen->current() == phase::closing_wait)
                session.tap("key:return");
            else
                session.tick();
        return screen->current() == wanted;
    }
    /// The screen drawn on `r`.
    const content::image& drawn(render::renderer& r) {
        const auto bindings = games::ui::default_bindings();
        input::input_state in(bindings);
        const auto font = block_font();
        const games::ui::theme t;
        games::ui::screen_context ctx{r, in, font, t};
        r.begin_frame(screen->layout());
        screen->draw(ctx);
        return r.screen_image();
    }
};

} // namespace

TEST(ending_layout, the_originals_record_is_their_own_layout) {
    const auto l = supply::original_ending_layout(test_fades());
    EXPECT_EQ(l.space, core::layout_space{});
    EXPECT_EQ(l.text_colour, 10);
    EXPECT_EQ(l.planet.cut_x, 0x28);
    EXPECT_EQ(l.planet.width, 0xEE);
    EXPECT_EQ(l.fades, test_fades());
    EXPECT_EQ(l.outcomes[2].passes[0], (std::vector<int>{3, 5, 1, 0}));
    ASSERT_EQ(l.outcomes.size(), 3u);
    EXPECT_EQ(l.outcomes[0].name, "foothold");
    EXPECT_EQ(l.outcomes[1].name, "safe_haven");
    EXPECT_EQ(l.outcomes[2].name, "supremacy");
}

TEST(ending_layout, every_thing_is_drawn_where_a_moved_record_puts_it) {
    const auto o = original(), m = moved();
    run before(o), after(m);
    const int width = 320;
    // The stars, around their moved middle (the same stream gives the same stars).
    {
        const auto a = bounds(before.screen->picture(), width, star_ink);
        const auto b = bounds(after.screen->picture(), width, star_ink);
        ASSERT_TRUE(a && b);
        int count = 0;
        for (int y = 0; y < 200; ++y)
            for (int x = 0; x < width; ++x) {
                const auto at = static_cast<std::size_t>(y * width + x);
                if (before.screen->picture()[at] != star_ink)
                    continue;
                const int mx = x + 13, my = y + 7;
                if (mx < width && my < 200) {
                    EXPECT_EQ(after.screen->picture()[static_cast<std::size_t>(my * width + mx)],
                              star_ink)
                        << x << "," << y;
                    ++count;
                }
            }
        EXPECT_GT(count, 5);
    }
    // The scene's actor: its picture's corner is moved.
    ASSERT_TRUE(after.until(phase::scene, 1));
    for (int i = 0; i < 40; ++i)
        before.session.tick(), after.session.tick();
    {
        const auto a = bounds(before.screen->picture(), width, scene_ink);
        const auto b = bounds(after.screen->picture(), width, scene_ink);
        ASSERT_TRUE(a && b);
        EXPECT_EQ(a->left, 5);
        EXPECT_EQ(a->top, 6);
        EXPECT_EQ(b->left, 5 + 11);
        EXPECT_EQ(b->top, 6 + 5);
    }
    // The words over the scene, once they are set, in the moved colour.
    for (int i = 0; i < 400 && after.screen->colour(77)[1] == 0; ++i)
        after.session.tick();
    render::indexed_renderer r;
    {
        ASSERT_EQ(after.screen->current(), phase::scene);
        const auto& image = after.drawn(r);
        const auto b = bounds(image.pixels, width, 77);
        ASSERT_TRUE(b);
        EXPECT_EQ(b->left, 29);
        EXPECT_EQ(b->top, 23);
        EXPECT_EQ(after.screen->colour(10), (std::array<int, 3>{40, 40, 40}))
            << "the old entry is not used";
        EXPECT_EQ(before.screen->colour(77), (std::array<int, 3>{40, 40, 40}));
    }
    // The page, faded in to the moved shade.
    ASSERT_TRUE(after.until(phase::page_wait));
    EXPECT_EQ(after.screen->colour(77), (std::array<int, 3>{21, 50, 33}));
    {
        const auto b = bounds(after.drawn(r).pixels, width, 77);
        ASSERT_TRUE(b);
        EXPECT_EQ(b->left, 17);
        EXPECT_EQ(b->top, 23);
    }
    // The planet: it comes in at its moved start, and its glow's colours start black.
    after.session.tap("key:return");
    ASSERT_TRUE(after.until(phase::planet_in));
    for (int i = 0; i < 20 && !bounds(after.screen->picture(), width, planet_ink); ++i)
        after.session.tick(); // (to its first step)
    {
        const auto b = bounds(after.screen->picture(), width, planet_ink);
        ASSERT_TRUE(b);
        EXPECT_EQ(b->left, 0x28 + 43);
        // (It is drawn, then moved up a unit.)
        EXPECT_EQ(b->top, after.screen->planet_y() + 1);
        EXPECT_EQ(b->top, 0x7D + 6);
        EXPECT_EQ(after.screen->colour(0x61), (std::array<int, 3>{0, 0, 0}));
        EXPECT_EQ(after.screen->colour(0x6B), (std::array<int, 3>{0, 0, 0}));
        EXPECT_EQ(after.screen->colour(0x40), (std::array<int, 3>{40, 40, 40}))
            << "the old glow is not used";
        EXPECT_EQ(after.screen->colour(0x6C), (std::array<int, 3>{40, 40, 40}));
    }
    // ... and stops at its moved stop.
    ASSERT_TRUE(after.until(phase::fades));
    EXPECT_EQ(after.screen->planet_y(), 1 + 53 + 1);
    // The closing words, at their moved places.
    ASSERT_TRUE(after.until(phase::closing_wait));
    {
        const auto& image = after.drawn(r);
        const auto b = bounds(image.pixels, width, 77);
        ASSERT_TRUE(b);
        EXPECT_EQ(b->left, 37); // (the line is further left than the title)
        EXPECT_EQ(b->top, 1 + 19);
        EXPECT_EQ(b->bottom, 0xBE - 41 + 4);
        // The title starts at its own place.
        EXPECT_EQ(image.pixels[static_cast<std::size_t>((1 + 19) * width + 0x5F + 31)], 77);
        EXPECT_NE(image.pixels[static_cast<std::size_t>((1 + 19) * width + 0x5F + 30)], 77);
    }
}

TEST(ending_layout, the_fades_and_the_outcomes_come_from_the_record) {
    auto l = original();
    l.outcomes[0].passes = {std::vector<int>{1}, std::vector<int>{}};
    l.outcomes[1].passes = {std::vector<int>{0}, std::vector<int>{}};
    l.outcomes[2].passes = {std::vector<int>{0, 1}, std::vector<int>{}};
    for (int variant = 0; variant < 3; ++variant) {
        auto a = assets_for(l);
        a.variant = variant;
        a.page.closing_title.clear(); // (the planet is held, then carried off)
        games::session session{block_font(), games::ui::default_bindings()};
        session.screens().push(std::make_unique<ending_screen>(assets_for(l), core::shared_rng(1)));
        auto made = std::make_unique<ending_screen>(std::move(a), core::shared_rng(3));
        auto* screen = made.get();
        session.screens().push(std::move(made));
        for (int i = 0; i < 20000 && screen->current() != phase::hold; ++i)
            if (screen->current() == phase::page_wait)
                session.tap("key:return");
            else
                session.tick();
        ASSERT_EQ(screen->current(), phase::hold) << variant;
        const bool red = variant != 0, blue = variant != 1;
        EXPECT_EQ(screen->colour(50)[0] > 50, red) << variant;
        EXPECT_EQ(screen->colour(63)[2] > 50, blue) << variant;
    }
}

TEST(ending_layout, a_record_for_1280_by_720_lays_the_ending_out_there) {
    auto l = original();
    l.space = {1280, 720, core::layout_space::pixel_shape::square};
    l.stars = {{640, 360}, 512, 360, 2};
    l.scene = {480, 260};
    l.page = {{100, 500}, 1000};
    l.narration = {{200, 40}, 900};
    l.closing_title = {600, 30};
    l.closing_line = {400, 690};
    l.planet.x = 1100, l.planet.start_y = 700, l.planet.stop_y = 300, l.planet.gone_y = -100;
    run big(l);
    EXPECT_EQ(big.screen->layout(), l.space);
    ASSERT_EQ(big.screen->picture().size(), 1280u * 720u);
    // The stars spread over the whole space.
    const auto stars = bounds(big.screen->picture(), 1280, star_ink);
    ASSERT_TRUE(stars);
    EXPECT_LT(stars->left, 640 - 200);
    EXPECT_GT(stars->right, 640 + 200);
    for (int i = 0; i < 40; ++i)
        big.session.tick();
    const auto actor = bounds(big.screen->picture(), 1280, scene_ink);
    ASSERT_TRUE(actor);
    EXPECT_EQ(actor->left, 485);
    EXPECT_EQ(actor->top, 266);
    // The page, broken to its width: a line of it is longer than 320 units would allow.
    ASSERT_TRUE(big.until(phase::page_wait));
    EXPECT_EQ(big.screen->lines().front(), long_paragraph());
    EXPECT_NE(run(original()).screen->lines().front(), long_paragraph());
    render::indexed_renderer one(l.space);
    const auto& small = big.drawn(one);
    ASSERT_EQ(small.width, 1280);
    const auto text = bounds(small.pixels, 1280, 10);
    ASSERT_TRUE(text);
    EXPECT_EQ(text->left, 100);
    EXPECT_EQ(text->top, 500);
    // Two pixels to a unit on the two-plane renderer: each unit is the colour of the same unit at
    // one.
    render::two_plane_renderer two(2, l.space);
    const auto& fine = big.drawn(two);
    ASSERT_EQ(fine.width, 2560);
    ASSERT_EQ(fine.height, 1440);
    ASSERT_TRUE(small.pal);
    for (int y = 0; y < 1440; y += 7)
        for (int x = 0; x < 2560; x += 5) {
            const auto c =
                small.pal->colors[small.pixels[static_cast<std::size_t>((y / 2) * 1280 + x / 2)]];
            const auto* p =
                &fine.pixels[(static_cast<std::size_t>(y) * 2560 + static_cast<std::size_t>(x)) *
                             4];
            ASSERT_EQ((std::array<int, 3>{p[0], p[1], p[2]}), (std::array<int, 3>{c.r, c.g, c.b}))
                << x << "," << y;
        }
    // A click anywhere does not move the page on; a key does.
    big.session.feed({input::input_event::kind::pointer, "", false, 1279, 719});
    big.session.tap("mouse:left");
    EXPECT_EQ(big.screen->current(), phase::page_wait);
    big.session.tap("key:space");
    EXPECT_EQ(big.screen->current(), phase::page_out);
    // The planet rises to its stop in this space, and is carried off.
    ASSERT_TRUE(big.until(phase::fades));
    EXPECT_EQ(big.screen->planet_y(), 301);
    const auto planet = bounds(big.screen->picture(), 1280, planet_ink);
    ASSERT_TRUE(planet);
    EXPECT_EQ(planet->left, 1100);
    EXPECT_EQ(planet->top, 301);
}

namespace {

/// The originals' record as a pack would write it.
nlohmann::json original_json() {
    nlohmann::json fades = nlohmann::json::array();
    for (const auto& f : test_fades())
        fades.push_back({{"from", f.from}, {"to", f.to}, {"colours", {f.first, f.last}}});
    return {{"space", {320, 200}},
            {"shape", "tall"},
            {"text_colour", 10},
            {"text_shade", {0, 63, 0}},
            {"fonts", "talk"},
            {"text_font", 8},
            {"title_font", 3},
            {"stars", {{"centre", {159, 99}}, {"field", {320, 200}}, {"spread", 1}}},
            {"scene", {0, 0}},
            {"page", {{"at", {0, 0}}, {"width", 320}}},
            {"narration", {{"at", {0, 20}}, {"width", 320}}},
            {"closing_title", {95, 1}},
            {"closing_line", {0, 190}},
            {"planet",
             {{"cut", {40, 0, 238, 198}}, {"x", 40}, {"start", 125}, {"stop", 1}, {"gone", -200}}},
            {"glow", {64, 95}},
            {"fades", fades},
            {"outcomes",
             {{{"name", "foothold"}, {"passes", {{0}, {1}}}},
              {{"name", "safe_haven"}, {"passes", {{0}, {1}}}},
              {{"name", "supremacy"}, {"passes", {{0}, {1}}}}}}};
}

} // namespace

TEST(ending_layout, a_packs_record_reads_as_the_originals) {
    const auto read = common::read_ending_layout(original_json().dump(), "layouts/ending.json");
    ASSERT_TRUE(read) << read.error().message;
    EXPECT_EQ(*read, original());
}

TEST(ending_layout, a_bad_record_is_refused_naming_the_file_and_the_place) {
    struct bad_case {
        std::string pointer;
        nlohmann::json value;
        std::string said;
    };
    const std::vector<bad_case> cases{
        {"/colour", 3, "layouts/ending.json: there is nothing called 'colour'"},
        {"/text_colour", 256, "'text_colour' must be a colour"},
        {"/text_colour", true, "'text_colour' must be a colour"},
        {"/space", nlohmann::json::array({10, 200}), "'space' must be two whole numbers"},
        {"/stars/field", nlohmann::json::array({1280, 200}),
         "stars: 'field' must be 2 whole numbers from 16 to 512"},
        {"/stars/size", 3, "stars: there is nothing called 'size'"},
        {"/page/width", 0, "page: 'width' must be a whole number from 1 to 4096"},
        {"/closing_line", nlohmann::json::array({0}), "'closing_line' must be 2 whole numbers"},
        {"/planet/stop", 200, "planet: 'gone' must be above 'stop', and 'stop' above 'start'"},
        {"/planet/cut", nlohmann::json::array({0, 0, 0, 10}),
         "planet: 'cut' must be at least a unit"},
        {"/glow", nlohmann::json::array({95, 64}),
         "'glow' must be its first colour, then its last"},
        {"/fades/1/to", nlohmann::json::array({0, 64, 0}),
         "fade 1: 'to' must be 3 whole numbers from 0 to 63"},
        {"/fades/0/colours", nlohmann::json::array({50, 40}),
         "fade 0: 'colours' must be its first"},
        {"/outcomes/2/passes/1", nlohmann::json::array({2}),
         "outcome 2: a pass names a fade by its place in 'fades', from 0 to 1"},
        {"/outcomes/1/passes", nlohmann::json::array({nlohmann::json::array()}),
         "outcome 1: must be two lists"},
        {"/fonts", "../talk", "'fonts' must be a plain name"},
    };
    for (const auto& c : cases) {
        auto in = original_json();
        in[nlohmann::json::json_pointer(c.pointer)] = c.value;
        const auto read = common::read_ending_layout(in.dump(), "layouts/ending.json");
        ASSERT_FALSE(read) << c.pointer;
        EXPECT_NE(read.error().message.find(c.said), std::string::npos)
            << c.pointer << ": " << read.error().message;
    }
    for (const char* key : {"space", "fades", "planet", "outcomes", "page"}) {
        auto in = original_json();
        in.erase(key);
        const auto read = common::read_ending_layout(in.dump(), "layouts/ending.json");
        ASSERT_FALSE(read) << key;
        EXPECT_NE(read.error().message.find(std::string("'") + key + "' is needed"),
                  std::string::npos)
            << read.error().message;
    }
    auto spread = original_json();
    spread["stars"].erase("spread");
    spread.erase("shape");
    EXPECT_TRUE(common::read_ending_layout(spread.dump(), "x.json"))
        << "spread and shape may be left out";
    EXPECT_FALSE(common::read_ending_layout("{", "x.json"));
}

TEST(ending_layout, the_schema_names_the_keys_the_reader_knows) {
    std::ifstream in(std::string(STARSPEED_SOURCE_DIR) +
                     "/docs/modding/schemas/ending_layout.schema.json");
    const auto schema = nlohmann::json::parse(in, nullptr, false);
    ASSERT_TRUE(schema.is_object());
    const auto keys = [](const nlohmann::json& object) {
        std::set<std::string> out;
        for (const auto& [key, value] : object.items())
            out.insert(key);
        return out;
    };
    const auto record = original_json();
    // (The page's heading and ground are a record's to give or not: the originals have neither.)
    auto top = keys(record);
    top.insert("page_heading"), top.insert("page_panel");
    EXPECT_EQ(keys(schema["properties"]), top);
    EXPECT_EQ(keys(schema["properties"]["page_panel"]["properties"]),
              (std::set<std::string>{"rect", "colour", "edge", "foot"}));
    EXPECT_EQ(keys(schema["properties"]["outcomes"]["items"]["oneOf"][1]["properties"]),
              (std::set<std::string>{"name", "passes", "paragraphs", "prompt", "scene", "cut"}));
    EXPECT_EQ(keys(schema["properties"]["stars"]["properties"]), keys(record["stars"]));
    EXPECT_EQ(keys(schema["properties"]["planet"]["properties"]), keys(record["planet"]));
    EXPECT_EQ(keys(schema["$defs"]["text"]["properties"]), keys(record["page"]));
    EXPECT_EQ(keys(schema["properties"]["fades"]["items"]["properties"]), keys(record["fades"][0]));
    // (Every key the reader needs is required, and only those.)
    std::set<std::string> required(schema["required"].begin(), schema["required"].end());
    auto needed = keys(record);
    needed.erase("shape");
    // (The shade is needed only where the words' colour is an entry.)
    for (const auto& key : schema["then"]["required"])
        required.insert(key.get<std::string>());
    EXPECT_EQ(required, needed);
}

TEST(ending_layout, a_pack_gives_its_record_in_its_layouts) {
    const auto pack_with = [](const std::string& text) {
        auto files = std::make_unique<vfs::vfs>();
        auto source =
            vfs::directory_source::open(std::string(STARSPEED_SOURCE_DIR) + "/tests/fixtures/pack");
        EXPECT_TRUE(source);
        if (source)
            files->mount("pack", std::move(*source));
        if (!text.empty()) {
            auto more = std::make_unique<vfs::memory_source>();
            more->add("layouts/ending.json", core::byte_vector(text.begin(), text.end()));
            files->mount("more", std::move(more));
        }
        return files;
    };
    {
        const auto files = pack_with("");
        const auto content = pack::read_pack_content(*files);
        ASSERT_TRUE(content) << content.error().message;
        EXPECT_FALSE((*content)->ending().layout) << "a pack without one has none";
        EXPECT_FALSE(pack::content_makes(**content, "ending"));
    }
    {
        const auto files = pack_with(original_json().dump());
        const auto content = pack::read_pack_content(*files);
        ASSERT_TRUE(content) << content.error().message;
        ASSERT_TRUE((*content)->ending().layout);
        EXPECT_EQ(*(*content)->ending().layout, original());
        // (Its picture, words and scene a pack cannot give yet: the ending stays withheld.)
        EXPECT_FALSE(pack::content_makes(**content, "ending"));
    }
    {
        auto bad = original_json();
        bad["planet"]["x"] = 5000;
        const auto files = pack_with(bad.dump());
        const auto content = pack::read_pack_content(*files);
        ASSERT_FALSE(content);
        EXPECT_NE(
            content.error().message.find("layouts/ending.json: planet: 'x' must be a whole number"),
            std::string::npos)
            << content.error().message;
    }
}

namespace {

/// A game's content that gives the ending what it is made from, each part as asked.
class ending_parts final : public supply::content_source {
public:
    bool picture_ = true, layout_ = true, words_ = true, scene_ = true;
    int fonts_ = 9;           ///< how many fonts the record's fonts are (the original asks for 9)
    int picture_width_ = 320; ///< the picture's width (the planet is cut from it)
    std::optional<std::array<int, 4>> own_cut_; ///< the last outcome's own cut, if it has one
    std::size_t program_words_ = common::ending_words::program_count;

    const content::string_table& strings() const override { return strings_; }
    const supply::cockpit_content& cockpit() const override { return cockpit_; }
    const supply::fight_words& fight() const override { return fight_; }
    const supply::world_names& names() const override { return names_; }
    const supply::screen_words& screens() const override { return screens_; }
    const supply::opening_content& opening() const override { return opening_; }
    const supply::ending_content& ending() const override {
        ending_.picture = picture_ ? "planet" : "";
        ending_.layout = layout_ ? std::optional(original()) : std::nullopt;
        if (ending_.layout && own_cut_)
            ending_.layout->outcomes.back().cut = own_cut_;
        ending_.words.assign(program_words_, "WORD");
        return ending_;
    }
    const supply::ship_tables& ships() const override { return ships_; }
    const supply::trade_content& trading() const override { return trade_; }
    const std::optional<supply::engine_room_content>& engine_room() const override { return room_; }
    const supply::translator_content& translator() const override { return translator_; }
    std::shared_ptr<const content::image> picture(std::string_view name) const override {
        if (name != "planet")
            return nullptr;
        auto image = std::make_shared<content::image>();
        image->width = picture_width_, image->height = 200;
        image->pixels.assign(static_cast<std::size_t>(picture_width_) * 200, std::uint8_t{1});
        return image;
    }
    std::shared_ptr<const formats::pan_file> animation(std::string_view name) const override {
        return scene_ && name == "ending" ? scene_at(0, 0) : nullptr;
    }
    std::shared_ptr<const formats::model_catalog> model_set(std::string_view) const override {
        return nullptr;
    }
    bool has_models(std::string_view) const override { return false; }
    std::optional<formats::palette_range> colours(std::string_view) const override {
        return std::nullopt;
    }
    core::result<std::vector<content::font>> fonts(std::string_view) const override {
        return std::vector<content::font>(static_cast<std::size_t>(fonts_));
    }
    std::optional<core::result<content::cluster>> cluster(int) const override {
        return std::nullopt;
    }
    bool has_cluster(int) const override { return false; }
    std::optional<core::result<formats::dialog_bin>> dialogue(std::string_view) const override {
        return std::nullopt;
    }
    std::optional<std::vector<std::string>> text_pages(std::string_view) const override {
        return std::nullopt;
    }
    std::optional<std::vector<std::string>> ending_words() const override {
        return words_ ? std::optional(std::vector<std::string>{"WORDS"}) : std::nullopt;
    }

private:
    content::string_table strings_;
    supply::cockpit_content cockpit_;
    supply::fight_words fight_;
    supply::world_names names_;
    supply::screen_words screens_;
    supply::opening_content opening_;
    mutable supply::ending_content ending_;
    supply::ship_tables ships_;
    supply::trade_content trade_;
    std::optional<supply::engine_room_content> room_;
    supply::translator_content translator_;
};

} // namespace

TEST(ending_layout, the_catalogue_offers_the_ending_with_its_record_picture_and_scene) {
    const ending_parts all;
    EXPECT_TRUE(pack::content_makes(all, "ending"));
    for (bool ending_parts::* part :
         {&ending_parts::picture_, &ending_parts::layout_, &ending_parts::scene_}) {
        ending_parts some;
        some.*part = false;
        EXPECT_FALSE(pack::content_makes(some, "ending"));
    }
    // (The original games' words are for the page their rules make; a game whose rules write the
    // page, as a pack's do, has none of them.)
    ending_parts no_words;
    no_words.words_ = false;
    no_words.program_words_ = 0;
    EXPECT_TRUE(pack::content_makes(no_words, "ending"));
}

TEST(ending_layout, the_catalogue_offers_the_ending_only_if_it_could_be_made) {
    // What the ending is made with refuses: fonts too few for the record's text and title
    // fonts and a picture the planet's cut runs out of.
    const auto& l = original();
    ending_parts few_fonts;
    few_fonts.fonts_ = std::max(l.text_font, l.title_font);
    EXPECT_FALSE(pack::content_makes(few_fonts, "ending"));
    EXPECT_FALSE(common::ending_parts_of(few_fonts));
    ending_parts narrow;
    narrow.picture_width_ = l.planet.cut_x + l.planet.width - 1;
    EXPECT_FALSE(pack::content_makes(narrow, "ending"));
    EXPECT_FALSE(common::ending_parts_of(narrow));
    const ending_parts all;
    const auto parts = common::ending_parts_of(all);
    ASSERT_TRUE(parts) << parts.error().message;
    EXPECT_EQ(parts->fonts.size(), 9u);
    EXPECT_EQ(parts->picture->width, 320);
}

// --------------------------------------------------------------- the page's heading and ground

TEST(ending_layout, a_page_has_a_heading_and_a_ground_only_where_the_record_gives_them) {
    const auto plain = common::read_ending_layout(original_json().dump(), "layouts/ending.json");
    ASSERT_TRUE(plain);
    EXPECT_FALSE(plain->page_heading);
    EXPECT_FALSE(plain->page_panel);
    auto in = original_json();
    in["page_heading"] = {30, 8};
    in["page_panel"] = {{"rect", {10, 4, 200, 150}}, {"colour", 3}, {"edge", 2}};
    const auto read = common::read_ending_layout(in.dump(), "layouts/ending.json");
    ASSERT_TRUE(read) << read.error().message;
    ASSERT_TRUE(read->page_heading && read->page_panel);
    EXPECT_EQ(*read->page_heading, (ending_layout::place{30, 8}));
    EXPECT_EQ(*read->page_panel, (ending_layout::ground{10, 4, 200, 150, 3, 2, -1}));
    in["page_panel"].erase("edge");
    in["page_panel"]["foot"] = 6;
    const auto bare = common::read_ending_layout(in.dump(), "layouts/ending.json");
    ASSERT_TRUE(bare) << bare.error().message;
    EXPECT_EQ(bare->page_panel->edge, 0) << "a ground without an edge has no frame";
    EXPECT_EQ(bare->page_panel->foot, 6);
    // What is wrong is refused, naming the file and the place.
    const auto refused = [&](const char* pointer, const nlohmann::json& value) {
        auto bad = in;
        bad[nlohmann::json::json_pointer(pointer)] = value;
        const auto got = common::read_ending_layout(bad.dump(), "layouts/ending.json");
        return got ? std::string() : got.error().message;
    };
    const auto has = [](const std::string& text, const char* part) {
        return text.find(part) != std::string::npos;
    };
    EXPECT_TRUE(has(refused("/page_heading", nlohmann::json::array({1})),
                    "layouts/ending.json: 'page_heading' must be 2 whole numbers"));
    EXPECT_TRUE(has(refused("/page_panel/rect", nlohmann::json::array({0, 0, 0, 5})),
                    "page_panel: 'rect' must be at least a unit across and down"));
    EXPECT_TRUE(has(refused("/page_panel/colour", 256), "page_panel: 'colour' must be a colour"));
    EXPECT_TRUE(has(refused("/page_panel/edge", 17),
                    "page_panel: 'edge' must be a whole number from 0 to 16"));
    EXPECT_TRUE(has(refused("/page_panel/foot", -1),
                    "page_panel: 'foot' must be a whole number from 0 to 4096"));
    EXPECT_TRUE(
        has(refused("/page_panel/shade", 1), "page_panel: there is nothing called 'shade'"));
    auto no_colour = in;
    no_colour["page_panel"].erase("colour");
    EXPECT_FALSE(common::read_ending_layout(no_colour.dump(), "layouts/ending.json"));
}

TEST(ending_layout, the_page_is_drawn_on_its_ground_under_its_heading) {
    auto l = moved();
    l.page_heading = ending_layout::place{40, 12};
    l.page_panel = ending_layout::ground{8, 6, 300, 180, 33, 2, -1};
    run with(l), without(moved());
    render::indexed_renderer r;
    const int width = 320;
    const auto at = [&](const content::image& image, int x, int y) {
        return image.pixels[static_cast<std::size_t>(y * width + x)];
    };
    // Over the scene there is neither.
    {
        const auto& image = with.drawn(r);
        EXPECT_FALSE(bounds(image.pixels, width, 33));
    }
    ASSERT_TRUE(with.until(phase::page_wait));
    ASSERT_TRUE(without.until(phase::page_wait));
    {
        const auto& image = with.drawn(r);
        // The ground fills its rectangle, inside a frame two units wide in the words' colour.
        const auto ground = bounds(image.pixels, width, 33);
        ASSERT_TRUE(ground);
        EXPECT_EQ(ground->left, 8 + 2);
        EXPECT_EQ(ground->top, 6 + 2);
        EXPECT_EQ(ground->right, 8 + 300 - 1 - 2);
        EXPECT_EQ(ground->bottom, 6 + 180 - 1 - 2);
        for (const auto& [x, y] : {std::pair{8, 6}, std::pair{9, 100}, std::pair{307, 185},
                                   std::pair{150, 7}, std::pair{150, 184}, std::pair{306, 50}})
            EXPECT_EQ(at(image, x, y), 77) << "the frame at " << x << "," << y;
        EXPECT_NE(at(image, 7, 100), 77);
        EXPECT_NE(at(image, 308, 100), 77);
        EXPECT_NE(at(image, 150, 5), 77);
        EXPECT_NE(at(image, 150, 186), 77);
        // The heading: the title's four letters, from its place.
        for (int x = 40; x < 40 + 16; ++x)
            for (int y = 12; y < 12 + 5; ++y)
                EXPECT_EQ(at(image, x, y), 77) << x << "," << y;
        EXPECT_EQ(at(image, 39, 12), 33);
        EXPECT_EQ(at(image, 56, 12), 33);
        EXPECT_EQ(at(image, 40, 11), 33);
        // The words lie on the ground, where the record puts the page.
        EXPECT_EQ(at(image, 17, 23), 77);
        EXPECT_EQ(at(image, 16, 23), 33);
    }
    {
        // A record without them draws the page as it was: no ground, no heading.
        const auto& image = without.drawn(r);
        EXPECT_FALSE(bounds(image.pixels, width, 33));
        EXPECT_NE(at(image, 40, 12), 77);
        const auto words = bounds(image.pixels, width, 77);
        ASSERT_TRUE(words);
        EXPECT_EQ(words->left, 17);
        EXPECT_EQ(words->top, 23);
    }
    // A page with no title has no heading.
    {
        auto a = assets_for(l);
        a.page.closing_title.clear();
        run untitled(std::move(a), core::shared_rng(7));
        ASSERT_TRUE(untitled.until(phase::page_wait));
        const auto& image = untitled.drawn(r);
        EXPECT_EQ(at(image, 40, 12), 33);
        EXPECT_EQ(at(image, 17, 23), 77);
    }
    // A ground with a foot ends that far under the page's last line: the page is at row 23, and
    // its four lines and two blank ones are 5 units each, so the last line ends before row 53.
    {
        auto footed = l;
        footed.page_panel->foot = 4;
        run shorter(footed);
        ASSERT_TRUE(shorter.until(phase::page_wait));
        ASSERT_EQ(shorter.screen->lines().size(), 4u);
        const auto& image = shorter.drawn(r);
        const auto ground = bounds(image.pixels, width, 33);
        ASSERT_TRUE(ground);
        EXPECT_EQ(ground->top, 6 + 2);
        EXPECT_EQ(ground->bottom, 53 + 4 - 1 - 2);
        EXPECT_EQ(at(image, 150, 53 + 4 - 1), 77) << "the frame's foot";
        EXPECT_NE(at(image, 150, 53 + 4), 77);
        // ... but never under its own bottom.
        footed.page_panel->foot = 4000;
        run tall(footed);
        ASSERT_TRUE(tall.until(phase::page_wait));
        const auto whole = bounds(tall.drawn(r).pixels, width, 33);
        ASSERT_TRUE(whole);
        EXPECT_EQ(whole->bottom, 6 + 180 - 1 - 2);
    }
    // Once the page is gone, so are they.
    with.session.tap("key:return");
    ASSERT_TRUE(with.until(phase::planet_in));
    EXPECT_FALSE(bounds(with.drawn(r).pixels, width, 33));
}

TEST(ending_layout, an_outcome_with_a_cut_of_its_own_rises_instead_of_the_planet) {
    auto in = original_json();
    in["outcomes"][1]["cut"] = {2, 1, 3, 2};
    const auto read = common::read_ending_layout(in.dump(), "layouts/ending.json");
    ASSERT_TRUE(read) << read.error().message;
    EXPECT_FALSE(read->outcomes[0].cut);
    ASSERT_TRUE(read->outcomes[1].cut);
    EXPECT_EQ(*read->outcomes[1].cut, (std::array<int, 4>{2, 1, 3, 2}));
    in["outcomes"][1]["cut"] = {2, 1, 0, 2};
    const auto none = common::read_ending_layout(in.dump(), "layouts/ending.json");
    ASSERT_FALSE(none);
    EXPECT_NE(none.error().message.find("outcome 1: 'cut' must be at least a unit"),
              std::string::npos)
        << none.error().message;
    in["outcomes"][1]["cut"] = {2, 1, 3};
    EXPECT_FALSE(common::read_ending_layout(in.dump(), "layouts/ending.json"));

    // A picture whose every unit says where it is: 10 across, 6 down.
    content::image picture;
    picture.width = 10, picture.height = 6;
    for (int i = 0; i < 60; ++i)
        picture.pixels.push_back(static_cast<std::uint8_t>(i + 1));
    auto l = original();
    l.planet.cut_x = 1, l.planet.cut_y = 0, l.planet.width = 4, l.planet.height = 5;
    l.outcomes[1].cut = std::array<int, 4>{2, 1, 3, 2};
    const auto planet = common::ending_planet_of(picture, l, 0);
    EXPECT_EQ(planet.width, 4);
    EXPECT_EQ(planet.height, 5);
    EXPECT_EQ(planet.pixels.front(), 2);
    EXPECT_EQ(planet.pixels.back(), 4 * 10 + 4 + 1);
    const auto own = common::ending_planet_of(picture, l, 1);
    EXPECT_EQ(own.width, 3);
    EXPECT_EQ(own.height, 2);
    EXPECT_EQ(own.pixels, (std::vector<std::uint8_t>{13, 14, 15, 23, 24, 25}));
    EXPECT_EQ(common::ending_planet_of(picture, l, 7).width, 4)
        << "past the list: the last outcome's, which has no cut of its own, so the planet's";
    // A variant outside the list is kept within it, as the fades are, so the cut is the last or
    // the first outcome's own.
    l.outcomes[2].cut = std::array<int, 4>{0, 0, 2, 2};
    EXPECT_EQ(common::ending_planet_of(picture, l, 7).width, 2) << "past the list: the last's";
    EXPECT_EQ(common::ending_planet_of(picture, l, -3).width, 4) << "before it: the first's";

    // The catalogue does not offer an ending one of whose outcomes is cut from outside its picture.
    ending_parts fits;
    fits.own_cut_ = std::array<int, 4>{300, 190, 20, 10};
    EXPECT_TRUE(common::ending_parts_of(fits));
    EXPECT_TRUE(pack::content_makes(fits, "ending"));
    ending_parts outside;
    outside.own_cut_ = std::array<int, 4>{300, 190, 21, 10};
    const auto parts = common::ending_parts_of(outside);
    ASSERT_FALSE(parts);
    EXPECT_NE(parts.error().message.find("outcome 2 is not cut from inside its picture"),
              std::string::npos)
        << parts.error().message;
    EXPECT_FALSE(pack::content_makes(outside, "ending"));
}

// ------------------------------------------------------------------- outcomes declared by name

TEST(ending_layout, the_originals_declare_their_three_outcomes_by_name) {
    const auto l = supply::original_ending_layout(test_fades());
    ASSERT_EQ(l.outcomes.size(), 3u);
    const std::array<const char*, 3> names{"foothold", "safe_haven", "supremacy"};
    for (std::size_t i = 0; i < 3; ++i) {
        EXPECT_EQ(l.outcomes[i].name, names[i]);
        EXPECT_TRUE(l.outcomes[i].paragraphs.empty()) << "the page is the game's rules'";
        EXPECT_TRUE(l.outcomes[i].scene.empty()) << "the scene is the ending's own";
        EXPECT_EQ(l.outcome_index(names[i], 0), static_cast<int>(i));
    }
    // Two passes each, the fades the original runs: first three or four at once, then three.
    EXPECT_EQ(l.outcomes[0].passes[0], (std::vector<int>{9, 11, 7}));
    EXPECT_EQ(l.outcomes[0].passes[1], (std::vector<int>{10, 12, 8}));
    EXPECT_EQ(l.outcomes[1].passes[0], (std::vector<int>{3, 5, 1}));
    EXPECT_EQ(l.outcomes[1].passes[1], (std::vector<int>{4, 6, 2}));
    EXPECT_EQ(l.outcomes[2].passes[0], (std::vector<int>{3, 5, 1, 0}));
    EXPECT_EQ(l.outcomes[2].passes[1], (std::vector<int>{4, 6, 2}));
}

TEST(ending_layout, an_outcome_is_found_by_name_or_by_its_number_kept_within_the_list) {
    auto l = original();
    EXPECT_EQ(l.outcome_index("safe_haven", 0), 1); // (a name beats the number)
    EXPECT_EQ(l.outcome_index("", 2), 2);
    EXPECT_EQ(l.outcome_index("", 7), 2) << "past the list is its last";
    EXPECT_EQ(l.outcome_index("", -3), 0);
    EXPECT_EQ(l.outcome_index("no_such", 0), -1);
    l.outcomes.clear();
    EXPECT_EQ(l.outcome_index("", 0), -1);
}

TEST(ending_layout, a_record_declares_any_number_of_outcomes_with_their_own_words_and_scene) {
    auto in = original_json();
    in["outcomes"] = nlohmann::json::array(
        {{{"name", "stranded"},
          {"passes", {{0}, {1}}},
          {"paragraphs", {"WE ARE HERE.", "WE STAY."}},
          {"prompt", "PRESS A KEY"},
          {"scene", "stranded_scene"}},
         {{"name", "home"}, {"passes", {{1}, {0}}}},
         nlohmann::json::array({nlohmann::json::array({0, 1}), nlohmann::json::array()}),
         {{"passes", nlohmann::json::array({nlohmann::json::array(), nlohmann::json::array()})}}});
    const auto read = common::read_ending_layout(in.dump(), "layouts/ending.json");
    ASSERT_TRUE(read) << read.error().message;
    ASSERT_EQ(read->outcomes.size(), 4u);
    EXPECT_EQ(read->outcomes[0].name, "stranded");
    EXPECT_EQ(read->outcomes[0].paragraphs, (std::vector<std::string>{"WE ARE HERE.", "WE STAY."}));
    EXPECT_EQ(read->outcomes[0].prompt, "PRESS A KEY");
    EXPECT_EQ(read->outcomes[0].scene, "stranded_scene");
    EXPECT_EQ(read->outcomes[1].passes[0], (std::vector<int>{1}));
    EXPECT_EQ(read->outcomes[2].name, "");
    EXPECT_EQ(read->outcomes[2].passes[0], (std::vector<int>{0, 1}));
    EXPECT_EQ(read->outcome_index("home", 0), 1);
    EXPECT_EQ(read->outcome_index("stranded", 3), 0);
    // One outcome is enough; sixteen are the most.
    in["outcomes"] = nlohmann::json::array({{{"name", "only"}, {"passes", {{0}, {0}}}}});
    EXPECT_TRUE(common::read_ending_layout(in.dump(), "layouts/ending.json"));
    in["outcomes"] = nlohmann::json::array();
    for (int i = 0; i < 16; ++i)
        in["outcomes"].push_back({{"name", "o" + std::to_string(i)}, {"passes", {{0}, {0}}}});
    EXPECT_TRUE(common::read_ending_layout(in.dump(), "layouts/ending.json"));
    in["outcomes"].push_back({{"name", "o16"}, {"passes", {{0}, {0}}}});
    EXPECT_FALSE(common::read_ending_layout(in.dump(), "layouts/ending.json"));
}

TEST(ending_layout, a_declared_outcome_that_is_wrong_is_refused_naming_the_file_and_the_place) {
    const auto refused = [](const std::function<void(nlohmann::json&)>& change) {
        auto in = original_json();
        in["outcomes"] = nlohmann::json::array(
            {{{"name", "a"}, {"passes", {{0}, {1}}}}, {{"name", "b"}, {"passes", {{0}, {1}}}}});
        change(in["outcomes"]);
        const auto read = common::read_ending_layout(in.dump(), "layouts/ending.json");
        return read ? std::string() : read.error().message;
    };
    const auto has = [](const std::string& text, const char* part) {
        return text.find(part) != std::string::npos;
    };
    EXPECT_TRUE(has(refused([](auto& o) { o[1]["name"] = "a"; }),
                    "layouts/ending.json: outcome 1: the name 'a' is given twice"));
    EXPECT_TRUE(
        has(refused([](auto& o) { o[1]["name"] = "no spaces"; }), "'name' must be a plain name"));
    EXPECT_TRUE(has(refused([](auto& o) { o[0]["colour"] = 3; }),
                    "outcome 0: there is nothing called 'colour'"));
    EXPECT_TRUE(
        has(refused([](auto& o) { o[0].erase("passes"); }), "outcome 0: 'passes' is needed"));
    EXPECT_TRUE(has(refused([](auto& o) { o[0]["paragraphs"] = nlohmann::json::array(); }),
                    "'paragraphs' must be a list of 1 to 32 paragraphs"));
    EXPECT_TRUE(has(refused([](auto& o) { o[0]["paragraphs"] = {1}; }),
                    "a paragraph must be words of at most 1000 bytes"));
    EXPECT_TRUE(has(refused([](auto& o) { o[0]["paragraphs"] = {std::string(1001, 'A')}; }),
                    "a paragraph must be words of at most 1000 bytes"));
    EXPECT_TRUE(has(refused([](auto& o) { o[0]["prompt"] = "PRESS"; }),
                    "outcome 0: 'prompt' goes with 'paragraphs'"));
    EXPECT_TRUE(
        has(refused([](auto& o) { o[0]["scene"] = "../x"; }), "'scene' must be a plain name"));
    EXPECT_TRUE(has(refused([](auto& o) { o[0]["passes"] = {{9}, {0}}; }),
                    "outcome 0: a pass names a fade by its place in 'fades', from 0 to 1"));
    EXPECT_TRUE(has(refused([](auto& o) { o = nlohmann::json::array(); }),
                    "'outcomes' must be a list of 1 to 16 outcomes"));
}

TEST(ending_layout, an_outcome_past_the_originals_three_runs_its_own_fades) {
    // Four outcomes; the fourth turns the glow only blue, and an outcome past the list is the last.
    auto l = original();
    l.outcomes.push_back({"fourth", {std::vector<int>{1}, std::vector<int>{}}, {}, {}, {}, {}});
    l.outcomes[0].passes = {std::vector<int>{0}, std::vector<int>{}};
    for (const int variant : {3, 9}) {
        auto a = assets_for(l);
        a.variant = variant;
        a.page.closing_title.clear();
        auto made = std::make_unique<ending_screen>(std::move(a), core::shared_rng(3));
        auto* screen = made.get();
        games::session session{block_font(), games::ui::default_bindings()};
        session.screens().push(std::make_unique<ending_screen>(assets_for(l), core::shared_rng(1)));
        session.screens().push(std::move(made));
        for (int i = 0; i < 20000 && screen->current() != phase::hold; ++i)
            if (screen->current() == phase::page_wait)
                session.tap("key:return");
            else
                session.tick();
        ASSERT_EQ(screen->current(), phase::hold) << variant;
        EXPECT_EQ(screen->colour(50)[0], 40) << variant << ": the red fade is not run";
        EXPECT_GT(screen->colour(63)[2], 50) << variant << ": the blue one is";
    }
}

// ------------------------------------------------------------------ an outcome of the picture alone

TEST(ending_layout, an_outcome_that_gives_only_its_picture_has_no_page_and_can_be_left) {
    auto a = assets_for(original());
    a.page = {};
    a.page.picture_only = true;
    run shown(std::move(a), core::shared_rng(7));
    bool page_seen = false, held = false;
    int ticks = 0;
    for (; ticks < 40000 && shown.session.screens().top() == shown.screen; ++ticks) {
        const auto now = shown.screen->current();
        page_seen = page_seen || now == phase::page_in || now == phase::page_wait ||
                    now == phase::page_out;
        if (now == phase::hold) {
            held = true;
            shown.session.tap("key:return"); // (a key leaves the held picture)
        } else {
            shown.session.tick();
        }
    }
    EXPECT_FALSE(page_seen) << "an outcome with no words has no page";
    EXPECT_TRUE(held) << "the planet still rises and its colours still change";
    EXPECT_NE(shown.session.screens().top(), shown.screen) << "the ending is left, in " << ticks;
}

TEST(ending_layout, the_second_pass_runs_where_the_first_has_no_fades) {
    auto l = original();
    for (auto& outcome : l.outcomes)
        outcome.passes = {std::vector<int>{}, std::vector<int>{1}};
    run of(l);
    ASSERT_TRUE(of.until(phase::closing_wait));
    EXPECT_GT(of.screen->colour(63)[2], 50);
}

// ------------------------------------------------------------------ a scene without an end

TEST(ending_layout, a_key_ends_a_flip_book_without_words_and_no_scene_that_ends_by_itself) {
    const auto book = supply::read_flipbook_scene(
        R"({"picture": "a.png", "at": [0, 0], "frames": [[0, 0, 2, 2]], "loop": [0],
            "ticks_a_frame": 3})",
        "scenes/2d/ending.json", [](const std::string&) -> core::result<content::image> {
            content::image out;
            out.width = out.height = 2;
            out.pixels.assign(4, scene_ink);
            return out;
        });
    ASSERT_TRUE(book) << book.error().message;
    auto a = assets_for(original());
    a.page.narration.clear();
    auto with_book = a;
    with_book.scene = std::make_shared<const formats::pan_file>(*book);
    run endless(std::move(with_book), core::shared_rng(7));
    run ending(std::move(a), core::shared_rng(7));
    for (int i = 0; i < 100; ++i)
        endless.session.tick(), ending.session.tick();
    ASSERT_EQ(endless.screen->current(), phase::scene);
    endless.session.tap("key:return"), ending.session.tap("key:return");
    EXPECT_EQ(endless.screen->current(), phase::page_in);
    EXPECT_EQ(ending.screen->current(), phase::scene) << "it plays to its end, as the originals'";
    EXPECT_TRUE(ending.until(phase::page_in));
    EXPECT_TRUE(endless.until(phase::closing_wait));
}

// --------------------------------------------------------------------- an ending in full colour

namespace {

/// A picture in full colour, `width` by `height`, all of `colour` (red, green, blue, alpha).
content::image full_picture(int width, int height, const std::array<std::uint8_t, 4>& colour) {
    content::image out;
    out.format = content::pixel_format::rgba8;
    out.width = width, out.height = height;
    for (int i = 0; i < width * height; ++i)
        out.pixels.insert(out.pixels.end(), colour.begin(), colour.end());
    return out;
}

/// What the display shows at the unit (`x`, `y`) of `of` drawn on `r`.
content::rgb seen(run& of, render::renderer& r, int x, int y) {
    const auto& shown = of.drawn(r);
    const auto at = static_cast<std::size_t>(y * shown.width + x);
    if (shown.format == content::pixel_format::indexed8)
        return shown.pal->colors[shown.pixels[at]];
    return {shown.pixels[at * 4], shown.pixels[at * 4 + 1], shown.pixels[at * 4 + 2]};
}

/// The test's ending with a planet in full colour and a glow over the left of it, no stars seen.
ending_screen::assets full_assets(const ending_layout& l) {
    auto a = assets_for(l);
    for (std::size_t i = 0; i < 256; ++i) // (greys, so that each has a nearest entry of its own)
        a.palette_picture.pal->colors[i] = {static_cast<std::uint8_t>(i),
                                            static_cast<std::uint8_t>(i),
                                            static_cast<std::uint8_t>(i)};
    a.star_tables.colours = {};
    a.planet = full_picture(5, 4, {40, 80, 120, 255});
    a.planet_glow = full_picture(5, 4, {240, 200, 0, 255});
    for (std::size_t i = 0; i < 20; ++i)
        if (i % 5 >= 2)
            a.planet_glow->pixels[i * 4 + 3] = 0;
    return a;
}

} // namespace

TEST(ending_full_colour, the_glow_comes_over_the_planet_as_the_fades_run) {
    const auto l = original();
    run of(full_assets(l), core::shared_rng(7));
    render::two_plane_renderer r(1, l.space);
    ASSERT_TRUE(of.until(phase::fades));
    const int x = l.planet.x, y = of.screen->planet_y() + 1;
    const content::rgb planet{40, 80, 120}, glow{240, 200, 0};
    EXPECT_EQ(of.screen->glow(), 0);
    EXPECT_EQ(seen(of, r, x, y), planet);
    for (int i = 0; i < 64; ++i)
        of.session.tick();
    EXPECT_NEAR(seen(of, r, x, y).r, 140, 4) << "half the fades have run";
    EXPECT_EQ(seen(of, r, x + 3, y), planet) << "the glow is clear there";
    ASSERT_TRUE(of.until(phase::closing_wait));
    EXPECT_EQ(seen(of, r, x, y), glow);
    EXPECT_EQ(seen(of, r, x + 3, y), planet);
}

TEST(ending_full_colour, an_outcome_without_fades_shows_the_glow_too) {
    auto l = original();
    for (auto& outcome : l.outcomes)
        outcome.passes = {};
    run of(full_assets(l), core::shared_rng(7));
    ASSERT_TRUE(of.until(phase::closing_wait));
    EXPECT_EQ(of.screen->glow(), 255);
}

TEST(ending_full_colour, a_display_of_256_colours_takes_the_nearest_that_do_not_change) {
    const auto l = original();
    auto a = full_assets(l);
    // The words' entry is the very colour of the planet, but it is black before they come in.
    a.palette_picture.pal->colors[static_cast<std::size_t>(l.text_colour)] = {40, 80, 120};
    run of(std::move(a), core::shared_rng(7));
    render::indexed_renderer r;
    ASSERT_TRUE(of.until(phase::fades));
    const auto at = seen(of, r, l.planet.x, of.screen->planet_y() + 1);
    EXPECT_EQ(at.r, at.g) << "one of the greys";
    EXPECT_NEAR(at.g, 80, 6);
}

TEST(ending_full_colour, the_words_fade_in_over_what_is_behind_them) {
    auto l = original();
    l.page.at = {20, 20};
    auto a = full_assets(l);
    // The scene fills the space with one colour, partly clear over the black ground.
    auto scene = std::make_shared<formats::pan_file>(*scene_at(0, 0));
    scene->sprites[0] = full_picture(320, 200, {200, 100, 50, 255});
    a.scene = scene;
    run of(std::move(a), core::shared_rng(7));
    render::two_plane_renderer r(1, l.space);
    ASSERT_TRUE(of.until(phase::page_in));
    const content::rgb behind{200, 100, 50};
    EXPECT_EQ(seen(of, r, 20, 20), behind) << "the words are not there yet";
    for (int i = 0; i < 32; ++i)
        of.session.tick();
    // (The words are green: 0, 63, 0.)
    const auto half = seen(of, r, 20, 20);
    EXPECT_NEAR(half.r, 100, 8);
    EXPECT_NEAR(half.g, 178, 8);
    EXPECT_EQ(seen(of, r, 300, 190), behind);
    ASSERT_TRUE(of.until(phase::page_wait));
    EXPECT_EQ(seen(of, r, 20, 20), (content::rgb{0, 255, 0}));
}

TEST(ending_full_colour, a_partly_clear_scene_is_laid_over_the_ground_by_its_alpha) {
    const auto l = original();
    auto a = assets_for(l); // (its planet is a palette picture: the two kinds may be mixed)
    a.palette_picture.pal->colors[0] = {0, 0, 0};
    a.star_tables.colours = {};
    auto scene = std::make_shared<formats::pan_file>(*scene_at(5, 6));
    scene->sprites[0] = full_picture(3, 2, {200, 100, 50, 128});
    a.scene = scene;
    run of(std::move(a), core::shared_rng(7));
    render::two_plane_renderer r(1, l.space);
    for (int i = 0; i < 40; ++i)
        of.session.tick();
    EXPECT_NEAR(seen(of, r, 5, 6).r, 100, 2);
    EXPECT_EQ(seen(of, r, 8, 6), (content::rgb{0, 0, 0}));
    ASSERT_TRUE(of.until(phase::closing_wait));
    const auto c = of.screen->colour(planet_ink);
    EXPECT_EQ(seen(of, r, l.planet.x, of.screen->planet_y() + 1),
              content::palette::from_vga6(static_cast<std::uint8_t>(c[0]),
                                          static_cast<std::uint8_t>(c[1]),
                                          static_cast<std::uint8_t>(c[2])));
}

TEST(ending_full_colour, a_pack_gives_its_pictures_and_colours) {
    const auto png = [](const content::image& image) {
        const auto bytes = formats::encode_png(image);
        EXPECT_TRUE(bytes);
        return bytes ? *bytes : core::byte_vector{};
    };
    const auto pack_of = [&](const content::image& glow) {
        auto files = std::make_unique<vfs::vfs>();
        auto source =
            vfs::directory_source::open(std::string(STARSPEED_SOURCE_DIR) + "/tests/fixtures/pack");
        EXPECT_TRUE(source);
        if (source)
            files->mount("pack", std::move(*source));
        auto more = std::make_unique<vfs::memory_source>();
        auto record = original_json();
        record["fonts"] = "body";
        record["text_font"] = record["title_font"] = 0;
        more->add("layouts/ending.json", std::string_view(record.dump()));
        more->add(
            "colours.json",
            std::string_view(R"({"named_colours": {"ink": {"rgb": [1, 2, 3], "entry": 10}}})"));
        more->add("pictures/ending.png", png(full_picture(320, 200, {40, 80, 120, 255})));
        more->add("pictures/ending_glow.png", png(glow));
        more->add("scenes/2d/ending.json",
                  std::string_view(R"({"picture": "sky.png", "at": [0, 0], "frames": [[0, 0, 4, 4]],
                                       "loop": [0], "ticks_a_frame": 9})"));
        more->add("scenes/2d/sky.png", png(full_picture(4, 4, {9, 8, 7, 100})));
        files->mount("more", std::move(more));
        return files;
    };
    const auto files = pack_of(full_picture(320, 200, {240, 200, 0, 90}));
    const auto content = pack::read_pack_content(*files);
    ASSERT_TRUE(content) << content.error().message;
    const auto parts = common::ending_parts_of(**content);
    ASSERT_TRUE(parts) << parts.error().message;
    ASSERT_TRUE(parts->glow && parts->colours);
    EXPECT_EQ(parts->colours->colors[10], (content::rgb{1, 2, 3}));
    EXPECT_EQ(parts->scene->sprites[0].format, content::pixel_format::rgba8);
    const auto planet = common::ending_planet_of(*parts->picture, *(*content)->ending().layout, 0);
    EXPECT_TRUE(planet.valid());
    EXPECT_EQ(planet.format, content::pixel_format::rgba8);
    // (A talk draws no scene in full colour, so it is not given one.)
    EXPECT_FALSE((*content)->animation("ending"));
    EXPECT_TRUE(pack::content_makes(**content, "ending"));

    const auto small = pack_of(full_picture(300, 200, {240, 200, 0, 90}));
    const auto wrong = pack::read_pack_content(*small);
    ASSERT_TRUE(wrong) << wrong.error().message;
    const auto refused = common::ending_parts_of(**wrong);
    ASSERT_FALSE(refused);
    EXPECT_NE(refused.error().message.find("ending_glow.png"), std::string::npos);
}

TEST(ending_layout, a_text_colour_that_is_no_entry_is_faded_to_as_it_is) {
    const ui::colour_names names{{"gold", {240, 201, 61}}};
    auto in = original_json();
    in["text_colour"] = "gold";
    in.erase("text_shade");
    const auto read = common::read_ending_layout(in.dump(), "x.json", &names);
    ASSERT_TRUE(read) << read.error().message;
    EXPECT_EQ(read->text_colour, ui::own_colour({240, 201, 61}));
    in["text_colour"] = "tin";
    EXPECT_FALSE(common::read_ending_layout(in.dump(), "x.json", &names));
    in["text_colour"] = 10;
    EXPECT_FALSE(common::read_ending_layout(in.dump(), "x.json", &names))
        << "an entry needs its shade";
    auto l = *read;
    l.fonts = original().fonts;
    l.page.at = {20, 20};
    const content::rgb behind{200, 100, 50};
    for (const bool full : {false, true}) {
        SCOPED_TRACE(full);
        auto a = assets_for(l);
        if (full) {
            auto scene = std::make_shared<formats::pan_file>(*scene_at(0, 0));
            scene->sprites[0] = full_picture(320, 200, {behind.r, behind.g, behind.b, 255});
            a.scene = scene;
        }
        run of(std::move(a), core::shared_rng(7));
        std::unique_ptr<render::renderer> r;
        if (full)
            r = std::make_unique<render::two_plane_renderer>(1, l.space);
        else
            r = std::make_unique<render::indexed_renderer>(l.space);
        ASSERT_TRUE(of.until(phase::page_in));
        const auto before = seen(of, *r, 20, 20);
        EXPECT_EQ(before, full ? behind : content::rgb{}) << "the words are not there yet";
        ASSERT_TRUE(of.until(phase::page_wait));
        EXPECT_EQ(seen(of, *r, 20, 20), (content::rgb{240, 201, 61}));
    }
}

TEST(ending_layout, a_text_colour_left_no_entry_does_not_change_the_one_the_pictures_are_drawn_in) {
    auto l = original();
    l.text_colour = ui::own_colour({240, 201, 61});
    l.page.at = {20, 20};
    auto a = assets_for(l);
    // (The planet is drawn in every entry; the nearest to the words' colour is 200.)
    a.planet.width = 256, a.planet.height = 1;
    a.planet.pixels.resize(256);
    for (std::size_t i = 0; i < 256; ++i)
        a.planet.pixels[i] = static_cast<std::uint8_t>(i);
    a.palette_picture.pal->colors[200] = {240, 200, 60};
    run of(std::move(a), core::shared_rng(7));
    render::indexed_renderer r(l.space);
    const std::array<int, 3> as_it_is{60, 50, 15};
    EXPECT_EQ(of.screen->colour(200), as_it_is);
    ASSERT_TRUE(of.until(phase::page_in));
    EXPECT_NE(of.drawn(r).pixels[20 * 320 + 20], 200) << "the words are not there yet";
    ASSERT_TRUE(of.until(phase::page_wait));
    EXPECT_EQ(of.screen->colour(200), as_it_is);
    EXPECT_EQ(of.drawn(r).pixels[20 * 320 + 20], 200);
}
