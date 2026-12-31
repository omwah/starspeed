// The pages drawn in the cockpit's window and the quit prompt: what their layout record moves.
#include "games/common/flight/flight_math.h"
#include "games/common/present/presentation.h"
#include "games/common/screens/cockpit_menu.h"
#include "games/common/screens/file_dialog.h"
#include "games/common/screens/mod_page.h"
#include "games/common/screens/status_screen.h"
#include "games/common/session.h"
#include "games/common/space3d/computed_tables.h"
#include "games/common/ui/colour_places.h"
#include "games/common/ui/quit_prompt.h"
#include "games/wide/pack/window_layout_json.h"
#include "render/indexed_renderer.h"
#include "render/two_plane_renderer.h"

#include <algorithm>
#include <array>
#include <cmath>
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

using namespace starspeed;
using namespace starspeed::games;

namespace {

content::font small_font() {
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

class plain_screen final : public ui::screen {
public:
    std::string_view name() const override { return "plain"; }
    ui::screen_action update(ui::screen_context&) override { return ui::screen_action::none(); }
    void draw(ui::screen_context& ctx) override { ctx.renderer.clear(0, 7); }
};

combat::ship_systems a_ship;

screens::cockpit_menu_screen::assets blank_assets() {
    screens::cockpit_menu_screen::assets a;
    auto picture = std::make_shared<content::image>();
    picture->width = 320, picture->height = 200;
    picture->pixels.assign(320 * 200, 0);
    a.cockpit.picture = picture;
    a.font = small_font();
    a.instruments.ship = &a_ship;
    return a;
}

/// One notch of the wheel, as the platform gives it: down and up before the tick.
void notch(session& s, const char* code) {
    s.feed({input::input_event::kind::button, code, true, 0, 0});
    s.feed({input::input_event::kind::button, code, false, 0, 0});
    s.tick();
}

} // namespace

TEST(window_pages, a_notch_of_the_wheel_is_no_key_to_bind) {
    session s(small_font(), ui::default_bindings());
    s.screens().push(std::make_unique<plain_screen>());
    auto made = std::make_unique<screens::cockpit_menu_screen>(
        "settings_keys", blank_assets(), "Keys",
        std::vector<screens::cockpit_menu_screen::item>{{"Fire", true}}, nullptr);
    auto* menu = made.get();
    s.screens().push(std::move(made));
    std::optional<input::input_code> bound;
    menu->capture("Fire", [&bound](const input::input_code& code) { bound = code; });
    s.tick();
    notch(s, "mouse:wheel_up");
    notch(s, "mouse:wheel_down");
    EXPECT_TRUE(menu->capturing());
    EXPECT_FALSE(bound);
    s.tap("key:f");
    s.tick();
    EXPECT_FALSE(menu->capturing());
    EXPECT_EQ(bound, input::input_code("key:f"));
}

TEST(window_pages, a_menu_of_controls_drawn_before_its_first_tick_plays_as_one_not_drawn) {
    // Drawn while its lines are the first of two sets, then ticked with the second.
    const auto chosen = [](bool drawn) {
        session s(small_font(), ui::default_bindings());
        s.screens().push(std::make_unique<plain_screen>());
        const auto lines = std::make_shared<std::vector<screens::cockpit_menu_screen::item>>(
            std::vector<screens::cockpit_menu_screen::item>{{"One", true}});
        std::optional<std::size_t> taken;
        auto menu = std::make_unique<screens::cockpit_menu_screen>(
            "settings", blank_assets(), "Menu", *lines, [&taken](std::size_t line) {
                taken = line;
                return ui::screen_action::none();
            });
        auto* const shown = menu.get();
        menu->set_live_items([lines] { return *lines; });
        menu->use_controls({});
        s.screens().push(std::move(menu));
        if (drawn) {
            ui::theme theme{};
            render::indexed_renderer r;
            r.begin_frame(shown->layout());
            const auto bound = ui::default_bindings();
            input::input_state in{bound};
            ui::screen_context ctx{r, in, s.font(), theme};
            shown->draw(ctx);
        }
        *lines = {{"One", true}, {"Two", true}};
        s.tap("key:down"); // (there is a line below only in the second set)
        s.tick();
        s.tap("key:return");
        s.tick();
        return taken;
    };
    EXPECT_EQ(chosen(false), 1u);
    EXPECT_EQ(chosen(true), 1u);
}

TEST(window_pages, a_notch_of_the_wheel_does_not_answer_the_quit_prompt) {
    session s(small_font(), ui::default_bindings());
    s.screens().push(std::make_unique<plain_screen>());
    s.screens().push(std::make_unique<ui::quit_prompt>());
    for (const char* code : {"mouse:wheel_up", "mouse:wheel_down"}) {
        notch(s, code);
        s.tick();
        ASSERT_EQ(s.screens().top()->name(), "quit_prompt") << code;
    }
    s.tap("key:n");
    s.tick();
    s.tick();
    EXPECT_EQ(s.screens().top()->name(), "plain");
}

namespace {

/// A renderer that draws as the indexed one does and writes down what it is asked to draw.
class recording_renderer final : public render::renderer {
public:
    struct drawn_text {
        int x, y;
        std::string words;
        int colour;
    };
    struct drawn_line {
        int x0, y0, x1, y1, colour;
    };
    struct filled {
        render::rect area;
        int colour;
    };
    struct drawn_sprite {
        int x, y;
        content::image picture;
    };
    std::vector<drawn_text> texts;
    std::vector<drawn_line> lines;
    std::vector<filled> rects;
    std::vector<drawn_sprite> sprites;
    std::vector<std::array<int, 3>> plots;
    render::indexed_renderer inner;

    explicit recording_renderer(const core::layout_space& space = {}) : inner(space) {}
    void forget() { texts.clear(), lines.clear(), rects.clear(), sprites.clear(), plots.clear(); }
    /// The words drawn in `colour` (any colour if negative) at `x`, `y`.
    bool has_text(int x, int y, std::string_view words, int colour = -1) const {
        return std::ranges::any_of(texts, [&](const drawn_text& t) {
            return t.x == x && t.y == y && t.words == words && (colour < 0 || t.colour == colour);
        });
    }
    bool has_line(int x0, int y0, int x1, int y1, int colour) const {
        return std::ranges::any_of(lines, [&](const drawn_line& l) {
            return l.x0 == x0 && l.y0 == y0 && l.x1 == x1 && l.y1 == y1 && l.colour == colour;
        });
    }
    const drawn_text* find(std::string_view words) const {
        for (const auto& t : texts)
            if (t.words == words)
                return &t;
        return nullptr;
    }

    void begin_frame(const core::layout_space& space) override { inner.begin_frame(space); }
    render::page_id create_page() override { return inner.create_page(); }
    void destroy_page(render::page_id page) override { inner.destroy_page(page); }
    void clear(render::page_id page, const render::ink& color) override {
        inner.clear(page, color);
    }
    void show(render::page_id page) override { inner.show(page); }
    void swap_with_screen(render::page_id page) override { inner.swap_with_screen(page); }
    void set_palette(int first, std::span<const content::rgb> colors) override {
        inner.set_palette(first, colors);
    }
    const content::palette& palette() const override { return inner.palette(); }
    render::color_index get_pixel(render::page_id page, int x, int y) const override {
        return inner.get_pixel(page, x, y);
    }
    void plot(const render::view& v, const render::pen& p, int x, int y) override {
        plots.push_back({x, y, p.color.entry()});
        inner.plot(v, p, x, y);
    }
    void line(const render::view& v, const render::pen& p, int x0, int y0, int x1,
              int y1) override {
        lines.push_back({x0, y0, x1, y1, p.color.entry()});
        inner.line(v, p, x0, y0, x1, y1);
    }
    void fill_spans(const render::view& v, const render::ink& color, int y0, int y1,
                    std::span<const std::uint16_t> left,
                    std::span<const std::uint16_t> right) override {
        inner.fill_spans(v, color, y0, y1, left, right);
    }
    void fill_rect(const render::view& v, const render::pen& p, const render::rect& r) override {
        rects.push_back({r, p.color.number()});
        inner.fill_rect(v, p, r);
    }
    void replace_color(const render::view& v, const render::rect& r, const render::ink& from,
                       const render::ink& to) override {
        inner.replace_color(v, r, from, to);
    }
    void copy_rect(const render::view& src, int sx, int sy, int w, int h, const render::view& dst,
                   int dx, int dy) override {
        inner.copy_rect(src, sx, sy, w, h, dst, dx, dy);
    }
    std::optional<render::rect> draw_sprite(const render::view& v, int x, int y,
                                            const content::image& s) override {
        sprites.push_back({x, y, s});
        return inner.draw_sprite(v, x, y, s);
    }
    std::optional<render::rect> draw_sprite_scaled(const render::view& v, int x, int y, int w,
                                                   int h, const content::image& s) override {
        return inner.draw_sprite_scaled(v, x, y, w, h, s);
    }
    int draw_text(const render::view& v, const content::font& font, render::text_style& style,
                  int x, int y, std::string_view words, unsigned clipping) override {
        texts.push_back({x, y, std::string(words), style.fg.number()});
        return inner.draw_text(v, font, style, x, y, words, clipping);
    }
    int text_width(const content::font& font, std::string_view words) const override {
        return inner.text_width(font, words);
    }
    const content::image& screen_image() override { return inner.screen_image(); }
    content::image snapshot() override { return inner.snapshot(); }
};

/// Draws `page` on `r`, with nothing pressed.
void record(ui::screen& page, recording_renderer& r, const content::font& font) {
    static const auto bindings = ui::default_bindings();
    input::input_state in(bindings);
    ui::theme colours;
    ui::screen_context ctx{r, in, font, colours};
    ctx.layout = page.layout();
    r.begin_frame(ctx.layout);
    r.forget();
    page.draw(ctx);
}

/// A layout of the window pages in which every value is moved from the original's, each by an
/// amount of its own that is no multiple of another.
screens::window_pages_layout moved() {
    screens::window_pages_layout l;
    l.window = {0x20 + 3, 1 + 5, 256 - 9, 106 - 11};
    auto& m = l.menu;
    m.text_x += 13, m.text_w -= 17, m.title_y += 3, m.rule_y += 7, m.rule_centre += 11,
        m.rule_letter = 7;
    m.rule_extra = 5, m.first_y += 19, m.line_step = 13, m.lines_a_page = 4, m.raised = 6,
    m.capture_line = 2;
    m.capture_escape_line = 5, m.line_room = 23, m.green = 0x21, m.white = 0x0E,
    m.faint = {5, 40, 9};
    m.faint_from = 177;
    auto& d = l.dialog;
    d.title_y += 4, d.title_w -= 21, d.prompt = {10 + 3, 8 + 2}, d.typed_x += 9,
                                     d.list = {10 + 5, 0x18 + 7};
    d.rows = 3, d.columns = 2, d.column_step += 11, d.row_step += 3, d.error = {0x14 + 6, 0x10 + 1};
    d.longest_name = 9, d.fill = 9, d.green = 0x22, d.white = 0x0D, d.red = 0x05;
    auto& s = l.status;
    s.fill = 11, s.shadow = 0x53, s.fore = 0x9D, s.shadow_offset = {2, 3},
    s.planet = {0x7F + 5, 0x3C - 7};
    s.planet_radius = 0x1D - 4, s.empty_offset = {2, -3}, s.planet_colour = 0x70;
    s.empty_words = {{{0x9C + 1, 0x32 + 2}, {0x94 + 3, 0x38 + 4}, {0x94 + 5, 0x3E + 6}}};
    s.colonies_words = {0x90 + 7, 0x5D - 8};
    s.icons = {{{0x9F - 9, 0x51 + 1},
                {0x32 + 10, 0x51 - 2},
                {0x9F + 11, 0x20 + 3},
                {0x32 - 12, 0x20 + 4}}};
    s.found_words = {{{0xBF + 13, 0x65 - 5},
                      {0x52 - 14, 0x65 + 6},
                      {0xBF + 15, 0x34 - 7},
                      {0x52 + 16, 0x34 + 8}}};
    s.icon_step = {3, -1}, s.icons_most = 4;
    s.treaties = {0x2A + 17, 9 + 1}, s.treaties_rule = {0x2A + 18, 0x46 + 19, 0xF + 2};
    s.treaties_x = 0x21 + 20, s.treaties_w = 0x30 + 21;
    s.eliminated = {0xF7 - 22, 9 + 3}, s.eliminated_rule = {0xF7 - 23, 0x119 - 24, 0xF + 4};
    s.eliminated_x = 0xF3 - 25, s.eliminated_w = 0x2C + 26;
    s.names_y = 0x11 + 5, s.names_step = 7, s.second_column_x = 0x109 - 27, s.column_w = 0x14 + 28;
    s.column_rows = 5;
    s.time = {0x102 - 29, 0x41 + 6}, s.time_rule = {0x102 - 30, 0x110 - 31, 0x47 + 7};
    s.months = {0xF5 - 32, 0x49 + 8}, s.months_long_x = 0xF0 - 33;
    s.cargo = {0x2E + 34, 0x41 - 9}, s.cargo_rule = {0x2E + 35, 0x40 + 36, 0x47 - 10};
    s.pods = {0x22 + 37, 0x49 - 11}, s.carried = {0x22 + 38, 0x4F - 12}, s.carried_step = 8;
    s.rating = {0x7D + 39, 8 + 13}, s.rating_value = {0x99 - 40, 0xE + 14};
    s.congratulation_y = {0x1A + 1, 0x26 + 2, 0x2E + 3, 0x36 + 4, 0x3E + 5};
    auto& p = l.page;
    p.view_x += 5, p.title_y += 3, p.rule_y += 4, p.first_y += 7, p.rule_extra = 3,
                                                                  p.cell_width = 7;
    p.row_height = 11, p.columns = 33, p.rows = 7, p.arrow_gap = 6, p.arrow_reach = 2,
    p.green = 0x23;
    p.white = 0x0C, p.shades = {{{60, 10, 10}, {61, 62, 11}, {20, 30, 62}, {31, 33, 35}}},
    p.shades_from = 170;
    l.prompt = {12, 19};
    return l;
}

/// A cockpit that is blank but for the stars and doors put on it.
screens::cockpit_menu_screen::assets moved_assets(screens::window_pages_layout layout = moved()) {
    auto a = blank_assets();
    a.layout = std::move(layout);
    a.star_tables.colours = {200, 201, 202, 203, 204};
    for (std::size_t i = 0; i < a.star_tables.speeds.size(); ++i)
        a.star_tables.speeds[i] = static_cast<std::int16_t>(10 + i);
    for (int i = 0; i < 256; ++i)
        a.palette.colors[static_cast<std::size_t>(i)] = {static_cast<std::uint8_t>(i), 0, 0};
    return a;
}

/// Whether every star of `picture` (colours 200 to 204) is inside `window`, and there are some.
bool stars_inside(const content::image& picture, const render::rect& window) {
    int seen = 0;
    for (int y = 0; y < picture.height; ++y)
        for (int x = 0; x < picture.width; ++x) {
            const auto c = picture.pixels[static_cast<std::size_t>(y * picture.width + x)];
            if (c < 200 || c > 204)
                continue;
            ++seen;
            if (x < window.x || x >= window.x + window.w || y < window.y ||
                y >= window.y + window.h)
                return false;
        }
    return seen > 0;
}

/// Where `words` stand when centred in a band from `x` `width` wide.
int centred(const recording_renderer& r, const content::font& font, int x, int width,
            std::string_view words) {
    return x + (width - r.text_width(font, words)) / 2;
}

} // namespace

TEST(window_pages, every_part_of_a_menu_is_drawn_and_answers_where_its_layout_puts_it) {
    const auto l = moved();
    const auto& m = l.menu;
    const auto font = small_font();
    session s(font, ui::default_bindings());
    s.screens().push(std::make_unique<plain_screen>());
    std::vector<screens::cockpit_menu_screen::item> items{
        {"Alpha", true}, {"Beta", true}, {"Gamma", false, true}};
    auto made = std::make_unique<screens::cockpit_menu_screen>("main_menu", moved_assets(), "Main",
                                                               items, nullptr, core::shared_rng(5));
    auto* menu = made.get();
    s.screens().push(std::move(made));
    s.tick();
    recording_renderer r;
    record(*menu, r, font);
    EXPECT_TRUE(
        r.has_text(centred(r, font, m.text_x, m.text_w, "Main"), m.title_y, "Main", m.green));
    const int half = (4 * m.rule_letter >> 1) + m.rule_extra;
    EXPECT_TRUE(
        r.has_line(m.rule_centre - half, m.rule_y, m.rule_centre + half, m.rule_y, m.green));
    EXPECT_TRUE(
        r.has_text(centred(r, font, m.text_x, m.text_w, "Alpha"), m.first_y, "Alpha", m.white));
    EXPECT_TRUE(r.has_text(centred(r, font, m.text_x, m.text_w, "Beta"), m.first_y + m.line_step,
                           "Beta", m.green));
    // (A line not to be had is in the first colour from `faint_from` down that the picture leaves
    // free.)
    EXPECT_TRUE(r.has_text(centred(r, font, m.text_x, m.text_w, "Gamma"),
                           m.first_y + 2 * m.line_step, "Gamma", m.faint_from));
    EXPECT_EQ(r.palette().colors[static_cast<std::size_t>(m.faint_from)].g,
              content::palette::from_vga6(5, 40, 9).g);
    ASSERT_FALSE(r.sprites.empty());
    EXPECT_TRUE(stars_inside(r.sprites.front().picture, l.window))
        << "the stars are in the layout's window";
    // The pointer chooses the line it is over where the layout puts it, and not where the
    // original's was.
    EXPECT_EQ(menu->line_at(m.text_x, m.first_y + m.line_step, 3), 2);
    EXPECT_EQ(menu->line_at(m.text_x - 1, m.first_y + m.line_step, 3), 0);
    EXPECT_EQ(menu->line_at(m.text_x + m.text_w, m.first_y, 3), 0);
    EXPECT_EQ(menu->line_at(m.text_x + 5, m.first_y - 1, 3), 0);
    s.feed({input::input_event::kind::pointer,
            {},
            false,
            0x40,
            0x28 + 10 + 2}); // (the original's second line)
    s.tick();
    EXPECT_EQ(menu->selected(), 0u);
    s.feed(
        {input::input_event::kind::pointer, {}, false, m.text_x + 40, m.first_y + m.line_step + 2});
    s.tick();
    EXPECT_EQ(menu->selected(), 1u);
    // A key asked for: its words on their lines.
    menu->capture("Fire", [](const input::input_code&) {});
    record(*menu, r, font);
    EXPECT_TRUE(r.has_text(centred(r, font, m.text_x, m.text_w, "Press a key or button"),
                           m.first_y + m.capture_line * m.line_step, "Press a key or button",
                           m.white));
    EXPECT_TRUE(r.has_text(centred(r, font, m.text_x, m.text_w, "Escape cancels"),
                           m.first_y + m.capture_escape_line * m.line_step, "Escape cancels",
                           m.green));
}

TEST(window_pages, a_menu_of_controls_fills_a_window_of_any_shape) {
    for (const auto& window : {render::rect{0, 0, 320, 200}, render::rect{40, 10, 240, 60},
                               render::rect{100, 20, 90, 170}, render::rect{32, 1, 256, 106}})
        for (const int count : {1, 3, 5, 14}) {
            SCOPED_TRACE(std::to_string(window.w) + " by " + std::to_string(window.h) + ", " +
                         std::to_string(count) + " lines");
            screens::window_pages_layout layout;
            layout.window = window;
            const auto font = small_font();
            recording_renderer r;
            auto assets = moved_assets(layout);
            assets.font = font;
            screens::cockpit_menu_screen menu("settings", assets, "Settings",
                                              std::vector<screens::cockpit_menu_screen::item>(
                                                  static_cast<std::size_t>(count), {"X", true}),
                                              nullptr);
            menu.use_controls({});
            record(menu, r, font);
            const auto* const page = menu.controls().find("page");
            ASSERT_TRUE(page);
            EXPECT_EQ(page->area, window);
            // (The lines are inside it, one under another, and as many as it holds are shown.)
            int shown = 0, bottom = window.y;
            for (const auto& c : menu.controls().placed())
                if (c.shown && c.node->kind == ui::control_kind::button) {
                    ++shown;
                    EXPECT_GE(c.area.y, bottom);
                    EXPECT_GE(c.area.x, window.x);
                    EXPECT_LE(c.area.x + c.area.w, window.x + window.w);
                    bottom = c.area.y + c.area.h;
                    EXPECT_LE(bottom, window.y + window.h);
                }
            EXPECT_GE(shown, std::min(count, 2));
            if (window.h > 100) {
                EXPECT_GE(shown, std::min(count, 5));
            }
        }
}

TEST(window_pages, the_lines_of_a_menu_of_controls_stand_as_far_apart_as_those_of_words) {
    screens::window_pages_layout layout;
    layout.window = {0, 0, 320, 200};
    for (const int line_step : {20, 30}) {
        SCOPED_TRACE(line_step);
        layout.menu.line_step = line_step;
        const auto font = small_font();
        recording_renderer r;
        auto assets = moved_assets(layout);
        assets.font = font;
        screens::cockpit_menu_screen menu(
            "settings", assets, "Settings",
            std::vector<screens::cockpit_menu_screen::item>(3, {"X", true}), nullptr);
        menu.use_controls({});
        record(menu, r, font);
        std::vector<render::rect> rows;
        for (const auto& c : menu.controls().placed())
            if (c.shown && c.node->kind == ui::control_kind::button)
                rows.push_back(c.area);
        ASSERT_EQ(rows.size(), 3u);
        // (A unit more than the words' own step, for the frame round the one with the focus.)
        EXPECT_EQ(rows[1].y - rows[0].y, line_step + 1);
        EXPECT_EQ(rows[2].y - rows[1].y, line_step + 1);
        EXPECT_EQ(rows[0].h, line_step);
    }
}

TEST(window_pages,
     a_menu_with_a_line_more_than_its_page_stands_higher_by_its_layout_and_turns_pages) {
    const auto l = moved();
    const auto& m = l.menu;
    const auto font = small_font();
    std::vector<screens::cockpit_menu_screen::item> items;
    for (int i = 0; i < m.lines_a_page; ++i)
        items.push_back({"L" + std::to_string(i), true});
    screens::cockpit_menu_screen menu("pause_menu", moved_assets(), "Pause", items, nullptr);
    menu.add_line({"More", true}, [] { return ui::screen_action::none(); });
    menu.set_note("A note");
    menu.set_pause();
    recording_renderer r;
    record(menu, r, font);
    const int up = m.raised;
    EXPECT_TRUE(r.has_text(centred(r, font, m.text_x, m.text_w, "Pause"), m.title_y - up, "Pause",
                           m.green));
    EXPECT_TRUE(r.has_text(centred(r, font, m.text_x, m.text_w, "More"),
                           m.first_y - up + m.lines_a_page * m.line_step, "More", m.green));
    EXPECT_TRUE(r.has_text(centred(r, font, m.text_x, m.text_w, "A note"),
                           m.first_y - up + (m.lines_a_page + 1) * m.line_step, "A note", m.green));
    EXPECT_EQ(menu.take_pointer_place(),
              (std::pair{m.text_x + m.text_w / 2,
                         m.first_y - up + (m.lines_a_page + 1) * m.line_step / 2}));
    // More than a page and one: a page at a time, the title counting them.
    std::vector<screens::cockpit_menu_screen::item> many(9, {"X", true});
    screens::cockpit_menu_screen paged("main_menu", moved_assets(), "Main", many, nullptr);
    record(paged, r, font);
    EXPECT_NE(r.find("Main 1/3"), nullptr);
    EXPECT_EQ(std::ranges::count_if(r.texts, [](const auto& t) { return t.words == "X"; }),
              m.lines_a_page);
}

TEST(window_pages, every_part_of_the_file_dialog_is_drawn_and_answers_where_its_layout_puts_it) {
    const auto l = moved();
    const auto& d = l.dialog;
    const auto font = small_font();
    const auto m = moved_assets();
    screens::file_dialog_screen::assets a;
    a.cockpit = m.cockpit;
    a.palette = m.palette;
    a.font = font;
    a.instruments = m.instruments;
    a.layout = l;
    std::string accepted;
    auto made = std::make_unique<screens::file_dialog_screen>(
        a, "Load", "Name:", std::vector<std::string>{"F0", "F1", "F2", "F3", "F4", "F5", "F6"},
        [&accepted](const std::string& name) -> screens::file_dialog_screen::outcome {
            accepted = name;
            return {"Bad", nullptr};
        });
    auto* dialog = made.get();
    session s(font, ui::default_bindings());
    s.screens().push(std::make_unique<plain_screen>());
    s.screens().push(std::move(made));
    s.tick();
    recording_renderer r;
    record(*dialog, r, font);
    const int wx = l.window.x, wy = l.window.y;
    EXPECT_TRUE(std::ranges::any_of(
        r.rects, [&](const auto& f) { return f.area == l.window && f.colour == d.fill; }));
    EXPECT_TRUE(r.has_text(wx + (d.title_w - r.text_width(font, "Load")) / 2, wy + d.title_y,
                           "Load", d.green));
    EXPECT_TRUE(r.has_text(wx + d.prompt.x, wy + d.prompt.y, "Name:", d.green));
    // Rows by columns: the seventh file is past the last shown.
    for (int i = 0; i < 6; ++i)
        EXPECT_TRUE(r.has_text(wx + d.list.x + i / d.rows * d.column_step,
                               wy + d.list.y + i % d.rows * d.row_step, "F" + std::to_string(i),
                               i == 0 ? d.white : d.green))
            << i;
    EXPECT_EQ(r.find("F6"), nullptr);
    // The pointer: the file under it, where the layout lists it.
    s.feed(
        {input::input_event::kind::pointer, {}, false, 0, 199}); // (where the pointer starts from)
    s.tick();
    s.feed({input::input_event::kind::pointer,
            {},
            false,
            wx + d.list.x + d.column_step + 1,
            wy + d.list.y + d.row_step + 1});
    s.tick();
    EXPECT_EQ(dialog->selected(), 4u);
    s.feed({input::input_event::kind::pointer, {}, false, wx + d.list.x - 1, wy + d.list.y + 1});
    s.tick();
    EXPECT_EQ(dialog->selected(), 4u) << "beside the list";
    // A name typed, as long as the layout lets it be, and what went wrong.
    for (int i = 0; i < 20; ++i)
        s.tap("key:q");
    EXPECT_EQ(dialog->typed().size(), static_cast<std::size_t>(d.longest_name));
    record(*dialog, r, font);
    EXPECT_TRUE(r.has_text(wx + d.typed_x, wy + d.prompt.y, dialog->typed(), d.white));
    s.tap("key:return");
    record(*dialog, r, font);
    EXPECT_TRUE(r.has_text(wx + d.error.x, wy + d.error.y, "Bad", d.red));
}

// The gamepad's choosing button (whichever the menus are given) takes the file marked, as Return
// does, and the keyboard takes it by Return alone, the space bar typing or doing nothing.
TEST(window_pages, the_file_dialog_is_answered_by_the_gamepads_choosing_button) {
    const auto font = small_font();
    const auto m = moved_assets();
    for (const char* choose : {"pad:south", "pad:west"}) {
        screens::file_dialog_screen::assets a;
        a.cockpit = m.cockpit;
        a.palette = m.palette;
        a.font = font;
        a.instruments = m.instruments;
        a.layout = moved();
        std::vector<std::string> taken;
        auto made = std::make_unique<screens::file_dialog_screen>(
            a, "Load", "Name:", std::vector<std::string>{"F0", "F1", "F2"},
            [&taken](const std::string& name) -> screens::file_dialog_screen::outcome {
                taken.push_back(name);
                return {"Bad", nullptr};
            });
        auto bindings = ui::default_bindings();
        bindings.set("ui.select", {"key:return", "key:space", choose, "mouse:left"});
        session s(font, bindings);
        s.screens().push(std::make_unique<plain_screen>());
        s.screens().push(std::move(made));
        s.tick();
        s.tap("key:space");
        s.tap("pad:north");
        EXPECT_TRUE(taken.empty()) << choose;
        s.tap("pad:dpad_down");
        s.tap(choose);
        EXPECT_EQ(taken, std::vector<std::string>{"F1"}) << choose;
        s.tap(choose); // (the error is read, and nothing taken)
        EXPECT_EQ(taken.size(), 1u) << choose;
        s.tap(choose);
        EXPECT_EQ(taken, (std::vector<std::string>{"F1", "F0"})) << choose;
    }
}

TEST(window_pages, the_file_dialog_is_answered_by_the_keypads_enter) {
    const auto font = small_font();
    const auto m = moved_assets();
    screens::file_dialog_screen::assets a;
    a.cockpit = m.cockpit;
    a.palette = m.palette;
    a.font = font;
    a.instruments = m.instruments;
    a.layout = moved();
    std::vector<std::string> taken;
    session s(font, ui::default_bindings());
    s.screens().push(std::make_unique<plain_screen>());
    s.screens().push(std::make_unique<screens::file_dialog_screen>(
        std::move(a), "Load", "Name:", std::vector<std::string>{"F0"},
        [&taken](const std::string& name) -> screens::file_dialog_screen::outcome {
            taken.push_back(name);
            return {};
        }));
    s.tick();
    s.tap("key:keypad_enter");
    EXPECT_EQ(taken, std::vector<std::string>{"F0"});
}

TEST(window_pages, a_gamepad_names_a_new_file_in_a_dialog_that_saves) {
    const auto font = small_font();
    const auto m = moved_assets();
    std::vector<std::string> taken;
    const auto opened = [&](std::vector<std::string> files, bool saving) {
        screens::file_dialog_screen::assets a;
        a.cockpit = m.cockpit;
        a.palette = m.palette;
        a.font = font;
        a.instruments = m.instruments;
        a.layout = moved();
        auto made = std::make_unique<screens::file_dialog_screen>(
            a, "Save", "Name:", std::move(files),
            [&taken](const std::string& name) -> screens::file_dialog_screen::outcome {
                taken.push_back(name);
                return {};
            });
        if (saving)
            made->set_new_name("SAVE");
        auto s = std::make_unique<session>(font, ui::default_bindings());
        s->screens().push(std::make_unique<plain_screen>());
        s->screens().push(std::move(made));
        s->tick();
        return s;
    };
    // With no file yet the choosing button makes one; with files it takes the one marked.
    opened({}, true)->tap("pad:south");
    opened({"F0"}, true)->tap("pad:south");
    EXPECT_EQ(taken, (std::vector<std::string>{"SAVE1", "F0"}));
    // Up from the top row names a new file, past the names there are; down goes back to the files.
    auto s = opened({"save1.json", "F1"}, true);
    s->tap("pad:dpad_up");
    s->tap("pad:south");
    EXPECT_EQ(taken.back(), "SAVE2");
    s = opened({"F0", "F1"}, true);
    s->tap("pad:dpad_up");
    s->tap("pad:dpad_down");
    s->tap("pad:south");
    EXPECT_EQ(taken.back(), "F0");
    // A dialog that loads names nothing, and the keyboard's arrow does not either.
    s = opened({"F0"}, false);
    s->tap("pad:dpad_up");
    s->tap("pad:south");
    EXPECT_EQ(taken.back(), "F0");
    s = opened({"F0"}, true);
    s->tap("key:up");
    s->tap("pad:south");
    EXPECT_EQ(taken.back(), "F0");
}

TEST(window_pages, the_file_dialog_keeps_the_case_typed_only_where_the_layout_asks) {
    for (const int cased : {0, 1}) {
        auto l = moved();
        l.dialog.case_names = cased;
        l.dialog.longest_name = 20;
        const auto font = small_font();
        const auto m = moved_assets(l);
        screens::file_dialog_screen::assets a;
        a.cockpit = m.cockpit;
        a.palette = m.palette;
        a.font = font;
        a.instruments = m.instruments;
        a.layout = l;
        auto made = std::make_unique<screens::file_dialog_screen>(
            a, "Save", "Name:", std::vector<std::string>{"mygame"},
            [](const std::string&) -> screens::file_dialog_screen::outcome { return {}; });
        auto* dialog = made.get();
        session s(font, ui::default_bindings());
        s.screens().push(std::make_unique<plain_screen>());
        s.screens().push(std::move(made));
        s.tick();
        auto shifted = [&](const char* code) {
            s.feed({input::input_event::kind::button, "key:left_shift", true, 0, 0});
            s.tick();
            s.tap(code);
            s.feed({input::input_event::kind::button, "key:left_shift", false, 0, 0});
            s.tick();
        };
        shifted("key:m");
        s.tap("key:y");
        shifted("key:g");
        for (const char* c : {"key:a", "key:m", "key:e"})
            s.tap(c);
        s.tap("key:_"); // (the minus key)
        shifted("key:_");
        s.tap("key:space");
        s.tap("key:1");
        EXPECT_EQ(dialog->typed(), cased ? "MyGame-__1" : "MYGAME--1") << cased;
    }
}

namespace {

/// Two presses in one tick, each let go before it.
void notch_with(session& s, const char* first, const char* then) {
    for (const char* code : {first, then}) {
        s.feed({input::input_event::kind::button, code, true, 0, 0});
        s.feed({input::input_event::kind::button, code, false, 0, 0});
    }
    s.tick();
}

/// Puts the pointer on (x, y) and clicks there.
void click(session& s, int x, int y) {
    s.feed({input::input_event::kind::pointer, {}, false, x, y});
    s.tick();
    s.tap("mouse:left");
}

} // namespace

TEST(window_pages, a_menu_longer_than_its_page_has_a_bar_and_the_wheel_scrolls_it) {
    const auto l = moved();
    const auto& m = l.menu;
    const auto lines = static_cast<std::size_t>(m.lines_a_page);
    const auto font = small_font();
    std::vector<screens::cockpit_menu_screen::item> items;
    for (std::size_t i = 0; i < 3 * lines; ++i)
        items.push_back({"L" + std::to_string(i), true});
    std::vector<std::size_t> taken;
    auto made = std::make_unique<screens::cockpit_menu_screen>("main_menu", moved_assets(), "Main",
                                                               items, [&taken](std::size_t i) {
                                                                   taken.push_back(i);
                                                                   return ui::screen_action::none();
                                                               });
    auto* menu = made.get();
    session s(font, ui::default_bindings());
    s.screens().push(std::move(made));
    s.tick();
    recording_renderer r;
    const auto top = [&] {
        record(*menu, r, font);
        for (std::size_t i = 0; i < items.size(); ++i)
            if (const auto* t = r.find(items[i].label); t != nullptr)
                return i;
        return items.size();
    };
    const auto bar = ui::scroll_bar_beside(m.text_x + m.text_w, l.window.x + l.window.w, m.first_y,
                                           m.lines_a_page * m.line_step, m.line_step);
    const auto bar_drawn = [&] {
        return std::ranges::any_of(r.rects, [&](const auto& f) {
            return f.area.x >= bar.x && f.area.x + f.area.w <= bar.x + bar.w && f.area.y >= bar.y &&
                   f.area.y + f.area.h <= bar.y + bar.h;
        });
    };
    EXPECT_EQ(top(), 0u);
    EXPECT_TRUE(bar_drawn());
    // The wheel moves the lines three a notch, the choice kept among them, and stops at the ends.
    notch(s, "mouse:wheel_down");
    EXPECT_EQ(top(), std::min<std::size_t>(3, 2 * lines));
    EXPECT_GE(menu->selected(), top());
    for (int i = 0; i < 10; ++i)
        notch(s, "mouse:wheel_down");
    EXPECT_EQ(top(), 2 * lines);
    for (int i = 0; i < 10; ++i)
        notch(s, "mouse:wheel_up");
    EXPECT_EQ(top(), 0u);
    EXPECT_LT(menu->selected(), lines);
    EXPECT_TRUE(taken.empty()) << "the wheel takes no line";
    // The keys turn the pages as they did, and Page Down a page.
    while (menu->selected() + 1 < lines)
        s.tap("key:down");
    EXPECT_EQ(top(), 0u);
    s.tap("key:down");
    EXPECT_EQ(top(), lines);
    s.tap("key:pagedown");
    EXPECT_EQ(top(), 2 * lines);
    s.tap("key:pageup");
    s.tap("key:pageup");
    EXPECT_EQ(top(), 0u);
    // The bar's arrows are clicked, and take no line.
    click(s, bar.x + bar.w / 2, bar.y + bar.h - 2);
    EXPECT_EQ(top(), std::min<std::size_t>(3, 2 * lines));
    click(s, bar.x + bar.w / 2, bar.y + 1);
    EXPECT_EQ(top(), 0u);
    EXPECT_TRUE(taken.empty());
    // A menu that fits has no bar and is not moved.
    items.resize(lines);
    screens::cockpit_menu_screen fits("main_menu", moved_assets(), "Main", items, nullptr);
    record(fits, r, font);
    EXPECT_FALSE(bar_drawn());
    EXPECT_EQ(screens::cockpit_menu_screen::line_width(l, lines), m.text_w);
    EXPECT_LE(screens::cockpit_menu_screen::line_width(l, lines + 1), m.text_w);
}

TEST(window_pages, a_click_in_the_tick_of_a_notch_takes_the_line_last_drawn_there) {
    const auto l = moved();
    const auto& m = l.menu;
    const auto lines = static_cast<std::size_t>(m.lines_a_page);
    const auto font = small_font();
    std::vector<screens::cockpit_menu_screen::item> items(5 * lines, {"X", true});
    std::vector<std::size_t> taken;
    auto made = std::make_unique<screens::cockpit_menu_screen>("main_menu", moved_assets(), "Main",
                                                               items, [&taken](std::size_t i) {
                                                                   taken.push_back(i);
                                                                   return ui::screen_action::none();
                                                               });
    auto* menu = made.get();
    session s(font, ui::default_bindings());
    s.screens().push(std::move(made));
    s.feed({input::input_event::kind::pointer, {}, false, m.text_x + 5, m.first_y + 2});
    s.tick();
    recording_renderer r;
    const auto title = [&](const char* words) {
        record(*menu, r, font);
        return r.find(words) != nullptr;
    };
    EXPECT_TRUE(title("Main 1/5"));
    // The first line is drawn under the pointer: a click with a notch, or a key that turns the
    // page, in its tick takes that one, whichever is told first.
    for (const char* other : {"mouse:wheel_down", "key:pagedown"})
        for (const bool click_first : {false, true}) {
            taken.clear();
            for (const char* code :
                 {click_first ? "mouse:left" : other, click_first ? other : "mouse:left"}) {
                s.feed({input::input_event::kind::button, code, true, 0, 0});
                s.feed({input::input_event::kind::button, code, false, 0, 0});
            }
            s.tick();
            EXPECT_EQ(taken, std::vector<std::size_t>{0}) << other << click_first;
            EXPECT_TRUE(title("Main 1/5")) << other << click_first;
        }
    // So does Return with a notch: it takes the line that was marked.
    taken.clear();
    s.feed({input::input_event::kind::button, "mouse:wheel_down", true, 0, 0});
    s.feed({input::input_event::kind::button, "mouse:wheel_down", false, 0, 0});
    s.tap("key:return");
    EXPECT_EQ(taken, std::vector<std::size_t>{0});
    // Several notches of a tick all count, and the title counts the page of the lines shown.
    for (int i = 0; i < 2; ++i) {
        s.feed({input::input_event::kind::button, "mouse:wheel_down", true, 0, 0});
        s.feed({input::input_event::kind::button, "mouse:wheel_down", false, 0, 0});
    }
    s.tick();
    s.tap("mouse:left");
    ASSERT_EQ(taken.size(), 2u);
    EXPECT_EQ(taken.back(), 6u) << "two notches of three lines";
    EXPECT_TRUE(title(("Main " + std::to_string(6 / lines + 1) + "/5").c_str()));
    for (int i = 0; i < 40; ++i)
        notch(s, "mouse:wheel_down");
    EXPECT_TRUE(title("Main 5/5"));
    notch(s, "mouse:wheel_up");
    EXPECT_TRUE(title(("Main " + std::to_string((4 * lines - 3) / lines + 1) + "/5").c_str()))
        << "by the lines shown, not the line marked";
}

TEST(window_pages, the_file_dialog_scrolls_to_the_files_past_its_last_column) {
    const auto l = moved();
    const auto& d = l.dialog;
    const auto font = small_font();
    const auto m = moved_assets();
    const auto page = static_cast<std::size_t>(d.rows * d.columns);
    const auto rows = static_cast<std::size_t>(d.rows);
    const auto dialog_of = [&](std::size_t count, std::string* accepted) {
        screens::file_dialog_screen::assets a;
        a.cockpit = m.cockpit;
        a.palette = m.palette;
        a.font = font;
        a.instruments = m.instruments;
        a.layout = l;
        std::vector<std::string> files;
        for (std::size_t i = 0; i < count; ++i)
            files.push_back("F" + std::to_string(i));
        return std::make_unique<screens::file_dialog_screen>(
            a, "Load", "Name:", files,
            [accepted](const std::string& name) -> screens::file_dialog_screen::outcome {
                *accepted = name;
                return {"Bad", nullptr};
            });
    };
    std::string accepted;
    auto made = dialog_of(page + rows + 1, &accepted); // (two columns more, the last of one file)
    auto* dialog = made.get();
    session s(font, ui::default_bindings());
    s.screens().push(std::make_unique<plain_screen>());
    s.screens().push(std::move(made));
    s.tick();
    recording_renderer r;
    const auto shown = [&](std::size_t i) {
        record(*dialog, r, font);
        return r.find("F" + std::to_string(i)) != nullptr;
    };
    EXPECT_TRUE(shown(0));
    EXPECT_FALSE(shown(page));
    notch(s, "mouse:wheel_down");
    EXPECT_FALSE(shown(0));
    EXPECT_TRUE(shown(page));
    EXPECT_EQ(dialog->selected(), rows) << "the choice kept among the files shown";
    notch(s, "mouse:wheel_down");
    notch(s, "mouse:wheel_down");
    EXPECT_TRUE(shown(page + rows)) << "the last file";
    EXPECT_TRUE(accepted.empty());
    notch(s, "mouse:wheel_up");
    notch(s, "mouse:wheel_up");
    EXPECT_TRUE(shown(0));
    // The keys go across to the last file, and Return takes it.
    while (dialog->selected() % rows != 0)
        s.tap("key:up");
    for (int i = 0; i < d.columns + 1; ++i)
        s.tap("key:right");
    EXPECT_EQ(dialog->selected(), page + rows);
    EXPECT_TRUE(shown(page + rows));
    s.tap("key:return");
    EXPECT_EQ(accepted, "F" + std::to_string(page + rows));
    // A click or Return in the tick of a notch takes the file last drawn there or marked, not the
    // one the notch would have brought in its place.
    s.tap("key:return"); // (the error is read)
    s.tick();
    ASSERT_EQ(dialog->selected(), 0u);
    ASSERT_TRUE(shown(0));
    for (const char* take : {"mouse:left", "key:return"}) {
        accepted.clear();
        s.feed({input::input_event::kind::pointer,
                {},
                false,
                l.window.x + d.list.x + 1,
                l.window.y + d.list.y + 1});
        s.tick();
        notch_with(s, "mouse:wheel_down", take);
        EXPECT_EQ(accepted, "F0") << take;
        EXPECT_TRUE(shown(0));
        s.tap("key:return"); // (the error is read)
        s.tick();
    }
    // Every notch of a tick counts.
    notch_with(s, "mouse:wheel_down", "mouse:wheel_down");
    EXPECT_FALSE(shown(rows));
    EXPECT_TRUE(shown(2 * rows));
    // Files that fit are not moved.
    accepted.clear();
    auto fits = dialog_of(page, &accepted);
    dialog = fits.get();
    s.screens().push(std::move(fits));
    s.tick();
    notch(s, "mouse:wheel_down");
    EXPECT_TRUE(shown(0));
    EXPECT_EQ(dialog->selected(), 0u);
}

TEST(window_pages, every_part_of_the_status_page_is_drawn_where_its_layout_puts_it) {
    const auto l = moved();
    const auto& st = l.status;
    const auto font = small_font();
    const auto m = moved_assets();
    for (const int colonies : {0, 2}) {
        screens::status_screen::assets a;
        a.cockpit = m.cockpit;
        a.palette = m.palette;
        a.math = std::make_shared<const flight::flight_math>(space3d::computed_sine_table());
        a.font = font;
        a.layout = l;
        for (int i = 0; i < 20; ++i)
            a.words.push_back("w" + std::to_string(i));
        for (auto& icon : a.icons) {
            icon.width = 3, icon.height = 2;
            icon.pixels.assign(6, 99);
        }
        screens::status_screen::data d;
        d.found = {1, 6, 0, 2};
        d.goal = 9;
        d.colonies = colonies;
        d.treaties = {"TA", "TB"};
        d.eliminated = {"E0", "E1", "E2", "E3", "E4", "E5", "E6"};
        d.two_columns = true;
        d.time = 120;
        d.pods = 2;
        d.carried = {"C0", "C1"};
        d.rating = 77;
        d.congratulation = {"G0", "G1", "G2", "G3", "G4"};
        screens::status_screen page(
            a, d,
            screens::instrument_readings{
                .ship = &a_ship, .compass = {}, .clock = {}, .true_speed = {}, .throttle = {}});
        recording_renderer r;
        record(page, r, font);
        const auto said = [&](int x, int y, const std::string& words) {
            return r.has_text(x, y, words, st.fore) &&
                   r.has_text(x + st.shadow_offset.x, y + st.shadow_offset.y, words, st.shadow);
        };
        const auto ruled = [&](screens::layout_rule rule) {
            return r.has_line(rule.x0, rule.y, rule.x1, rule.y, st.fore) &&
                   r.has_line(rule.x0 + st.shadow_offset.x, rule.y + st.shadow_offset.y,
                              rule.x1 + st.shadow_offset.x, rule.y + st.shadow_offset.y, st.shadow);
        };
        const auto band = [&](int x, int width, const std::string& words) {
            return x + (width - (r.text_width(font, words) + 1)) / 2;
        };
        EXPECT_TRUE(std::ranges::any_of(
            r.rects, [&](const auto& f) { return f.area == l.window && f.colour == st.fill; }));
        const int px = l.window.x + st.planet.x, py = l.window.y + st.planet.y;
        if (colonies == 0) {
            for (std::size_t i = 0; i < 3; ++i)
                EXPECT_TRUE(
                    said(st.empty_words[i].x, st.empty_words[i].y, "w" + std::to_string(2 + i)))
                    << i;
            // The circle and its bright outline round the planet's place.
            const auto reach = [&](int colour, int dx, int dy) {
                int left = 9999, right = -9999, top = 9999, bottom = -9999;
                for (const auto& [x, y, c] : r.plots)
                    if (c == colour)
                        left = std::min(left, x), right = std::max(right, x),
                        top = std::min(top, y), bottom = std::max(bottom, y);
                return left == px + dx - st.planet_radius && right == px + dx + st.planet_radius &&
                       top == py + dy - st.planet_radius && bottom == py + dy + st.planet_radius;
            };
            EXPECT_TRUE(reach(st.shadow, 0, 0));
            EXPECT_TRUE(reach(st.fore, st.empty_offset.x, st.empty_offset.y));
        } else {
            EXPECT_TRUE(said(st.colonies_words.x, st.colonies_words.y, "2w0w1"));
            // The sphere: its colours are the ramp from `planet_colour`, about the planet's place.
            const auto& frame = r.inner.screen_image();
            int left = 9999, right = -9999;
            for (int x = 0; x < frame.width; ++x) {
                const auto c = frame.pixels[static_cast<std::size_t>(py * frame.width + x)];
                if (c >= st.planet_colour && c < st.planet_colour + 32)
                    left = std::min(left, x), right = std::max(right, x);
            }
            EXPECT_NEAR(left, px - st.planet_radius, 1);
            EXPECT_NEAR(right, px + st.planet_radius, 1);
        }
        // The piles of the resources found, and their words.
        for (std::size_t i = 0; i < 4; ++i) {
            if (d.found[i] == 0)
                continue;
            for (int k = 0; k < std::min(d.found[i], st.icons_most); ++k)
                EXPECT_TRUE(std::ranges::any_of(
                    r.sprites,
                    [&](const auto& s) {
                        return s.x == l.window.x + st.icons[i].x + k * st.icon_step.x &&
                               s.y == l.window.y + st.icons[i].y + k * st.icon_step.y &&
                               s.picture.width == 3;
                    }))
                    << i << " " << k;
            const int piled = static_cast<int>(std::ranges::count_if(
                r.sprites, [](const auto& s) { return s.picture.width == 3; }));
            (void)piled;
            EXPECT_TRUE(said(st.found_words[i].x, st.found_words[i].y,
                             "w" + std::to_string(5 + i) + std::to_string(d.found[i]) + "w199"))
                << i;
        }
        EXPECT_EQ(
            std::ranges::count_if(r.sprites, [](const auto& s) { return s.picture.width == 3; }),
            1 + std::min(6, st.icons_most) + 2);
        EXPECT_TRUE(said(st.treaties.x, st.treaties.y, "w9"));
        EXPECT_TRUE(ruled(st.treaties_rule));
        for (int n = 0; n < 2; ++n)
            EXPECT_TRUE(
                said(band(st.treaties_x, st.treaties_w, d.treaties[static_cast<std::size_t>(n)]),
                     st.names_y + n * st.names_step, d.treaties[static_cast<std::size_t>(n)]));
        EXPECT_TRUE(said(st.eliminated.x, st.eliminated.y, "w10"));
        EXPECT_TRUE(ruled(st.eliminated_rule));
        // Seven gone, more than `column_rows`: two columns.
        for (int n = 0; n < 7; ++n) {
            const bool first = n < st.column_rows;
            const auto& name = d.eliminated[static_cast<std::size_t>(n)];
            EXPECT_TRUE(said(band(first ? st.eliminated_x : st.second_column_x, st.column_w, name),
                             st.names_y + (first ? n : n - st.column_rows) * st.names_step, name))
                << n;
        }
        EXPECT_TRUE(said(st.time.x, st.time.y, "w11"));
        EXPECT_TRUE(ruled(st.time_rule));
        EXPECT_TRUE(said(st.months.x, st.months.y, "1.0w12"));
        EXPECT_TRUE(said(st.cargo.x, st.cargo.y, "w13"));
        EXPECT_TRUE(ruled(st.cargo_rule));
        EXPECT_TRUE(said(st.pods.x, st.pods.y, "2w14w15"));
        for (int n = 0; n < 2; ++n)
            EXPECT_TRUE(said(st.carried.x, st.carried.y + n * st.carried_step,
                             d.carried[static_cast<std::size_t>(n)]));
        EXPECT_TRUE(said(st.rating.x, st.rating.y, "w17"));
        EXPECT_TRUE(said(st.rating_value.x, st.rating_value.y, "77w18"));
        // A thousand months and more: the months stand where the layout says for them.
        auto later = d;
        later.time = 12 * 1200;
        later.congratulation.clear();
        screens::status_screen long_page(
            a, later,
            screens::instrument_readings{
                .ship = &a_ship, .compass = {}, .clock = {}, .true_speed = {}, .throttle = {}});
        record(long_page, r, font);
        EXPECT_TRUE(said(st.months_long_x, st.months.y, "120.0w12"));
        // The page that follows the first key: the congratulation, centred across the window.
        session s(font, ui::default_bindings());
        s.screens().push(std::make_unique<plain_screen>());
        auto shown = std::make_unique<screens::status_screen>(
            a, d,
            screens::instrument_readings{
                .ship = &a_ship, .compass = {}, .clock = {}, .true_speed = {}, .throttle = {}});
        auto* second = shown.get();
        s.screens().push(std::move(shown));
        s.tick();
        s.tick();
        s.tap("key:a");
        record(*second, r, font);
        for (std::size_t n = 0; n < 5; ++n)
            EXPECT_TRUE(said(band(l.window.x, l.window.w, d.congratulation[n]),
                             st.congratulation_y[n], d.congratulation[n]))
                << n;
    }
}

TEST(window_pages, every_part_of_a_mods_page_is_drawn_and_answers_where_its_layout_puts_it) {
    const auto l = moved();
    const auto& p = l.page;
    const auto font = small_font();
    screens::page_content content;
    content.what = screens::page_content::kind::list;
    content.title = "LOG";
    for (int i = 0; i < 12; ++i)
        content.lines.push_back({"e" + std::to_string(i), false,
                                 i == 1 ? screens::page_colour::red : screens::page_colour::green});
    screens::page_source source;
    source.name = "mod.m.page";
    source.show = [content] { return std::optional(content); };
    std::vector<std::size_t> taken;
    source.choose = [&taken](std::size_t i) {
        taken.push_back(i);
        return screens::page_answer{};
    };
    auto made = std::make_unique<screens::mod_page_screen>(moved_assets(), source);
    auto* page = made.get();
    session s(font, ui::default_bindings());
    s.screens().push(std::make_unique<plain_screen>());
    s.screens().push(std::move(made));
    s.tick();
    recording_renderer r;
    record(*page, r, font);
    const int view_w = p.columns * p.cell_width, middle = p.view_x + view_w / 2;
    const int title_w = r.text_width(font, "LOG");
    EXPECT_TRUE(r.has_text(middle - title_w / 2, p.title_y, "LOG", p.green));
    EXPECT_TRUE(r.has_line(middle - title_w / 2 - p.rule_extra, p.rule_y,
                           middle + title_w / 2 + p.rule_extra, p.rule_y, p.green));
    EXPECT_TRUE(r.has_text(p.view_x, p.first_y, "e0", p.white));
    // (Red is the first colour from `shades_from` down that the picture leaves free.)
    EXPECT_TRUE(r.has_text(p.view_x, p.first_y + p.row_height, "e1", p.shades_from));
    EXPECT_TRUE(r.has_text(p.view_x, p.first_y + (p.rows - 1) * p.row_height,
                           "e" + std::to_string(p.rows - 1)));
    EXPECT_EQ(r.find("e" + std::to_string(p.rows)), nullptr) << "a page of rows";
    // The arrow head below, at its place.
    const int arrow_x = p.view_x + view_w + p.arrow_gap,
              below = p.first_y + (p.rows - 1) * p.row_height + 1;
    const auto bright_row = [&](int y) {
        return std::ranges::any_of(r.rects, [&](const auto& f) {
            return f.area.x + f.area.w / 2 == arrow_x && f.area.y == y && f.area.h == 1 &&
                   f.area.w > 1 && f.colour == p.white;
        });
    };
    EXPECT_TRUE(bright_row(below));
    EXPECT_FALSE(bright_row(p.first_y + 1 + 2)) << "no bright head above at the top";
    // A click on the head scrolls a row; one beside it, past its reach, does not.
    const auto click = [&s](int x, int y) {
        s.feed({input::input_event::kind::pointer, {}, false, x, y});
        s.tick();
        s.tap("mouse:left");
    };
    click(arrow_x + p.arrow_reach + 1, below);
    EXPECT_EQ(page->first_row(), 0u);
    click(arrow_x + p.arrow_reach, below + 1);
    EXPECT_EQ(page->first_row(), 1u);
    record(*page, r, font);
    EXPECT_TRUE(bright_row(p.first_y + 1 + 2)) << "the head above";
    click(arrow_x - p.arrow_reach, p.first_y + 1);
    EXPECT_EQ(page->first_row(), 0u);
    // A click on a row takes its line.
    click(p.view_x + 1, p.first_y + 3 * p.row_height + 1);
    EXPECT_EQ(taken, std::vector<std::size_t>{3});
    click(p.view_x - 1, p.first_y + 3 * p.row_height + 1);
    EXPECT_EQ(taken.size(), 1u) << "beside the rows";
    // Cells of the grid are the layout's.
    screens::page_content free;
    free.what = screens::page_content::kind::free;
    free.title = "F";
    free.cells.push_back({1, 4, {"cell", false, screens::page_colour::green}});
    free.cells.push_back({0, p.columns, {"past", false, screens::page_colour::green}});
    screens::page_source cells;
    cells.name = "mod.m.cells";
    cells.show = [free] { return std::optional(free); };
    auto grid = std::make_unique<screens::mod_page_screen>(moved_assets(), cells);
    auto* grid_page = grid.get();
    s.screens().push(std::move(grid));
    s.tick();
    record(*grid_page, r, font);
    EXPECT_TRUE(r.has_text(p.view_x + 4 * p.cell_width, p.first_y + p.row_height, "cell"));
    EXPECT_EQ(r.find("past"), nullptr) << "a column past the grid";
}

TEST(window_pages, the_quit_questions_frame_is_as_its_layout_says) {
    const auto font = small_font();
    const auto frame_of = [&](ui::prompt_layout place) {
        ui::quit_prompt prompt(false, place);
        recording_renderer r;
        record(prompt, r, font);
        EXPECT_FALSE(r.rects.empty());
        return r.rects.front().area;
    };
    const auto usual = frame_of({});
    const auto wide = frame_of({12, 19});
    EXPECT_EQ(wide.w - usual.w, 2 * (19 - 8));
    EXPECT_EQ(wide.x - usual.x, -(19 - 8));
    EXPECT_EQ(wide.h - usual.h, 2 * (12 - 7));
    EXPECT_EQ(wide.y - usual.y, -(12 - 7));
}

namespace {

/// `question` over `below` as asked over a screen of `space`, in the small font made `times` as
/// large.
recording_renderer asked_in(const ui::prompt_layout& place, const core::layout_space& space,
                            const std::string& question = "ASKED",
                            const std::string& below = "LOST", int times = 1) {
    auto font = small_font();
    font.height *= times, font.descender *= times;
    for (auto& glyph : font.glyphs)
        glyph.assign(static_cast<std::size_t>(6 * times), 0xF0);
    ui::confirm_prompt prompt(
        question, below, [] { return ui::screen_action::quit(); }, false, place);
    static const auto bindings = ui::default_bindings();
    input::input_state in(bindings);
    const ui::theme colours;
    recording_renderer r(space);
    ui::screen_context ctx{r, in, font, colours};
    ctx.layout = space;
    r.begin_frame(space);
    prompt.draw(ctx);
    return r;
}

} // namespace

TEST(window_pages, the_question_has_the_window_and_the_colours_its_layout_gives) {
    const auto read = pack::read_window_pages_layout(
        R"({"space": [640, 400], "shape": "square", "window": [0, 0, 640, 400], "backdrop": "",
            "quit_prompt": {"window": [100, 40, 200, 100], "fill": [1, 2, 3], "frame": -1,
                            "text": 40, "text_below": [4, 5, 6], "line_step": 30}})",
        "test.json");
    ASSERT_TRUE(read) << read.error().message;
    const auto& place = read->prompt;
    const auto r = asked_in(place, read->space);
    ASSERT_EQ(r.rects.size(), 1u) << "no frame is drawn about the ground";
    EXPECT_EQ(r.rects[0].area, (render::rect{100, 40, 200, 100}));
    EXPECT_EQ(r.rects[0].colour, ui::own_colour({1, 2, 3}));
    ASSERT_EQ(r.texts.size(), 2u);
    EXPECT_EQ(r.texts[0].colour, 40);
    EXPECT_EQ(r.texts[1].colour, ui::own_colour({4, 5, 6}));
    EXPECT_EQ(r.texts[1].y - r.texts[0].y, 30);
    // (In the middle: as much above the first line's letters, 6 high, as below the second's.)
    EXPECT_EQ(r.texts[0].y - 40, 140 - (r.texts[1].y + 6));
    // Over a screen of another space it is as large a part of that.
    const auto half = asked_in(place, {320, 200, core::layout_space::pixel_shape::square});
    EXPECT_EQ(half.rects.at(0).area, (render::rect{50, 20, 100, 50}));
    // Words too wide for it go on in the next line.
    auto narrow = place;
    narrow.window[2] = 60, narrow.side = 10;
    const auto wrapped = asked_in(narrow, read->space, "ONE TWO THREE FOUR", "");
    EXPECT_GT(wrapped.texts.size(), 1u);
    for (const auto& t : wrapped.texts) {
        EXPECT_GE(t.x, 110);
        EXPECT_LE(t.x + r.text_width(small_font(), t.words), 151);
    }
    for (const char* const wrong : {"[600, 0, 100, 50]", "[0, 0, 0, 50]"}) {
        const auto refused = pack::read_window_pages_layout(
            std::string(R"({"quit_prompt": {"window": )") + wrong + "}}", "test.json");
        ASSERT_FALSE(refused) << wrong;
        EXPECT_NE(refused.error().message.find("'window' is the frame of the question"),
                  std::string::npos)
            << refused.error().message;
    }
}

TEST(window_pages, the_two_lines_of_a_question_do_not_touch_in_a_tall_font) {
    // (Letters 36 units high, as on a page of a unit to each of the window's 1080 rows.)
    const auto r =
        asked_in({}, {1920, 1080, core::layout_space::pixel_shape::square}, "ASKED", "LOST", 6);
    ASSERT_EQ(r.texts.size(), 2u);
    EXPECT_GE(r.texts[1].y - r.texts[0].y, 36 + 6);
}

TEST(window_pages, the_lines_of_a_menu_of_controls_stand_in_the_middle_where_the_layout_says_so) {
    screens::window_pages_layout layout;
    layout.window = {0, 0, 320, 200};
    const auto font = small_font();
    // The top of the first line and the foot of the last, of a menu of `count` with `note` said.
    const auto ends = [&](int count, const std::string& note = "") {
        auto assets = moved_assets(layout);
        assets.font = font;
        screens::cockpit_menu_screen menu("pause_menu", assets, "Pause",
                                          std::vector<screens::cockpit_menu_screen::item>(
                                              static_cast<std::size_t>(count), {"X", true}),
                                          nullptr);
        menu.use_controls({});
        menu.set_note(note);
        recording_renderer r;
        record(menu, r, font);
        std::pair<int, int> out{-1, -1};
        for (const auto& c : menu.controls().placed())
            if (c.shown && c.node->kind == ui::control_kind::button) {
                if (out.first < 0)
                    out.first = c.area.y;
                out.second = c.area.y + c.area.h;
            }
        return out;
    };
    const auto top = ends(3), full = ends(40);
    EXPECT_EQ(top.first, full.first);
    layout.menu_controls.lines = screens::lines_place::middle;
    const auto middle = ends(3);
    EXPECT_EQ(middle.second - middle.first, top.second - top.first);
    // (As much room above them, from where the lines began, as below, to the window's margin.)
    EXPECT_NEAR(middle.first - top.first, 200 - 6 - middle.second, 1);
    EXPECT_EQ(ends(3, "Not now."), middle) << "what is said below does not move them";
    EXPECT_EQ(ends(40), full) << "a page that is full stays so";
    const auto read = [](const std::string& where) {
        return pack::read_window_pages_layout(R"({"menu_controls": {"lines": ")" + where + "\"}}",
                                              "test.json");
    };
    ASSERT_TRUE(read("middle"));
    EXPECT_EQ(read("middle")->menu_controls.lines, screens::lines_place::middle);
    ASSERT_FALSE(read("centre"));
    EXPECT_NE(read("centre").error().message.find("\"top\""), std::string::npos);
}

namespace {

/// Draws on the two-plane renderer, two pixels to a unit.
class two_plane_presentation final : public present::presentation {
public:
    std::unique_ptr<render::renderer> make_renderer() override {
        return std::make_unique<render::two_plane_renderer>(2);
    }
    int pixels_per_unit(const core::layout_space&) const override { return 2; }
    std::unique_ptr<present::model_painter> make_painter(const space3d::trig&) override {
        return nullptr;
    }
};

/// Window pages laid out at 1280 by 720, with no cockpit behind them.
screens::window_pages_layout wide_layout() {
    screens::window_pages_layout l;
    l.space = {1280, 720, core::layout_space::pixel_shape::square};
    l.backdrop.clear();
    l.clear = 3;
    l.window = {100, 60, 1000, 560};
    auto& m = l.menu;
    m.text_x = 200, m.text_w = 880, m.title_y = 100, m.rule_y = 130, m.rule_centre = 640,
    m.first_y = 180;
    m.line_step = 40, m.lines_a_page = 8;
    auto& d = l.dialog;
    d.list = {40, 100}, d.column_step = 240, d.row_step = 30, d.prompt = {40, 40}, d.typed_x = 200;
    auto& p = l.page;
    p.view_x = 150, p.title_y = 80, p.rule_y = 110, p.first_y = 140, p.row_height = 30,
    p.cell_width = 20;
    p.columns = 45, p.rows = 12;
    l.prompt = {20, 30};
    return l;
}

screens::cockpit_menu_screen::assets wide_assets() {
    screens::cockpit_menu_screen::assets a;
    a.layout = wide_layout();
    a.font = small_font();
    for (int i = 0; i < 256; ++i)
        a.palette.colors[static_cast<std::size_t>(i)] = {static_cast<std::uint8_t>(i),
                                                         static_cast<std::uint8_t>(i / 2),
                                                         static_cast<std::uint8_t>(255 - i)};
    return a;
}

/// A page shown at 1280 by 720 by both renderers: the indexed one, a pixel to a unit, and the
/// two-plane one, two pixels to a unit. What is done is done to both, and their pictures are
/// compared.
struct both_sizes {
    two_plane_presentation doubled;
    session one{small_font(), ui::default_bindings()};
    session two{small_font(), ui::default_bindings(), {}, &doubled};
    std::vector<ui::screen*> pages;

    void push(const std::function<std::unique_ptr<ui::screen>()>& make) {
        for (auto* s : {&one, &two}) {
            s->screens().push(std::make_unique<plain_screen>());
            auto page = make();
            pages.push_back(page.get());
            s->screens().push(std::move(page));
            s->tick();
        }
    }
    /// The pointer at `x`, `y` units (fed as each picture's pixels).
    void point(int x, int y) {
        one.feed({input::input_event::kind::pointer, {}, false, x, y});
        two.feed({input::input_event::kind::pointer, {}, false, 2 * x + 1, 2 * y + 1});
        tick();
    }
    void tap(const char* code) {
        one.tap(code);
        two.tap(code);
        tick();
    }
    void click(int x, int y) {
        point(x, y);
        tap("mouse:left");
    }
    void tick() {
        one.tick();
        two.tick();
    }
    /// Both pictures are of the space (and twice it), and the second reduced is the first.
    ::testing::AssertionResult same_picture() {
        const content::image a = one.draw();
        const content::image& b = two.draw();
        if (a.width != 1280 || a.height != 720 || b.width != 2560 || b.height != 1440)
            return ::testing::AssertionFailure()
                   << "sizes " << a.width << "x" << a.height << ", " << b.width << "x" << b.height;
        for (int y = 0; y < 720; ++y)
            for (int x = 0; x < 1280; ++x) {
                const auto& c = a.pal->colors[a.pixels[static_cast<std::size_t>(y * 1280 + x)]];
                const auto at =
                    (static_cast<std::size_t>(2 * y) * 2560 + static_cast<std::size_t>(2 * x)) * 4;
                if (b.pixels[at] != c.r || b.pixels[at + 1] != c.g || b.pixels[at + 2] != c.b)
                    return ::testing::AssertionFailure() << "differs at " << x << "," << y;
            }
        return ::testing::AssertionSuccess();
    }
};

} // namespace

TEST(window_pages,
     a_menu_laid_out_at_1280_by_720_is_drawn_and_answers_at_one_and_two_pixels_to_a_unit) {
    const auto l = wide_layout();
    const auto& m = l.menu;
    both_sizes run;
    run.push([] {
        std::vector<screens::cockpit_menu_screen::item> items;
        for (int i = 0; i < 12; ++i)
            items.push_back({"Line " + std::to_string(i), true});
        auto menu = std::make_unique<screens::cockpit_menu_screen>("pause_menu", wide_assets(),
                                                                   "Pause", items, nullptr);
        menu->set_pause();
        return menu;
    });
    EXPECT_EQ(run.one.take_pointer_place(),
              (std::pair{m.text_x + m.text_w / 2, m.first_y + 8 * m.line_step / 2}));
    EXPECT_EQ(run.two.take_pointer_place(),
              (std::pair{2 * (m.text_x + m.text_w / 2), 2 * (m.first_y + 8 * m.line_step / 2)}));
    EXPECT_TRUE(run.same_picture());
    const auto selected = [&](std::size_t i) {
        return static_cast<screens::cockpit_menu_screen*>(run.pages[i])->selected();
    };
    run.point(10, 10);
    run.point(m.text_x + 400, m.first_y + 3 * m.line_step + 5);
    EXPECT_EQ(selected(0), 3u);
    EXPECT_EQ(selected(1), 3u);
    for (int i = 0; i < 6; ++i)
        run.tap("key:down");
    EXPECT_EQ(selected(0), 9u) << "the second page";
    EXPECT_EQ(selected(1), 9u);
    EXPECT_TRUE(run.same_picture());
    run.point(m.text_x + 20, m.first_y + 2 * m.line_step + 1);
    EXPECT_EQ(selected(0), 10u) << "the third line of the second page";
    EXPECT_EQ(selected(1), 10u);
    // Escape asks the question, about the middle of the space.
    std::vector<screens::cockpit_menu_screen::item> quit_items{{"A", true}};
    run.push([&quit_items] {
        auto menu = std::make_unique<screens::cockpit_menu_screen>("main_menu", wide_assets(),
                                                                   "Main", quit_items, nullptr);
        menu->set_back(ui::screen_action::quit());
        return menu;
    });
    run.tap("key:escape");
    ASSERT_EQ(run.one.screens().top()->name(), "quit_prompt");
    ASSERT_EQ(run.two.screens().top()->name(), "quit_prompt");
    EXPECT_TRUE(run.same_picture());
    const auto& asked = run.one.draw();
    EXPECT_NE(asked.pixels[360 * 1280 + 640], 3) << "the question's frame at the middle";
    EXPECT_EQ(asked.pixels[5 * 1280 + 5], 3) << "the page's clear colour about it";
}

TEST(window_pages,
     the_file_dialog_laid_out_at_1280_by_720_is_drawn_and_answers_at_one_and_two_pixels_to_a_unit) {
    const auto l = wide_layout();
    const auto& d = l.dialog;
    both_sizes run;
    std::vector<std::string> taken;
    run.push([&taken] {
        screens::file_dialog_screen::assets a;
        const auto m = wide_assets();
        a.palette = m.palette;
        a.font = m.font;
        a.layout = m.layout;
        return std::make_unique<screens::file_dialog_screen>(
            a, "Load", "Name:",
            std::vector<std::string>{"A0", "A1", "A2", "A3", "A4", "A5", "A6", "A7", "A8", "A9",
                                     "B0", "B1"},
            [&taken](const std::string& name) -> screens::file_dialog_screen::outcome {
                taken.push_back(name);
                return {};
            });
    });
    EXPECT_TRUE(run.same_picture());
    const auto& frame = run.one.draw();
    EXPECT_EQ(frame.pixels[700 * 1280 + 1270], 3) << "the clear colour outside the window";
    EXPECT_EQ(frame.pixels[(l.window.y + l.window.h - 2) * 1280 + l.window.x + 2], d.fill)
        << "the window";
    run.tap("key:right");
    EXPECT_EQ(static_cast<screens::file_dialog_screen*>(run.pages[0])->selected(), 10u);
    EXPECT_TRUE(run.same_picture());
    run.point(0, 0);
    // A click on the twelfth file (the second column's second), where the layout lists it.
    run.click(l.window.x + d.list.x + d.column_step + 3, l.window.y + d.list.y + d.row_step + 3);
    EXPECT_EQ(taken, (std::vector<std::string>{"B1", "B1"}));
}

TEST(window_pages, a_mods_page_of_another_size_that_closes_at_once_never_blanks_the_picture) {
    session run{small_font(), ui::default_bindings()};
    run.screens().push(std::make_unique<plain_screen>());
    run.tick();
    const content::image before = run.draw();
    screens::page_source source;
    source.name = "mod.m.shut";
    source.show = [] { return std::optional<screens::page_content>(); };
    run.screens().push(std::make_unique<screens::mod_page_screen>(wide_assets(), source));
    const content::image opened = run.draw();
    EXPECT_EQ(opened.width, before.width);
    EXPECT_EQ(opened.pixels, before.pixels);
    run.tick();
    EXPECT_EQ(run.screens().top()->name(), plain_screen().name());
    // (One that has something to show has its own size as soon as it shows it.)
    source.show = [] { return std::optional(screens::page_content{}); };
    run.screens().push(std::make_unique<screens::mod_page_screen>(wide_assets(), source));
    run.tick();
    EXPECT_EQ(run.draw().width, 1280);
}

TEST(window_pages,
     a_mods_page_laid_out_at_1280_by_720_is_drawn_and_answers_at_one_and_two_pixels_to_a_unit) {
    const auto l = wide_layout();
    const auto& p = l.page;
    both_sizes run;
    std::vector<std::size_t> taken;
    run.push([&taken] {
        screens::page_content content;
        content.what = screens::page_content::kind::list;
        content.title = "WIDE";
        for (int i = 0; i < 30; ++i)
            content.lines.push_back(
                {"entry " + std::to_string(i), i % 3 == 0, screens::page_colour::yellow});
        screens::page_source source;
        source.name = "mod.m.wide";
        source.show = [content] { return std::optional(content); };
        source.choose = [&taken](std::size_t i) {
            taken.push_back(i);
            return screens::page_answer{};
        };
        return std::make_unique<screens::mod_page_screen>(wide_assets(), source);
    });
    EXPECT_TRUE(run.same_picture());
    const auto first = [&](std::size_t i) {
        return static_cast<screens::mod_page_screen*>(run.pages[i])->first_row();
    };
    const int arrow_x = p.view_x + p.columns * p.cell_width + p.arrow_gap;
    run.click(arrow_x, p.first_y + (p.rows - 1) * p.row_height + 2);
    EXPECT_EQ(first(0), 1u);
    EXPECT_EQ(first(1), 1u);
    for (auto* s : {&run.one, &run.two}) {
        s->feed({input::input_event::kind::button, "mouse:wheel_down", true, 0, 0});
        s->feed({input::input_event::kind::button, "mouse:wheel_down", false, 0, 0});
    }
    run.tick();
    EXPECT_EQ(first(0), 4u);
    EXPECT_EQ(first(1), 4u);
    EXPECT_TRUE(run.same_picture());
    run.click(p.view_x + 10, p.first_y + 2 * p.row_height + 4);
    EXPECT_EQ(taken, (std::vector<std::size_t>{6, 6}));
}

TEST(window_pages, the_status_page_laid_out_at_1280_by_720_draws_at_one_and_two_pixels_to_a_unit) {
    both_sizes run;
    run.push([] {
        screens::status_screen::assets a;
        const auto m = wide_assets();
        a.palette = m.palette;
        a.font = m.font;
        a.layout = m.layout;
        a.math = std::make_shared<const flight::flight_math>(space3d::computed_sine_table());
        for (int i = 0; i < 20; ++i)
            a.words.push_back("w" + std::to_string(i));
        screens::status_screen::data d;
        d.colonies = 3;
        d.found = {2, 0, 0, 1};
        d.treaties = {"T"};
        d.time = 600;
        auto page = std::make_unique<screens::status_screen>(a, d, screens::instrument_readings{});
        page->draw_from(core::shared_rng(3));
        return page;
    });
    EXPECT_TRUE(run.same_picture());
}

TEST(window_pages, the_schema_names_every_key_the_reader_knows_with_the_originals_values) {
    std::ifstream in(std::string(STARSPEED_SOURCE_DIR) +
                     "/docs/modding/schemas/window_pages.schema.json");
    ASSERT_TRUE(in);
    const auto schema = nlohmann::json::parse(in);
    const auto& top = schema.at("properties");
    for (const char* key : {"space", "shape", "window", "backdrop", "clear"})
        EXPECT_TRUE(top.contains(key)) << key;
    const screens::window_pages_layout original;
    for (const auto& [part, keys] : pack::window_pages_keys()) {
        ASSERT_TRUE(top.contains(part)) << part;
        const auto& properties = top.at(part).at("properties");
        EXPECT_EQ(properties.size(), keys.size()) << part;
        for (const auto& key : keys) {
            ASSERT_TRUE(properties.contains(key)) << part << "." << key;
            // The value the schema gives as the default is read as the original's own. (What has
            // none, as it depends on the screen, says what comes of leaving it out.)
            if (!properties.at(key).contains("default")) {
                EXPECT_NE(properties.at(key).at("description").get<std::string>().find("Left out:"),
                          std::string::npos)
                    << part << "." << key;
                continue;
            }
            nlohmann::json one;
            one[part][key] = properties.at(key).at("default");
            const auto read = pack::read_window_pages_layout(one.dump(), "test.json");
            ASSERT_TRUE(read) << read.error().message;
            EXPECT_TRUE(*read == original) << part << "." << key;
        }
    }
    nlohmann::json window;
    window["window"] = top.at("window").at("default");
    window["clear"] = top.at("clear").at("default");
    const auto read = pack::read_window_pages_layout(window.dump(), "test.json");
    ASSERT_TRUE(read);
    EXPECT_TRUE(*read == original);
}

TEST(window_pages, the_new_menus_colours_are_a_scheme_by_name_or_the_packs_own) {
    const auto read = [](const std::string& part) {
        return pack::read_window_pages_layout("{\"menu_controls\": " + part + "}", "test.json");
    };
    const auto refused = [&](const std::string& part) {
        const auto got = read(part);
        return got ? std::string("(read)") : got.error().message;
    };
    const auto brass = read(R"({"scheme": "brass", "theme": {"panel_edge": -1}})");
    ASSERT_TRUE(brass) << brass.error().message;
    EXPECT_EQ(brass->menu_controls.scheme, "brass");
    EXPECT_FALSE(brass->menu_controls.colours);
    EXPECT_EQ(brass->menu_controls.theme.at("panel_edge"), -1);

    nlohmann::json colours;
    int n = 0;
    for (const auto& c : ui::scheme_colour_names)
        colours[std::string(c.name)] = {n, n + 1, n + 2}, n += 3;
    const auto own = read(nlohmann::json{{"colours", colours}}.dump());
    ASSERT_TRUE(own) << own.error().message;
    ASSERT_TRUE(own->menu_controls.colours);
    EXPECT_EQ(own->menu_controls.colours->ground, (content::rgb{0, 1, 2}));
    EXPECT_EQ(own->menu_controls.colours->risk, (content::rgb{36, 37, 38}));

    EXPECT_NE(refused(R"({"scheme": "mauve"})").find("no colour scheme called 'mauve'"),
              std::string::npos);
    EXPECT_NE(refused(nlohmann::json{{"scheme", "brass"}, {"colours", colours}}.dump())
                  .find("cannot both be given"),
              std::string::npos);
    auto wrong = colours;
    wrong["mauve"] = {1, 2, 3};
    EXPECT_NE(refused(nlohmann::json{{"colours", wrong}}.dump()).find("no colour called 'mauve'"),
              std::string::npos);
    wrong = colours;
    wrong.erase("edge");
    EXPECT_NE(refused(nlohmann::json{{"colours", wrong}}.dump()).find("'edge' is missing"),
              std::string::npos);
    for (const auto& bad : {nlohmann::json(3), nlohmann::json{1, 2}, nlohmann::json{1, 2, 300}}) {
        wrong = colours;
        wrong["text"] = bad;
        EXPECT_NE(refused(nlohmann::json{{"colours", wrong}}.dump())
                      .find("'text' must be a colour written as [red, green, blue], three whole "
                            "numbers from 0 to 255, for example [220, 180, 90]."),
                  std::string::npos)
            << bad;
    }
    EXPECT_NE(refused(R"({"theme": {"buton": 3}})").find("no colour called 'buton'"),
              std::string::npos);
    EXPECT_NE(refused(R"({"theme": {"text": -1}})"), "(read)"); // (words are always drawn)

    EXPECT_EQ(brass->menu_controls.toggles, ui::toggle_style::check);
    for (const auto& [name, style] : {std::pair{"check", ui::toggle_style::check},
                                      std::pair{"switch", ui::toggle_style::toggle_switch},
                                      std::pair{"pair", ui::toggle_style::pair}}) {
        const auto chosen = read(nlohmann::json{{"toggles", name}}.dump());
        ASSERT_TRUE(chosen) << chosen.error().message;
        EXPECT_EQ(chosen->menu_controls.toggles, style);
    }
    EXPECT_NE(refused(R"({"toggles": "lever"})")
                  .find("there is no style of on and off called 'lever'. The styles are check"),
              std::string::npos)
        << refused(R"({"toggles": "lever"})");
}

TEST(window_pages, a_picture_in_full_colour_goes_over_a_backdrop_and_never_over_the_cockpit) {
    const auto read = pack::read_window_pages_layout(
        R"({"space": [640, 360], "shape": "square", "window": [10, 20, 300, 200],
            "backdrop": "sky", "full_colour": "sky_full"})",
        "test.json");
    ASSERT_TRUE(read) << read.error().message;
    EXPECT_EQ(read->full_colour, "sky_full");
    const auto over = pack::read_window_pages_layout(R"({"full_colour": "sky_full"})", "test.json");
    ASSERT_FALSE(over);
    EXPECT_NE(over.error().message.find("this layout is over the cockpit"), std::string::npos)
        << over.error().message;
}

TEST(window_pages, a_layout_read_puts_every_value_where_it_says) {
    const auto read = pack::read_window_pages_layout(
        R"({"space": [640, 360], "shape": "square", "window": [10, 20, 300, 200], "backdrop": "sky", "clear": 5,
            "menu": {"first_y": 77, "faint": [1, 2, 3]}, "file_dialog": {"list": [4, 6], "rows": 3},
            "status_page": {"icons": [[1, 2], [3, 4], [5, 6], [7, 8]], "time_rule": [9, 10, 11],
                            "congratulation_y": [1, 2, 3, 4, 5], "ramp_to": [200, 100, 50]},
            "mod_page": {"shades": [[1, 1, 1], [2, 2, 2], [3, 3, 3], [4, 4, 4]], "rows": 5},
            "quit_prompt": {"side": 30}})",
        "layouts/window_pages.json");
    ASSERT_TRUE(read) << read.error().message;
    EXPECT_EQ(read->space, (core::layout_space{640, 360, core::layout_space::pixel_shape::square}));
    EXPECT_EQ(read->window, (render::rect{10, 20, 300, 200}));
    EXPECT_EQ(read->backdrop, "sky");
    EXPECT_FALSE(read->over_cockpit());
    EXPECT_EQ(read->clear, 5);
    EXPECT_EQ(read->menu.first_y, 77);
    EXPECT_EQ(read->menu.faint, (screens::layout_level{1, 2, 3}));
    EXPECT_EQ(read->dialog.list, (screens::layout_point{4, 6}));
    EXPECT_EQ(read->dialog.rows, 3);
    EXPECT_EQ(read->status.icons[3], (screens::layout_point{7, 8}));
    EXPECT_EQ(read->status.time_rule, (screens::layout_rule{9, 10, 11}));
    EXPECT_EQ(read->status.congratulation_y[4], 5);
    EXPECT_EQ(read->status.ramp_to, (std::array<int, 3>{200, 100, 50}));
    EXPECT_EQ(read->page.shades[2], (screens::layout_level{3, 3, 3}));
    EXPECT_EQ(read->page.rows, 5);
    EXPECT_EQ(read->prompt.side, 30);
    EXPECT_EQ(read->menu.title_y, screens::menu_layout{}.title_y)
        << "what is left out is the original's";
}

TEST(window_pages, the_empty_planets_circle_is_round_at_the_largest_radius_a_layout_allows) {
    // (At 2048 units the sums of the circle are past 32 bits.)
    for (const int radius : {0x1D, 2048}) {
        recording_renderer r;
        screens::outline_circle(r, radius, 0, 0, 5);
        ASSERT_FALSE(r.plots.empty());
        int left = 0, right = 0, top = 0, bottom = 0;
        for (const auto& [x, y, c] : r.plots) {
            EXPECT_EQ(c, 5);
            const double out = std::sqrt(static_cast<double>(x) * x + static_cast<double>(y) * y);
            EXPECT_NEAR(out, radius, 1.5) << x << "," << y;
            left = std::min(left, x), right = std::max(right, x);
            top = std::min(top, y), bottom = std::max(bottom, y);
        }
        EXPECT_EQ(left, -radius);
        EXPECT_EQ(right, radius);
        EXPECT_EQ(top, -radius);
        EXPECT_EQ(bottom, radius);
    }
}
