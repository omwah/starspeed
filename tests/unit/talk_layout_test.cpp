// The conversation's translator display laid out by its record: every part drawn and hit where the
// record puts it, at 320 by 200 and at 1280 by 720, and the record's JSON form.
#include "formats/modern/png.h"
#include "games/common/present/presentation.h"
#include "games/common/screens/screens.h"
#include "games/common/session.h"
#include "games/common/supply/talk_content.h"
#include "games/common/ui/colour_places.h"
#include "games/common/ui/ui.h"
#include "games/dos16/present/original_presentation.h"
#include "games/wide/pack/pack_content.h"
#include "games/wide/pack/withheld_screens.h"
#include "games/wide/supply/flipbook_scene.h"
#include "games/wide/supply/talk_layout_json.h"
#include "render/two_plane_renderer.h"
#include "vfs/vfs.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <fstream>
#include <functional>
#include <gtest/gtest.h>
#include <iterator>
#include <map>
#include <memory>
#include <nlohmann/json.hpp>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

using namespace starspeed;
using namespace starspeed::games;
using layout = screens::talk_layout;

namespace {

// The colours the test's pictures and layout are drawn in.
enum colour : int {
    scroll_up_colour = 101,
    scroll_down_colour = 102,
    button_colour = 103,
    lit_colour = 104, // (the lit scroll buttons' ground, which flashes)
    button_lit_colour = 106,
    choice_flash = 107,
    below_light = 108,
    bar_colour = 110,
    button_area_colour = 111,
    window_colour = 112,
    text_colour = 113,
    label_colour = 114,
    shadow_colour = 115,
    clear_colour = 116,
    scene_colour = 117,
    above_light = 118,
    arrow_flash = 119,
    up_lit_mark = 121, // (the last column of the lit scroll buttons tells them apart)
    down_lit_mark = 122,
};

std::string read_text(const std::string& path) {
    std::ifstream in(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), {}};
}

content::font make_font() {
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

/// A node with three choices on the left and two on the right, saying nine lines; and a reply with
/// one choice on the right.
std::shared_ptr<const formats::dialog_bin>
make_bin(const std::string& first = "1\r2\r3\r4\r5\r6\r7\r8\r9",
         const std::string& last_button = "S") {
    const std::vector<std::string> texts{first, "A", "B", "C", "R", last_button, "Z"};
    std::string pool;
    std::vector<int> at;
    for (const auto& t : texts) {
        at.push_back(static_cast<int>(pool.size()));
        pool += t;
        pool.push_back('\0');
    }
    auto put = [](std::vector<std::uint8_t>& f, int v) {
        f.push_back(static_cast<std::uint8_t>(v)), f.push_back(static_cast<std::uint8_t>(v >> 8));
    };
    std::vector<std::uint8_t> f;
    put(f, 2);
    auto node = [&](std::vector<int> left, std::vector<int> right, int prose) {
        const int lc = static_cast<int>(left.size()), rc = static_cast<int>(right.size());
        left.resize(6, 0xFFFF), right.resize(2, 0xFFFF);
        for (int w : left)
            put(f, w);
        for (int w : right)
            put(f, w);
        put(f, prose), put(f, lc), put(f, rc);
    };
    node({at[1], at[2], at[3]}, {at[4], at[5]}, at[0]);
    node({}, {at[4]}, at[6]);
    put(f, static_cast<int>(pool.size() - 1));
    f.insert(f.end(), pool.begin(), pool.end());
    auto bin = formats::parse_dialog_bin(f);
    EXPECT_TRUE(bin) << (bin ? "" : bin.error().message);
    return std::make_shared<const formats::dialog_bin>(*bin);
}

std::shared_ptr<const dialog::conversation> make_conversation() {
    auto c = dialog::parse_conversation(nlohmann::json::parse(R"({
      "bin": "x.bin", "start": [ { "state": "menu" } ],
      "states": {
        "menu": { "node": 0, "remember": true, "choices": [ { "target": "reply" }, { "target": "reply" },
                  { "target": "reply" }, { "target": "reply" }, { "target": "$end" } ] },
        "reply": { "node": 1, "choices": [ { "target": "$previous" } ] } } })"));
    EXPECT_TRUE(c) << (c ? "" : c.error().message);
    return std::make_shared<const dialog::conversation>(*c);
}

/// A layout of the test's own at 320 by 200, its parts apart from each other.
layout base_layout() {
    layout l;
    l.scene = {4, 4};
    l.clear_colour = clear_colour;
    l.terrains = {{3, false, {{200, 4, 1}}}};
    l.window = {60, 30, 120, 60};
    l.window_colour = window_colour;
    l.text_x = 64;
    l.text_depth = 20;
    l.centred_width = 100;
    l.text_colour = text_colour;
    l.bar = {{60, 100, 150, 10}, bar_colour};
    l.button_area = {{230, 30, 60, 40}, button_area_colour};
    l.scroll_up_at = {40, 30};
    l.scroll_down_at = {40, 50};
    const std::array<layout::point, 10> corners{{{40, 130},
                                                 {40, 150},
                                                 {60, 130},
                                                 {60, 145},
                                                 {60, 160},
                                                 {120, 130},
                                                 {120, 145},
                                                 {120, 160},
                                                 {240, 130},
                                                 {240, 150}}};
    for (std::size_t i = 0; i < corners.size(); ++i) {
        const auto c = corners[i];
        l.places[i] = {c.x - 1, c.x + 12, c.y - 1, c.y + 8, c};
    }
    l.probe = {3, 2};
    l.arrangements.assign(21, 0);
    layout::moves_of_arrangement moves(10);
    for (int p = 1; p <= 10; ++p) {
        auto& m = moves[static_cast<std::size_t>(p - 1)];
        m = {p > 1 ? p - 1 : 0, p < 10 ? p + 1 : 0, p + 3 <= 10 ? p + 3 : 0, p > 3 ? p - 3 : 0};
    }
    l.moves = {moves};
    l.scroll_up_cut = {0, 0, 8, 8};
    l.scroll_down_cut = {8, 0, 8, 8};
    l.button_cut = {16, 0, 10, 6};
    l.scroll_up_lit_cut = {0, 8, 8, 8};
    l.scroll_down_lit_cut = {8, 8, 8, 8};
    l.button_lit_cut = {16, 8, 10, 6};
    l.left_label = {14, 1};
    l.right_label_x = 256;
    l.right_label_dy = 1;
    l.shadow = {1, 1};
    l.label_colour = label_colour;
    l.label_shadow = shadow_colour;
    l.lit_inset = {4, 3};
    l.choice_colour = button_lit_colour;
    l.choice_flash = choice_flash;
    l.arrow_colour = lit_colour;
    l.arrow_flash = arrow_flash;
    l.more_above = {{41, 31, 3, 3}, scroll_up_colour, above_light};
    l.more_below = {{41, 51, 3, 3}, scroll_down_colour, below_light};
    return l;
}

/// The base layout with every part moved by an offset of its own.
layout moved_layout() {
    auto l = base_layout();
    const auto move = [](render::rect& r, int dx, int dy) { r.x += dx, r.y += dy; };
    l.scene = {11, 7};
    move(l.window, 11, -5);
    l.text_x += 9;
    l.text_depth = 26;
    l.centred_width = 90;
    move(l.bar.area, -13, 9);
    move(l.button_area.area, 5, 17);
    l.scroll_up_at = {37, 37};
    l.scroll_down_at = {57, 39};
    l.more_above.area = {40, 39, 3, 3};
    l.more_below.area = {59, 43, 3, 3};
    for (int p = 1; p <= 10; ++p) {
        auto& place = l.places[static_cast<std::size_t>(p - 1)];
        const int dx = 2 * p + 1, dy = p % 3 + 1;
        place.left += dx, place.right += dx, place.top += dy, place.bottom += dy;
        place.corner.x += dx, place.corner.y += dy;
    }
    l.probe = {5, 3};
    l.scroll_up_cut = {2, 1, 8, 8};
    l.scroll_down_cut = {13, 2, 8, 8};
    l.button_cut = {25, 3, 10, 6};
    l.scroll_up_lit_cut = {3, 13, 8, 8};
    l.scroll_down_lit_cut = {14, 15, 8, 8};
    l.button_lit_cut = {27, 17, 10, 6};
    l.left_label = {15, 3};
    l.right_label_x = 279;
    l.right_label_dy = 2;
    l.shadow = {2, 2};
    l.lit_inset = {5, 4};
    l.terrains = {{3, false, {{210, 4, -1}}}};
    return l;
}

/// The moved layout again, far down and right in a space of 1280 by 720.
layout wide_layout() {
    auto l = moved_layout();
    constexpr int dx = 613, dy = 421;
    l.space = {1280, 720, core::layout_space::pixel_shape::square};
    const auto move = [](render::rect& r) { r.x += dx, r.y += dy; };
    const auto shift = [](layout::point& p) { p.x += dx, p.y += dy; };
    shift(l.scene);
    move(l.window);
    l.text_x += dx;
    move(l.bar.area);
    move(l.button_area.area);
    shift(l.scroll_up_at);
    shift(l.scroll_down_at);
    move(l.more_above.area);
    move(l.more_below.area);
    for (auto& place : l.places) {
        place.left += dx, place.right += dx, place.top += dy, place.bottom += dy;
        shift(place.corner);
    }
    l.right_label_x += dx;
    return l;
}

/// The buttons' picture with each sprite where the layout cuts it from.
std::shared_ptr<const content::image> buttons_for(const layout& l) {
    auto b = std::make_shared<content::image>();
    b->width = 64, b->height = 32;
    b->pixels.assign(static_cast<std::size_t>(b->width * b->height), 0);
    const auto paint = [&](const render::rect& r, int colour, int last_column) {
        for (int y = 0; y < r.h; ++y)
            for (int x = 0; x < r.w; ++x)
                b->pixels[static_cast<std::size_t>((r.y + y) * b->width + r.x + x)] =
                    static_cast<std::uint8_t>(x == r.w - 1 && last_column ? last_column : colour);
    };
    paint(l.scroll_up_cut, scroll_up_colour, 0);
    paint(l.scroll_down_cut, scroll_down_colour, 0);
    paint(l.button_cut, button_colour, 0);
    paint(l.scroll_up_lit_cut, lit_colour, up_lit_mark);
    paint(l.scroll_down_lit_cut, lit_colour, down_lit_mark);
    paint(l.button_lit_cut, button_lit_colour, 0);
    return b;
}

/// The base colours of the scene's picture: every entry its own.
content::palette scene_palette() {
    content::palette p;
    for (int i = 0; i < 256; ++i)
        p.colors[static_cast<std::size_t>(i)] = {static_cast<std::uint8_t>(i),
                                                 static_cast<std::uint8_t>(i / 2),
                                                 static_cast<std::uint8_t>(255 - i)};
    return p;
}

screens::conversation_screen::translator translator_for(const layout& l) {
    screens::conversation_screen::translator t;
    auto backdrop = std::make_shared<content::image>();
    backdrop->width = 30, backdrop->height = 20;
    backdrop->pixels.assign(600, scene_colour);
    backdrop->pal = scene_palette();
    t.backdrop = backdrop;
    auto pan = std::make_shared<formats::pan_file>();
    pan->max_x = 29, pan->max_y = 19;
    pan->control = {0x05, 0x00, 0x03, 0x00, 0x02, 0x15};
    t.pan = pan;
    t.buttons = buttons_for(l);
    t.text_font = make_font();
    t.label_font = make_font();
    t.layout = l;
    return t;
}

/// The two-plane renderer at `k` pixels to a unit.
class two_plane_presentation final : public present::presentation {
public:
    explicit two_plane_presentation(int k) : k_(k) {}
    std::unique_ptr<render::renderer> make_renderer() override {
        return std::make_unique<render::two_plane_renderer>(k_);
    }
    int pixels_per_unit(const core::layout_space&) const override { return k_; }
    std::unique_ptr<present::model_painter> make_painter(const space3d::trig& trig) override {
        return below_->make_painter(trig);
    }

private:
    int k_;
    std::unique_ptr<present::presentation> below_ = present::make_original_presentation();
};

/// A talk on screen with a layout, drawn by the indexed renderer or the two-plane one.
struct talk_run {
    std::map<std::string, std::int64_t> vars;
    std::unique_ptr<two_plane_presentation> drawing;
    std::unique_ptr<session> s;
    screens::conversation_screen* talk = nullptr;
    layout l;
    int k = 1;

    talk_run(const layout& with, bool two_plane, int per_unit, bool centred = false,
             std::shared_ptr<const formats::dialog_bin> bin = make_bin())
        : l(with), k(per_unit) {
        if (two_plane)
            drawing = std::make_unique<two_plane_presentation>(per_unit);
        s = std::make_unique<session>(make_font(), ui::default_bindings(), content::font{},
                                      drawing.get());
        auto made = std::make_unique<screens::conversation_screen>(
            make_conversation(), std::move(bin), vars, "TESTER", nullptr);
        talk = made.get();
        auto t = translator_for(l);
        t.centred = centred;
        talk->set_translator(std::move(t), 3);
        s->screens().push(std::move(made));
        point(0, 0); // (the pointer's first place is not a move)
    }
    const content::image* shown_ = nullptr;
    std::span<const std::uint8_t> indices_;
    /// Draws the screen, a picture of the space `k` times over.
    void draw() {
        shown_ = &s->draw();
        EXPECT_EQ(shown_->width, l.space.width * k);
        EXPECT_EQ(shown_->height, l.space.height * k);
        if (drawing)
            indices_ = dynamic_cast<render::two_plane_renderer&>(s->renderer()).indices(0);
    }
    /// The picture's index at the pixel `px`, `py`.
    int pixel(int px, int py) const {
        const auto i = static_cast<std::size_t>(py * shown_->width + px);
        return drawing ? indices_[i] : shown_->pixels.at(i);
    }
    /// The picture's index at the unit `x`, `y` (or -1 where the unit's pixels differ).
    int at(int x, int y) const {
        const int first = pixel(x * k, y * k);
        return first == pixel(x * k + k - 1, y * k + k - 1) ? first : -1;
    }
    void tick(int n = 1) {
        for (int i = 0; i < n; ++i)
            s->tick();
    }
    /// Puts the pointer on the unit `x`, `y`.
    void point(int x, int y) {
        s->feed({input::input_event::kind::pointer, {}, false, x * k + k / 2, y * k + k / 2});
        s->tick();
    }
    void click() {
        s->feed({input::input_event::kind::button, "mouse:left", true, 0, 0});
        s->tick();
        s->feed({input::input_event::kind::button, "mouse:left", false, 0, 0});
    }
    const layout::place& place(int n) const { return l.places[static_cast<std::size_t>(n - 1)]; }
    void point_at_place(int n) {
        const auto& p = place(n);
        point((p.left + p.right) / 2, (p.top + p.bottom) / 2);
    }
    /// Whether the place's lit button is drawn at its corner (a choice's, or a scroll button's).
    bool lit(int n) {
        const auto& c = place(n).corner;
        if (n == 1)
            return at(c.x + 7, c.y + 1) == up_lit_mark;
        if (n == 2)
            return at(c.x + 7, c.y + 1) == down_lit_mark;
        return at(c.x + 9, c.y + 5) == button_lit_colour || at(c.x + 9, c.y + 5) == choice_flash;
    }
    /// Whether the lit choice at place `n` flashes from the layout's inset of the place.
    bool flashing(int n) {
        const auto& p = place(n);
        const int x = p.left + l.lit_inset.x, y = p.top + l.lit_inset.y;
        return at(x, y) == choice_flash && at(x - 1, y) == button_lit_colour &&
               at(x, y - 1) == button_lit_colour;
    }
    /// Ticks until `seen` holds of a frame (at most `ticks`).
    bool until(const std::function<bool()>& seen, int ticks = 40) {
        for (int i = 0; i < ticks; ++i) {
            tick();
            draw();
            if (seen())
                return true;
        }
        return false;
    }
};

/// Every part of the translator is drawn and hit where `l` puts it.
void check_layout(const layout& l, bool two_plane, int k) {
    SCOPED_TRACE(std::to_string(l.space.width) + " by " + std::to_string(l.space.height) + " at " +
                 std::to_string(k) + (two_plane ? " on two planes" : ""));
    talk_run run(l, two_plane, k);
    // The words are up a tick after the scene; the pointer is put on the right-hand button 9.
    run.point_at_place(9);
    run.tick(8);
    run.draw();
    // The scene and what is under it.
    EXPECT_EQ(run.at(l.scene.x + 1, l.scene.y + 1), scene_colour);
    EXPECT_EQ(run.at(l.scene.x - 1, l.scene.y + 1), clear_colour);
    // The bar, the buttons' ground and the scroll buttons.
    EXPECT_EQ(run.at(l.bar.area.x + 1, l.bar.area.y + 1), bar_colour);
    EXPECT_NE(run.at(l.bar.area.x - 1, l.bar.area.y + 1), bar_colour);
    EXPECT_EQ(run.at(l.button_area.area.x + 1, l.button_area.area.y + 1), button_area_colour);
    EXPECT_NE(run.at(l.button_area.area.x - 1, l.button_area.area.y + 1), button_area_colour);
    EXPECT_EQ(run.at(l.scroll_up_at.x + 6, l.scroll_up_at.y + 6), scroll_up_colour);
    EXPECT_NE(run.at(l.scroll_up_at.x - 1, l.scroll_up_at.y), scroll_up_colour);
    EXPECT_EQ(run.at(l.scroll_down_at.x + 6, l.scroll_down_at.y + 6), scroll_down_colour);
    EXPECT_NE(run.at(l.scroll_down_at.x - 1, l.scroll_down_at.y), scroll_down_colour);
    // The window and its words, from text_x, down to the text's depth.
    EXPECT_EQ(run.at(l.window.x + l.window.w - 2, l.window.y + l.window.h - 2), window_colour);
    EXPECT_EQ(run.at(l.window.x, l.window.y), window_colour);
    EXPECT_EQ(run.at(l.text_x + 1, l.window.y + 1), text_colour);
    EXPECT_EQ(run.at(l.text_x - 1, l.window.y + 1), window_colour);
    const int pitch = make_font().rows_in_units(), lines = l.text_depth / pitch + 1;
    EXPECT_EQ(run.at(l.text_x + 1, l.window.y + (lines - 1) * pitch + 1), text_colour);
    EXPECT_EQ(run.at(l.text_x + 1, l.window.y + lines * pitch + 1), window_colour);
    // The left-hand choices (three of six places) and the right-hand buttons, with their labels.
    for (int n = 3; n <= 8; ++n) {
        const auto& c = run.place(n).corner;
        const int x = c.x + l.left_label.x, y = c.y + l.left_label.y;
        EXPECT_EQ(run.at(c.x + 1, c.y + 1) == button_colour, n <= 5) << n;
        EXPECT_EQ(run.at(x + 1, y + 1) == label_colour, n <= 5) << n;
        EXPECT_EQ(run.at(x + l.shadow.x + 3, y + l.shadow.y + 4) == shadow_colour, n <= 5) << n;
    }
    EXPECT_EQ(run.at(run.place(10).corner.x + 1, run.place(10).corner.y + 1), button_colour);
    for (const int n : {9, 10}) {
        const int y = run.place(n).corner.y + l.right_label_dy;
        EXPECT_EQ(run.at(l.right_label_x + 1, y + 1), label_colour) << n;
        EXPECT_EQ(run.at(l.right_label_x + l.shadow.x + 3, y + l.shadow.y + 4), shadow_colour) << n;
    }
    // The pointer's place is lit, and flashes from the inset; the words below light their arrow.
    EXPECT_TRUE(run.until([&] { return run.lit(9); }));
    EXPECT_TRUE(run.until([&] { return run.flashing(9); }));
    const auto& below = l.more_below.area;
    EXPECT_TRUE(run.until([&] {
        return run.at(below.x, below.y) == below_light &&
               run.at(below.x + below.w, below.y) == scroll_down_colour &&
               run.at(below.x + below.w - 1, below.y + below.h - 1) == below_light;
    }));
    // The terrain's colours turn as the layout says.
    const auto& turn = l.terrains.front().turns.front();
    const auto base = scene_palette();
    EXPECT_TRUE(run.until(
        [&] {
            const auto& now = run.s->renderer().palette().colors;
            const auto same = [](const content::rgb& a, const content::rgb& b) {
                return a.r == b.r && a.g == b.g && a.b == b.b;
            };
            if (!same(now[static_cast<std::size_t>(turn.first - 1)],
                      base.colors[static_cast<std::size_t>(turn.first - 1)]) ||
                !same(now[static_cast<std::size_t>(turn.first + turn.count)],
                      base.colors[static_cast<std::size_t>(turn.first + turn.count)]))
                return false;
            // (turned one step that way)
            for (int i = 0; i < turn.count; ++i) {
                const int from = ((i - turn.way) % turn.count + turn.count) % turn.count;
                if (!same(now[static_cast<std::size_t>(turn.first + i)],
                          base.colors[static_cast<std::size_t>(turn.first + from)]))
                    return false;
            }
            return true;
        },
        80));

    // The pointer lights the place it is put on, and nothing else lights a place.
    for (const int n : {4, 5, 3, 10, 1, 2}) {
        run.point_at_place(n);
        EXPECT_TRUE(run.until([&] { return run.lit(n); })) << n;
    }
    run.point_at_place(6); // (a place the node does not use: the pointer stays on 2)
    EXPECT_TRUE(run.until([&] { return run.lit(2); }));
    run.point(l.places[0].left, l.places[0].top); // (the edge is outside)
    EXPECT_TRUE(run.until([&] { return run.lit(2); }));

    // The keys move along the layout's moves, landing by its probe.
    run.point_at_place(3);
    EXPECT_TRUE(run.until([&] { return run.lit(3); }));
    run.s->tap("key:down");
    EXPECT_TRUE(run.until([&] { return run.lit(4); }));
    run.s->tap("key:right"); // (to 7, which the node does not use: it stays)
    EXPECT_TRUE(run.until([&] { return run.lit(4); }));
    run.s->tap("key:up");
    EXPECT_TRUE(run.until([&] { return run.lit(3); }));
    run.s->tap("key:up");
    EXPECT_TRUE(run.until([&] { return run.lit(2); }));

    // Once the words are scrolled down a line, the arrow above lights.
    run.s->tap("key:pagedown");
    const auto& above = l.more_above.area;
    EXPECT_TRUE(run.until(
        [&] {
            return run.at(above.x, above.y) == above_light &&
                   run.at(above.x + above.w, above.y) == scroll_up_colour;
        },
        120));

    // A click on a choice's place takes it; a click on the reply's button goes back.
    run.point_at_place(4);
    run.click();
    run.tick(30);
    EXPECT_EQ(run.talk->runner().current()->id, "reply");
    run.point_at_place(9);
    run.click();
    run.tick(30);
    EXPECT_EQ(run.talk->runner().current()->id, "menu");
}

/// A centred species' words are centred in the layout's width from text_x.
void check_centred(const layout& l) {
    talk_run run(l, false, 1, true);
    run.tick(8);
    run.draw();
    // (a line of one letter: four units wide, and a unit of spacing)
    const int x = l.text_x + (l.centred_width - 5) / 2;
    EXPECT_EQ(run.at(x, l.window.y + 1), text_colour);
    EXPECT_EQ(run.at(x - 1, l.window.y + 1), window_colour);
    EXPECT_EQ(run.at(x + 4, l.window.y + 1), window_colour);
}

} // namespace

namespace {

/// `picture` in full colour, in the colours of `colours`: its entry 0 clear.
std::shared_ptr<content::image> in_full_colour(const content::image& picture,
                                               const content::palette& colours) {
    auto out = std::make_shared<content::image>();
    out->width = picture.width, out->height = picture.height;
    out->format = content::pixel_format::rgba8;
    for (const auto p : picture.pixels) {
        const auto& c = colours.colors[p];
        out->pixels.insert(out->pixels.end(),
                           {c.r, c.g, c.b, static_cast<std::uint8_t>(p ? 255 : 0)});
    }
    return out;
}

/// The colour the talk shows at the unit `x`, `y`.
content::rgb shown_at(talk_run& run, int x, int y) {
    const auto& now = *run.shown_;
    const auto i = static_cast<std::size_t>(y * run.k * now.width + x * run.k);
    if (now.format == content::pixel_format::rgba8)
        return {now.pixels[i * 4], now.pixels[i * 4 + 1], now.pixels[i * 4 + 2]};
    return now.pal->colors[now.pixels[i]];
}

} // namespace

// A terrain in full colour is shown in its own colours (the nearest of 256, where those are all
// there are), whatever colours the layout turns, and a flip-book's frames are drawn over it.
TEST(talk_layout, a_terrain_in_full_colour_is_shown_under_the_scenes_actors) {
    const content::rgb own{201, 33, 77}; // (of no entry of the palette)
    for (const bool two_plane : {false, true}) {
        SCOPED_TRACE(two_plane);
        const auto l = base_layout();
        talk_run run(l, two_plane, two_plane ? 2 : 1);
        auto t = translator_for(l);
        auto terrain = std::make_shared<content::image>();
        terrain->width = 30, terrain->height = 20;
        terrain->format = content::pixel_format::rgba8;
        for (int i = 0; i < 600; ++i)
            terrain->pixels.insert(terrain->pixels.end(), {own.r, own.g, own.b, 255});
        terrain->pal = scene_palette();
        t.backdrop = terrain;
        // (An actor of one picture, at (5, 5).)
        auto sheet = content::image{};
        sheet.width = 2, sheet.height = 2;
        sheet.pixels.assign(4, scene_colour);
        const auto pan = games::supply::read_flipbook_scene(
            R"({"picture": "a.png", "at": [5, 5], "frames": [[0, 0, 2, 2]], "loop": [0],
                "ticks_a_frame": 1})",
            "a.json", [&](const std::string&) -> core::result<content::image> { return sheet; });
        ASSERT_TRUE(pan) << pan.error().message;
        t.pan = std::make_shared<formats::pan_file>(*pan);
        run.talk->set_translator(std::move(t), 3);
        const auto base = scene_palette();
        const auto wanted = two_plane ? own : base.colors[render::nearest_entry(base, own)];
        for (int i = 0; i < 60; ++i) {
            run.tick();
            run.draw();
            ASSERT_EQ(shown_at(run, l.scene.x + 1, l.scene.y + 1), wanted) << i;
            ASSERT_EQ(shown_at(run, l.scene.x + 5, l.scene.y + 5), base.colors[scene_colour]) << i;
        }
    }
}

// A flip-book's frames in full colour are drawn in their own colours, one after another, over a
// terrain of either kind, and what is clear of them shows it.
TEST(talk_layout, a_flip_books_frames_in_full_colour_are_shown_in_turn) {
    const content::rgb ground{201, 33, 77};
    for (const bool two_plane : {false, true})
        for (const bool full_terrain : {false, true}) {
            SCOPED_TRACE(two_plane);
            SCOPED_TRACE(full_terrain);
            const auto l = base_layout();
            talk_run run(l, two_plane, two_plane ? 2 : 1);
            auto t = translator_for(l);
            const auto base = scene_palette();
            if (full_terrain) {
                auto terrain = std::make_shared<content::image>();
                terrain->width = 30, terrain->height = 20;
                terrain->format = content::pixel_format::rgba8;
                for (int i = 0; i < 600; ++i)
                    terrain->pixels.insert(terrain->pixels.end(),
                                           {ground.r, ground.g, ground.b, 255});
                terrain->pal = base;
                t.backdrop = terrain;
            }
            // (Two frames of two pixels, the second pixel of each clear.)
            const content::rgb first{11, 222, 33}, second{44, 55, 233};
            content::image sheet;
            sheet.width = 4, sheet.height = 1, sheet.format = content::pixel_format::rgba8;
            for (const auto& c : {first, second})
                sheet.pixels.insert(sheet.pixels.end(), {c.r, c.g, c.b, 255, c.r, c.g, c.b, 0});
            const auto pan = games::supply::read_flipbook_scene(
                R"({"picture": "a.png", "at": [5, 5], "frames": [[0, 0, 2, 1], [2, 0, 2, 1]],
                    "loop": [0, 1], "ticks_a_frame": 3})",
                "a.json",
                [&](const std::string&) -> core::result<content::image> { return sheet; });
            ASSERT_TRUE(pan) << pan.error().message;
            t.pan = std::make_shared<formats::pan_file>(*pan);
            run.talk->set_translator(std::move(t), 0);
            const auto seen = [&](const content::rgb& c) {
                return two_plane ? c : base.colors[render::nearest_entry(base, c)];
            };
            run.tick();
            run.draw();
            const auto under = shown_at(run, l.scene.x + 9, l.scene.y + 5);
            EXPECT_EQ(shown_at(run, l.scene.x + 6, l.scene.y + 5), under);
            for (const auto& c : {first, second, first})
                EXPECT_TRUE(run.until(
                    [&] { return shown_at(run, l.scene.x + 5, l.scene.y + 5) == seen(c); }));
        }
}

// A button in full colour flashes as one in palette entries does, from the inset of its place, and
// the scroll button's arrow lights, its other pixels as they were.
TEST(talk_layout, buttons_in_full_colour_flash_and_light) {
    for (const bool two_plane : {false, true}) {
        SCOPED_TRACE(two_plane);
        const auto l = base_layout();
        talk_run run(l, two_plane, two_plane ? 2 : 1);
        // (An earlier entry is the colour that flashes too: the nearest to it is not the one
        // named.)
        auto base = scene_palette();
        base.colors[1] = base.colors[button_lit_colour];
        auto t = translator_for(l);
        auto terrain = std::make_shared<content::image>(*t.backdrop);
        terrain->pal = base;
        t.backdrop = terrain;
        t.buttons = in_full_colour(*t.buttons, base);
        run.talk->set_translator(std::move(t), 3);
        const auto colour_of = [&](int entry) {
            return base.colors[static_cast<std::size_t>(entry)];
        };
        run.point_at_place(9);
        const auto& p = run.place(9);
        const int x = p.left + l.lit_inset.x, y = p.top + l.lit_inset.y;
        EXPECT_TRUE(run.until([&] { return shown_at(run, x, y) == colour_of(button_lit_colour); }));
        EXPECT_TRUE(run.until([&] {
            return shown_at(run, x, y) == colour_of(choice_flash) &&
                   shown_at(run, x - 1, y) == colour_of(button_lit_colour) &&
                   shown_at(run, x, y - 1) == colour_of(button_lit_colour);
        }));
        const auto& below = l.more_below.area;
        EXPECT_TRUE(run.until([&] {
            return shown_at(run, below.x, below.y) == colour_of(below_light) &&
                   shown_at(run, below.x + below.w, below.y) == colour_of(scroll_down_colour);
        }));
    }
}

// (Two of the originals' files have the label with a space at its end, which the original does not
// take for its FIGHT: the button stays, treaty or not.)
TEST(talk_layout, the_fight_button_goes_with_a_treaty_only_where_it_is_labelled_exactly_so) {
    for (const std::string label : {"FIGHT", "FIGHT "}) {
        SCOPED_TRACE("'" + label + "'");
        const auto l = base_layout();
        talk_run run(l, false, 1, false, make_bin("HELLO", label));
        auto t = translator_for(l);
        t.fight_flag = "treaty";
        run.talk->set_translator(std::move(t), 3);
        const auto& corner = run.place(10).corner;
        run.tick(8);
        run.draw();
        EXPECT_EQ(run.at(corner.x + 1, corner.y + 1), button_colour);
        run.vars["treaty"] = 1;
        run.tick();
        run.draw();
        EXPECT_EQ(run.at(corner.x + 1, corner.y + 1) == button_colour, label != "FIGHT");
    }
}

TEST(talk_layout, a_panel_shows_as_many_of_a_scripts_answers_as_it_has_places_and_the_buttons) {
    const auto talk = std::make_shared<const dialog::conversation>(
        dialog::parse_conversation(nlohmann::json::parse(R"({
          "bin": "x.bin", "start": [{"state": "menu"}],
          "states": {"menu": {"node": 0, "list": [{"from": "mod.p.things", "target": "menu"}],
                              "choices": [{"target": "menu"}, {"target": "$end"}]}}})"))
            .value());
    std::map<std::string, std::int64_t> vars;
    session s(make_font(), ui::default_bindings());
    auto made = std::make_unique<screens::conversation_screen>(
        talk, make_bin(), vars, "TESTER", nullptr, nullptr,
        [](const std::string&, const std::string&) {
            return std::vector<dialog::given_answer>(20, {"ONE", {}});
        });
    std::vector<std::string> taken;
    made->set_observer(
        {nullptr, nullptr, nullptr, [&](const screens::conversation_screen::taken_choice& c) {
             taken.push_back(std::to_string(c.option) + " " + c.text);
         }});
    testing::internal::CaptureStderr();
    made->set_translator(translator_for(base_layout()), 3);
    EXPECT_NE(testing::internal::GetCapturedStderr().find("places for 6"), std::string::npos)
        << "what is left out is told of in the talk's first state too";
    EXPECT_EQ(made->offers().size(), 8u);
    made->pick(99); // (the last there is)
    s.screens().push(std::move(made));
    for (int i = 0; i < 40 && !s.screens().empty(); ++i)
        s.tick();
    EXPECT_EQ(taken, std::vector<std::string>{"7 S"});
    EXPECT_TRUE(s.screens().empty()) << "the button does what it does, past the lines not shown";
}

TEST(talk_layout, a_smooth_edge_near_the_colour_that_flashes_moves_as_far_as_it_is_near) {
    content::image p;
    p.width = 4, p.height = 1, p.format = content::pixel_format::rgba8;
    // (The colour itself, one half as far off as is reached, one past it, and a clear one.)
    p.pixels = {100, 100, 100, 255, 148, 100, 100, 200, 100, 200, 100, 255, 100, 100, 100, 0};
    const auto part = screens::recoloured_part(p, {0, 0, 4, 1}, {100, 100, 100}, {200, 100, 100});
    EXPECT_EQ(part.pixels, (std::vector<std::uint8_t>{200, 100, 100, 255, 198, 100, 100, 200, 0, 0,
                                                      0, 0, 0, 0, 0, 0}));
}

TEST(talk_layout, the_test_layout_is_drawn_and_hit_where_it_says) {
    check_layout(base_layout(), false, 1);
    check_centred(base_layout());
}

TEST(talk_layout, every_part_moved_by_its_own_offset_is_drawn_and_hit_at_its_new_place) {
    const auto base = base_layout(), moved = moved_layout();
    // (every part is somewhere else)
    EXPECT_NE(moved.scene, base.scene);
    EXPECT_NE(moved.window, base.window);
    EXPECT_NE(moved.text_x - moved.window.x, base.text_x - base.window.x);
    EXPECT_NE(moved.bar, base.bar);
    EXPECT_NE(moved.button_area, base.button_area);
    EXPECT_NE(moved.scroll_up_at, base.scroll_up_at);
    EXPECT_NE(moved.scroll_down_at, base.scroll_down_at);
    EXPECT_NE(moved.more_above, base.more_above);
    EXPECT_NE(moved.more_below, base.more_below);
    for (std::size_t i = 0; i < moved.places.size(); ++i)
        EXPECT_NE(moved.places[i], base.places[i]) << i;
    EXPECT_NE(moved.left_label, base.left_label);
    EXPECT_NE(moved.right_label_x, base.right_label_x);
    EXPECT_NE(moved.right_label_dy, base.right_label_dy);
    EXPECT_NE(moved.shadow, base.shadow);
    EXPECT_NE(moved.lit_inset, base.lit_inset);
    EXPECT_NE(moved.probe, base.probe);
    EXPECT_NE(moved.scroll_up_cut, base.scroll_up_cut);
    EXPECT_NE(moved.button_lit_cut, base.button_lit_cut);
    check_layout(moved, false, 1);
    check_centred(moved);
}

TEST(talk_layout, a_layout_of_1280_by_720_is_drawn_and_hit_on_both_software_renderers) {
    const auto wide = wide_layout();
    check_layout(wide, false, 1);
    check_layout(wide, true, 2);
    talk_run run(wide, false, 1);
    EXPECT_EQ(run.talk->layout(), wide.space);
}

TEST(talk_layout, the_plain_conversation_keeps_the_original_space) {
    std::map<std::string, std::int64_t> vars;
    screens::conversation_screen talk(make_conversation(), make_bin(), vars, "TESTER", nullptr);
    EXPECT_EQ(talk.layout(), core::layout_space{});
}

// ------------------------------------------------------------------- the original's layout

TEST(talk_layout, the_originals_tables_become_places_arrangements_and_moves) {
    core::byte_vector regions(154, 0), arrangements(20, 0), moves(840, 0);
    // Place 3: left 10, right -2 (as a signed word), top 30, bottom 40, corner 11, 31.
    const std::array<int, 7> words{10, -2, 30, 40, 11, 31, 3};
    for (std::size_t i = 0; i < words.size(); ++i) {
        regions[3 * 14 + i * 2] = static_cast<std::uint8_t>(words[i] & 0xff);
        regions[3 * 14 + i * 2 + 1] = static_cast<std::uint8_t>((words[i] >> 8) & 0xff);
    }
    arrangements[7] = 2;
    // Arrangement 2, place 4, down (the second way): to the place numbered 9 (8 in the table).
    moves[1 + (2 * 10 + 4) * 4] = 8;
    // A move to a place past the table's ten goes nowhere.
    moves[0 + (1 * 10 + 1) * 4] = 12;
    const auto l = supply::original_talk_layout(regions, arrangements, moves);
    ASSERT_TRUE(l);
    EXPECT_EQ(l->places[2], (layout::place{10, -2, 30, 40, {11, 31}}));
    EXPECT_EQ(l->arrangements.size(), 20u);
    EXPECT_EQ(l->arrangements[7], 2);
    EXPECT_EQ(l->moves[2][3][layout::down], 9);
    EXPECT_EQ(l->moves[1][0][layout::up], 0);
    EXPECT_EQ(l->moves[0][0][layout::up], 1);
    // (the table holds 210 places' moves: the last arrangement's tenth place is past it)
    ASSERT_EQ(l->moves.size(), 21u);
    EXPECT_EQ(l->moves[20][9], (std::array<int, 4>{0, 0, 0, 0}));
    EXPECT_EQ(l->moves[20][8], (std::array<int, 4>{1, 1, 1, 1}));
    EXPECT_EQ(l->space, core::layout_space{});
    EXPECT_FALSE(supply::original_talk_layout(regions, arrangements, core::byte_vector(839, 0)));
    EXPECT_FALSE(supply::original_talk_layout(core::byte_vector(153, 0), arrangements, moves));
}

// ------------------------------------------------------------------- the JSON form

TEST(talk_layout, its_json_reads_back_as_the_same_layout) {
    core::byte_vector regions(154, 1), arrangements(20, 3), moves(840, 2);
    const auto original = supply::original_talk_layout(regions, arrangements, moves);
    ASSERT_TRUE(original);
    for (const auto& l : {*original, moved_layout(), wide_layout()}) {
        const auto json = supply::talk_layout_to_json(l);
        const auto back = supply::talk_layout_from_json(json, "layouts/talk.json");
        ASSERT_TRUE(back) << back.error().message;
        EXPECT_TRUE(*back == l);
    }
}

TEST(talk_layout, the_reader_refuses_what_is_wrong_naming_the_file_and_the_place) {
    const auto good = supply::talk_layout_to_json(moved_layout());
    struct bad_case {
        std::function<void(nlohmann::json&)> change;
        std::string said;
    };
    const std::vector<bad_case> cases{
        {[](auto& j) { j["colour"] = 3; }, "layouts/talk.json: there is nothing called 'colour'"},
        {[](auto& j) { j["window"] = "wide"; },
         "layouts/talk.json: 'window': must be a list of 4 whole numbers"},
        {[](auto& j) { j["window"][2] = -1; }, "'window': must not be of a negative size"},
        {[](auto& j) { j["scene"] = {1, 99999}; },
         "'scene': each must be a whole number from -4096 to 4096"},
        {[](auto& j) { j["text_colour"] = 256; }, "'text_colour' must be a colour"},
        {[](auto& j) { j.erase("text_x"); }, "'text_x' is needed"},
        {[](auto& j) { j["places"].erase(0); }, "'places': must be a list of 10 places"},
        {[](auto& j) { j["places"][4]["middle"] = 1; },
         "place 5: there is nothing called 'middle'"},
        {[](auto& j) { j["moves"][0][3] = {1, 2, 3, 11}; },
         "arrangement 0: place 4: each must be a whole number from 0 to 10"},
        {[](auto& j) { j["arrangements"][2] = 1; },
         "'arrangements': each must be a whole number from 0 to 0"},
        {[](auto& j) { j["sprites"].erase("button"); }, "'sprites': 'button' is needed"},
        {[](auto& j) { j["bar"]["colour"] = -1; }, "'bar': 'colour' must be a colour"},
        {[](auto& j) { j["more_above"]["to"] = true; }, "'more_above': 'to' must be a colour"},
        {[](auto& j) { j["terrains"][0]["turns"][0]["way"] = 0; },
         "terrain 0: run 0: 'way' must be 1 or -1"},
        {[](auto& j) { j["terrains"][0]["turns"][0]["first"] = 254; },
         "the run goes past the last colour"},
        {[](auto& j) { j["terrains"].push_back(j["terrains"][0]); },
         "terrain 1: terrain 3 is given twice"},
        {[](auto& j) { j["space"] = {8, 8}; }, "'space' must be two whole numbers from 16 to 4096"},
        {[](auto& j) { j["shape"] = "round"; }, "'shape' must be \"tall\" or \"square\""},
    };
    for (const auto& [change, said] : cases) {
        auto in = good;
        change(in);
        const auto read = supply::talk_layout_from_json(in, "layouts/talk.json");
        ASSERT_FALSE(read) << said;
        EXPECT_NE(read.error().message.find(said), std::string::npos) << read.error().message;
    }
    // What may be left out takes its default.
    auto in = good;
    for (const char* key :
         {"space", "shape", "clear_colour", "scene_colours", "terrains", "window_colour"})
        in.erase(key);
    const auto read = supply::talk_layout_from_json(in, "layouts/talk.json");
    ASSERT_TRUE(read) << read.error().message;
    EXPECT_EQ(read->space, core::layout_space{});
    EXPECT_EQ(read->scene_colours, 256);
    EXPECT_TRUE(read->terrains.empty());
}

// ------------------------------------------------------------------- the captions

/// The test's layout with captions, wide enough for a line of the test's words.
layout captioned_layout() {
    auto l = base_layout();
    l.captions = decltype(l.captions)::value_type{};
    auto& c = *l.captions;
    c.bezel_top = 10, c.bezel_edge = 2;
    c.scene = {2, 10};
    c.width = 300, c.bottom = 150, c.line = 10;
    c.shade_top = 120, c.shade_bottom = 155;
    c.choices_top = 160, c.choice_step = 8;
    return l;
}

/// A page over a talk that goes at its first tick.
class passing_page final : public ui::screen {
public:
    std::string_view name() const override { return "passing"; }
    ui::screen_action update(ui::screen_context&) override { return ui::screen_action::pop(); }
    void draw(ui::screen_context&) override {}
};

TEST(talk_layout, the_captions_bezel_leaves_room_inside_it) {
    const auto good = supply::talk_layout_to_json(captioned_layout());
    for (const auto& [key, value] : {std::pair{"bezel_edge", 160}, std::pair{"bezel_top", 198}}) {
        auto in = good;
        in["captions"][key] = value;
        const auto read = supply::talk_layout_from_json(in, "layouts/talk.json");
        ASSERT_FALSE(read) << key;
        EXPECT_NE(read.error().message.find("the bezel takes up the whole screen"),
                  std::string::npos)
            << read.error().message;
    }
    // (A layout not read from a file is drawn all the same.)
    auto l = captioned_layout();
    l.captions->bezel_edge = 4000;
    talk_run run(l, false, 1);
    run.tick(10);
    run.draw();
}

TEST(talk_layout, captions_say_the_new_word_after_a_page_over_the_talk) {
    talk_run run(captioned_layout(), false, 1, false, make_bin("HELLO %s"));
    std::string word = "OLD";
    bool page = false;
    run.talk->set_insert([&](int) { return word; });
    run.talk->set_pages_over([&]() -> std::unique_ptr<ui::screen> {
        return std::exchange(page, false) ? std::make_unique<passing_page>() : nullptr;
    });
    run.tick(10);
    run.draw();
    ASSERT_FALSE(run.talk->caption_lines().empty());
    EXPECT_EQ(run.talk->caption_lines().front(), "HELLO OLD");
    const auto said = run.talk->transcript().size();
    word = "NEW", page = true;
    run.tick(10);
    run.draw();
    EXPECT_EQ(run.talk->caption_lines().front(), "HELLO NEW");
    ASSERT_EQ(run.talk->transcript().size(), said);
    EXPECT_EQ(run.talk->transcript().back().text, "HELLO NEW");
}

TEST(talk_layout, a_place_more_than_the_spaces_size_outside_it_is_refused_naming_it) {
    auto good = supply::talk_layout_to_json(base_layout());
    good["space"] = {320, 200};
    ASSERT_TRUE(supply::talk_layout_from_json(good, "layouts/talk.json"));
    const auto said = [&](const std::function<void(nlohmann::json&)>& change) {
        auto in = good;
        change(in);
        const auto read = supply::talk_layout_from_json(in, "layouts/talk.json");
        return read ? std::string() : read.error().message;
    };
    // As far off as the space's size is taken, on any side; a unit further is not.
    EXPECT_EQ(said([](auto& j) { j["places"][0]["corner"] = {640, 0}; }), "");
    EXPECT_EQ(said([](auto& j) { j["places"][0]["corner"] = {-320, -200}; }), "");
    EXPECT_EQ(said([](auto& j) { j["places"][0]["corner"] = {641, 0}; }),
              "layouts/talk.json: place 1: lies more than the space's size outside the space");
    EXPECT_EQ(said([](auto& j) { j["places"][9]["top"] = -201; }),
              "layouts/talk.json: place 10: lies more than the space's size outside the space");
    EXPECT_EQ(said([](auto& j) { j["window"] = {300, 100, 400, 20}; }),
              "layouts/talk.json: 'window': lies more than the space's size outside the space");
    EXPECT_EQ(said([](auto& j) { j["scene"] = {0, 401}; }),
              "layouts/talk.json: 'scene': lies more than the space's size outside the space");
    EXPECT_EQ(said([](auto& j) { j["text_x"] = -400; }),
              "layouts/talk.json: 'text_x': lies more than the space's size outside the space");
}

TEST(talk_layout, the_schema_names_every_key_the_reader_knows) {
    const auto schema = nlohmann::json::parse(read_text(
        std::string(STARSPEED_SOURCE_DIR) + "/docs/modding/schemas/talk_layout.schema.json"));
    const auto json = supply::talk_layout_to_json(moved_layout());
    const auto& properties = schema.at("properties");
    for (const auto& [key, value] : json.items())
        EXPECT_TRUE(properties.contains(key)) << key;
    for (const auto& [key, value] : json.at("places")[0].items())
        EXPECT_TRUE(properties.at("places").at("items").at("properties").contains(key)) << key;
    for (const auto& [key, value] : json.at("sprites").items())
        EXPECT_TRUE(properties.at("sprites").at("properties").contains(key)) << key;
    for (const auto& [key, value] : json.at("terrains")[0].items())
        EXPECT_TRUE(properties.at("terrains").at("items").at("properties").contains(key)) << key;
    const auto all = schema.dump();
    for (const char* key : {"first", "count", "way", "area", "colour", "from", "to"})
        EXPECT_NE(all.find(std::string("\"") + key + "\""), std::string::npos) << key;
    // (and what the reader needs, the schema needs)
    for (const auto& key : schema.at("required"))
        EXPECT_TRUE(json.contains(key.get<std::string>())) << key;
}

// ------------------------------------------------------------------- a pack's layout

namespace {

/// The pack's files: a cluster, with any more files given (as text, or as bytes).
core::result<std::unique_ptr<supply::content_source>>
pack_with(std::vector<std::pair<std::string, std::string>> more, vfs::vfs& files,
          std::vector<std::pair<std::string, core::byte_vector>> binary = {}) {
    auto source = std::make_unique<vfs::memory_source>();
    source->add("clusters/1.json", R"({"systems": [{"name": "A", "position": [0, 0, 0]}]})");
    for (const auto& [path, text] : more)
        source->add(path, std::string_view(text));
    for (auto& [path, bytes] : binary)
        source->add(path, std::move(bytes));
    files.mount("pack", std::move(source));
    return pack::read_pack_content(files);
}

} // namespace

TEST(talk_layout, a_pack_gives_its_layout_in_its_layouts_folder) {
    {
        vfs::vfs files;
        auto content = pack_with({}, files);
        ASSERT_TRUE(content) << content.error().message;
        EXPECT_FALSE((*content)->translator().layout);
        EXPECT_FALSE(pack::content_makes(**content, "talk"));
    }
    {
        vfs::vfs files;
        auto content = pack_with(
            {{"layouts/talk.json", supply::talk_layout_to_json(wide_layout()).dump()}}, files);
        ASSERT_TRUE(content) << content.error().message;
        ASSERT_TRUE((*content)->translator().layout);
        EXPECT_TRUE(*(*content)->translator().layout == wide_layout());
        // (without a talk font and the buttons' picture the screen is still withheld)
        EXPECT_FALSE(pack::content_makes(**content, "talk"));
    }
    {
        vfs::vfs files;
        auto content = pack_with({{"layouts/talk.json", R"({"places": 3})"}}, files);
        ASSERT_FALSE(content);
        EXPECT_NE(content.error().message.find("layouts/talk.json: 'scene' is needed"),
                  std::string::npos)
            << content.error().message;
    }
    {
        // With the talk fonts and the buttons' picture too, the catalogue may offer it.
        const std::string fixture =
            std::string(STARSPEED_SOURCE_DIR) + "/tests/fixtures/pack/fonts/";
        const auto atlas = read_text(fixture + "body.png");
        auto buttons = *buttons_for(wide_layout());
        buttons.pal = scene_palette();
        const auto png = formats::encode_png(buttons);
        ASSERT_TRUE(png);
        vfs::vfs files;
        auto content =
            pack_with({{"layouts/talk.json", supply::talk_layout_to_json(wide_layout()).dump()},
                       {"fonts/talk.json", read_text(fixture + "body.json")}},
                      files,
                      {{"fonts/body.png", core::byte_vector(atlas.begin(), atlas.end())},
                       {"pictures/talk.buttons.png", *png}});
        ASSERT_TRUE(content) << content.error().message;
        EXPECT_TRUE(pack::content_makes(**content, "talk"));
    }
    {
        vfs::vfs files;
        auto content = pack_with({{"layouts/talk.json", "{"}}, files);
        ASSERT_FALSE(content);
        EXPECT_NE(content.error().message.find("layouts/talk.json: is not JSON"),
                  std::string::npos);
    }
}

// ------------------------------------------------------------------- other numbers of places

namespace {

/// The test layout with five choices and two buttons: nine places (two scrolls, the choices 3 to
/// 7, the buttons 8 and 9), keys that lead from the last choice shown to the first button.
layout nine_place_layout() {
    auto l = base_layout();
    l.choice_count = 5;
    l.places.erase(l.places.begin() + 7); // (the old sixth choice's)
    std::vector<std::array<int, 4>> moves(9);
    for (int p = 1; p <= 9; ++p)
        moves[static_cast<std::size_t>(p - 1)] = {p > 1 ? p - 1 : 0, p < 9 ? p + 1 : 0,
                                                  p == 5 ? 8 : 0, p == 8 ? 5 : 0};
    l.moves = {moves};
    l.arrangements.assign(18, 0); // ((5 + 1) * (2 + 1) arrangements of a node's choices)
    return l;
}

} // namespace

TEST(talk_layout, the_originals_panel_is_todays_ten_places) {
    core::byte_vector regions(154, 1), arrangements(20, 3), moves(840, 2);
    const auto original = supply::original_talk_layout(regions, arrangements, moves);
    ASSERT_TRUE(original);
    EXPECT_EQ(original->choice_count, 6);
    EXPECT_EQ(original->button_count, 2);
    EXPECT_EQ(original->total_places(), 10);
    EXPECT_EQ(original->places.size(), 10u);
    EXPECT_EQ(original->first_choice(), 3);
    EXPECT_EQ(original->first_button(), 9);
    for (const auto& arrangement : original->moves)
        EXPECT_EQ(arrangement.size(), 10u);
    // The arrangement of a node is its left count times three plus its right count, as ever.
    for (int left = 0; left <= 6; ++left)
        for (int right = 0; right <= 2; ++right)
            EXPECT_EQ(original->arrangement_index(left, right),
                      static_cast<std::size_t>(left * 3 + right));
    // (the originals' record gives neither count in its JSON)
    const auto json = supply::talk_layout_to_json(*original);
    EXPECT_FALSE(json.contains("choices"));
    EXPECT_FALSE(json.contains("buttons"));
}

TEST(talk_layout, a_panel_of_five_choices_and_two_buttons_has_nine_places) {
    const auto l = nine_place_layout();
    EXPECT_EQ(l.total_places(), 9);
    EXPECT_EQ(l.first_button(), 8);
    EXPECT_EQ(l.arrangement_index(3, 2), 11u); // (three times three, and two)
    talk_run run(l, false, 1);
    run.tick(8);
    // The node has three choices and two buttons: places 3 to 5, and the buttons at 8 and 9.
    run.point_at_place(8);
    EXPECT_TRUE(run.until([&] { return run.lit(8); }));
    // Keys lead along this layout's moves: right from 5 to the first button.
    run.point_at_place(5);
    EXPECT_TRUE(run.until([&] { return run.lit(5); }));
    run.s->tap("key:right");
    EXPECT_TRUE(run.until([&] { return run.lit(8); }));
    // The first button is the node's fourth option: a click on it takes the fourth choice
    // ("reply"); the second button is the fifth, which ends the talk.
    run.click();
    run.tick(30);
    EXPECT_EQ(run.talk->runner().current()->id, "reply");
    // (the reply has one button, the first; a click on it goes back)
    run.point_at_place(8);
    run.click();
    run.tick(30);
    EXPECT_EQ(run.talk->runner().current()->id, "menu");
}

TEST(talk_layout, a_layout_with_other_counts_reads_and_writes_its_json) {
    const auto l = nine_place_layout();
    auto json = supply::talk_layout_to_json(l);
    EXPECT_EQ(json.at("choices"), 5);
    EXPECT_FALSE(json.contains("buttons")); // (two is the original's)
    EXPECT_EQ(json.at("places").size(), 9u);
    const auto back = supply::talk_layout_from_json(json, "layouts/talk.json");
    ASSERT_TRUE(back) << back.error().message;
    EXPECT_TRUE(*back == l);
    EXPECT_EQ(back->choice_count, 5);
    auto three = l;
    three.button_count = 3;
    three.places.push_back(three.places.back());
    for (auto& arrangement : three.moves)
        arrangement.push_back({0, 0, 0, 0});
    three.arrangements.assign(24, 0);
    const auto again = supply::talk_layout_from_json(supply::talk_layout_to_json(three), "x.json");
    ASSERT_TRUE(again) << again.error().message;
    EXPECT_TRUE(*again == three);
}

TEST(talk_layout, the_reader_holds_the_places_to_the_counts_it_is_given) {
    const auto good = supply::talk_layout_to_json(nine_place_layout());
    const auto said = [&](const std::function<void(nlohmann::json&)>& change) {
        auto in = good;
        change(in);
        const auto read = supply::talk_layout_from_json(in, "layouts/talk.json");
        return read ? std::string() : read.error().message;
    };
    const auto has = [](const std::string& text, const char* part) {
        return text.find(part) != std::string::npos;
    };
    EXPECT_EQ(said([](auto&) {}), "");
    // Ten places for nine, nine for ten.
    EXPECT_TRUE(has(said([](auto& j) { j["places"].push_back(j["places"][0]); }),
                    "'places': must be a list of 9 places"));
    EXPECT_TRUE(has(said([](auto& j) { j["choices"] = 6; }), "'places': must be a list of 10"));
    // The counts are bounded: a page has a hundred places at the most, and a node three buttons.
    EXPECT_TRUE(has(said([](auto& j) { j["choices"] = 91; }),
                    "'choices' must be a whole number from 1 to 90"));
    EXPECT_TRUE(has(said([](auto& j) { j["choices"] = 0; }),
                    "'choices' must be a whole number from 1 to 90"));
    EXPECT_TRUE(has(said([](auto& j) { j["buttons"] = 4; }),
                    "'buttons' must be a whole number from 1 to 3"));
    EXPECT_TRUE(has(said([](auto& j) { j["choices"] = "five"; }), "'choices' must be a whole"));
    // The moves go to places of this panel, and each arrangement has a move for every place.
    EXPECT_TRUE(has(said([](auto& j) { j["moves"][0][0] = {0, 0, 0, 10}; }),
                    "each must be a whole number from 0 to 9"));
    EXPECT_TRUE(has(said([](auto& j) { j["moves"][0].push_back({0, 0, 0, 0}); }),
                    "must be a list of the moves from each of the 9 places"));
    // At most (choices + 1) * (buttons + 1) arrangements are ever asked for.
    EXPECT_TRUE(has(said([](auto& j) { j["arrangements"] = std::vector<int>(19, 0); }),
                    "must be a list of 1 to 18 arrangements"));
    EXPECT_EQ(said([](auto& j) { j["arrangements"] = std::vector<int>(18, 0); }), "");
    // The schema gives both counts.
    const auto schema = nlohmann::json::parse(read_text(
        std::string(STARSPEED_SOURCE_DIR) + "/docs/modding/schemas/talk_layout.schema.json"));
    EXPECT_TRUE(schema.at("properties").contains("choices"));
    EXPECT_TRUE(schema.at("properties").contains("buttons"));
}

TEST(talk_layout, the_dialogue_reader_takes_its_choices_from_the_layouts_places) {
    // A node of six choices on the left and two buttons: whole for the original's panel...
    const auto six = [] {
        formats::dialog_bin bin;
        formats::dialog_node node;
        node.left_count = 6, node.right_count = 2;
        bin.nodes = {node};
        return bin;
    }();
    EXPECT_TRUE(formats::check_dialog_limits(six, {6, 3}));
    // ...and refused, naming the node, for a panel of five choices.
    const auto refused = formats::check_dialog_limits(six, {5, 3});
    ASSERT_FALSE(refused);
    EXPECT_NE(refused.error().message.find("node 0 has 6 choices and 2 buttons"), std::string::npos)
        << refused.error().message;
    EXPECT_FALSE(formats::check_dialog_limits(six, {6, 1}));
    // The file's own bytes are held to the same limits when they are parsed.
    std::vector<std::uint8_t> file;
    const auto put = [&](int v) {
        file.push_back(static_cast<std::uint8_t>(v)),
            file.push_back(static_cast<std::uint8_t>(v >> 8));
    };
    put(1);
    for (int i = 0; i < 6; ++i)
        put(0);
    put(0xFFFF), put(0xFFFF), put(0), put(6), put(0);
    put(1);
    file.push_back('x'), file.push_back(0);
    EXPECT_TRUE(formats::parse_dialog_bin(file));
    EXPECT_TRUE(formats::parse_dialog_bin(file, {6, 3}));
    EXPECT_FALSE(formats::parse_dialog_bin(file, {5, 3}));
}

TEST(talk_layout, a_node_with_more_buttons_than_places_is_arranged_as_one_with_all_the_places) {
    games::screens::talk_layout l;
    l.button_count = 2;
    // (A node of one choice and three buttons is not the node of two choices and no buttons.)
    EXPECT_EQ(l.arrangement_index(1, 2), 1u * 3 + 2);
    EXPECT_EQ(l.arrangement_index(1, 3), l.arrangement_index(1, 2));
    EXPECT_NE(l.arrangement_index(1, 3), l.arrangement_index(2, 0));
    EXPECT_EQ(l.arrangement_index(2, 0), 6u);
    EXPECT_EQ(l.arrangement_index(0, 1), 1u);
}

TEST(talk_layout, a_layout_names_its_buttons_picture_font_and_right_hand_sprites) {
    auto l = moved_layout();
    EXPECT_EQ(l.buttons_picture, "talk.buttons");
    EXPECT_EQ(l.label_font, 0);
    EXPECT_FALSE(l.right_button_cut.has_value());
    l.buttons_picture = "own_sheet";
    l.label_font = 1;
    l.right_label_dx = 16;
    l.right_button_cut = render::rect{1, 2, 30, 20};
    l.right_button_lit_cut = render::rect{1, 40, 30, 20};
    const auto json = supply::talk_layout_to_json(l);
    EXPECT_EQ(json.at("buttons_picture"), "own_sheet");
    EXPECT_EQ(json.at("label_font"), 1);
    EXPECT_EQ(json.at("right_label_dx"), 16);
    const auto back = supply::talk_layout_from_json(json, "layouts/talk.json");
    ASSERT_TRUE(back) << back.error().message;
    EXPECT_TRUE(*back == l);
    // A layout that uses none of them writes none of them.
    const auto plain = supply::talk_layout_to_json(moved_layout());
    EXPECT_FALSE(plain.contains("buttons_picture"));
    EXPECT_FALSE(plain.contains("label_font"));
    EXPECT_FALSE(plain.contains("right_label_dx"));
    const auto refuses = [&](const std::function<void(nlohmann::json&)>& change,
                             const std::string& said) {
        auto in = json;
        change(in);
        const auto read = supply::talk_layout_from_json(in, "layouts/talk.json");
        ASSERT_FALSE(read) << said;
        EXPECT_NE(read.error().message.find(said), std::string::npos) << read.error().message;
    };
    refuses([](auto& j) { j["label_font"] = 2; }, "'label_font'");
    // The label drawn again over the lit picture: off by default, written only when on.
    EXPECT_FALSE(l.label_over_lit);
    EXPECT_FALSE(plain.contains("label_over_lit"));
    l.label_over_lit = true;
    const auto lit = supply::talk_layout_to_json(l);
    EXPECT_EQ(lit.at("label_over_lit"), true);
    const auto lit_back = supply::talk_layout_from_json(lit, "layouts/talk.json");
    ASSERT_TRUE(lit_back) << lit_back.error().message;
    EXPECT_TRUE(lit_back->label_over_lit);
    refuses([](auto& j) { j["label_over_lit"] = 1; }, "'label_over_lit'");
    refuses([](auto& j) { j["buttons_picture"] = "../x"; }, "'buttons_picture'");
    refuses([](auto& j) { j["sprites"].erase("right_button_lit"); }, "right_button");
}

// A call between ships offers no trade: a line of the state's own list and a button whose choice
// runs a trade are not shown, the buttons after it move up, and a choice taken is the one that is
// shown.
namespace {
struct trade_talk {
    std::map<std::string, std::int64_t> vars;
    std::unique_ptr<session> s;
    screens::conversation_screen* talk = nullptr;
    layout l = base_layout();

    explicit trade_talk(bool between_ships) {
        const auto conversation = dialog::parse_conversation(nlohmann::json::parse(R"({
          "bin": "x.bin", "start": [ { "state": "hub" } ],
          "states": {
            "hub": { "node": 0,
              "list": [ { "text": 1, "target": "hub", "effects": [ { "var": "a", "set": 1 } ] },
                        { "text": 2, "target": "hub", "actions": [ "trade_special:x" ],
                          "effects": [ { "var": "b", "set": 1 } ] },
                        { "text": 3, "target": "hub", "effects": [ { "var": "c", "set": 1 } ] } ],
              "choices": [ { "target": "hub", "actions": [ "trade" ], "effects": [ { "var": "trade", "set": 1 } ] },
                           { "target": "$end", "effects": [ { "var": "end", "set": 1 } ] } ] } } })"));
        EXPECT_TRUE(conversation);
        s = std::make_unique<session>(make_font(), ui::default_bindings(), content::font{},
                                      nullptr);
        auto made = std::make_unique<screens::conversation_screen>(
            std::make_shared<const dialog::conversation>(*conversation), make_bin(), vars, "TESTER",
            nullptr);
        talk = made.get();
        auto t = translator_for(l);
        t.ship_talk = between_ships;
        talk->set_translator(std::move(t), 3);
        s->screens().push(std::move(made));
        s->feed({input::input_event::kind::pointer,
                 {},
                 false,
                 0,
                 0}); // (the first place is not a move)
        for (int i = 0; i < 8; ++i)
            s->tick();
        s->draw();
    }
    void click_place(int n) {
        const auto& p = l.places[static_cast<std::size_t>(n - 1)];
        const int x = (p.left + p.right) / 2, y = (p.top + p.bottom) / 2;
        s->feed({input::input_event::kind::pointer, {}, false, x, y});
        s->tick();
        s->feed({input::input_event::kind::button, "mouse:left", true, 0, 0});
        s->tick();
        s->feed({input::input_event::kind::button, "mouse:left", false, 0, 0});
        for (int i = 0; i < 30; ++i) {
            s->tick();
            s->draw();
        }
    }
    std::int64_t var(const std::string& name) { return vars.contains(name) ? vars[name] : 0; }
};
} // namespace

TEST(talk_layout, a_talk_on_a_place_offers_its_trade_as_it_always_did) {
    trade_talk talk(false);
    EXPECT_EQ(talk.talk->runner().lines().size(), 3u);
    talk.click_place(talk.l.first_button());
    EXPECT_EQ(talk.var("trade"), 1);
    EXPECT_EQ(talk.var("end"), 0);
}

TEST(talk_layout, a_call_between_ships_leaves_out_the_offers_to_trade) {
    trade_talk talk(true);
    EXPECT_EQ(talk.talk->runner().lines().size(), 2u) << "the line that trades is not shown";
    EXPECT_EQ(talk.talk->offers(), (std::vector<std::string>{"A", "C", "S"}))
        << "the trade button is not shown and the one after it is the first";
    talk.click_place(talk.l.first_choice() + 1);
    EXPECT_EQ(talk.var("c"), 1) << "the second line shown is the third of the state's";
    EXPECT_EQ(talk.var("b"), 0);
    talk.click_place(talk.l.first_button());
    EXPECT_EQ(talk.var("trade"), 0) << "the first button is the one that ends the talk";
    EXPECT_EQ(talk.var("end"), 1);
    EXPECT_TRUE(talk.talk->runner().finished());
}

// ------------------------------------------------- colours given as red, green and blue or by name

TEST(talk_layout, colours_of_no_entry_are_read_written_and_drawn_over_the_scene_as_it_was) {
    const content::rgb gold{240, 201, 61}, rust{151, 71, 41};
    const ui::colour_names names{{"gold", gold}};
    auto json = supply::talk_layout_to_json(base_layout());
    json["text_colour"] = "gold";
    json["window_colour"] = {rust.r, rust.g, rust.b};
    const auto l = supply::talk_layout_from_json(json, "layouts/talk.json", &names);
    ASSERT_TRUE(l) << l.error().message;
    EXPECT_EQ(l->text_colour, ui::own_colour(gold));
    const auto back = supply::talk_layout_from_json(supply::talk_layout_to_json(*l), "x.json");
    ASSERT_TRUE(back) << back.error().message;
    EXPECT_TRUE(*back == *l);
    json["text_colour"] = "tin";
    EXPECT_FALSE(supply::talk_layout_from_json(json, "layouts/talk.json", &names));
    json["text_colour"] = 4;
    json["terrains"] = {
        {{"terrain", 3}, {"turns", {{{"first", {1, 2, 3}}, {"count", 2}, {"way", 1}}}}}};
    EXPECT_FALSE(supply::talk_layout_from_json(json, "layouts/talk.json", &names))
        << "a run of entries starts at an entry";
    for (const bool two_plane : {false, true}) {
        SCOPED_TRACE(two_plane);
        talk_run run(*l, two_plane, 1);
        bool words = false;
        run.tick(8); // (the scene is up a tick before the words are)
        for (int i = 0; i < 60; ++i) {
            run.tick();
            run.draw();
            EXPECT_EQ(shown_at(run, l->window.x, l->window.y), rust);
            EXPECT_EQ(shown_at(run, l->scene.x + 1, l->scene.y + 1),
                      scene_palette().colors[scene_colour]);
            for (int y = 0; y < l->space.height && !words; ++y)
                for (int x = 0; x < l->space.width && !words; ++x)
                    words = shown_at(run, x, y) == gold;
        }
        EXPECT_TRUE(words) << "the words are in their colour";
    }
}
