// The cockpit laid out by its record: the reader of a pack's record, every element drawn where a
// moved record puts it, and a cockpit at 1280 x 720 on both renderers, steered as at 320 x 200.
#include "cockpit_test_assets.h"
#include "games/builtin_modules.h"
#include "games/common/flight/attitude.h"
#include "games/common/flight/projection.h"
#include "games/common/flight/starfield.h"
#include "games/common/screens/bay_doors.h"
#include "games/common/screens/cockpit_compositor.h"
#include "games/common/screens/cockpit_instruments.h"
#include "games/common/screens/cockpit_panel.h"
#include "games/common/screens/window_backdrop.h"
#include "games/common/session.h"
#include "games/dos16/combat/dos_fight.h"
#include "games/wide/pack/pack_content.h"
#include "games/wide/pack/withheld_screens.h"
#include "games/wide/screens/cockpit_layout_json.h"
#include "games/wide/screens/wide_marks.h"
#include "render/indexed_renderer.h"
#include "render/two_plane_renderer.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <fstream>
#include <functional>
#include <gtest/gtest.h>
#include <memory>
#include <nlohmann/json.hpp>
#include <optional>
#include <set>
#include <sstream>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>
#include <vector>

using namespace starspeed;
using games::screens::cockpit_compositor;
using games::screens::cockpit_layout;
using games::screens::cockpit_rect;
namespace controls = games::controls;
namespace flight = games::flight;

namespace {

/// A layout in which every place is moved from the original's by an offset of its own, none a
/// multiple of another's, in a space of 400 x 260.
cockpit_layout moved_layout() {
    cockpit_layout l;
    l.space = {400, 260, core::layout_space::pixel_shape::tall};
    l.window = {0x20 + 7, 1 + 3, 256 - 11, 106 + 5};
    l.star_field_w = 255 - 13, l.star_field_h = 105 + 9;
    l.radar = {0xA1 + 17, 0x7C + 29, 100 + 3, 75 - 7};
    l.display = {0x3C + 19, 0x7C + 31, 100 - 9, 75 + 4};
    l.hull_bar = {0x78 + 125, 0xA0 + 23, 0x57 + 13, 0xE7 + 21, 13 + 1, 4 + 2};
    l.message.clear = {73 + 41, 108 + 9, 174 - 13, 7 + 2};
    l.message.text_x = 74 + 41, l.message.text_y = 109 + 9, l.message.colour = 2 + 3;
    l.meter = {0x12F + 47, 0x13 + 53, 12 + 1, 0x15 + 2};
    l.crosses = {0x127 + 59, 0x31 + 61, 0x14, 10};
    l.slider = {0x127 + 67, 0x3D + 71, 10 + 1, 0x27 - 3, 0x23 + 73, 2 + 79,
                99 + 83,    0x25 - 5,  0,      {},       {}};
    l.fuel = {0x132 + 33, 0xB + 2,  0x28 - 1, 0x32 + 89, 13 - 1,
              0x13E + 39, 100 + 97, 0x26 - 7, 0x81 + 5};
    l.glow_first = 26 + 101;
    l.sight_colour = 7 + 1;
    l.glare_colour = 0x10 + 3;
    l.doors_x = 0 + 51, l.doors_y = 0 + 57;
    auto& m = l.missile;
    m.view_h = 0x72 + 3;
    m.radar_x = 0x6D + 107, m.radar_y = 0x7C + 19;
    m.flash_colour = 13 + 7;
    m.gauges = {0xFA + 63, 0x8E + 49, 0x2B + 3, 0x27 - 5};
    m.gauges_max_y = 0xB4 + 47;
    m.piece_base = 0xB0 + 51;
    m.piece_w = 0x10 - 1, m.piece_h = 0x26 - 3;
    m.filler = {0x125 + 77, 0x8E + 49, 3 + 2, 0x27 - 5};
    m.filler_colour = 8 + 9;
    m.hull = {0x96 + 11, 0xA1 + 13, 0x118 + 59};
    m.speed = {0x85 + 17, 0xA1 + 19, 0x109 + 61};
    m.charge = {0x74 + 23, 0xA1 + 29, 0xFA + 63};
    m.dark_bar = {{{10 + 1, 0x0C + 2}, {0x49 + 3, 0x1A + 4}}};
    m.system_name = {31 + 113, 174 + 27, 44 + 5, 7 + 1};
    m.name_colour = 0x1A + 5, m.name_shadow = 0x0C + 6;
    l.plain = {320 + 27, 150 + 31, 8 + 3, 4 + 5, {6 + 1, 18 + 2, 30 + 4}};
    return l;
}

std::uint8_t pixel(const content::image& frame, int x, int y) {
    return frame.pixels[static_cast<std::size_t>(y) * static_cast<std::size_t>(frame.width) +
                        static_cast<std::size_t>(x)];
}

/// The colour of the left end of the radar's outer ring at its middle range, in a field at (x, y),
/// w x h.
std::uint8_t ring(const content::image& frame, int x, int y, int w, int h) {
    return pixel(frame, x + (w - 1) / 2 - 0x2C, y + (h - 1) / 2 + 4);
}

bool in(const cockpit_rect& r, int x, int y) {
    return x >= r.x && x < r.x + r.w && y >= r.y && y < r.y + r.h;
}

/// A cockpit picture of the layout's size all of colour `ground`, with the meter's block dark, the
/// crosses lit, and the slider's and fuel gauge's pieces in colours of their own at their cuts.
std::shared_ptr<content::image> marked_cockpit(const cockpit_layout& l, std::uint8_t ground) {
    auto image = std::make_shared<content::image>();
    image->width = l.space.width, image->height = l.space.height;
    image->pixels.assign(static_cast<std::size_t>(image->width * image->height), ground);
    const auto fill = [&](int x, int y, int w, int h, std::uint8_t c) {
        for (int j = 0; j < h; ++j)
            for (int i = 0; i < w; ++i)
                image->pixels[static_cast<std::size_t>((y + j) * image->width + x + i)] = c;
    };
    fill(l.meter.x, l.meter.y, l.meter.w, l.meter.h, 73);
    fill(l.crosses.x, l.crosses.y, l.crosses.w, l.crosses.h, 174);
    fill(l.slider.cut_x, l.slider.cut_y, l.slider.w, l.slider.h, 0x66);
    fill(l.fuel.cut_x, l.slider.cut_y, l.fuel.cut_w, l.fuel.h, 0x67);
    return image;
}

struct drawn_cockpit {
    std::unique_ptr<games::screens::combat_screen> screen;
    content::font font = test::block_font();
    games::ui::theme theme;
    input::bindings bindings = games::ui::default_bindings();
    input::input_state input{bindings};
};

/// A cockpit of `layout` with the marked picture, run for `ticks`.
std::unique_ptr<drawn_cockpit> cockpit_of(const cockpit_layout& layout, int missiles, int ticks) {
    auto out = std::make_unique<drawn_cockpit>();
    auto a = test::cockpit_assets(layout);
    a.cockpit = marked_cockpit(layout, 0x55);
    a.missiles = missiles;
    out->screen = games::make_cockpit_maker()->make(std::move(a), core::shared_rng(5));
    render::indexed_renderer scratch(layout.space);
    games::ui::screen_context ctx{scratch, out->input, out->font, out->theme};
    for (int i = 0; i < ticks; ++i)
        (void)out->screen->update(ctx);
    // (On an odd frame: the sight's box, shown on a target in reach, blinks off on the even ones.)
    for (int i = 0; i < 16 && out->screen->frames() % 2 == 0; ++i)
        (void)out->screen->update(ctx);
    return out;
}

content::image frame_of(drawn_cockpit& c, render::renderer& r) {
    games::ui::screen_context ctx{r, c.input, c.font, c.theme};
    c.screen->draw(ctx);
    return r.snapshot();
}

} // namespace

// ---- The reader of a pack's record ----

TEST(cockpit_layout, an_empty_record_is_the_original_games_cockpit) {
    const auto read = games::screens::read_cockpit_layout("{}", "layouts/cockpit.json");
    ASSERT_TRUE(read) << read.error().message;
    EXPECT_EQ(*read, games::screens::original_cockpit_layout());
    EXPECT_EQ(games::screens::cockpit_layout_problem(games::screens::original_cockpit_layout()),
              "");
}

TEST(cockpit_layout, a_written_record_reads_back_as_it_was) {
    for (const auto& l : {games::screens::original_cockpit_layout(), moved_layout()}) {
        const auto text = games::screens::write_cockpit_layout(l);
        const auto read = games::screens::read_cockpit_layout(text, "layouts/cockpit.json");
        ASSERT_TRUE(read) << read.error().message;
        EXPECT_EQ(*read, l);
    }
}

TEST(cockpit_layout,
     the_reader_refuses_unknown_keys_wrong_kinds_and_numbers_out_of_range_naming_the_place) {
    const auto refused = [](const std::string& text) {
        const auto read = games::screens::read_cockpit_layout(text, "layouts/cockpit.json");
        return read ? std::string() : read.error().message;
    };
    EXPECT_EQ(refused(R"({"portholes": {}})"),
              "layouts/cockpit.json: there is nothing called 'portholes'");
    EXPECT_EQ(refused(R"({"missile": {"flash": 1}})"),
              "layouts/cockpit.json: missile: there is nothing called 'flash'");
    EXPECT_EQ(refused(R"({"window": {"x": "left"}})"),
              "layouts/cockpit.json: window: 'x' must be a whole number from 0 to 4096");
    EXPECT_TRUE(refused(R"({"sight_colour": 256})")
                    .starts_with("layouts/cockpit.json: 'sight_colour' must be a colour"));
    EXPECT_EQ(refused(R"({"star_field": [512, 100]})"),
              "layouts/cockpit.json: 'star_field' must be two whole numbers, each from 1 to 511");
    EXPECT_EQ(refused(R"({"window": {"x": 100}})"),
              "layouts/cockpit.json: 'window' does not lie inside the space");
    EXPECT_EQ(refused(R"({"space": [200, 200]})"),
              "layouts/cockpit.json: 'window' does not lie inside the space");
    EXPECT_EQ(refused(R"({"crosses": {"y": 192}})"),
              "layouts/cockpit.json: 'crosses' does not lie inside the space");
    EXPECT_EQ(refused(R"({"missile": {"hull": {"cut": [310, 0]}}})"),
              "layouts/cockpit.json: a piece of 'missile' does not lie inside the space");
    EXPECT_EQ(refused(R"({"shape": "round"})"),
              "layouts/cockpit.json: 'shape' must be \"tall\" or \"square\"");
    EXPECT_EQ(refused("[1, 2"),
              "layouts/cockpit.json: is not JSON (line 1, column 5, syntax error while parsing "
              "array - unexpected end of input; expected ']', near `[1, 2`)");
}

TEST(cockpit_layout, the_schema_names_exactly_the_keys_a_record_has) {
    std::ifstream file(std::string(STARSPEED_SOURCE_DIR) +
                       "/docs/modding/schemas/cockpit_layout.schema.json");
    ASSERT_TRUE(file);
    std::stringstream text;
    text << file.rdbuf();
    const auto schema = nlohmann::json::parse(text.str());
    auto moved = moved_layout();
    moved.radar_ranges = {{1000, 2000, 3000}}; // (written only where the record has them)
    moved.streak_sublight = 20;         // (so is the streak, when it is not the original games')
    moved.eye = {1, 2, 3};              // (and so is the eye)
    moved.field_of_view_setting = true; // (and the field of view setting)
    moved.square_models = true;         // (and the square pixels of the models)
    moved.target_mark.shown = true;     // (and the mark on the target)
    moved.target_mark.turret = true;    // (in the turret's view too, with its line)
    moved.message.in_turret = true, moved.message.turret_x = 3, moved.message.turret_y = 4;
    moved.view_label = {true, 40, 8, 3, 2, 1, 4}; // (and the view's label, with every key)
    moved.dock_readout = games::screens::port_readout_place{100, 60, 14, 7, 8, 0};
    moved.hoist = {{1, 2, 3, 4}, "hold", "down"};  // (and the hoist)
    moved.meter_full = 60, moved.slider.full = 80; // (and so are these)
    moved.meter_shown = false, moved.crosses_shown = false, moved.fuel_shown = false;
    moved.slider.true_speed.shown = true;    // (and the true speed and the flight path)
    moved.slider.throttle_tick.shown = true; // (and the throttle's tick)
    moved.flight_path.shown = true, moved.flight_path.has_rgb = true;
    moved.radar_field_w = 100, moved.radar_field_h = 75, moved.display_focal = 410;
    moved.sky.stars = 300, moved.sky.streak_from_motion = true, moved.sky.colours.count = 2,
    moved.sky.colours.has_rgb = true;
    moved.sky.colours.entries = {{200, 201}};
    moved.dust.count = 20, moved.dust.colours.count = 1,
    moved.dust.colours.has_rgb = true; // (and so are the sky and the dust)
    moved.lights.fill = true;          // (and so are the lights and the bars)
    moved.lights.colours = {{1, 2, 3, 4}};
    moved.bars[0].area = {1, 2, 3, 4};
    moved.bar_count = 1;
    moved.windows[0] = {1, 2, 3, 4, 5}, moved.window_count = 1; // (and the windows and lamps)
    moved.indicators[0].area = {1, 2, 3, 4}, moved.indicator_count = 1;
    moved.missile.radar_w = 30, moved.missile.radar_h = 20, moved.missile.piece_rise = 20,
    moved.missile.speed_full = 150, moved.missile.show_radar = false,
    moved.missile.show_hull = false, moved.missile.show_speed = false,
    moved.missile.show_charge = false, moved.missile.show_bars = false,
    moved.missile.show_name = false; // (and what a craft's panel shows)
    moved.crafts.push_back({2, moved.missile, "panel", "frame"});
    moved.glows = {{"spot", {1, 2, 3, 4}, games::screens::cockpit_glow::kind::run, 2}};
    const auto written = nlohmann::json::parse(games::screens::write_cockpit_layout(moved));
    // Every object the record writes has the keys its schema's object names, and no other.
    const std::function<void(const nlohmann::json&, const nlohmann::json&, const std::string&)>
        same =
            [&](const nlohmann::json& value, const nlohmann::json& form, const std::string& where) {
                auto shape = form;
                if (shape.contains("$ref")) {
                    const auto name =
                        shape.at("$ref").get<std::string>().substr(std::string("#/$defs/").size());
                    shape = schema.at("$defs").at(name);
                }
                if (!value.is_object())
                    return;
                ASSERT_TRUE(shape.contains("properties")) << where;
                std::set<std::string> written_keys, schema_keys;
                for (const auto& [key, v] : value.items())
                    written_keys.insert(key);
                for (const auto& [key, v] : shape.at("properties").items())
                    schema_keys.insert(key);
                EXPECT_EQ(written_keys, schema_keys) << where;
                for (const auto& [key, v] : value.items())
                    same(v, shape.at("properties").at(key), where + "." + key);
            };
    // (The dials have a test of their own: a compass and a gauge write different keys.)
    auto without_dials = schema;
    without_dials.at("properties").erase("dials");
    same(written, without_dials, "");
}

// ---- Every element where the moved record puts it ----

TEST(cockpit_layout, every_element_of_the_panel_is_drawn_where_a_moved_layout_puts_it) {
    const auto l = moved_layout();
    auto c = cockpit_of(l, 3, 40);
    ASSERT_GE(c->screen->target(), 0) << "the ship ahead is the target";
    EXPECT_EQ(c->screen->layout(), l.space);
    render::indexed_renderer r(l.space);
    const auto frame = frame_of(*c, r);
    ASSERT_EQ(frame.width, l.space.width);
    ASSERT_EQ(frame.height, l.space.height);
    const auto& w = l.window;
    const int mx = w.x + (w.w + 1) / 2, my = w.y + (w.h + 1) / 2;
    std::set<std::pair<int, int>> sight, bracket;
    for (int y = 0; y < frame.height; ++y)
        for (int x = 0; x < frame.width; ++x) {
            const auto p = pixel(frame, x, y);
            if (in(w, x, y)) {
                EXPECT_NE(p, 0x55) << "the window is cleared at " << x << ", " << y;
                if (p == l.sight_colour)
                    sight.insert({x, y});
                if (p == 0x77)
                    bracket.insert({x, y});
            }
            if (in(l.meter, x, y)) {
                EXPECT_EQ(p, 174) << "the gun's meter is bright when it is ready";
            }
        }
    // The sight about the window's middle; the bracket on the target ahead, in the window.
    ASSERT_FALSE(sight.empty());
    for (const auto& [x, y] : sight) {
        EXPECT_LE(std::abs(x - mx), 12);
        EXPECT_LE(std::abs(y - my), 12);
    }
    EXPECT_FALSE(bracket.empty());
    // Just outside the window the panel is as it was.
    EXPECT_EQ(pixel(frame, w.x - 1, w.y + 5), 0x55);
    EXPECT_EQ(pixel(frame, w.x + w.w, w.y + 5), 0x55);
    EXPECT_EQ(pixel(frame, w.x + 5, w.y - 1), 0x55);
    // The crosses: 3 missiles light the lower row's last 12 columns; the rest is dark.
    const auto& x0 = l.crosses;
    for (int y = x0.y; y < x0.y + x0.h; ++y)
        for (int x = x0.x; x < x0.x + x0.w; ++x) {
            const bool lit = y >= x0.y + 6 && y < x0.y + 10 && x >= x0.x + x0.w - 12;
            EXPECT_EQ(pixel(frame, x, y), lit ? 174 : 73) << x << ", " << y;
        }
    // The slider is at the bottom of its column at a stop; the fuel gauge at the top, full; its
    // line beside it.
    const auto& s = l.slider;
    EXPECT_EQ(pixel(frame, s.x, s.top), 0);
    EXPECT_EQ(pixel(frame, s.x, s.top + s.travel), 0x66);
    EXPECT_EQ(pixel(frame, s.x + s.w - 1, s.top + s.travel), 0x66);
    EXPECT_EQ(pixel(frame, s.x + s.w, s.top + s.travel), 0x55);
    const auto& f = l.fuel;
    EXPECT_EQ(pixel(frame, f.x, s.top), 0x67);
    EXPECT_EQ(pixel(frame, f.x + f.cut_w - 1, s.top), 0x67);
    for (int y = s.top; y <= f.max_y; ++y)
        EXPECT_EQ(pixel(frame, f.line_x, y), f.line_colour);
    EXPECT_EQ(pixel(frame, f.line_x, f.max_y + 1), 0x55);
    // The hull bar's row: cleared, with the whole hull's bar about its middle in what is left's
    // colour.
    const auto& hb = l.hull_bar;
    EXPECT_EQ(pixel(frame, hb.middle, hb.y), hb.left_colour);
    EXPECT_EQ(pixel(frame, hb.clear_from, hb.y), 0);
    EXPECT_EQ(pixel(frame, hb.clear_to, hb.y), 0);
    EXPECT_EQ(pixel(frame, hb.clear_to + 1, hb.y), 0x55);
    EXPECT_EQ(pixel(frame, hb.middle, hb.y - 1), 0x55);
    // The message bar is cleared; the radar's middle has the ship's mark.
    for (int y = l.message.clear.y; y < l.message.clear.y + l.message.clear.h; ++y)
        for (int x = l.message.clear.x; x < l.message.clear.x + l.message.clear.w; ++x)
            EXPECT_EQ(pixel(frame, x, y), 0);
    EXPECT_EQ(ring(frame, l.radar.x, l.radar.y, l.radar.w, l.radar.h), 2);
    // The target's display and the 3D view are the record's windows.
    const auto display = games::screens::combat_screen::display_window(l);
    EXPECT_EQ(display.left, l.display.x);
    EXPECT_EQ(display.top, l.display.y);
    EXPECT_EQ(display.right, l.display.x + l.display.w - 1);
    EXPECT_EQ(display.bottom, l.display.y + l.display.h - 1);
    const auto scene = c->screen->scene_window();
    EXPECT_EQ(scene.left, w.x);
    EXPECT_EQ(scene.top, w.y);
    EXPECT_EQ(scene.right, w.x + w.w - 1);
    EXPECT_EQ(scene.bottom, w.y + w.h - 1);
}

TEST(cockpit_layout, a_line_is_put_up_in_the_moved_message_bar) {
    const auto l = moved_layout();
    auto c = cockpit_of(l, 3, 4);
    c->screen->say("A LINE");
    render::indexed_renderer r(l.space);
    const auto frame = frame_of(*c, r);
    int inked = 0;
    for (int y = 0; y < frame.height; ++y)
        for (int x = 0; x < frame.width; ++x)
            if (pixel(frame, x, y) == l.message.colour) {
                ++inked;
                EXPECT_TRUE(in(l.message.clear, x, y)) << x << ", " << y;
            }
    EXPECT_GT(inked, 0);
}

TEST(cockpit_layout, the_plain_view_is_laid_out_by_the_record) {
    const auto l = moved_layout();
    auto a = test::cockpit_assets(l, false);
    auto screen_made = games::make_cockpit_maker()->make(std::move(a), core::shared_rng(5));
    auto& screen = *screen_made;
    content::font font = test::block_font();
    games::ui::theme theme;
    const auto bindings = games::ui::default_bindings();
    input::input_state input(bindings);
    render::indexed_renderer r(l.space);
    games::ui::install_ui_palette(r);
    games::ui::screen_context ctx{r, input, font, theme};
    screen.draw(ctx);
    const auto frame = r.snapshot();
    // The cross in the middle of the view, the text's lines starting at their places under it.
    const int cx = l.plain.view_w / 2, cy = l.plain.view_h / 2;
    const auto mark = pixel(frame, cx - 10, cy);
    EXPECT_NE(mark, 0);
    EXPECT_EQ(pixel(frame, cx, cy - 8), mark);
    EXPECT_EQ(pixel(frame, cx - 11, cy), 0);
    for (const int line : l.plain.lines) {
        bool ink = false;
        for (int x = l.plain.text_x; x < l.plain.text_x + 3; ++x)
            ink = ink || pixel(frame, x, l.plain.view_h + line) != 0;
        EXPECT_TRUE(ink) << "a line at " << line;
        EXPECT_EQ(pixel(frame, l.plain.text_x - 1, l.plain.view_h + line), 0);
    }
}

TEST(cockpit_layout,
     the_turret_looks_over_the_whole_space_with_the_radar_where_the_missile_panel_has_it) {
    const auto l = moved_layout();
    auto a = test::cockpit_assets(l);
    auto asked = std::make_shared<bool>(false);
    a.make_controls = [asked] {
        struct turret_key final : controls::flight_controls {
            std::shared_ptr<bool> asked;
            controls::flight_orders orders(const input::input_state&,
                                           const controls::flight_situation&) override {
                controls::flight_orders o;
                o.next_view = std::exchange(*asked, false);
                return o;
            }
            controls::throttle_orders fly(const input::input_state&,
                                          const controls::flight_situation&) override {
                return {};
            }
            flight::asked_turn take_turn(const controls::flight_situation&) override { return {}; }
            int turn_limit(int craft, const controls::flight_situation&) const override {
                return craft;
            }
        };
        auto made = std::make_unique<turret_key>();
        made->asked = asked;
        return std::unique_ptr<controls::flight_controls>(std::move(made));
    };
    auto screen_made = games::make_cockpit_maker()->make(std::move(a), core::shared_rng(5));
    auto& screen = *screen_made;
    content::font font = test::block_font();
    games::ui::theme theme;
    const auto bindings = games::ui::default_bindings();
    input::input_state input(bindings);
    render::indexed_renderer r(l.space);
    games::ui::screen_context ctx{r, input, font, theme};
    *asked = true;
    for (int i = 0; i < 10; ++i)
        (void)screen.update(ctx);
    ASSERT_EQ(screen.sim().dos()->world_ref().viewpoint, 1);
    screen.draw(ctx);
    const auto frame = r.snapshot();
    // The radar's middle at the missile panel's place for it; the sight in the middle of the whole
    // space.
    EXPECT_EQ(ring(frame, l.missile.radar_x, l.missile.radar_y, l.radar.w, l.radar.h), 2);
    const int mx = (l.space.width + 1) / 2, my = (l.space.height + 1) / 2;
    bool sight = false;
    for (int y = my - 12; y <= my + 12; ++y)
        for (int x = mx - 12; x <= mx + 12; ++x)
            sight = sight || pixel(frame, x, y) == l.sight_colour;
    EXPECT_TRUE(sight);
}

TEST(cockpit_layout, the_missile_panel_is_composed_where_a_moved_layout_puts_it) {
    const auto l = moved_layout();
    cockpit_compositor c(l);
    // The panel's picture all 0x55, with the pieces in colours of their own at their cuts.
    content::image panel;
    panel.width = l.space.width, panel.height = l.space.height;
    panel.pixels.assign(static_cast<std::size_t>(panel.width * panel.height), 0x55);
    const auto& m = l.missile;
    const auto put = [&](const games::screens::cockpit_cut& cut, std::uint8_t colour) {
        for (int j = 0; j < m.piece_h; ++j)
            for (int i = 0; i < m.piece_w; ++i)
                panel.pixels[static_cast<std::size_t>((cut.cut_y + j) * panel.width + cut.cut_x +
                                                      i)] = colour;
    };
    put(m.hull, 0x61), put(m.speed, 0x62), put(m.charge, 0x63);
    // A systems' bar dark over a few units of the panel, in the bar's first colour.
    for (int i = 0; i < 4; ++i)
        panel.pixels[static_cast<std::size_t>(230 * panel.width + 300 + i)] = m.dark_bar[0].from;
    c.start_missile_panel(panel.pixels, false);
    const std::vector<cockpit_compositor::dark_place> dark{{300, 230, 2, 1}};
    c.missile_gauges(panel, dark, {.hull_rise = 5, .speed_rise = 7, .charge_rise = 9});
    const auto at = [&](int x, int y) { return c.at(x, y); };
    // The view's rows and the radar's field are cleared, the rest is the panel.
    EXPECT_EQ(at(5, m.view_h - 1), 0);
    EXPECT_EQ(at(5, m.view_h), 0x55);
    EXPECT_EQ(at(m.radar_x, m.radar_y), 0);
    EXPECT_EQ(at(m.radar_x + l.radar.w - 1, m.radar_y + l.radar.h - 1), 0);
    EXPECT_EQ(at(m.radar_x + l.radar.w, m.radar_y), 0x55);
    // The dark bar turns only its own place.
    EXPECT_EQ(at(300, 230), m.dark_bar[0].to);
    EXPECT_EQ(at(301, 230), m.dark_bar[0].to);
    EXPECT_EQ(at(302, 230), m.dark_bar[0].from);
    // The instruments' room cleared, the filler beside it, and each piece risen by its reading.
    EXPECT_EQ(at(m.filler.x, m.filler.y), m.filler_colour);
    EXPECT_EQ(at(m.filler.x + m.filler.w - 1, m.filler.y + m.filler.h - 1), m.filler_colour);
    EXPECT_EQ(at(m.hull.x + m.piece_w - 1, m.piece_base - 5), 0x61);
    EXPECT_EQ(at(m.hull.x + m.piece_w - 1, m.piece_base - 6), 0);
    EXPECT_EQ(at(m.speed.x + m.piece_w - 1, m.piece_base - 7), 0x62);
    EXPECT_EQ(at(m.charge.x, m.piece_base - 9), 0x63);
    EXPECT_EQ(at(m.charge.x, m.gauges_max_y), 0x63);
    EXPECT_EQ(at(m.charge.x, m.gauges_max_y + 1), 0x55);
}

TEST(cockpit_layout, a_record_gives_a_craft_its_own_places_over_the_missiles_and_writes_them_back) {
    const auto read = games::screens::read_cockpit_layout(R"({
        "missile": {"view_h": 100},
        "crafts": [
          {"craft": 2, "panel": "fighter", "frame": "fighter_frame",
           "missile": {"radar": [20, 130], "radar_size": [64, 48], "piece_rise": 90, "speed_full": 150,
                       "show": {"name": false}}},
          {"craft": 0, "missile": {"show": {"radar": false, "charge": false, "bars": false}}}
        ]})",
                                                          "layouts/cockpit.json");
    ASSERT_TRUE(read) << read.error().message;
    const auto& l = *read;
    ASSERT_EQ(l.crafts.size(), 2u);
    const auto* fighter = l.craft_of(2);
    const auto* kamikaze = l.craft_of(0);
    ASSERT_NE(fighter, nullptr);
    ASSERT_NE(kamikaze, nullptr);
    EXPECT_EQ(l.craft_of(1), nullptr) << "a kind the layout leaves out has the missile's panel";
    EXPECT_EQ(fighter->panel, "fighter");
    EXPECT_EQ(fighter->frame, "fighter_frame");
    EXPECT_EQ(fighter->place.view_h, 100) << "keys left out are the layout's missile's";
    EXPECT_EQ(fighter->place.radar_x, 20);
    EXPECT_EQ(fighter->place.radar_w, 64);
    EXPECT_EQ(fighter->place.radar_h, 48);
    EXPECT_EQ(fighter->place.piece_rise, 90);
    EXPECT_EQ(kamikaze->place.piece_rise, 32) << "(the original's, where it is not given)";
    EXPECT_EQ(fighter->place.speed_full, 150);
    EXPECT_EQ(kamikaze->place.speed_full, 0) << "(the original's 200, with no stop)";
    EXPECT_FALSE(fighter->place.show_name);
    EXPECT_TRUE(fighter->place.show_radar);
    EXPECT_EQ(kamikaze->panel, "");
    EXPECT_FALSE(kamikaze->place.show_radar);
    EXPECT_FALSE(kamikaze->place.show_charge);
    EXPECT_FALSE(kamikaze->place.show_bars);
    EXPECT_TRUE(kamikaze->place.show_hull);
    EXPECT_TRUE(kamikaze->place.show_speed);
    EXPECT_EQ(l.missile.radar_w, 0) << "the missile's own is as it was";
    EXPECT_TRUE(l.missile.show_radar);
    const auto again = games::screens::read_cockpit_layout(games::screens::write_cockpit_layout(l),
                                                           "layouts/cockpit.json");
    ASSERT_TRUE(again) << again.error().message;
    EXPECT_EQ(*again, l);
    // A layout without them writes none, as the original's does.
    EXPECT_EQ(games::screens::write_cockpit_layout(games::screens::original_cockpit_layout())
                  .find("crafts"),
              std::string::npos);
}

TEST(cockpit_layout, a_craft_that_is_given_wrongly_is_refused_naming_the_place) {
    const auto refused = [](const std::string& text) {
        const auto read = games::screens::read_cockpit_layout(text, "layouts/cockpit.json");
        return read ? std::string() : read.error().message;
    };
    EXPECT_EQ(refused(R"({"crafts": [{"craft": 2}, {"craft": 2}]})"),
              "layouts/cockpit.json: crafts[1]: names a kind of craft an earlier one has");
    EXPECT_EQ(refused(R"({"crafts": [{"panel": "x"}]})"),
              "layouts/cockpit.json: crafts[0]: needs 'craft', the number of the kind of craft");
    EXPECT_EQ(refused(R"({"crafts": [{"craft": 1, "panel": "../x"}]})"),
              "layouts/cockpit.json: crafts[0]: 'panel' must be the plain name of a picture");
    EXPECT_EQ(refused(R"({"crafts": [{"craft": 1, "frame": 4}]})"),
              "layouts/cockpit.json: crafts[0]: 'frame' must be the plain name of a picture");
    EXPECT_EQ(refused(R"({"crafts": [{"craft": 1, "colour": 4}]})"),
              "layouts/cockpit.json: crafts[0]: there is nothing called 'colour'");
    EXPECT_EQ(refused(R"({"crafts": [{"craft": 1, "missile": {"radar_size": [10, 0]}}]})"),
              "layouts/cockpit.json: missile: 'radar_size' must give both sides or none (0 and 0: "
              "the drawing's own)");
    EXPECT_EQ(refused(R"({"crafts": [{"craft": 1, "missile": {"show": {"radar": 0}}}]})"),
              "layouts/cockpit.json: missile.show: 'radar' must be true or false");
    EXPECT_EQ(refused(R"({"crafts": [{"craft": 1, "missile": {"show": {"sound": true}}}]})"),
              "layouts/cockpit.json: missile.show: there is nothing called 'sound'");
    EXPECT_EQ(refused(R"({"crafts": [{"craft": 1, "missile": {"radar": [300, 100]}}]})"),
              "layouts/cockpit.json: 'crafts[0].missile.radar' does not lie inside the space");
    EXPECT_EQ(refused(R"({"crafts": [{"craft": 1, "missile": {"radar": [201, 100],
                                                                "radar_size": [200, 80]}}]})"),
              "layouts/cockpit.json: 'crafts[0].missile.radar' does not lie inside the space");
    std::string nine = R"({"crafts": [)";
    for (int i = 0; i < 9; ++i)
        nine += (i ? ", " : "") + std::string(R"({"craft": )") + std::to_string(i) + "}";
    EXPECT_EQ(refused(nine + "]}"),
              "layouts/cockpit.json: crafts: must be a list of at most 8 craft");
}

TEST(cockpit_layout, a_craft_panel_shows_only_what_its_place_says_and_a_larger_radar_clears_more) {
    auto l = moved_layout();
    auto place = l.missile;
    place.show_radar = false, place.show_hull = false, place.show_speed = true,
    place.show_charge = false, place.show_bars = false;
    cockpit_compositor c(l);
    content::image panel;
    panel.width = l.space.width, panel.height = l.space.height;
    panel.pixels.assign(static_cast<std::size_t>(panel.width * panel.height), 0x55);
    const auto put = [&](const games::screens::cockpit_cut& cut, std::uint8_t colour) {
        for (int j = 0; j < place.piece_h; ++j)
            for (int i = 0; i < place.piece_w; ++i)
                panel.pixels[static_cast<std::size_t>((cut.cut_y + j) * panel.width + cut.cut_x +
                                                      i)] = colour;
    };
    put(place.hull, 0x61), put(place.speed, 0x62), put(place.charge, 0x63);
    for (int i = 0; i < 4; ++i)
        panel.pixels[static_cast<std::size_t>(230 * panel.width + 300 + i)] =
            place.dark_bar[0].from;
    c.start_missile_panel(panel.pixels, false, &place);
    c.missile_gauges(panel, std::vector<cockpit_compositor::dark_place>{{300, 230, 2, 1}},
                     {.hull_rise = 5, .speed_rise = 7, .charge_rise = 9}, &place);
    EXPECT_EQ(c.at(place.radar_x, place.radar_y), 0x55) << "no radar: its field is not cleared";
    EXPECT_EQ(c.at(300, 230), place.dark_bar[0].from) << "no bars: nothing goes dark";
    EXPECT_EQ(c.at(place.speed.x + place.piece_w - 1, place.piece_base - 7), 0x62);
    EXPECT_EQ(c.at(place.hull.x + place.piece_w - 1, place.piece_base - 5), 0)
        << "(the room of the instruments is cleared, and a piece not shown is not laid)";
    EXPECT_EQ(c.at(place.charge.x, place.piece_base - 9), 0);
    // A radar of its own size clears a field that large.
    place.show_radar = true, place.radar_w = 150, place.radar_h = 90;
    c.start_missile_panel(panel.pixels, false, &place);
    EXPECT_EQ(c.at(place.radar_x + 149, place.radar_y + 89), 0);
    EXPECT_EQ(c.at(place.radar_x + 150, place.radar_y), 0x55);
    EXPECT_EQ(c.at(place.radar_x, place.radar_y + 90), 0x55);
}

TEST(cockpit_layout, the_system_name_and_the_hull_bar_follow_the_record) {
    const auto l = moved_layout();
    render::indexed_renderer r(l.space);
    const auto font = test::block_font();
    games::screens::draw_system_name(r, {}, font, "AB", l.missile);
    const auto frame = r.snapshot();
    const auto& n = l.missile.system_name;
    int name = 0, shadow = 0;
    for (int y = 0; y < frame.height; ++y)
        for (int x = 0; x < frame.width; ++x) {
            const auto p = pixel(frame, x, y);
            if (p == l.missile.name_colour || p == l.missile.name_shadow) {
                EXPECT_TRUE(x >= n.x && x <= n.x + n.w && y >= n.y && y < n.y + n.h + 1)
                    << x << ", " << y;
                (p == l.missile.name_colour ? name : shadow)++;
            }
        }
    EXPECT_GT(name, 0);
    EXPECT_GT(shadow, 0);
}

TEST(cockpit_layout, the_doors_are_put_at_their_place_and_only_in_the_window) {
    const auto l = moved_layout();
    content::image doors;
    doors.width = 320, doors.height = 200;
    doors.pixels.assign(320 * 200, 0x44);
    std::vector<std::uint8_t> screen(static_cast<std::size_t>(l.space.width * l.space.height), 0);
    games::screens::draw_bay_doors(screen, doors, 0, l);
    const auto at = [&](int x, int y) {
        return screen[static_cast<std::size_t>(y * l.space.width + x)];
    };
    const auto& w = l.window;
    // Closed, the doors' columns 0..153 and 166.. fill the window from their corner on, the gap
    // between black.
    EXPECT_EQ(at(w.x + w.w - 1, w.y + w.h - 1), 0x44);
    EXPECT_EQ(at(l.doors_x + 153, w.y + w.h - 1), 0x44);
    EXPECT_EQ(at(l.doors_x + 160, w.y + w.h - 1), 0);
    EXPECT_EQ(at(l.doors_x, w.y + w.h - 1), 0x44);
    EXPECT_EQ(at(l.doors_x - 1, w.y + w.h - 1), 0);
    // Above the doors' first row and outside the window nothing is drawn.
    EXPECT_EQ(at(w.x + 20, l.doors_y - 1), 0);
    EXPECT_EQ(at(w.x + 20, l.doors_y), 0x44);
    EXPECT_EQ(at(w.x - 1, w.y + w.h - 1), 0);
    EXPECT_EQ(at(w.x + 20, w.y + w.h), 0);
}

TEST(cockpit_layout, the_shake_reads_the_whole_space_a_few_units_on) {
    const core::layout_space space{400, 260};
    render::indexed_renderer r(space);
    content::image ramp;
    ramp.width = 400, ramp.height = 260;
    for (int i = 0; i < 400 * 260; ++i)
        ramp.pixels.push_back(static_cast<std::uint8_t>(i % 251 + 1));
    r.draw_sprite({}, 0, 0, ramp);
    cockpit_compositor::shake(r, space, 3);
    const auto frame = r.snapshot();
    EXPECT_EQ(pixel(frame, 0, 0), pixel(ramp, 3, 0));
    EXPECT_EQ(pixel(frame, 397, 0), pixel(ramp, 0, 1)); // (the end of a row is the next's start)
    EXPECT_EQ(pixel(frame, 399, 258), pixel(ramp, 2, 259));
    EXPECT_EQ(pixel(frame, 397, 259), 0); // (the last row runs out into black)
}

TEST(cockpit_layout, the_radar_puts_its_middle_in_the_middle_of_its_field) {
    struct marks final : games::flight::radar_canvas {
        std::vector<std::pair<int, int>> plotted;
        void plot(int x, int y, int) override { plotted.push_back({x, y}); }
        void line(int, int, int, int, int) override {}
    } canvas;
    games::flight::radar radar;
    radar.set_field(103, 68);
    radar.draw_rings(canvas);
    EXPECT_EQ(canvas.plotted.back(), std::make_pair(51, 33));
}

// ---- A cockpit at 1280 x 720 ----

namespace {

cockpit_layout wide_layout() {
    const auto read = games::screens::read_cockpit_layout(R"({
        "space": [1280, 720], "shape": "square",
        "window": {"x": 128, "y": 4, "w": 1024, "h": 420},
        "star_field": [511, 420],
        "radar": {"x": 700, "y": 500, "w": 100, "h": 75},
        "display": {"x": 200, "y": 500, "w": 100, "h": 75},
        "hull_bar": {"y": 480, "middle": 640, "clear_from": 300, "clear_to": 980},
        "message": {"clear": {"x": 300, "y": 440, "w": 680, "h": 7}, "text": [300, 441]},
        "meter": {"x": 1200, "y": 60, "w": 24, "h": 40},
        "crosses": {"x": 1180, "y": 120, "w": 20, "h": 10},
        "slider": {"x": 1180, "top": 200, "w": 10, "h": 39, "cut": [35, 2], "max_y": 260, "travel": 37},
        "fuel": {"x": 1220, "w": 11, "h": 40, "cut_x": 50, "cut_w": 13, "line_x": 1240, "max_y": 260},
        "missile": {"view_h": 460, "radar": [600, 600], "gauges": {"x": 1000, "y": 560, "w": 43, "h": 39},
                    "gauges_max_y": 600, "piece_base": 596, "filler": {"x": 1043, "y": 560, "w": 3, "h": 39},
                    "hull": {"cut": [150, 161], "x": 1030}, "speed": {"cut": [133, 161], "x": 1015},
                    "charge": {"cut": [116, 161], "x": 1000}, "system_name": {"x": 100, "y": 680, "w": 44, "h": 7}},
        "plain": {"view": [1280, 600]}
    })",
                                                          "wide.json");
    EXPECT_TRUE(read) << read.error().message;
    return read ? *read : cockpit_layout{};
}

} // namespace

TEST(cockpit_layout,
     a_cockpit_at_1280_by_720_is_drawn_on_the_indexed_renderer_and_the_two_plane_one_alike) {
    const auto l = wide_layout();
    ASSERT_EQ(l.space.width, 1280);
    auto c = cockpit_of(l, 7, 40);
    render::indexed_renderer one(l.space);
    const auto frame = frame_of(*c, one);
    ASSERT_EQ(frame.width, 1280);
    ASSERT_EQ(frame.height, 720);
    // The window cleared, the panel round it, the radar's mark and the meter where the record has
    // them.
    EXPECT_NE(pixel(frame, l.window.x + 3, l.window.y + 3), 0x55);
    EXPECT_EQ(pixel(frame, l.window.x - 1, l.window.y + 3), 0x55);
    EXPECT_EQ(ring(frame, l.radar.x, l.radar.y, l.radar.w, l.radar.h), 2);
    EXPECT_EQ(pixel(frame, l.meter.x + l.meter.w - 1, l.meter.y + l.meter.h - 1), 174);
    // At two pixels to a unit, the same picture a block of four pixels to a unit.
    render::two_plane_renderer two(2, l.space);
    two.begin_frame(l.space);
    games::ui::screen_context ctx{two, c->input, c->font, c->theme};
    c->screen->draw(ctx);
    const auto indices = two.indices(0);
    ASSERT_EQ(indices.size(), static_cast<std::size_t>(2560 * 1440));
    int differing = 0;
    for (int y = 0; y < 1440; ++y)
        for (int x = 0; x < 2560; ++x)
            if (indices[static_cast<std::size_t>(y * 2560 + x)] != pixel(frame, x / 2, y / 2))
                ++differing;
    EXPECT_EQ(differing, 0);
}

TEST(cockpit_layout, a_mouse_sweep_across_1280_units_steers_as_one_across_320) {
    // The same sweep of the hand: a quarter of the picture's width, in a cockpit at 320 x 200 and
    // at 1280 x 720.
    const auto turned = [](const cockpit_layout& l) {
        games::session session(test::block_font(), games::ui::default_bindings());
        auto a = test::cockpit_assets(l);
        a.approach = true;
        session.screens().push(
            games::make_cockpit_maker()->make(std::move(a), core::shared_rng(5)));
        auto* cockpit = dynamic_cast<games::screens::combat_screen*>(session.screens().top());
        (void)session.tick();
        const int step = l.space.width / 80; // (4 units of 320 a tick)
        int x = l.space.width / 4;
        for (int i = 0; i < 20; ++i) {
            session.feed({input::input_event::kind::pointer, {}, false, x, l.space.height / 2});
            x += step;
            (void)session.tick();
        }
        for (int i = 0; i < 20; ++i)
            (void)session.tick();
        return cockpit->sim().dos()->world_ref().objects[0].heading;
    };
    const auto at_320 = turned(games::screens::original_cockpit_layout());
    const auto at_1280 = turned(wide_layout());
    EXPECT_NE(at_320, 0) << "the sweep turned the ship";
    EXPECT_EQ(at_1280, at_320);
}

// ---- A pack's record ----

namespace {

/// A pack's content with the cockpit's picture and the ship models said to be there.
class with_cockpit final : public games::supply::content_source {
public:
    explicit with_cockpit(std::unique_ptr<games::supply::content_source> pack)
        : pack_(std::move(pack)) {
        cockpit_.picture = "cockpit";
    }
    const content::string_table& strings() const override { return pack_->strings(); }
    const games::supply::cockpit_content& cockpit() const override { return cockpit_; }
    const games::supply::fight_words& fight() const override { return pack_->fight(); }
    const games::supply::world_names& names() const override { return pack_->names(); }
    const games::supply::screen_words& screens() const override { return pack_->screens(); }
    const games::supply::opening_content& opening() const override { return pack_->opening(); }
    const games::supply::ending_content& ending() const override { return pack_->ending(); }
    const games::supply::ship_tables& ships() const override { return pack_->ships(); }
    const games::supply::trade_content& trading() const override { return pack_->trading(); }
    const std::optional<games::supply::engine_room_content>& engine_room() const override {
        return pack_->engine_room();
    }
    const games::supply::translator_content& translator() const override {
        return pack_->translator();
    }
    std::optional<games::screens::cockpit_layout> cockpit_layout() const override {
        return pack_->cockpit_layout();
    }
    std::shared_ptr<const content::image> picture(std::string_view name) const override {
        return pack_->picture(name);
    }
    std::shared_ptr<const formats::pan_file> animation(std::string_view name) const override {
        return pack_->animation(name);
    }
    std::shared_ptr<const formats::model_catalog> model_set(std::string_view name) const override {
        return pack_->model_set(name);
    }
    bool has_models(std::string_view name) const override {
        return name == "ships" || pack_->has_models(name);
    }
    std::optional<formats::palette_range> colours(std::string_view name) const override {
        return pack_->colours(name);
    }
    core::result<std::vector<content::font>> fonts(std::string_view name) const override {
        return pack_->fonts(name);
    }
    std::optional<core::result<content::cluster>> cluster(int number) const override {
        return pack_->cluster(number);
    }
    bool has_cluster(int number) const override { return pack_->has_cluster(number); }
    std::optional<core::result<formats::dialog_bin>>
    dialogue(std::string_view name) const override {
        return pack_->dialogue(name);
    }
    std::optional<std::vector<std::string>> text_pages(std::string_view name) const override {
        return pack_->text_pages(name);
    }
    std::optional<std::vector<std::string>> ending_words() const override {
        return pack_->ending_words();
    }

private:
    std::unique_ptr<games::supply::content_source> pack_;
    games::supply::cockpit_content cockpit_;
};

core::result<std::unique_ptr<games::supply::content_source>> pack_with(const char* record,
                                                                       vfs::vfs& files) {
    auto source = std::make_unique<vfs::memory_source>();
    if (record)
        source->add("layouts/cockpit.json", record);
    files.mount("pack", std::move(source));
    return games::pack::read_pack_content(files);
}

} // namespace

TEST(cockpit_layout, a_pack_gives_its_record_and_the_catalogue_offers_its_cockpit_only_with_one) {
    vfs::vfs without_files, with_files, bad_files;
    auto without = pack_with(nullptr, without_files);
    ASSERT_TRUE(without) << without.error().message;
    EXPECT_FALSE((*without)->cockpit_layout().has_value());
    auto with = pack_with(
        R"({"space": [1280, 720], "window": {"x": 128, "y": 4, "w": 1024, "h": 420}})", with_files);
    ASSERT_TRUE(with) << with.error().message;
    ASSERT_TRUE((*with)->cockpit_layout().has_value());
    EXPECT_EQ((*with)->cockpit_layout()->space.width, 1280);
    EXPECT_EQ((*with)->cockpit_layout()->window.w, 1024);
    const auto bad = pack_with(R"({"window": {"x": 500}})", bad_files);
    ASSERT_FALSE(bad);
    EXPECT_EQ(bad.error().message, "layouts/cockpit.json: 'window' does not lie inside the space");
    // The cockpit, and a practice fight, need the record as well as the picture and the models.
    const with_cockpit drawn_without(std::move(*without)), drawn_with(std::move(*with));
    EXPECT_TRUE(games::pack::content_draws_cockpit(drawn_without));
    EXPECT_FALSE(games::pack::content_makes(drawn_without, "cockpit"));
    EXPECT_FALSE(games::pack::content_makes(drawn_without, "practice_fight"));
    EXPECT_TRUE(games::pack::content_makes(drawn_with, "cockpit"));
    EXPECT_TRUE(games::pack::content_makes(drawn_with, "practice_fight"));
    EXPECT_TRUE(games::pack::content_makes(drawn_without,
                                           "main_menu")); // (the pages keep the original's places)
}

// ---- A panel whose picture is not its layout's size ----

namespace {

/// A picture of `w` x `h`, every pixel `colour`.
std::shared_ptr<content::image> plain_picture(int w, int h, std::uint8_t colour) {
    auto image = std::make_shared<content::image>();
    image->width = w, image->height = h;
    image->pixels.assign(static_cast<std::size_t>(w) * static_cast<std::size_t>(h), colour);
    return image;
}

} // namespace

TEST(cockpit_layout, a_panel_refuses_a_picture_of_another_size_than_its_layout) {
    // A picture of 1280 x 720 with the original's layout (320 x 200): the panel is black, the
    // size of the layout's space.
    games::screens::cockpit_panel::assets a;
    a.picture = plain_picture(1280, 720, 0x55);
    content::palette colours{};
    games::screens::cockpit_panel panel(a, colours);
    const auto& picture = panel.compose({});
    ASSERT_EQ(picture.size(), static_cast<std::size_t>(320 * 200));
    EXPECT_EQ(picture[static_cast<std::size_t>(150 * 320 + 5)], 0);
    EXPECT_EQ(panel.space(), games::screens::original_cockpit_layout().space);
    EXPECT_FALSE(games::screens::cockpit_panel::fits(*a.picture, a.layout));
}

TEST(cockpit_layout, a_panel_of_1280_by_720_is_the_backdrop_of_the_window_pages_at_its_size) {
    games::screens::cockpit_panel::assets a;
    a.picture = plain_picture(1280, 720, 0x55);
    a.layout = wide_layout();
    content::palette colours{};
    games::screens::window_pages_layout pages;
    pages.backdrop = games::screens::window_pages_layout::cockpit;
    pages.space = a.layout.space;
    ASSERT_TRUE(pages.over_cockpit());
    auto panel = games::screens::window_panel(pages, a, colours, {});
    ASSERT_TRUE(panel);
    const auto backdrop = games::screens::window_backdrop(pages, panel.get(), {}, nullptr);
    ASSERT_EQ(backdrop.width, 1280);
    ASSERT_EQ(backdrop.height, 720);
    ASSERT_EQ(backdrop.pixels.size(), static_cast<std::size_t>(1280 * 720));
    // The panel round the view, and the view cleared.
    EXPECT_EQ(pixel(backdrop, 1270, 700), 0x55);
    EXPECT_EQ(pixel(backdrop, a.layout.window.x + 5, a.layout.window.y + 5), 0);
}

TEST(cockpit_layout, a_light_outside_the_panel_paints_nothing) {
    const cockpit_compositor c(games::screens::original_cockpit_layout());
    std::vector<std::uint8_t> small(100, 7); // (a panel smaller than the layout's space)
    c.paint_light(small, -5, -5, 400, 300, 7, 9);
    EXPECT_EQ(std::count(small.begin(), small.end(), std::uint8_t{9}), 100);
    std::vector<std::uint8_t> whole(320 * 200, 7);
    c.paint_light(whole, 318, 198, 10, 10, 7, 9);
    EXPECT_EQ(std::count(whole.begin(), whole.end(), std::uint8_t{9}), 4);
}

TEST(cockpit_layout, crosses_too_small_for_two_rows_of_five_are_refused_by_name) {
    const auto narrow =
        games::screens::read_cockpit_layout(R"({"crosses":{"x":0,"y":0,"w":4,"h":10}})", "c.json");
    ASSERT_FALSE(narrow);
    EXPECT_EQ(narrow.error().message,
              "c.json: 'crosses' must be at least 20 units wide and 10 high (two rows of five "
              "missiles)");
    const auto low =
        games::screens::read_cockpit_layout(R"({"crosses":{"x":0,"y":0,"w":20,"h":9}})", "c.json");
    ASSERT_FALSE(low);
    EXPECT_NE(low.error().message.find("'crosses'"), std::string::npos);
    EXPECT_TRUE(games::screens::read_cockpit_layout(R"({"crosses":{"x":0,"y":0,"w":20,"h":10}})",
                                                    "c.json"));
}

TEST(cockpit_layout, the_crosses_of_many_missiles_light_nothing_outside_the_picture) {
    // Crosses at the left edge, and more missiles than the two rows hold: the lit run would start
    // left of the picture; nothing is put there, and nothing outside the two rows changes.
    auto l = games::screens::original_cockpit_layout();
    l.crosses = {0, 0, 20, 10};
    cockpit_compositor c(l);
    std::vector<std::uint8_t> panel(320 * 200, 73); // (all of it the dark light)
    content::image picture;
    picture.width = 320, picture.height = 200, picture.pixels = panel;
    c.compose_panel(panel, picture, {.gun_wait = 0, .missiles = 30, .speed = 0, .fuel = 500},
                    {73, 168, 174, 13});
    ASSERT_EQ(c.picture().size(), static_cast<std::size_t>(320 * 200));
    for (int y = 0; y < 10; ++y)
        for (int x = 0; x < 20; ++x) {
            const bool row = y < 4 || (y >= 6 && y < 10);
            EXPECT_EQ(c.at(x, y), row ? 174 : 73) << x << "," << y;
        }
    // The rows run on only to the right of the crosses' end, nowhere else.
    EXPECT_EQ(c.at(25, 2), 73);
    EXPECT_EQ(c.at(319, 0), 73);
}

namespace {

/// A pack whose files are all there but none of which can be read.
class unreadable_source final : public vfs::file_source {
public:
    bool exists(const std::string& path) const override { return path == "layouts/cockpit.json"; }
    core::result<vfs::bytes> read(const std::string&) const override {
        return core::fail(core::errc::io, "the disk would not give it");
    }
    std::vector<std::string> list() const override { return {"layouts/cockpit.json"}; }
};

} // namespace

TEST(cockpit_layout, a_record_that_is_there_but_cannot_be_read_stops_the_pack_naming_it) {
    vfs::vfs files;
    files.mount("pack", std::make_unique<unreadable_source>());
    const auto read = games::pack::read_pack_content(files);
    ASSERT_FALSE(read);
    EXPECT_EQ(read.error().message, "layouts/cockpit.json: the disk would not give it");
}

// ---- The cockpit's counts: stars, radar ranges, blinking lights and missiles to a row ----

TEST(cockpit_layout, the_original_cockpit_has_the_original_games_counts) {
    const auto& l = games::screens::original_cockpit_layout();
    EXPECT_EQ(l.stars, 30);
    EXPECT_EQ(l.missiles_per_row, 5);
    EXPECT_FALSE(l.radar_ranges.has_value());
    EXPECT_EQ(l.blink, (std::array<int, 4>{13, 16, 17, 18}));
    EXPECT_EQ(games::flight::starfield::count, 30);
    // A record that gives none of them reads as the original's, and a written one reads back.
    const auto read = games::screens::read_cockpit_layout("{}", "c.json");
    ASSERT_TRUE(read);
    EXPECT_EQ(read->stars, 30);
    auto varied = moved_layout();
    varied.stars = 47, varied.missiles_per_row = 7, varied.radar_ranges = {{1000, 2000, 30000}};
    varied.blink = {{40, 41, 42, 43}};
    varied.crosses.w = 28;
    const auto back =
        games::screens::read_cockpit_layout(games::screens::write_cockpit_layout(varied), "c.json");
    ASSERT_TRUE(back) << back.error().message;
    EXPECT_EQ(*back, varied);
}

TEST(cockpit_layout, the_reader_refuses_counts_out_of_range_naming_the_place) {
    const auto refused = [](const std::string& text) {
        const auto read = games::screens::read_cockpit_layout(text, "c.json");
        return read ? std::string() : read.error().message;
    };
    for (const char* bad : {R"({"stars": 0})", R"({"stars": 65})", R"({"stars": "30"})"})
        EXPECT_NE(refused(bad).find("'stars'"), std::string::npos) << bad;
    for (const char* bad : {R"({"missiles_per_row": 0})", R"({"missiles_per_row": 17})",
                            R"({"missiles_per_row": 2.5})"})
        EXPECT_NE(refused(bad).find("'missiles_per_row'"), std::string::npos) << bad;
    for (const char* bad : {R"({"radar_ranges": [1, 2]})", R"({"radar_ranges": [0, 5, 9]})",
                            R"({"radar_ranges": [1, 2, 40000]})", R"({"radar_ranges": 7})"})
        EXPECT_NE(refused(bad).find("'radar_ranges'"), std::string::npos) << bad;
    // Each further than the last.
    EXPECT_NE(refused(R"({"radar_ranges": [5, 5, 9]})").find("'radar_ranges'"), std::string::npos);
    EXPECT_EQ(refused(R"({"radar_ranges": [5, 6, 9]})"), "");
    EXPECT_NE(refused(R"({"blink_entries": {"flash": 256}})").find("blink_entries"),
              std::string::npos);
    EXPECT_NE(refused(R"({"blink_entries": {"glow": 5}})").find("'glow'"), std::string::npos);
    // (16 is the pulse's already.)
    EXPECT_NE(refused(R"({"blink_entries": {"flash": 16}})").find("blink_entries"),
              std::string::npos);
    // Crosses must hold a row of the size asked.
    EXPECT_NE(refused(R"({"missiles_per_row": 8, "crosses": {"x": 0, "y": 0, "w": 31, "h": 10}})")
                  .find("32 units wide"),
              std::string::npos);
}

TEST(cockpit_layout, the_games_radar_ranges_replace_the_cockpit_datas_and_none_leaves_them) {
    games::flight::radar::tables given;
    given.range = {111, 222, 333};
    auto l = games::screens::original_cockpit_layout();
    EXPECT_EQ(games::screens::with_layout_ranges(l, given).range, given.range);
    l.radar_ranges = {{1000, 2000, 3000}};
    const auto changed = games::screens::with_layout_ranges(l, given);
    EXPECT_EQ(changed.range, (std::array<std::int16_t, 3>{1000, 2000, 3000}));
    EXPECT_EQ(changed.box_width, given.box_width);
}

TEST(cockpit_layout, a_cockpit_has_as_many_stars_as_its_layout_says) {
    for (const int stars : {30, 12, 64}) {
        auto l = games::screens::original_cockpit_layout();
        l.stars = stars;
        auto c = cockpit_of(l, 3, 4);
        EXPECT_EQ(c->screen->stars().size(), stars);
        // Only that many are scattered over the view: the rest of the table is untouched.
        int placed = 0;
        for (int i = 0; i < games::flight::starfield::capacity; ++i)
            placed += c->screen->stars().x[static_cast<std::size_t>(i)] != 0 ||
                              c->screen->stars().y[static_cast<std::size_t>(i)] != 0
                          ? 1
                          : 0;
        EXPECT_GT(placed, stars / 2);
        EXPECT_LE(placed, stars);
    }
}

TEST(cockpit_layout, the_blinking_lights_are_the_palette_entries_the_layout_names) {
    const auto frame_of_layout = [](const cockpit_layout& l) {
        auto c = cockpit_of(l, 3, 40);
        render::indexed_renderer r(l.space);
        return frame_of(*c, r);
    };
    const auto original = frame_of_layout(games::screens::original_cockpit_layout());
    auto l = games::screens::original_cockpit_layout();
    l.blink = {{40, 41, 42, 43}};
    const auto moved = frame_of_layout(l);
    ASSERT_TRUE(original.pal && moved.pal);
    for (int i = 0; i < 4; ++i) {
        const auto was = original.pal->colors[static_cast<std::size_t>(13 + (i == 0 ? 0 : 2 + i))];
        const auto now = moved.pal->colors[static_cast<std::size_t>(40 + i)];
        EXPECT_EQ(now.r, was.r) << i;
        EXPECT_EQ(now.g, was.g) << i;
        EXPECT_EQ(now.b, was.b) << i;
    }
}

TEST(cockpit_layout, the_crosses_show_the_missiles_in_rows_of_the_size_the_layout_says) {
    auto l = games::screens::original_cockpit_layout();
    l.missiles_per_row = 8;
    l.crosses = {288, 10, 32, 10};
    cockpit_compositor c(l);
    std::vector<std::uint8_t> panel(320 * 200, 73);
    content::image picture;
    picture.width = 320, picture.height = 200, picture.pixels = panel;
    // Eleven missiles: the lower row full (eight, 32 units), three in the upper row (12 units, at
    // its right end).
    c.compose_panel(panel, picture, {.gun_wait = 0, .missiles = 11, .speed = 0, .fuel = 500},
                    {73, 168, 174, 13});
    for (int x = 288; x < 320; ++x) {
        EXPECT_EQ(c.at(x, 17), 174) << x;                 // the lower row, lit all along
        EXPECT_EQ(c.at(x, 11), x >= 308 ? 174 : 73) << x; // the upper, from the right
    }
    // The original's five to a row, in the same place, is the original's picture.
    l.missiles_per_row = 5;
    l.crosses = {300, 10, 20, 10};
    cockpit_compositor five(l);
    five.compose_panel(panel, picture, {.gun_wait = 0, .missiles = 7, .speed = 0, .fuel = 500},
                       {73, 168, 174, 13});
    for (int x = 300; x < 320; ++x) {
        EXPECT_EQ(five.at(x, 17), 174) << x;
        EXPECT_EQ(five.at(x, 11), x >= 312 ? 174 : 73) << x;
    }
}

TEST(cockpit_layout, a_box_of_crosses_wider_than_its_rows_lights_rows_as_wide_as_their_missiles) {
    auto l = games::screens::original_cockpit_layout();
    l.missiles_per_row = 5;
    l.crosses = {288, 10, 32, 10}; // (wider than the 20 units the five missiles of a row need)
    cockpit_compositor c(l);
    std::vector<std::uint8_t> panel(320 * 200, 73);
    content::image picture;
    picture.width = 320, picture.height = 200, picture.pixels = panel;
    // Seven missiles: the lower row full (20 units, at the right end), two in the upper row.
    c.compose_panel(panel, picture, {.gun_wait = 0, .missiles = 7, .speed = 0, .fuel = 500},
                    {73, 168, 174, 13});
    for (int x = 288; x < 320; ++x) {
        EXPECT_EQ(c.at(x, 17), x >= 300 ? 174 : 73) << x;
        EXPECT_EQ(c.at(x, 11), x >= 312 ? 174 : 73) << x;
    }
}

TEST(cockpit_layout, more_missiles_than_the_rows_hold_light_nothing_beside_the_crosses) {
    // (A store larger than a game's two rows can show: the crosses fill and stop at their edges.)
    auto l = games::screens::original_cockpit_layout();
    const auto composed = [&](int missiles) {
        cockpit_compositor c(l);
        std::vector<std::uint8_t> panel(320 * 200, 73);
        content::image picture;
        picture.width = 320, picture.height = 200, picture.pixels = panel;
        c.compose_panel(panel, picture,
                        {.gun_wait = 0, .missiles = missiles, .speed = 0, .fuel = 500},
                        {73, 168, 174, 13});
        return std::vector<std::uint8_t>(c.picture().begin(), c.picture().end());
    };
    const auto none = composed(0), many = composed(30);
    int lit = 0;
    for (int y = 0; y < 200; ++y)
        for (int x = 0; x < 320; ++x) {
            const auto at = static_cast<std::size_t>(y * 320 + x);
            if (many[at] == none[at])
                continue;
            ++lit;
            EXPECT_TRUE(x >= l.crosses.x && x < l.crosses.x + l.crosses.w && y >= l.crosses.y &&
                        y < l.crosses.y + l.crosses.h)
                << x << "," << y;
        }
    EXPECT_GT(lit, 0);
}

TEST(cockpit_layout,
     a_radar_of_another_size_is_drawn_in_its_own_field_with_its_middle_in_the_middle) {
    for (const auto& size : {std::pair{120, 70}, std::pair{91, 60}}) {
        auto l = games::screens::original_cockpit_layout();
        l.radar = {100, 90, size.first, size.second};
        ASSERT_EQ(games::screens::cockpit_layout_problem(l), "");
        auto c = cockpit_of(l, 3, 8);
        render::indexed_renderer r(l.space);
        const auto frame = frame_of(*c, r);
        // The middle range's outer ring at its left end, and the ship's mark in the middle.
        EXPECT_EQ(ring(frame, l.radar.x, l.radar.y, l.radar.w, l.radar.h), 2)
            << size.first << "x" << size.second;
        EXPECT_EQ(pixel(frame, l.radar.x + (l.radar.w - 1) / 2, l.radar.y + (l.radar.h - 1) / 2),
                  2);
        // Nothing of it outside its field.
        EXPECT_EQ(pixel(frame, l.radar.x - 1, l.radar.y + (l.radar.h - 1) / 2 + 4), 0x55);
    }
}

TEST(cockpit_layout, every_star_of_the_view_is_drawn_and_spread_as_far_as_the_layout_says) {
    auto l = games::screens::original_cockpit_layout();
    EXPECT_EQ(l.star_spread, 1);
    // Forty-seven stars in a column, 10 units to the right of the middle, each in a colour of its
    // own.
    games::flight::starfield stars;
    stars.set_size(47);
    for (int i = 0; i < 47; ++i) {
        const auto k = static_cast<std::size_t>(i);
        stars.x[k] = static_cast<std::int16_t>(10 * 64);
        stars.y[k] = static_cast<std::int16_t>((i - 23) * 64);
        stars.colour[k] = static_cast<std::int16_t>(100 + i);
        stars.from_x[k] = stars.to_x[k] = stars.x[k];
        stars.from_y[k] = stars.to_y[k] = stars.y[k];
    }
    const int view_h = 150;
    {
        cockpit_compositor c(l);
        c.clear();
        c.points(stars, view_h);
        const int mx = (c.width() - 1) / 2, my = (view_h - 1) / 2;
        // (Not only the original's thirty: the last star is there too.)
        EXPECT_EQ(c.at(mx + 10, my + 23), 100 + 46);
        EXPECT_EQ(c.at(mx + 10, my), 100 + 23);
    }
    l.star_spread = 3;
    {
        cockpit_compositor c(l);
        c.clear();
        c.points(stars, view_h);
        const int mx = (c.width() - 1) / 2, my = (view_h - 1) / 2;
        EXPECT_EQ(c.at(mx + 30, my + 3 * 23), 100 + 46);
        EXPECT_EQ(c.at(mx + 30, my), 100 + 23);
        EXPECT_EQ(c.at(mx + 10, my), 0);
    }
    {
        // Streaks are spread as their points are.
        cockpit_compositor c(l);
        c.clear();
        c.streaking_stars(stars, 0, 0, c.width(), view_h);
        const int mx = (c.width() - 1) / 2, my = (view_h - 1) / 2;
        EXPECT_EQ(c.at(mx + 30, my), 100 + 23);
        EXPECT_EQ(c.at(mx + 30, my + 3 * 23), 100 + 46);
    }
}

TEST(cockpit_layout, star_spread_is_read_written_and_kept_to_its_range) {
    auto varied = moved_layout();
    varied.star_spread = 4;
    const auto back =
        games::screens::read_cockpit_layout(games::screens::write_cockpit_layout(varied), "c.json");
    ASSERT_TRUE(back) << back.error().message;
    EXPECT_EQ(back->star_spread, 4);
    EXPECT_EQ(games::screens::read_cockpit_layout("{}", "c.json")->star_spread, 1);
    for (const char* bad :
         {R"({"star_spread": 0})", R"({"star_spread": 9})", R"({"star_spread": "2"})"}) {
        const auto read = games::screens::read_cockpit_layout(bad, "c.json");
        ASSERT_FALSE(read) << bad;
        EXPECT_NE(read.error().message.find("'star_spread'"), std::string::npos) << bad;
    }
}

TEST(cockpit_layout, streak_is_read_written_kept_to_its_range_and_shortens_the_lines_drawn) {
    EXPECT_EQ(games::screens::read_cockpit_layout("{}", "c.json")->streak_sublight, 100);
    EXPECT_EQ(games::screens::read_cockpit_layout("{}", "c.json")->streak_light, 100);
    auto varied = moved_layout();
    varied.streak_sublight = 10, varied.streak_light = 90;
    const auto back =
        games::screens::read_cockpit_layout(games::screens::write_cockpit_layout(varied), "c.json");
    ASSERT_TRUE(back) << back.error().message;
    EXPECT_EQ(back->streak_sublight, 10);
    EXPECT_EQ(back->streak_light, 90);
    for (const char* bad : {R"({"streak": {"sublight": 101}})", R"({"streak": {"light": -1}})",
                            R"({"streak": {"fast": 1}})"})
        EXPECT_FALSE(games::screens::read_cockpit_layout(bad, "c.json")) << bad;
    // A star pushed out along a row of twenty pixels is drawn all of it, half of it, or as a point.
    auto l = moved_layout();
    flight::starfield stars;
    stars.set_size(1);
    stars.x[0] = static_cast<std::int16_t>(30 * 64);
    stars.from_x[0] = static_cast<std::int16_t>(10 * 64);
    stars.to_x[0] = static_cast<std::int16_t>(30 * 64);
    stars.colour[0] = 77;
    const auto drawn = [&](int percent) {
        cockpit_compositor c(l);
        c.clear();
        c.streaking_stars(stars, 0, 0, c.width(), 150, percent);
        const int mx = (c.width() - 1) / 2, my = (150 - 1) / 2;
        int count = 0;
        for (int x = 0; x < c.width(); ++x)
            count += c.at(x, my) == 77;
        return std::pair{count, c.at(mx + 30, my) == 77};
    };
    EXPECT_EQ(drawn(100).first, 21);
    EXPECT_EQ(drawn(50).first, 11);
    EXPECT_EQ(drawn(0).first, 1) << "a point where the push ended";
    EXPECT_TRUE(drawn(0).second);
}

TEST(cockpit_layout, focal_is_read_written_and_kept_to_its_range) {
    auto varied = moved_layout();
    varied.focal = 832;
    const auto back =
        games::screens::read_cockpit_layout(games::screens::write_cockpit_layout(varied), "c.json");
    ASSERT_TRUE(back) << back.error().message;
    EXPECT_EQ(back->focal, 832);
    EXPECT_EQ(games::screens::read_cockpit_layout("{}", "c.json")->focal, 256);
    for (const char* bad : {R"({"focal": 63})", R"({"focal": 4097})", R"({"focal": "832"})"}) {
        const auto read = games::screens::read_cockpit_layout(bad, "c.json");
        ASSERT_FALSE(read) << bad;
        EXPECT_NE(read.error().message.find("'focal'"), std::string::npos) << bad;
    }
}

namespace {

/// The compositor of a layout with a meter at (10, 10) 6 across and 60 down and a slider at (100,
/// 130), 8 x 30 with travel 60, drawn over a picture all of colour 73 (the dark light) whose slider
/// piece is colour 0x66; `readings` are composed and the compositor is returned.
cockpit_compositor composed_meter_and_slider(cockpit_layout l,
                                             const cockpit_compositor::panel_readings& readings) {
    l.space = {400, 260, core::layout_space::pixel_shape::tall};
    l.window = {0, 0, 4, 4};
    l.meter = {10, 10, 6, 60};
    l.slider = {100, 130, 8, 30, 200, 2, 255, 60, l.slider.full, {}, {}};
    l.crosses = {300, 200, 20, 10};
    l.fuel = {150, 8, 30, 220, 8, 160, 255, 90, 0x81};
    cockpit_compositor c(l);
    std::vector<std::uint8_t> panel(400 * 260, 1);
    for (int y = 0; y < 60; ++y)
        for (int x = 0; x < 6; ++x)
            panel[static_cast<std::size_t>((10 + y) * 400 + 10 + x)] = 73;
    content::image picture;
    picture.width = 400, picture.height = 260, picture.pixels.assign(400 * 260, 0x66);
    c.compose_panel(panel, picture, readings, {73, 168, 174, 13});
    return c;
}

/// How many rows of the meter of `composed_meter_and_slider` are the dark colour (73), from the
/// top.
int dark_meter_rows(cockpit_compositor& c) {
    int rows = 0;
    while (rows < 60 && c.at(12, 10 + rows) == 73)
        ++rows;
    return rows;
}

/// The row of the first pixel of the slider's piece (colour 0x66) in its column.
int slider_row(cockpit_compositor& c) {
    for (int y = 0; y < 260; ++y)
        if (c.at(102, y) == 0x66)
            return y;
    return -1;
}

} // namespace

TEST(cockpit_layout, a_meter_with_a_full_wait_drains_in_proportion_from_the_top) {
    cockpit_layout l;
    l.meter_full = 60;
    // Nothing to wait: all lit. Any wait darkens a row. Half the wait, half the rows. All of it,
    // all.
    for (const auto& [wait, rows] : std::vector<std::pair<int, int>>{
             {0, 0}, {1, 1}, {30, 30}, {59, 59}, {60, 60}, {500, 60}, {-5, 0}}) {
        auto c = composed_meter_and_slider(l, {.gun_wait = wait});
        EXPECT_EQ(dark_meter_rows(c), rows) << wait;
        // (The rows below the dark ones are lit: the dark-light colour turned to the working one.)
        for (int y = rows; y < 60; ++y)
            EXPECT_EQ(c.at(12, 10 + y), 174) << wait << "," << y;
    }
    // The delay of the shot, where the game says it, is what the whole meter stands for.
    auto c = composed_meter_and_slider(l, {.gun_wait = 12, .gun_delay = 24});
    EXPECT_EQ(dark_meter_rows(c), 30);
    c = composed_meter_and_slider(l, {.gun_wait = 24, .gun_delay = 24});
    EXPECT_EQ(dark_meter_rows(c), 60);
    c = composed_meter_and_slider(l, {.gun_wait = 12, .gun_delay = 0});
    EXPECT_EQ(dark_meter_rows(c), 12) << "a delay not told is the layout's wait";
}

TEST(cockpit_layout, a_meter_with_no_full_wait_keeps_the_original_games_rule) {
    // A row for each 32 frames of the wait, rounded up, and the whole block lit at none.
    cockpit_layout l;
    for (const auto& [wait, rows] :
         std::vector<std::pair<int, int>>{{0, 0}, {1, 1}, {32, 1}, {33, 2}, {60, 2}, {780, 25}}) {
        auto c = composed_meter_and_slider(l, {.gun_wait = wait, .gun_delay = 60});
        EXPECT_EQ(dark_meter_rows(c), rows) << wait;
    }
}

TEST(cockpit_layout, a_slider_with_a_full_speed_reaches_the_top_at_it_and_halfway_at_half) {
    cockpit_layout l;
    l.slider.full = 80;
    auto c = composed_meter_and_slider(l, {.speed = 80});
    EXPECT_EQ(slider_row(c), 130) << "at the top at the full speed";
    c = composed_meter_and_slider(l, {.speed = 40});
    EXPECT_EQ(slider_row(c), 130 + 30) << "halfway at half of it";
    c = composed_meter_and_slider(l, {.speed = 500});
    EXPECT_EQ(slider_row(c), 130) << "and no higher for more";
    c = composed_meter_and_slider(l, {.speed = 0});
    EXPECT_EQ(slider_row(c), 130 + 60);
    // Left out, the column's top is 64, as the original games have it.
    cockpit_layout original;
    c = composed_meter_and_slider(original, {.speed = 40});
    EXPECT_EQ(slider_row(c), 130 + (64 - 40) * 60 / 64);
    c = composed_meter_and_slider(original, {.speed = 64});
    EXPECT_EQ(slider_row(c), 130);
}

TEST(cockpit_layout,
     the_meters_full_wait_and_the_sliders_full_speed_are_read_written_and_kept_to_range) {
    auto varied = moved_layout();
    varied.meter_full = 60, varied.slider.full = 80;
    const auto text = games::screens::write_cockpit_layout(varied);
    const auto back = games::screens::read_cockpit_layout(text, "c.json");
    ASSERT_TRUE(back) << back.error().message;
    EXPECT_EQ(back->meter_full, 60);
    EXPECT_EQ(back->slider.full, 80);
    EXPECT_EQ(*back, varied);
    const auto plain = games::screens::read_cockpit_layout("{}", "c.json");
    ASSERT_TRUE(plain);
    EXPECT_EQ(plain->meter_full, 0);
    EXPECT_EQ(plain->slider.full, 0);
    // (Written only where the record has them.)
    const auto original = nlohmann::json::parse(
        games::screens::write_cockpit_layout(games::screens::original_cockpit_layout()));
    EXPECT_FALSE(original.at("meter").contains("full"));
    EXPECT_FALSE(original.at("slider").contains("full"));
    const std::vector<std::pair<std::string, std::string>> bad{
        {R"({"meter": {"full": -1}})", "meter"},      {R"({"meter": {"full": 32768}})", "meter"},
        {R"({"meter": {"full": "sixty"}})", "meter"}, {R"({"slider": {"full": -1}})", "slider"},
        {R"({"slider": {"full": 40000}})", "slider"},
    };
    for (const auto& [record, place] : bad) {
        const auto read = games::screens::read_cockpit_layout(record, "c.json");
        ASSERT_FALSE(read) << record;
        EXPECT_NE(read.error().message.find(place + ": 'full'"), std::string::npos) << record;
    }
}

namespace {

/// The corners of the box that holds every pixel of `r` in `frame` that is not `ground`.
struct drawn_box {
    int left = 1 << 20, top = 1 << 20, right = -1, bottom = -1, count = 0;
};
drawn_box drawn_in(const content::image& frame, const cockpit_rect& r, std::uint8_t ground) {
    drawn_box box;
    for (int y = r.y; y < r.y + r.h; ++y)
        for (int x = r.x; x < r.x + r.w; ++x)
            if (pixel(frame, x, y) != ground) {
                box.left = std::min(box.left, x - r.x), box.right = std::max(box.right, x - r.x);
                box.top = std::min(box.top, y - r.y), box.bottom = std::max(box.bottom, y - r.y);
                ++box.count;
            }
    return box;
}

/// The frame a cockpit of `l` shows after a few dozen ticks.
content::image frame_after_ticks(const cockpit_layout& l) {
    auto c = cockpit_of(l, 3, 40);
    render::indexed_renderer r(l.space);
    return frame_of(*c, r);
}

} // namespace

TEST(cockpit_layout, a_radar_field_drawn_at_another_size_is_the_same_drawing_scaled_to_the_field) {
    // The radar drawn at 100 x 75 on a field of that size, and on one twice as wide and twice as
    // high: the second has the first's picture twice the size, and nothing outside the field.
    auto small = moved_layout();
    // (In a space of their own, clear of the other places.)
    small.space = {800, 700, core::layout_space::pixel_shape::tall};
    small.radar = {300, 400, 100, 75};
    auto large = small;
    large.radar = {300, 400, 200, 150};
    large.radar_field_w = 100, large.radar_field_h = 75;
    const auto a = frame_after_ticks(small), b = frame_after_ticks(large);
    // (The ground is the picture's: no mark is in its colour.)
    const auto first = drawn_in(a, small.radar, 0x55), second = drawn_in(b, large.radar, 0x55);
    ASSERT_GT(first.count, 20);
    EXPECT_GT(second.count, 2 * first.count);
    EXPECT_LE(std::abs(second.left - 2 * first.left), 2);
    EXPECT_LE(std::abs(second.top - 2 * first.top), 2);
    EXPECT_LE(std::abs(second.right - (2 * first.right + 1)), 2);
    EXPECT_LE(std::abs(second.bottom - (2 * first.bottom + 1)), 2);
    // Nothing is drawn beside the field.
    EXPECT_EQ(pixel(b, large.radar.x - 1, large.radar.y + 75), 0x55);
    EXPECT_EQ(pixel(b, large.radar.x + large.radar.w, large.radar.y + 75), 0x55);
}

TEST(cockpit_layout, a_radar_with_no_field_of_its_own_is_drawn_exactly_as_it_was) {
    // A field equal to the rectangle is no scaling at all: the same picture as no field.
    auto plain = moved_layout();
    auto same = plain;
    same.radar_field_w = plain.radar.w, same.radar_field_h = plain.radar.h;
    EXPECT_EQ(frame_after_ticks(plain).pixels, frame_after_ticks(same).pixels);
}

TEST(cockpit_layout, the_displays_window_has_the_focal_the_layout_gives_and_256_by_default) {
    // (The meshes' painter reads the window's focal: see the mesh painter's tests.)
    auto l = moved_layout();
    EXPECT_EQ(games::screens::combat_screen::display_window(l).focal, 256);
    EXPECT_EQ(
        games::screens::combat_screen::display_window(games::screens::original_cockpit_layout())
            .focal,
        256);
    l.display = {200, 398, 200, 120};
    l.display_focal = 410;
    const auto window = games::screens::combat_screen::display_window(l);
    EXPECT_EQ(window.focal, 410);
    EXPECT_EQ(window.left, 200);
    EXPECT_EQ(window.right, 399);
    EXPECT_EQ(window.bottom, 517);
}

TEST(cockpit_layout, the_radars_field_and_the_displays_focal_are_read_written_and_kept_to_range) {
    auto varied = moved_layout();
    varied.radar_field_w = 100, varied.radar_field_h = 75, varied.display_focal = 410;
    const auto text = games::screens::write_cockpit_layout(varied);
    const auto back = games::screens::read_cockpit_layout(text, "c.json");
    ASSERT_TRUE(back) << back.error().message;
    EXPECT_EQ(*back, varied);
    const auto original = nlohmann::json::parse(
        games::screens::write_cockpit_layout(games::screens::original_cockpit_layout()));
    EXPECT_FALSE(original.at("radar").contains("field"));
    EXPECT_FALSE(original.at("display").contains("focal"));
    const auto plain = games::screens::read_cockpit_layout("{}", "c.json");
    ASSERT_TRUE(plain);
    EXPECT_EQ(plain->radar_field_w, 0);
    EXPECT_EQ(plain->display_focal, 256);
    const std::vector<std::pair<std::string, std::string>> bad{
        {R"({"radar": {"field": [0, 75]}})", "radar: 'field'"},
        {R"({"radar": {"field": [100]}})", "radar: 'field'"},
        {R"({"radar": {"field": [5000, 75]}})", "radar: 'field'"},
        {R"({"display": {"focal": 63}})", "display: 'focal'"},
        {R"({"display": {"focal": 4097}})", "display: 'focal'"},
        {R"({"display": {"focal": "400"}})", "display: 'focal'"},
    };
    for (const auto& [record, place] : bad) {
        const auto read = games::screens::read_cockpit_layout(record, "c.json");
        ASSERT_FALSE(read) << record;
        EXPECT_NE(read.error().message.find(place), std::string::npos) << record;
    }
    // The missile's panel keeps the drawing's size: a drawing must fit the space from its place.
    const auto wide = games::screens::read_cockpit_layout(
        R"({"radar": {"field": [100, 75]}, "missile": {"radar": [250, 150]}})", "c.json");
    EXPECT_FALSE(wide) << "a drawing 100 wide from column 250 of 320 does not fit";
}

TEST(cockpit_layout, eye_is_read_written_and_kept_to_its_range) {
    auto varied = moved_layout();
    varied.eye = {-20, 468, 152};
    const auto back =
        games::screens::read_cockpit_layout(games::screens::write_cockpit_layout(varied), "c.json");
    ASSERT_TRUE(back) << back.error().message;
    EXPECT_EQ(back->eye, varied.eye);
    const auto none = games::screens::read_cockpit_layout("{}", "c.json");
    ASSERT_TRUE(none);
    EXPECT_EQ(none->eye, games::screens::cockpit_layout::eye_place{});
    // (Left at zero it is not written: the original games' record has no such key.)
    EXPECT_EQ(games::screens::write_cockpit_layout(*none).find("\"eye\""), std::string::npos);
    for (const char* bad : {R"({"eye": {"y": 8193}})", R"({"eye": {"z": -8193}})",
                            R"({"eye": {"x": "1"}})", R"({"eye": {"w": 1}})", R"({"eye": 5})"}) {
        const auto read = games::screens::read_cockpit_layout(bad, "c.json");
        ASSERT_FALSE(read) << bad;
        EXPECT_NE(read.error().message.find("eye"), std::string::npos) << bad;
    }
}

TEST(cockpit_layout, windows_and_their_lamps_are_read_written_and_kept_to_their_range) {
    auto varied = moved_layout();
    varied.windows[0] = {0, 515, 123, 0, 0};
    varied.windows[1] = {-100, 456, 132, 49853, -100};
    varied.window_count = 2;
    varied.indicators[0].area = {10, 20, 5, 5};
    varied.indicators[0].off = 3, varied.indicators[0].on = 9;
    varied.indicators[1].area = {20, 20, 5, 5};
    varied.indicators[1].index = 1;
    varied.indicator_count = 2;
    const auto back =
        games::screens::read_cockpit_layout(games::screens::write_cockpit_layout(varied), "c.json");
    ASSERT_TRUE(back) << back.error().message;
    EXPECT_EQ(back->windows, varied.windows);
    EXPECT_EQ(back->window_count, 2);
    EXPECT_EQ(back->indicators, varied.indicators);
    EXPECT_EQ(back->indicator_count, 2);
    // (Left out they are none, and not written: the original games' record has neither.)
    const auto none = games::screens::read_cockpit_layout("{}", "c.json");
    ASSERT_TRUE(none);
    EXPECT_EQ(none->window_count, 0);
    EXPECT_EQ(none->indicator_count, 0);
    const auto text = games::screens::write_cockpit_layout(*none);
    EXPECT_EQ(text.find("\"windows\""), std::string::npos);
    EXPECT_EQ(text.find("\"indicators\""), std::string::npos);
    const std::string lamp = R"({"area": {"x": 1, "y": 1, "w": 3, "h": 3}, "off": 1, "on": 2)";
    for (const char* bad : {R"({"windows": [{"x": 8193}]})", R"({"windows": [{"yaw": 65536}]})",
                            R"({"windows": [{"yaw": -1}]})", R"({"windows": [{"pitch": 16385}]})",
                            R"({"windows": [{"w": 1}]})", R"({"windows": 5})",
                            R"({"windows": [{}, {}, {}, {}, {}, {}, {}, {}, {}]})"}) {
        const auto read = games::screens::read_cockpit_layout(bad, "c.json");
        ASSERT_FALSE(read) << bad;
        EXPECT_NE(read.error().message.find("windows"), std::string::npos) << bad;
    }
    const std::vector<std::string> refused_lamps{
        "{\"windows\": [{}], \"indicators\": [" + lamp + R"(, "index": 1}]})",
        "{\"windows\": [{}], \"indicators\": [" + lamp + R"(, "source": "speed"}]})",
        std::string(R"({"windows": [{}], "indicators": [{"off": 1, "on": 2}]})"),
        "{\"windows\": [{}], \"indicators\": [" + lamp + R"(, "colour": 1}]})",
        "{\"indicators\": [" + lamp + "}]}", // (a lamp for a window there is not)
        R"({"windows": [{}], "indicators": [{"area": {"x": 2000, "y": 1, "w": 3, "h": 3},)"
        R"( "off": 1, "on": 2}]})"};
    for (const std::string& bad : refused_lamps) {
        const auto read = games::screens::read_cockpit_layout(bad, "c.json");
        ASSERT_FALSE(read) << bad;
        EXPECT_NE(read.error().message.find("indicators"), std::string::npos) << bad;
    }
    EXPECT_TRUE(games::screens::read_cockpit_layout(
        "{\"windows\": [{}], \"indicators\": [" + lamp + "}]}", "c.json"));
}

// ---- The ship's lights and bars ----

namespace {

/// A record with the lights filled and four bars: a framed one across, one across with no frame,
/// one that grows up and one for the tank.
const char* const bars_record = R"({
  "lights": {"fill": true, "colours": [10, 11, 12, 13]},
  "bars": [
    {"area": {"x": 10, "y": 100, "w": 22, "h": 6}, "source": "gauge", "index": 2, "full": 4,
     "colour": 100, "back": 101, "frame": 102},
    {"area": {"x": 10, "y": 110, "w": 20, "h": 4}, "source": "item", "item": "part", "full": 8,
     "colour": 100, "back": 101},
    {"area": {"x": 40, "y": 100, "w": 6, "h": 22}, "grows": "up", "source": "power", "full": 40,
     "colour": 100, "back": 101},
    {"area": {"x": 60, "y": 100, "w": 20, "h": 4}, "source": "fuel", "colour": 100, "back": 101},
    {"area": {"x": 60, "y": 110, "w": 20, "h": 4}, "source": "shield_front", "full": 4,
     "colour": 100, "back": 101, "over": {"full": 40, "colour": 103}}
  ]})";

/// How many pixels of the picture's part `r` are `colour`.
int count_in(const std::vector<std::uint8_t>& picture, int width, const cockpit_rect& r,
             std::uint8_t colour) {
    int found = 0;
    for (int y = r.y; y < r.y + r.h; ++y)
        for (int x = r.x; x < r.x + r.w; ++x)
            found += picture[static_cast<std::size_t>(y * width + x)] == colour;
    return found;
}

} // namespace

TEST(cockpit_layout, the_lights_and_bars_are_read_written_and_read_back) {
    const auto read = games::screens::read_cockpit_layout(bars_record, "layouts/cockpit.json");
    ASSERT_TRUE(read) << read.error().message;
    EXPECT_TRUE(read->lights.fill);
    ASSERT_TRUE(read->lights.colours);
    EXPECT_EQ(*read->lights.colours, (std::array<std::uint8_t, 4>{10, 11, 12, 13}));
    ASSERT_EQ(read->bar_count, 5);
    EXPECT_EQ(read->bars[0].from, games::screens::bar_source::gauge);
    EXPECT_EQ(read->bars[0].index, 2);
    ASSERT_TRUE(read->bars[0].frame);
    EXPECT_EQ(*read->bars[0].frame, 102);
    EXPECT_EQ(read->bars[4].over_full, 40);
    EXPECT_EQ(read->bars[4].over_colour, 103);
    EXPECT_EQ(read->bars[0].over_full, 0) << "nothing is laid over a bar that does not say";
    EXPECT_EQ(read->bars[1].item_id(), "part");
    EXPECT_TRUE(read->bars[2].upright);
    EXPECT_EQ(read->bars[3].full, 500) << "a tank is full at 500 unless the record says";
    const auto again = games::screens::read_cockpit_layout(
        games::screens::write_cockpit_layout(*read), "layouts/cockpit.json");
    ASSERT_TRUE(again) << again.error().message;
    EXPECT_EQ(*again, *read);
    // The original games' cockpit has neither, and writes neither.
    const auto original = nlohmann::json::parse(
        games::screens::write_cockpit_layout(games::screens::original_cockpit_layout()));
    EXPECT_FALSE(original.contains("lights"));
    EXPECT_FALSE(original.contains("bars"));
}

TEST(cockpit_layout, the_reader_refuses_wrong_lights_and_bars_naming_the_place) {
    const auto refused = [](const std::string& text) {
        const auto read = games::screens::read_cockpit_layout(text, "layouts/cockpit.json");
        return read ? std::string() : read.error().message;
    };
    const auto bar = [](const std::string& body) {
        return R"({"bars": [{"area": {"x": 0, "y": 0, "w": 10, "h": 5}, "colour": 1, "back": 2, )" +
               body + "}]}";
    };
    EXPECT_EQ(refused(R"({"lights": {"fill": 1}})"),
              "layouts/cockpit.json: lights: 'fill' must be true or false");
    EXPECT_EQ(refused(R"({"lights": {"colours": [1, 2, 3]}})"),
              "layouts/cockpit.json: lights: 'colours' must be four palette entries");
    EXPECT_NE(refused(R"({"lights": {"colours": [1, 2, 3, 256]}})").find("lights.colours[3]"),
              std::string::npos);
    EXPECT_EQ(refused(R"({"lights": {"glow": 1}})"),
              "layouts/cockpit.json: lights: there is nothing called 'glow'");
    EXPECT_EQ(refused(bar(R"("source": "mana", "full": 3)")),
              "layouts/cockpit.json: bars[0]: 'source' must be one of gauge, power, shield_front, "
              "shield_back, drive, plating, fuel, item, speed, integrity, ebb_days, thrusters, "
              "hull and variable");
    EXPECT_EQ(refused(bar(R"("source": "power")")),
              "layouts/cockpit.json: bars[0]: 'full' is needed: the reading at which the bar is "
              "full");
    EXPECT_EQ(refused(bar(R"("source": "power", "full": 0)")),
              "layouts/cockpit.json: bars[0]: 'full' must be a whole number from 1 to 32767");
    EXPECT_EQ(refused(bar(R"("source": "power", "full": 3, "grows": "down")")),
              "layouts/cockpit.json: bars[0]: 'grows' must be \"up\" or \"right\"");
    EXPECT_NE(refused(bar(R"("source": "item", "full": 3)")).find("'item' must be the plain id"),
              std::string::npos);
    EXPECT_NE(refused(bar(R"("source": "item", "item": "a b", "full": 3)")).find("plain id"),
              std::string::npos);
    EXPECT_EQ(refused(bar(R"("source": "power", "item": "part", "full": 3)")),
              "layouts/cockpit.json: bars[0]: 'item' is for a bar whose source is item");
    EXPECT_EQ(refused(R"({"bars": [{"area": {"x": 0, "y": 0, "w": 10, "h": 5}, "source": "power",
                                    "full": 3, "back": 2}]})"),
              "layouts/cockpit.json: bars[0]: 'colour' is needed: the palette entry of the lit "
              "part");
    EXPECT_EQ(refused(R"({"bars": [{"area": {"x": 0, "y": 0, "w": 10, "h": 5}, "source": "power",
                                    "full": 3, "colour": 1}]})"),
              "layouts/cockpit.json: bars[0]: 'back' is needed: the palette entry of the rest of "
              "the bar");
    EXPECT_EQ(refused(R"({"bars": [{"source": "power"}]})"),
              "layouts/cockpit.json: bars[0]: 'area' and 'source' are needed");
    EXPECT_EQ(refused(bar(R"("source": "power", "full": 3, "mark": 1)")),
              "layouts/cockpit.json: bars[0]: there is nothing called 'mark'");
    EXPECT_EQ(refused(R"({"bars": {}})"),
              "layouts/cockpit.json: 'bars' must be a list of at most 24 bars");
    // A bar outside the space, and a framed one too small for its frame.
    EXPECT_EQ(refused(R"({"bars": [{"area": {"x": 316, "y": 0, "w": 10, "h": 5}, "colour": 1,
        "back": 2, "source": "fuel"}]})"),
              "layouts/cockpit.json: 'bars' 0 does not lie inside the space");
    EXPECT_EQ(refused(R"({"bars": [{"area": {"x": 0, "y": 0, "w": 10, "h": 2}, "colour": 1,
        "back": 2, "frame": 3, "source": "fuel"}]})"),
              "layouts/cockpit.json: 'bars' 0 has a frame and must be at least 3 units each way");
    std::string many = R"({"bars": [)";
    for (int i = 0; i < 25; ++i)
        many +=
            std::string(i ? "," : "") +
            R"({"area": {"x": 0, "y": 0, "w": 4, "h": 4}, "colour": 1, "back": 2, "source": "fuel"})";
    EXPECT_EQ(refused(many + "]}"),
              "layouts/cockpit.json: 'bars' must be a list of at most 24 bars");
}

TEST(cockpit_layout, the_schema_names_the_keys_of_the_lights_and_the_bars) {
    std::ifstream file(std::string(STARSPEED_SOURCE_DIR) +
                       "/docs/modding/schemas/cockpit_layout.schema.json");
    ASSERT_TRUE(file);
    std::stringstream text;
    text << file.rdbuf();
    const auto schema = nlohmann::json::parse(text.str());
    auto read = games::screens::read_cockpit_layout(bars_record, "c.json");
    ASSERT_TRUE(read);
    read->bars[0].from = games::screens::bar_source::variable;
    const auto written = nlohmann::json::parse(games::screens::write_cockpit_layout(*read));
    std::set<std::string> lights_written, lights_schema;
    for (const auto& [key, v] : written.at("lights").items())
        lights_written.insert(key);
    for (const auto& [key, v] : schema.at("properties").at("lights").at("properties").items())
        lights_schema.insert(key);
    EXPECT_EQ(lights_written, lights_schema);
    // (The record has a bar that names an item, one of a variable and one with a frame: every key a
    // bar can have is written for one of them, and no other.)
    const auto& bar_schema = schema.at("properties").at("bars").at("items").at("properties");
    std::set<std::string> schema_keys, written_keys;
    for (const auto& [key, v] : bar_schema.items())
        schema_keys.insert(key);
    for (const auto& bar : written.at("bars"))
        for (const auto& [key, v] : bar.items())
            written_keys.insert(key);
    EXPECT_EQ(written_keys, schema_keys);
}

TEST(cockpit_layout, the_view_label_is_read_written_kept_to_the_space_and_left_out_by_default) {
    const auto none = games::screens::read_cockpit_layout("{}", "c.json");
    ASSERT_TRUE(none);
    EXPECT_FALSE(none->view_label.given);
    EXPECT_EQ(none->view_label.x, -1);
    EXPECT_EQ(none->view_label.y, -1);
    EXPECT_EQ(none->view_label.colour, -1);
    EXPECT_EQ(none->view_label.dim_colour, -1);
    EXPECT_EQ(none->view_label.font, 0);
    EXPECT_EQ(none->view_label.fore_fade_seconds, 10) << "the forward word fades after ten seconds";
    // (Written only where the record has it: the original games' record is as it was.)
    EXPECT_FALSE(
        nlohmann::json::parse(games::screens::write_cockpit_layout(*none)).contains("view_label"));
    EXPECT_FALSE(nlohmann::json::parse(games::screens::write_cockpit_layout(
                                           games::screens::original_cockpit_layout()))
                     .contains("view_label"));
    // An empty object is a label in its default place and colours.
    const auto empty = games::screens::read_cockpit_layout(R"({"view_label": {}})", "c.json");
    ASSERT_TRUE(empty) << empty.error().message;
    EXPECT_TRUE(empty->view_label.given);
    EXPECT_EQ(games::screens::view_label_x(*empty), empty->window.x + 4);
    EXPECT_EQ(games::screens::view_label_y(*empty), empty->window.y + 3);
    EXPECT_EQ(nlohmann::json::parse(games::screens::write_cockpit_layout(*empty)).at("view_label"),
              nlohmann::json::object());
    const auto full = games::screens::read_cockpit_layout(
        R"({"view_label": {"x": 40, "y": 8, "colour": 3, "dim_colour": 2, "font": 1,
                          "fore_fade_seconds": 4}})",
        "c.json");
    ASSERT_TRUE(full) << full.error().message;
    EXPECT_EQ(full->view_label,
              (games::screens::cockpit_layout::view_label_place{true, 40, 8, 3, 2, 1, 4}));
    EXPECT_EQ(nlohmann::json::parse(games::screens::write_cockpit_layout(*full))
                  .at("view_label")
                  .at("fore_fade_seconds"),
              4);
    // (The fade's seconds: 0 is never, and the default ten is not written.)
    const auto never = games::screens::read_cockpit_layout(
        R"({"view_label": {"fore_fade_seconds": 0}})", "c.json");
    ASSERT_TRUE(never) << never.error().message;
    EXPECT_EQ(never->view_label.fore_fade_seconds, 0);
    EXPECT_EQ(nlohmann::json::parse(games::screens::write_cockpit_layout(*never))
                  .at("view_label")
                  .at("fore_fade_seconds"),
              0);
    const auto ten = games::screens::read_cockpit_layout(
        R"({"view_label": {"fore_fade_seconds": 10}})", "c.json");
    ASSERT_TRUE(ten) << ten.error().message;
    EXPECT_EQ(nlohmann::json::parse(games::screens::write_cockpit_layout(*ten)).at("view_label"),
              nlohmann::json::object());
    EXPECT_EQ(games::screens::view_label_x(*full), 40);
    EXPECT_EQ(games::screens::view_label_y(*full), 8);
    const auto again =
        games::screens::read_cockpit_layout(games::screens::write_cockpit_layout(*full), "c.json");
    ASSERT_TRUE(again);
    EXPECT_EQ(*again, *full);
    // A key it does not know, a value of the wrong kind or out of its range, or a place outside
    // the space is refused by name.
    const std::vector<std::pair<std::string, std::string>> bad{
        {R"({"view_label": {"size": 3}})", "view_label"},
        {R"({"view_label": {"x": -1}})", "view_label: 'x'"},
        {R"({"view_label": {"y": "top"}})", "view_label: 'y'"},
        {R"({"view_label": {"colour": 256}})", "view_label: 'colour'"},
        {R"({"view_label": {"dim_colour": -2}})", "view_label: 'dim_colour'"},
        {R"({"view_label": {"font": 2}})", "view_label: 'font'"},
        {R"({"view_label": {"fore_fade_seconds": -1}})", "view_label: 'fore_fade_seconds'"},
        {R"({"view_label": {"fore_fade_seconds": 3601}})", "view_label: 'fore_fade_seconds'"},
        {R"({"view_label": {"fore_fade_seconds": "ten"}})", "view_label: 'fore_fade_seconds'"},
        {R"({"view_label": {"x": 320}})", "'view_label' does not lie inside the space"},
        {R"({"view_label": {"y": 200}})", "'view_label' does not lie inside the space"},
        {R"({"view_label": []})", "view_label"},
    };
    for (const auto& [record, words] : bad) {
        const auto read = games::screens::read_cockpit_layout(record, "c.json");
        ASSERT_FALSE(read) << record;
        EXPECT_NE(read.error().message.find(words), std::string::npos)
            << record << ": " << read.error().message;
    }
}

TEST(cockpit_layout, a_bar_fills_by_its_reading_from_the_end_the_layout_names) {
    using games::screens::bar_source;
    auto l = games::screens::original_cockpit_layout();
    l.bars[0].area = {10, 100, 22, 6};
    l.bars[0].from = bar_source::gauge;
    l.bars[0].full = 4;
    l.bars[0].colour = 100, l.bars[0].back = 101, l.bars[0].frame = 102;
    l.bars[1].area = {10, 110, 20, 4};
    l.bars[1].from = bar_source::power;
    l.bars[1].full = 40;
    l.bars[1].colour = 100, l.bars[1].back = 101;
    l.bars[2].area = {40, 100, 6, 22};
    l.bars[2].upright = true;
    l.bars[2].from = bar_source::drive;
    l.bars[2].full = 40;
    l.bars[2].colour = 100, l.bars[2].back = 101;
    l.bar_count = 3;
    const auto drawn = [&](int a, int b, int c) {
        cockpit_compositor compositor(l);
        compositor.picture().assign(compositor.picture().size(), 0);
        const std::array<int, 3> readings{a, b, c};
        compositor.draw_bars(readings);
        return compositor.picture();
    };
    const int across = l.space.width;
    {
        // Empty: the frame and the back, nothing lit.
        const auto empty = drawn(0, 0, 0);
        EXPECT_EQ(count_in(empty, across, {10, 100, 22, 6}, 102), 22 * 6 - 20 * 4);
        EXPECT_EQ(count_in(empty, across, {10, 100, 22, 6}, 101), 20 * 4);
        EXPECT_EQ(count_in(empty, across, {0, 0, across, 200}, 100), 0);
    }
    {
        const auto some = drawn(2, 30, 10);
        // Half of the framed bar's inside (10 of its 20 units across, 4 down), from its left.
        EXPECT_EQ(count_in(some, across, {11, 101, 10, 4}, 100), 40);
        EXPECT_EQ(count_in(some, across, {21, 101, 10, 4}, 100), 0);
        // Three quarters of the bar of 20 x 4.
        EXPECT_EQ(count_in(some, across, {10, 110, 15, 4}, 100), 60);
        EXPECT_EQ(count_in(some, across, {25, 110, 5, 4}, 100), 0);
        // A quarter of the bar that grows up, from its bottom: 5 of 22 rows.
        EXPECT_EQ(count_in(some, across, {40, 117, 6, 5}, 100), 30);
        EXPECT_EQ(count_in(some, across, {40, 100, 6, 17}, 100), 0);
    }
    {
        // Any reading shows a unit; the full count and more fill the bar; a negative one nothing.
        const auto tiny = drawn(1, 1, -5);
        EXPECT_EQ(count_in(tiny, across, {11, 101, 20, 4}, 100), 5 * 4);
        EXPECT_EQ(count_in(tiny, across, {10, 110, 20, 4}, 100), 1 * 4);
        EXPECT_EQ(count_in(tiny, across, {40, 100, 6, 22}, 100), 0);
        const auto over = drawn(9, 99, 400);
        EXPECT_EQ(count_in(over, across, {11, 101, 20, 4}, 100), 20 * 4);
        EXPECT_EQ(count_in(over, across, {10, 110, 20, 4}, 100), 20 * 4);
        EXPECT_EQ(count_in(over, across, {40, 100, 6, 22}, 100), 6 * 22);
    }
}

// ---- The sky and the dust ----

TEST(cockpit_layout, the_original_cockpit_has_no_sky_and_no_dust_and_writes_neither) {
    const auto& l = games::screens::original_cockpit_layout();
    EXPECT_EQ(l.sky.stars, 0);
    EXPECT_EQ(l.dust.count, 0);
    const auto written = nlohmann::json::parse(games::screens::write_cockpit_layout(l));
    EXPECT_FALSE(written.contains("sky"));
    EXPECT_FALSE(written.contains("dust"));
    const auto read = games::screens::read_cockpit_layout("{}", "c.json");
    ASSERT_TRUE(read);
    EXPECT_EQ(read->sky, games::screens::sky_layout{});
    EXPECT_EQ(read->dust, games::screens::dust_layout{});
}

TEST(cockpit_layout, a_sky_and_dust_read_and_write_back_as_they_were) {
    const auto read = games::screens::read_cockpit_layout(
        R"({"sky": {"stars": 1024, "seed": 7, "bright": 4, "band": 25, "stretch": 45,
             "colours": [234, 235], "rgb": [[1, 2, 3], [4, 5, 6]]},
            "dust": {"count": 192, "box": 512, "near": 40, "trail": 50, "drive_speed": 400}})",
        "c.json");
    ASSERT_TRUE(read) << read.error().message;
    EXPECT_EQ(read->sky.stars, 1024);
    EXPECT_EQ(read->sky.colours.count, 2);
    EXPECT_TRUE(read->sky.colours.has_rgb);
    EXPECT_EQ(read->sky.colours.rgb[1][2], 6);
    EXPECT_EQ(read->dust.drive_speed, 400);
    const auto back =
        games::screens::read_cockpit_layout(games::screens::write_cockpit_layout(*read), "c.json");
    ASSERT_TRUE(back) << back.error().message;
    EXPECT_EQ(*back, *read);
}

TEST(cockpit_layout, a_sky_streaks_from_the_middle_unless_it_is_told_to_follow_the_motion) {
    const auto plain = games::screens::read_cockpit_layout(
        R"({"sky": {"stars": 10, "colours": [234]}})", "c.json");
    ASSERT_TRUE(plain) << plain.error().message;
    EXPECT_FALSE(plain->sky.streak_from_motion) << "off unless a layout asks";
    const auto read = games::screens::read_cockpit_layout(
        R"({"sky": {"stars": 10, "streak_from_motion": true, "colours": [234]}})", "c.json");
    ASSERT_TRUE(read) << read.error().message;
    EXPECT_TRUE(read->sky.streak_from_motion);
    const auto back =
        games::screens::read_cockpit_layout(games::screens::write_cockpit_layout(*read), "c.json");
    ASSERT_TRUE(back) << back.error().message;
    EXPECT_EQ(*back, *read);
    EXPECT_FALSE(
        games::screens::read_cockpit_layout(R"({"sky": {"streak_from_motion": 1}})", "c.json"));
}

TEST(cockpit_layout, the_reader_refuses_a_sky_and_dust_out_of_range_naming_the_place) {
    const auto refused = [](const std::string& text) {
        const auto read = games::screens::read_cockpit_layout(text, "c.json");
        return read ? std::string() : read.error().message;
    };
    for (const char* bad : {R"({"sky": {"stars": 4097}})", R"({"sky": {"seed": 65536}})",
                            R"({"sky": {"bright": 21}})", R"({"sky": {"band": 101}})",
                            R"({"sky": {"stretch": -1}})", R"({"sky": {"flash": 1}})"})
        EXPECT_NE(refused(bad).find("sky"), std::string::npos) << bad;
    for (const char* bad :
         {R"({"dust": {"count": 513}})", R"({"dust": {"box": 100}})", R"({"dust": {"box": 8192}})",
          R"({"dust": {"near": 7}})", R"({"dust": {"trail": 101}})",
          R"({"dust": {"drive_speed": 99}})", R"({"dust": {"box": 64, "near": 64}})"})
        EXPECT_NE(refused(bad).find("dust"), std::string::npos) << bad;
    for (const char* bad : {R"({"sky": {"colours": []}})", R"({"sky": {"colours": [256]}})",
                            R"({"sky": {"colours": [1, 2, 3, 4, 5, 6, 7, 8, 9]}})",
                            R"({"sky": {"colours": [1, 2], "rgb": [[1, 2, 3]]}})",
                            R"({"sky": {"colours": [1], "rgb": [[1, 2, 256]]}})"})
        EXPECT_NE(refused(bad).find("sky"), std::string::npos) << bad;
}

TEST(cockpit_layout, a_sky_or_dust_with_no_colours_to_draw_in_is_refused) {
    const auto refused = [](const std::string& text) {
        const auto read = games::screens::read_cockpit_layout(text, "c.json");
        return read ? std::string() : read.error().message;
    };
    EXPECT_NE(refused(R"({"sky": {"stars": 100}})").find("colours"), std::string::npos);
    EXPECT_NE(refused(R"({"dust": {"count": 10}})").find("colours"), std::string::npos);
    EXPECT_EQ(refused(R"({"sky": {"stars": 100, "colours": [200]}, "dust": {"count": 10}})"), "")
        << "the dust takes the sky's";
    EXPECT_EQ(refused(R"({"dust": {"count": 10, "colours": [200]}})"), "");
}

namespace {

/// How far (in the cube's units, summed over the specks) the ship's dust has moved while `frames`
/// updates of `c` are run.
int dust_travel(drawn_cockpit& c, int frames) {
    render::indexed_renderer scratch(games::screens::original_cockpit_layout().space);
    games::ui::screen_context ctx{scratch, c.input, c.font, c.theme};
    const auto before = c.screen->ship_dust().specks();
    for (int i = 0; i < frames; ++i)
        (void)c.screen->update(ctx);
    const auto& after = c.screen->ship_dust().specks();
    int sum = 0;
    for (std::size_t i = 0; i < after.size(); ++i)
        sum += std::abs(after[i].x - before[i].x) + std::abs(after[i].y - before[i].y) +
               std::abs(after[i].z - before[i].z);
    return sum;
}

games::screens::cockpit_layout dusty_layout(int drive_speed) {
    auto l = games::screens::original_cockpit_layout();
    l.dust.count = 64, l.dust.colours.count = 1, l.dust.colours.entries[0] = 200;
    l.dust.drive_speed = drive_speed;
    l.streak_sublight = 0, l.streak_light = 100;
    return l;
}

} // namespace

TEST(cockpit_layout, the_dust_goes_by_in_a_pass_by_though_the_ship_does_not_move) {
    auto c = cockpit_of(dusty_layout(100), 0, 0);
    c->screen->pass_by("A fleet goes by", {}, {});
    EXPECT_GT(dust_travel(*c, 24), 0);
}

TEST(cockpit_layout, the_dust_goes_by_on_the_way_in_from_the_drive_the_faster_for_the_drive_speed) {
    auto slow = cockpit_of(dusty_layout(100), 0, 0), fast = cockpit_of(dusty_layout(400), 0, 0);
    slow->screen->come_out_of_drive();
    fast->screen->come_out_of_drive();
    const int a = dust_travel(*slow, 12), b = dust_travel(*fast, 12);
    EXPECT_GT(a, 0);
    EXPECT_GT(b, a * 2) << "the drive speed counts, in step with the streaks";
}

TEST(cockpit_layout, the_originals_cockpit_has_no_dust_to_move_in_a_pass_by) {
    auto c = cockpit_of(games::screens::original_cockpit_layout(), 0, 0);
    c->screen->pass_by("A fleet goes by", {}, {});
    EXPECT_EQ(dust_travel(*c, 24), 0);
    EXPECT_EQ(c->screen->ship_dust().size(), 0);
}

TEST(cockpit_layout, a_sky_fills_the_view_and_leaves_the_stars_field_and_its_numbers_as_they_were) {
    auto plain = games::screens::original_cockpit_layout();
    auto with_sky = plain;
    with_sky.sky.stars = 1024;
    with_sky.sky.band = 25;
    with_sky.sky.colours.count = 5;
    with_sky.sky.colours.entries = {{200, 201, 202, 203, 204}};
    with_sky.dust.count = 100;
    auto a = cockpit_of(plain, 3, 30), b = cockpit_of(with_sky, 3, 30);
    // The old field is stepped as ever (it draws from the fight's generator), though it is not
    // drawn.
    for (int i = 0; i < games::flight::starfield::capacity; ++i) {
        const auto k = static_cast<std::size_t>(i);
        EXPECT_EQ(a->screen->stars().x[k], b->screen->stars().x[k]);
        EXPECT_EQ(a->screen->stars().y[k], b->screen->stars().y[k]);
    }
    render::indexed_renderer ra(plain.space), rb(with_sky.space);
    const auto fa = frame_of(*a, ra), fb = frame_of(*b, rb);
    const auto lit = [&](const content::image& f, int from, int to) {
        int n = 0;
        for (int y = plain.window.y; y < plain.window.y + plain.window.h; ++y)
            for (int x = from; x < to; ++x)
                n += pixel(f, x, y) >= 200 && pixel(f, x, y) <= 204;
        return n;
    };
    const auto& w = plain.window;
    EXPECT_EQ(lit(fa, w.x, w.x + w.w), 0);
    EXPECT_GT(lit(fb, w.x, w.x + w.w), 20);
    // Both edges of the view have stars.
    EXPECT_GT(lit(fb, w.x, w.x + w.w / 5), 0);
    EXPECT_GT(lit(fb, w.x + w.w - w.w / 5, w.x + w.w), 0);
}

// ---------------------------------------------------------------------------------------------
// The dials: a compass and gauges, one needle mechanism.

namespace {

/// A dial record of frames 4 x 4: 64 needles 16 to a row from (0, 0), then in the row below the
/// compass's face, dim face, stowed needle, lamp and seat, and nine bead frames from (20, 16).
const char* const compass_json = R"({"kind": "compass", "at": [10, 10], "picture": "sheet",
  "frame": [4, 4], "needles": {"count": 64, "columns": 16, "cut": [0, 0]}, "face": [0, 16],
  "face_dim": [4, 16], "stowed": [8, 16], "pip": [12, 16], "socket": [16, 16],
  "elevations": {"count": 9, "cut": [20, 16], "step": 1024}, "item": "star_compass"})";
const char* const gauge_json = R"({"kind": "gauge", "at": [30, 10], "picture": "gauges",
  "frame": [4, 4], "needles": {"count": 24, "columns": 8, "cut": [0, 0]}, "face": [0, 12],
  "source": "speed", "full": 80})";

cockpit_layout dial_layout() {
    const auto l = games::screens::read_cockpit_layout(
        std::string(R"({"space": [320, 200], "dials": [)") + compass_json + "," + gauge_json + "]}",
        "c.json");
    EXPECT_TRUE(l) << (l ? "" : l.error().message);
    return l ? *l : cockpit_layout{};
}

/// A sheet of 64 x 24 whose frame (column c, row r) is all of the colour 1 + 16 r + c, or (with
/// `clear_needles`) whose needle rows are clear.
std::shared_ptr<const content::image> frames(bool clear_needles = false) {
    auto image = std::make_shared<content::image>();
    image->width = 64, image->height = 24;
    image->pixels.resize(64 * 24);
    for (int y = 0; y < 24; ++y)
        for (int x = 0; x < 64; ++x)
            image->pixels[static_cast<std::size_t>(y * 64 + x)] =
                clear_needles && y < 16 ? 0 : static_cast<std::uint8_t>(1 + 16 * (y / 4) + x / 4);
    return image;
}

/// The colour the dial `i` lays at its corner, drawn with `state`.
int dial_colour(const cockpit_layout& l, std::size_t i, const cockpit_compositor::dial_state& state,
                bool clear_needles = false) {
    cockpit_compositor compositor(l);
    compositor.picture().assign(compositor.picture().size(), 0);
    std::vector<std::shared_ptr<const content::image>> sheets{frames(clear_needles),
                                                              frames(clear_needles)};
    std::vector<cockpit_compositor::dial_state> states(2, state);
    compositor.draw_dials(sheets, states);
    const auto& d = l.dials[i];
    return compositor.picture()[static_cast<std::size_t>(d.at.y * l.space.width + d.at.x)];
}

constexpr int cell(int column, int row) {
    return 1 + 16 * row + column;
}

} // namespace

TEST(cockpit_layout, a_compass_with_no_part_shows_its_seat_and_never_a_needle) {
    const auto l = dial_layout();
    cockpit_compositor::dial_state state;
    state.fitted = false, state.chosen = true, state.bearing = 5000, state.in_sight = true;
    EXPECT_EQ(dial_colour(l, 0, state), cell(4, 4)); // the seat
    // (Without a seat of its own the dim face stands in.)
    auto no_seat = l;
    no_seat.dials[0].socket.reset();
    EXPECT_EQ(dial_colour(no_seat, 0, state), cell(1, 4));
}

TEST(cockpit_layout, a_compass_with_a_part_and_no_place_chosen_is_dim_with_its_needle_stowed) {
    const auto l = dial_layout();
    cockpit_compositor::dial_state state;
    state.fitted = true, state.chosen = false, state.bearing = 5000;
    EXPECT_EQ(dial_colour(l, 0, state), cell(2, 4)); // the stowed needle over the dim face
}

TEST(cockpit_layout, a_compass_needle_is_the_bearing_in_frames_of_1024_and_the_lamp_the_sight) {
    const auto l = dial_layout();
    cockpit_compositor::dial_state state;
    state.chosen = true;
    const auto needle = [&](int bearing) {
        state.bearing = bearing;
        return dial_colour(l, 0, state);
    };
    EXPECT_EQ(needle(0), cell(0, 0));
    EXPECT_EQ(needle(511), cell(0, 0));
    EXPECT_EQ(needle(512), cell(1, 0));
    EXPECT_EQ(needle(5 * 1024), cell(5, 0));
    EXPECT_EQ(needle(16 * 1024), cell(0, 1)); // (the 17th frame starts the second row)
    EXPECT_EQ(needle(63 * 1024), cell(15, 3));
    // Just left of the nose, and the whole turn round, is the first frame again.
    EXPECT_EQ(needle(65535), cell(0, 0));
    EXPECT_EQ(needle(-1), cell(0, 0));
    EXPECT_EQ(needle(65536 + 3 * 1024), cell(3, 0));
    // The lamp lights over the needle only when the place is in the sight.
    state.bearing = 0;
    state.in_sight = true;
    EXPECT_EQ(dial_colour(l, 0, state), cell(3, 4));
}

TEST(cockpit_layout, a_compass_bead_is_the_elevation_in_nine_places_and_clamps) {
    const auto l = dial_layout();
    cockpit_compositor::dial_state state;
    state.chosen = true;
    // (The needles are clear in this sheet, so the bead shows through them.)
    const auto bead = [&](int elevation) {
        state.elevation = elevation;
        return dial_colour(l, 0, state, true);
    };
    const auto place = [](int n) { return cell(5 + n, 4); };
    EXPECT_EQ(bead(0), place(4));
    EXPECT_EQ(bead(511), place(4));
    EXPECT_EQ(bead(-512), place(4));
    EXPECT_EQ(bead(512), place(5));
    EXPECT_EQ(bead(-513), place(3));
    EXPECT_EQ(bead(4 * 1024), place(8));
    EXPECT_EQ(bead(-4 * 1024), place(0));
    EXPECT_EQ(bead(16000), place(8));
    EXPECT_EQ(bead(-16000), place(0));
}

TEST(cockpit_layout, a_gauge_needle_is_its_reading_of_its_full_one_from_the_first_to_the_last) {
    const auto l = dial_layout();
    const auto needle = [&](int reading) {
        cockpit_compositor::dial_state state;
        state.reading = reading;
        return dial_colour(l, 1, state);
    };
    EXPECT_EQ(needle(0), cell(0, 0));
    EXPECT_EQ(needle(-9), cell(0, 0));
    EXPECT_EQ(needle(40), cell(12 % 8, 12 / 8));
    EXPECT_EQ(needle(80), cell(23 % 8, 23 / 8));
    EXPECT_EQ(needle(999), cell(23 % 8, 23 / 8));
    // A dial with no sheet is left alone.
    cockpit_compositor compositor(l);
    compositor.picture().assign(compositor.picture().size(), 0);
    std::vector<std::shared_ptr<const content::image>> none{nullptr, nullptr};
    std::vector<cockpit_compositor::dial_state> states(2);
    compositor.draw_dials(none, states);
    for (const auto p : compositor.picture())
        EXPECT_EQ(p, 0);
}

TEST(cockpit_layout, the_dials_are_read_written_and_refused_naming_the_dial) {
    const auto l = dial_layout();
    ASSERT_EQ(l.dial_count, 2);
    EXPECT_EQ(l.dials[0].item_id(), "star_compass");
    EXPECT_EQ(l.dials[1].source, games::screens::bar_source::speed);
    const auto back =
        games::screens::read_cockpit_layout(games::screens::write_cockpit_layout(l), "c.json");
    ASSERT_TRUE(back) << back.error().message;
    EXPECT_EQ(*back, l);
    // The original's cockpit has none and writes none.
    const auto original = nlohmann::json::parse(
        games::screens::write_cockpit_layout(games::screens::original_cockpit_layout()));
    EXPECT_FALSE(original.contains("dials"));
    EXPECT_EQ(games::screens::original_cockpit_layout().dial_count, 0);
    const auto refused = [](const std::string& dial) {
        const auto r =
            games::screens::read_cockpit_layout(R"({"dials": [)" + dial + "]}", "c.json");
        return r ? std::string() : r.error().message;
    };
    const auto edit = [](const char* base, const char* from, const char* to) {
        std::string s = base;
        s.replace(s.find(from), std::string(from).size(), to);
        return s;
    };
    const auto names = [&](const std::string& text, const char* what) {
        EXPECT_NE(text.find(what), std::string::npos) << text;
    };
    names(refused(edit(gauge_json, "\"full\": 80", "\"full\": 0")), "dials[0]: 'full'");
    names(refused(edit(gauge_json, "\"speed\"", "\"mana\"")), "dials[0]: 'source'");
    names(refused(edit(compass_json, "\"count\": 9", "\"count\": 8")),
          "dials[0].elevations: 'count' must be odd");
    names(refused(edit(compass_json, "\"count\": 64", "\"count\": 0")),
          "dials[0].needles: 'count'");
    names(refused(edit(compass_json, "\"picture\": \"sheet\"", "\"picture\": \"a b\"")),
          "dials[0]: 'picture'");
    names(refused(edit(gauge_json, "\"source\"", "\"face_dim\": [0, 0], \"source\"")),
          "'face_dim' is for a compass");
    names(refused(edit(compass_json, "\"item\"", "\"full\": 3, \"item\"")), "is for a gauge");
    names(refused(edit(compass_json, "\"at\": [10, 10], ", "")), "'at' is needed");
    names(refused(edit(compass_json, "\"kind\": \"compass\"", "\"kind\": \"dial\"")),
          "'kind' must be");
    // At most four.
    std::string five = compass_json;
    for (int i = 0; i < 4; ++i)
        five += std::string(",") + gauge_json;
    names(refused(five), "at most 4 dials");
}

namespace {

/// A gauge that is a clock: it reads the day of 40, has a seat for the part that fits it, a lamp
/// and a plate whose words are made from the reading. The frames are those of `frames()`.
const char* const clock_json = R"({"kind": "gauge", "at": [30, 10], "picture": "sheet",
  "frame": [4, 4], "needles": {"count": 24, "columns": 8, "cut": [0, 0]}, "face": [0, 12],
  "pip": [12, 16], "socket": [16, 16], "item": "star_compass", "source": "ebb_days", "full": 40,
  "plate": {"at": [40, 10], "cut": [0, 20], "cut_dim": [4, 20], "size": [4, 4], "text": [1, 1],
            "colour": 14, "dim_colour": 8, "format": "DAY {}/{full}"}})";

cockpit_layout clock_layout() {
    const auto l = games::screens::read_cockpit_layout(
        std::string(R"({"space": [320, 200], "dials": [)") + clock_json + "]}", "c.json");
    EXPECT_TRUE(l) << (l ? "" : l.error().message);
    return l ? *l : cockpit_layout{};
}

/// The colours at the clock's corner and at its plate's corner after it is drawn with `state`.
std::pair<int, int> clock_colours(const cockpit_layout& l,
                                  const cockpit_compositor::dial_state& state) {
    cockpit_compositor compositor(l);
    compositor.picture().assign(compositor.picture().size(), 0);
    std::vector<std::shared_ptr<const content::image>> sheets{frames()};
    compositor.draw_dials(sheets, std::vector{state});
    const auto at = [&](const games::screens::cockpit_point& p) {
        return static_cast<int>(
            compositor.picture()[static_cast<std::size_t>(p.y * l.space.width + p.x)]);
    };
    return {at(l.dials[0].at), at(l.dials[0].plate.at)};
}

} // namespace

TEST(cockpit_layout,
     a_gauge_may_name_an_item_and_have_a_seat_a_lamp_and_a_plate_of_words_made_by_its_reading) {
    const auto l = clock_layout();
    ASSERT_EQ(l.dial_count, 1);
    const auto& d = l.dials[0];
    EXPECT_EQ(d.source, games::screens::bar_source::ebb_days);
    EXPECT_EQ(d.item_id(), "star_compass");
    EXPECT_EQ(d.plate_format(), "DAY {}/{full}");
    ASSERT_TRUE(d.socket);
    ASSERT_TRUE(d.pip);
    const auto back =
        games::screens::read_cockpit_layout(games::screens::write_cockpit_layout(l), "c.json");
    ASSERT_TRUE(back) << back.error().message;
    EXPECT_EQ(*back, l);
    // The words: the reading and the full one put in, the reading kept in the dial's range.
    EXPECT_EQ(games::screens::gauge_plate_words(d, 0), "DAY 0/40");
    EXPECT_EQ(games::screens::gauge_plate_words(d, 23), "DAY 23/40");
    EXPECT_EQ(games::screens::gauge_plate_words(d, 99), "DAY 40/40");
    EXPECT_EQ(games::screens::gauge_plate_words(d, -3), "DAY 0/40");
    EXPECT_EQ(games::screens::gauge_plate_words(dial_layout().dials[1], 5), "")
        << "a plate with no format has no words";
    // A compass has no format, and a plate over thirty-one characters is refused.
    const auto refused = [&](const std::string& from, const std::string& to) {
        std::string text = clock_json;
        text.replace(text.find(from), from.size(), to);
        const auto r =
            games::screens::read_cockpit_layout(R"({"dials": [)" + text + "]}", "c.json");
        return r ? std::string() : r.error().message;
    };
    EXPECT_NE(
        refused("\"format\": \"DAY {}/{full}\"", "\"format\": \"" + std::string(32, 'x') + "\"")
            .find("dials[0].plate: 'format'"),
        std::string::npos);
    std::string compass = compass_json;
    compass.replace(compass.find("\"item\""), 6,
                    "\"plate\": {\"at\": [0, 0], \"cut\": [0, 0], "
                    "\"cut_dim\": [0, 0], \"size\": [4, 4], "
                    "\"format\": \"x\"}, \"item\"");
    const auto bad =
        games::screens::read_cockpit_layout(R"({"dials": [)" + compass + "]}", "c.json");
    ASSERT_FALSE(bad);
    EXPECT_NE(bad.error().message.find("'format' is for the plate of a gauge"), std::string::npos);
    // The new sources are named by bars and dials alike.
    for (const char* source : {"ebb_days", "thrusters"}) {
        const auto bar = games::screens::read_cockpit_layout(
            std::string(R"({"bars": [{"area": {"x": 0, "y": 0, "w": 4, "h": 4}, "source": ")") +
                source + R"(", "full": 40, "colour": 1, "back": 2}]})",
            "c.json");
        EXPECT_TRUE(bar) << source;
    }
}

TEST(cockpit_layout, a_gauge_with_an_item_lays_its_seat_and_a_dark_plate_until_the_part_works) {
    const auto l = clock_layout();
    cockpit_compositor::dial_state state;
    state.reading = 20;
    // Working, no warning: the face and the needle at the half (frame 12 of 24 is two thirds of
    // the way across the sheet's rows, as any gauge's is), and the lit plate.
    auto [needle, plate] = clock_colours(l, state);
    EXPECT_EQ(needle, cell(12 % 8, 12 / 8));
    EXPECT_EQ(plate, cell(0, 5));
    state.reading = 0;
    EXPECT_EQ(clock_colours(l, state).first, cell(0, 0));
    state.reading = 40;
    EXPECT_EQ(clock_colours(l, state).first, cell(23 % 8, 23 / 8));
    // The warning lights the lamp over the needle.
    state.in_sight = true;
    EXPECT_EQ(clock_colours(l, state).first, cell(3, 4));
    // Not fitted: the seat, and the plate dark, whatever the reading and the warning.
    state.fitted = false;
    std::tie(needle, plate) = clock_colours(l, state);
    EXPECT_EQ(needle, cell(4, 4)) << "the seat is the frame at [16, 16]";
    EXPECT_EQ(plate, cell(1, 5));
}

TEST(cockpit_layout,
     the_clock_and_thruster_sources_read_what_the_cockpit_is_told_and_the_lamp_is_the_clocks) {
    auto l = clock_layout();
    const games::screens::compass_reading none;
    const games::combat::original_ship_model ship;
    // The part that fits the clock is not in a ship of the original's shape: the seat.
    auto states =
        games::screens::dial_states(l, &ship, 0, 0, none, {.day = 12, .warning = true}, 400);
    EXPECT_FALSE(states[0].fitted);
    // With no item named the dial is always fitted and reads the day, the lamp being the warning.
    l.dials[0].item[0] = '\0';
    states = games::screens::dial_states(l, &ship, 0, 0, none, {.day = 12, .warning = true}, 400);
    EXPECT_TRUE(states[0].fitted);
    EXPECT_EQ(states[0].reading, 12);
    EXPECT_TRUE(states[0].in_sight);
    states = games::screens::dial_states(l, &ship, 0, 0, none, {.day = 12, .warning = false}, 400);
    EXPECT_FALSE(states[0].in_sight);
    // The thrusters' source reads the use (and its lamp is never lit by the clock's warning).
    l.dials[0].source = games::screens::bar_source::thrusters;
    states = games::screens::dial_states(l, &ship, 0, 0, none, {.day = 12, .warning = true}, 400);
    EXPECT_EQ(states[0].reading, 400);
    EXPECT_FALSE(states[0].in_sight);
    // Bars read the same two.
    auto bars = games::screens::read_cockpit_layout(
        R"({"bars": [{"area": {"x": 0, "y": 0, "w": 4, "h": 4}, "source": "ebb_days", "full": 40,
            "colour": 1, "back": 2}, {"area": {"x": 0, "y": 0, "w": 4, "h": 4},
            "source": "thrusters", "full": 1000, "colour": 1, "back": 2}]})",
        "c.json");
    ASSERT_TRUE(bars) << bars.error().message;
    EXPECT_EQ(games::screens::bar_readings(*bars, ship, 0, 0, 17, 650),
              (std::vector<int>{17, 650}));
}

TEST(cockpit_layout, a_panel_composed_for_a_page_shows_the_clock_and_the_thrusters) {
    auto l = clock_layout();
    l.dials[0].item[0] = '\0'; // (fitted whatever the ship)
    games::screens::cockpit_panel::assets a;
    a.picture = plain_picture(l.space.width, l.space.height, 0);
    a.layout = l;
    a.dial_sheets = {frames()};
    content::palette colours{};
    const games::combat::original_ship_model ship;
    const auto picture_of = [&](int day, int use) {
        games::screens::cockpit_panel panel(a, colours);
        games::screens::instrument_readings now;
        now.model = &ship;
        now.clock.day = day, now.thrust_use = use;
        return panel.compose(now);
    };
    EXPECT_NE(picture_of(0, 0), picture_of(30, 0)) << "the day moves the clock's needle";
    a.layout.dials[0].source = games::screens::bar_source::thrusters;
    a.layout.dials[0].full = 1000;
    EXPECT_NE(picture_of(0, 0), picture_of(0, 800)) << "the use moves the thrusters' needle";
}

TEST(cockpit_layout, a_plate_is_a_dial_of_words_alone_with_a_colour_for_a_low_reading) {
    const std::string plate = R"({"kind": "plate", "picture": "sheet", "source": "hull",
      "full": 100, "plate": {"at": [40, 10], "cut": [0, 20], "cut_dim": [4, 20], "size": [4, 4],
      "text": [1, 1], "colour": 14, "dim_colour": 8, "format": "HULL {}%", "warn_at": 30,
      "warn_colour": 4}})";
    const auto read = [](const std::string& dial) {
        return games::screens::read_cockpit_layout(
            R"({"space": [320, 200], "dials": [)" + dial + "]}", "c.json");
    };
    const auto l = read(plate);
    ASSERT_TRUE(l) << l.error().message;
    ASSERT_EQ(l->dial_count, 1);
    const auto& d = l->dials[0];
    EXPECT_EQ(d.what, games::screens::cockpit_dial::kind::plate);
    EXPECT_EQ(d.source, games::screens::bar_source::hull);
    EXPECT_EQ(d.plate.warn_at, 30);
    EXPECT_EQ(d.plate.warn_colour, 4);
    EXPECT_EQ(games::screens::gauge_plate_words(d, 55), "HULL 55%");
    const auto back =
        games::screens::read_cockpit_layout(games::screens::write_cockpit_layout(*l), "c.json");
    ASSERT_TRUE(back) << back.error().message;
    EXPECT_EQ(*back, *l);
    const auto refused = [&](const std::string& from, const std::string& to) {
        std::string text = plate;
        text.replace(text.find(from), from.size(), to);
        const auto r = read(text);
        return r ? std::string() : r.error().message;
    };
    const auto names = [](const std::string& message, const char* what) {
        EXPECT_NE(message.find(what), std::string::npos) << message;
    };
    names(refused("\"source\"", "\"face\": [0, 0], \"source\""), "'face' is not for a plate");
    names(refused("\"picture\": \"sheet\", ", ""), "'picture' is needed");
    names(refused("\"full\": 100, ", ""), "'source' and 'full' are needed");
    names(refused(", \"warn_at\": 30", ""), "'warn_at' and 'warn_colour' are given together");
    // Frames are laid and the words start at `text` unless the record says otherwise.
    EXPECT_TRUE(d.plate.laid);
    EXPECT_FALSE(d.plate.centred);
    names(refused("\"cut\": [0, 20], ", ""), "'cut' and 'cut_dim' are given together");
    names(refused("\"text\"", "\"centred\": 1, \"text\""), "'centred' must be true or false");
    // A window painted in the cockpit's picture: no frame is laid, and the words are centred.
    std::string window = plate;
    const std::string frames = "\"cut\": [0, 20], \"cut_dim\": [4, 20], ";
    window.replace(window.find(frames), frames.size(), "\"centred\": true, ");
    const auto painted = read(window);
    ASSERT_TRUE(painted) << painted.error().message;
    EXPECT_FALSE(painted->dials[0].plate.laid);
    EXPECT_TRUE(painted->dials[0].plate.centred);
    const auto painted_back = games::screens::read_cockpit_layout(
        games::screens::write_cockpit_layout(*painted), "c.json");
    ASSERT_TRUE(painted_back) << painted_back.error().message;
    EXPECT_EQ(*painted_back, *painted);
    // A compass reads nothing, so its plate has no reading to warn of.
    std::string compass = compass_json;
    compass.replace(compass.find("\"item\""), 6,
                    "\"plate\": {\"at\": [0, 0], \"cut\": [0, 0], \"cut_dim\": [0, 0], "
                    "\"size\": [4, 4], \"warn_at\": 3, \"warn_colour\": 4}, \"item\"");
    const auto bad = read(compass);
    ASSERT_FALSE(bad);
    names(bad.error().message, "'warn_at' is for a reading's plate");
}

TEST(cockpit_layout, the_schema_names_the_keys_of_the_dials_the_writer_has) {
    std::ifstream in(std::string(STARSPEED_SOURCE_DIR) +
                     "/docs/modding/schemas/cockpit_layout.schema.json");
    ASSERT_TRUE(in);
    const auto schema = nlohmann::json::parse(in);
    const auto& dials = schema.at("properties").at("dials");
    EXPECT_EQ(dials.at("maxItems"), static_cast<int>(games::screens::cockpit_dial::most));
    std::set<std::string> schema_keys, written_keys;
    for (const auto& [key, v] : dials.at("items").at("properties").items())
        schema_keys.insert(key);
    auto both = dial_layout();
    both.dials[0].plate.has = true;
    for (auto& dial : both.dials)
        dial.source = games::screens::bar_source::variable; // (a compass writes none)
    const auto written = nlohmann::json::parse(games::screens::write_cockpit_layout(both));
    for (const auto& dial : written.at("dials"))
        for (const auto& [key, v] : dial.items())
            written_keys.insert(key);
    EXPECT_EQ(written_keys, schema_keys);
}

TEST(cockpit_layout, the_camera_turns_a_world_direction_into_the_ships_own_axes) {
    const auto identity = games::flight::identity();
    // Straight ahead (world +y) is ahead of the camera, +x to its right, +z up.
    const auto ahead = games::flight::camera_vector(identity, 0, 30000, 0);
    EXPECT_EQ(ahead.right, 0);
    EXPECT_EQ(ahead.up, 0);
    EXPECT_GT(ahead.ahead, 0);
    const auto right = games::flight::camera_vector(identity, 30000, 0, 0);
    EXPECT_GT(right.right, 0);
    EXPECT_EQ(right.ahead, 0);
    const auto up = games::flight::camera_vector(identity, 0, 0, 30000);
    EXPECT_GT(up.up, 0);
    EXPECT_EQ(up.right, 0);
    EXPECT_EQ(up.ahead, 0);
    EXPECT_EQ(right.right, ahead.ahead);
    EXPECT_EQ(up.up, ahead.ahead);
}

TEST(cockpit_layout, a_compass_of_no_ship_is_not_fitted_and_a_gauge_reads_nothing) {
    const auto l = dial_layout();
    games::screens::compass_reading reading;
    reading.chosen = true;
    const auto states = games::screens::dial_states(l, nullptr, 0, 40, reading);
    ASSERT_EQ(states.size(), 2u);
    EXPECT_FALSE(states[0].fitted);
    EXPECT_TRUE(states[0].chosen);
    EXPECT_EQ(states[1].reading, 0);
}

TEST(cockpit_layout, the_target_mark_is_read_and_written_and_off_by_default) {
    EXPECT_FALSE(games::screens::read_cockpit_layout("{}", "c.json")->target_mark.shown);
    auto varied = games::screens::original_cockpit_layout();
    EXPECT_EQ(games::screens::write_cockpit_layout(varied).find("target_mark"), std::string::npos);
    varied.target_mark = {true, 221, 20, 12, 40, 7, 3};
    const auto back =
        games::screens::read_cockpit_layout(games::screens::write_cockpit_layout(varied), "c.json");
    ASSERT_TRUE(back);
    EXPECT_EQ(back->target_mark, varied.target_mark);
    for (const char* bad : {R"({"target_mark": {}})", R"({"target_mark": {"colour": 256}})",
                            R"({"target_mark": {"colour": 1, "least": 3}})",
                            R"({"target_mark": {"colour": 1, "most": 201}})",
                            R"({"target_mark": {"colour": 1, "stroke": 1}})",
                            R"({"target_mark": {"colour": 1, "padding": -1}})",
                            R"({"target_mark": {"colour": 1, "size": 3}})"}) {
        const auto read = games::screens::read_cockpit_layout(bad, "c.json");
        ASSERT_FALSE(read) << bad;
        EXPECT_NE(read.error().message.find("target_mark"), std::string::npos) << bad;
    }
}

TEST(cockpit_layout, the_flight_path_marker_is_read_and_written_and_off_by_default) {
    EXPECT_FALSE(games::screens::read_cockpit_layout("{}", "c.json")->flight_path.shown);
    auto varied = games::screens::original_cockpit_layout();
    EXPECT_FALSE(varied.flight_path.shown);
    EXPECT_EQ(games::screens::write_cockpit_layout(varied).find("flight_path"), std::string::npos);
    varied.flight_path = {true, 239, true, {64, 144, 255}, 9, 6, 4, 10, 30, 7};
    const auto back =
        games::screens::read_cockpit_layout(games::screens::write_cockpit_layout(varied), "c.json");
    ASSERT_TRUE(back) << back.error().message;
    EXPECT_EQ(back->flight_path, varied.flight_path);
    for (const char* bad : {R"({"flight_path": {}})", R"({"flight_path": {"colour": 256}})",
                            R"({"flight_path": {"colour": 1, "radius": 1}})",
                            R"({"flight_path": {"colour": 1, "arrow": 2}})",
                            R"({"flight_path": {"colour": 1, "least_speed": 0}})",
                            R"({"flight_path": {"colour": 1, "rgb": [0, 0]}})",
                            R"({"flight_path": {"colour": 1, "rgb": [0, 0, 256]}})",
                            R"({"flight_path": {"colour": 1, "size": 3}})"}) {
        const auto read = games::screens::read_cockpit_layout(bad, "c.json");
        ASSERT_FALSE(read) << bad;
        EXPECT_NE(read.error().message.find("flight_path"), std::string::npos) << bad;
    }
}

TEST(cockpit_layout, a_slider_of_the_true_speed_is_read_and_written_and_off_by_default) {
    auto varied = games::screens::original_cockpit_layout();
    EXPECT_FALSE(varied.slider.true_speed.shown);
    EXPECT_EQ(games::screens::write_cockpit_layout(varied).find("true_speed"), std::string::npos);
    varied.slider.true_speed = {true, 16, 1, 2};
    const auto back =
        games::screens::read_cockpit_layout(games::screens::write_cockpit_layout(varied), "c.json");
    ASSERT_TRUE(back) << back.error().message;
    EXPECT_EQ(back->slider, varied.slider);
    for (const char* bad :
         {R"({"slider": {"true_speed": {}}})", R"({"slider": {"true_speed": {"colour": 1}}})",
          R"({"slider": {"true_speed": {"colour": 1, "edge": 256}}})",
          R"({"slider": {"true_speed": {"colour": 1, "edge": 2, "overhang": 65}}})",
          R"({"slider": {"true_speed": {"colour": 1, "edge": 2, "size": 3}}})",
          R"({"slider": {"x": 1, "true_speed": {"colour": 1, "edge": 2}}})"}) {
        const auto read = games::screens::read_cockpit_layout(bad, "c.json");
        ASSERT_FALSE(read) << bad;
        EXPECT_NE(read.error().message.find("true_speed"), std::string::npos) << bad;
    }
}

TEST(cockpit_layout, a_slider_without_the_true_speed_pays_no_heed_to_a_reading_of_it) {
    const auto l = games::screens::original_cockpit_layout();
    content::image cockpit;
    cockpit.width = l.space.width, cockpit.height = l.space.height;
    cockpit.pixels.assign(static_cast<std::size_t>(cockpit.width * cockpit.height), 0x55);
    const cockpit_compositor::light_colours lights{1, 2, 3, 4};
    cockpit_compositor plain(l), told(l);
    cockpit_compositor::panel_readings readings;
    readings.speed = 20;
    plain.compose_panel(cockpit.pixels, cockpit, readings, lights);
    readings.true_speed = games::screens::true_speed_reading{60, 5};
    told.compose_panel(cockpit.pixels, cockpit, readings, lights);
    EXPECT_EQ(plain.picture(), told.picture());
}

TEST(cockpit_layout, a_sliders_throttle_tick_is_read_and_written_and_off_by_default) {
    auto varied = games::screens::original_cockpit_layout();
    EXPECT_FALSE(varied.slider.throttle_tick.shown);
    EXPECT_EQ(games::screens::write_cockpit_layout(varied).find("throttle_tick"),
              std::string::npos);
    varied.slider.throttle_tick = {true, 16, 1, 8, 2};
    const auto back =
        games::screens::read_cockpit_layout(games::screens::write_cockpit_layout(varied), "c.json");
    ASSERT_TRUE(back) << back.error().message;
    EXPECT_EQ(back->slider, varied.slider);
    for (const char* bad :
         {R"({"slider": {"throttle_tick": {}}})", R"({"slider": {"throttle_tick": {"colour": 1}}})",
          R"({"slider": {"throttle_tick": {"colour": 1, "edge": 256}}})",
          R"({"slider": {"throttle_tick": {"colour": 1, "edge": 2, "length": 7}}})",
          R"({"slider": {"throttle_tick": {"colour": 1, "edge": 2, "length": 66}}})",
          R"({"slider": {"throttle_tick": {"colour": 1, "edge": 2, "gap": -1}}})",
          R"({"slider": {"throttle_tick": {"colour": 1, "edge": 2, "size": 3}}})",
          R"({"slider": {"x": 8, "throttle_tick": {"colour": 1, "edge": 2}}})"}) {
        const auto read = games::screens::read_cockpit_layout(bad, "c.json");
        ASSERT_FALSE(read) << bad;
        EXPECT_NE(read.error().message.find("throttle_tick"), std::string::npos) << bad;
    }
}

TEST(cockpit_layout, a_slider_without_a_throttle_tick_pays_no_heed_to_a_reading_of_the_throttle) {
    const auto l = games::screens::original_cockpit_layout();
    content::image cockpit;
    cockpit.width = l.space.width, cockpit.height = l.space.height;
    cockpit.pixels.assign(static_cast<std::size_t>(cockpit.width * cockpit.height), 0x55);
    const cockpit_compositor::light_colours lights{1, 2, 3, 4};
    cockpit_compositor plain(l), told(l);
    cockpit_compositor::panel_readings readings;
    readings.speed = 20;
    plain.compose_panel(cockpit.pixels, cockpit, readings, lights);
    readings.throttle = games::screens::throttle_reading{60, false};
    told.compose_panel(cockpit.pixels, cockpit, readings, lights);
    EXPECT_EQ(plain.picture(), told.picture());
}

TEST(cockpit_layout, a_throttle_tick_is_not_there_out_of_the_bay_in_the_drive_or_in_a_passage) {
    auto layout = games::screens::original_cockpit_layout();
    layout.slider.throttle_tick = {true, 16, 1, 4, 2};
    const auto tick_of = [&](const auto& set, const auto& then) {
        auto a = test::cockpit_assets(layout);
        set(a);
        auto screen_made = games::make_cockpit_maker()->make(std::move(a), core::shared_rng(5));
        auto& screen = *screen_made;
        then(screen);
        return screen.instruments().throttle.has_value();
    };
    const auto as_it_is = [](auto&) {};
    EXPECT_TRUE(tick_of(as_it_is, as_it_is));
    EXPECT_FALSE(tick_of(
        [](auto& a) {
            a.arrival_banner = "Refit";
            a.doors = std::make_shared<content::image>();
        },
        as_it_is));
    EXPECT_FALSE(tick_of([](auto& a) { a.drive_frames = 20; }, as_it_is));
    EXPECT_FALSE(tick_of(as_it_is, [](auto& s) { s.pass_by("A world.", {}, {}); }));
}

TEST(cockpit_flight_path, the_place_is_the_velocitys_own_point_of_the_view_to_the_nearest_unit) {
    // A view of 832 by 330 with a picture plane 832 away: its middle is (415, 164).
    const auto place = [](std::int64_t right, std::int64_t up, std::int64_t ahead) {
        return games::screens::place_flight_path({right << 16, up << 16, ahead << 16}, 832, 330,
                                                 832, true, 20);
    };
    EXPECT_TRUE(place(0, 0, 2000).in_view);
    // A unit of the view is 1 in 416: less than half of one either way is the middle.
    for (const int off : {-2, -1, 0, 1, 2}) {
        EXPECT_EQ(place(off, off, 2000).x, 415) << off;
        EXPECT_EQ(place(off, off, 2000).y, 164) << off;
    }
    EXPECT_EQ(place(3, 0, 2000).x, 416);
    EXPECT_EQ(place(-3, 0, 2000).x, 414);
    EXPECT_EQ(place(500, 0, 2000).x, 415 + 104);
    EXPECT_EQ(place(0, 500, 2000).y, 164 - 104) << "up is up";
    // Out of the view, and behind: the arrow, on that side, inside the edge.
    const auto right = place(2000, 0, 1000);
    EXPECT_FALSE(right.in_view);
    EXPECT_EQ(right.x, 415 + 395);
    EXPECT_EQ(right.y, 164);
    EXPECT_EQ(right.way_x, 1024);
    EXPECT_EQ(right.way_y, 0);
    const auto behind_left = place(-500, 0, -2000);
    EXPECT_FALSE(behind_left.in_view);
    EXPECT_EQ(behind_left.x, 20);
    const auto astern = place(3, -3, -2000);
    EXPECT_EQ(astern.x, 415);
    EXPECT_EQ(astern.y, 164 + 144);
    EXPECT_EQ(astern.way_y, 1024);
    const auto beside = place(0, -2000, 0);
    EXPECT_FALSE(beside.in_view);
    EXPECT_EQ(beside.way_y, 1024);
}

TEST(cockpit_flight_path, the_sight_drawn_after_the_marker_is_whole_where_they_cross) {
    const core::layout_space space{64, 64, core::layout_space::pixel_shape::square};
    constexpr std::uint8_t sight = 7, blue = 9;
    cockpit_layout::flight_path_style style;
    style.shown = true, style.colour = blue;
    const games::screens::flight_path_place at{true, 31, 31, 0, 0};
    for (const bool box : {false, true}) {
        render::indexed_renderer marker(space), alone(space), both(space);
        for (auto* const r : {&marker, &alone, &both})
            r->clear(0, 0);
        games::screens::draw_flight_path(marker, {}, at, style);
        // (As the screen draws them: the sight about the unit below and right of its middle.)
        games::screens::draw_sight(alone, {}, 32, 32, box, 1, sight);
        games::screens::draw_flight_path(both, {}, at, style);
        games::screens::draw_sight(both, {}, 32, 32, box, 1, sight);
        int crossed = 0, shown = 0;
        for (std::size_t i = 0; i < both.pixels(0).size(); ++i) {
            if (alone.pixels(0)[i] == sight) {
                EXPECT_EQ(both.pixels(0)[i], sight) << i;
                crossed += marker.pixels(0)[i] == blue;
            }
            shown += both.pixels(0)[i] == blue;
        }
        EXPECT_GT(crossed, 0) << "they do overlap";
        EXPECT_GT(shown, 40) << "and most of the marker is seen";
        EXPECT_EQ(both.pixels(0)[31 * 64 + 31], 0) << "the middle is clear";
    }
}

TEST(cockpit_layout, square_models_is_read_and_written_and_off_by_default) {
    EXPECT_FALSE(games::screens::read_cockpit_layout("{}", "c.json")->square_models);
    EXPECT_EQ(games::screens::write_cockpit_layout(games::screens::cockpit_layout{})
                  .find("square_models"),
              std::string::npos);
    auto varied = moved_layout();
    varied.square_models = true;
    const auto back =
        games::screens::read_cockpit_layout(games::screens::write_cockpit_layout(varied), "c.json");
    ASSERT_TRUE(back) << back.error().message;
    EXPECT_TRUE(back->square_models);
    const auto bad = games::screens::read_cockpit_layout(R"({"square_models": 1})", "c.json");
    ASSERT_FALSE(bad);
    EXPECT_NE(bad.error().message.find("square_models"), std::string::npos);
}

TEST(cockpit_layout, the_field_of_view_setting_is_read_and_written_and_off_by_default) {
    EXPECT_FALSE(games::screens::read_cockpit_layout("{}", "c.json")->field_of_view_setting);
    EXPECT_EQ(games::screens::write_cockpit_layout(games::screens::cockpit_layout{})
                  .find("field_of_view_setting"),
              std::string::npos);
    auto varied = moved_layout();
    varied.field_of_view_setting = true;
    const auto back =
        games::screens::read_cockpit_layout(games::screens::write_cockpit_layout(varied), "c.json");
    ASSERT_TRUE(back) << back.error().message;
    EXPECT_TRUE(back->field_of_view_setting);
    const auto bad =
        games::screens::read_cockpit_layout(R"({"field_of_view_setting": 1})", "c.json");
    ASSERT_FALSE(bad);
    EXPECT_NE(bad.error().message.find("field_of_view_setting"), std::string::npos);
}

// ---- A meeting on a journey that may be flown ----

namespace {

/// A meeting with a fleet in a cockpit whose numbers allow it to be flown: the hold is 20 frames,
/// standing still is a speed of 2 or less, and a rise of `gain` within 30 frames is an approach.
/// `led_to` says what the meeting led to.
struct meeting_rig {
    std::unique_ptr<drawn_cockpit> c;
    std::string led_to;
    explicit meeting_rig(const std::string& approach_line, int gain = 10, int max_frames = 0) {
        c = std::make_unique<drawn_cockpit>();
        auto a = test::cockpit_assets(games::screens::original_cockpit_layout());
        // (A ship with everything fitted, so that its engines give the throttle somewhere to go.)
        for (std::uint16_t at = 0; at < 60; ++at)
            a.ship.systems()->at(at) = 1;
        a.ship.systems()->refresh();
        a.numbers.meeting_still_frames = 20;
        a.numbers.meeting_still_speed = 2;
        a.numbers.meeting_approach_gain = gain;
        a.numbers.meeting_approach_frames = 30;
        a.numbers.meeting_max_frames = max_frames;
        c->screen = games::make_cockpit_maker()->make(std::move(a), core::shared_rng(5));
        games::screens::combat_screen::meeting_plan plan;
        const auto lead = [this](const char* name) {
            return games::screens::combat_screen::next_fn(
                [this, name]() -> std::unique_ptr<games::ui::screen> {
                    led_to = name;
                    return nullptr;
                });
        };
        plan.on_hail = lead("hail");
        plan.on_still = lead("still");
        plan.on_approach = lead("approach");
        plan.approach_line = approach_line;
        c->screen->meet("They wait.", std::move(plan));
    }
    /// Presses and lets go of `code`, then runs updates until `frames` more frames have gone or the
    /// meeting is left.
    void run(int frames, const char* code = nullptr) {
        render::indexed_renderer scratch(games::screens::original_cockpit_layout().space);
        games::ui::screen_context ctx{scratch, c->input, c->font, c->theme};
        if (code) {
            c->input.handle({input::input_event::kind::button, code, true, 0, 0});
            c->input.handle({input::input_event::kind::button, code, false, 0, 0});
        }
        const int until = c->screen->frames() + frames;
        for (int i = 0; i < 4000 && c->screen->frames() < until; ++i) {
            const auto action = c->screen->update(ctx);
            c->input.end_tick();
            if (action.what != games::ui::screen_action::kind::none)
                break;
        }
    }
};

} // namespace

TEST(cockpit_layout,
     a_meeting_that_is_flown_stands_still_for_the_hold_and_then_rolls_the_fleets_attack) {
    meeting_rig rig("");
    EXPECT_TRUE(rig.c->screen->meeting());
    rig.run(15);
    EXPECT_EQ(rig.led_to, "") << "before the hold is out nothing is rolled";
    rig.run(10);
    EXPECT_EQ(rig.led_to, "still");
}

TEST(cockpit_layout, a_turn_of_the_ship_is_not_an_approach_and_does_not_end_the_hold_early) {
    meeting_rig rig("");
    rig.run(8, "key:left");
    rig.run(3, "key:up");
    EXPECT_EQ(rig.led_to, "") << "a turn at no speed leads nowhere";
    rig.run(20);
    EXPECT_EQ(rig.led_to, "still") << "the ship stood still through it";
}

TEST(cockpit_layout, raising_the_speed_is_an_approach_and_leads_on_at_once_with_no_line) {
    meeting_rig rig("");
    rig.run(3, "key:=");
    rig.run(40);
    EXPECT_EQ(rig.led_to, "approach");
}

TEST(cockpit_layout, an_approach_with_a_line_says_it_for_two_seconds_and_then_leads_on) {
    meeting_rig rig("They ask what you do.");
    rig.run(3, "key:=");
    rig.run(10);
    EXPECT_EQ(rig.led_to, "") << "the line is up first";
    EXPECT_EQ(rig.c->screen->banner(), "They ask what you do.");
    rig.run(games::screens::combat_screen::approach_frames + 10);
    EXPECT_EQ(rig.led_to, "approach");
}

TEST(cockpit_layout, a_ship_that_keeps_moving_is_not_rolled_for_however_long_it_does) {
    // (A gain of 1000 is not reached: the ship moves, it does not approach.)
    meeting_rig rig("", 1000);
    rig.run(3, "key:=");
    rig.run(200);
    EXPECT_EQ(rig.led_to, "") << "while it moves the hold does not run";
}

TEST(cockpit_layout, a_slow_throttle_up_is_neither_still_nor_an_approach_and_the_limit_ends_it) {
    // (One step of the throttle is a speed of 10; with a gain of 20 it is no approach, and it is
    // not standing still either: such a ship could hold the fleet for ever.)
    {
        meeting_rig rig("", 20);
        rig.run(3, "key:=");
        rig.run(400);
        EXPECT_EQ(rig.led_to, "") << "no limit, no end: the original rule";
        EXPECT_TRUE(rig.c->screen->meeting());
    }
    meeting_rig rig("", 20, 150);
    rig.run(3, "key:=");
    rig.run(100);
    EXPECT_EQ(rig.led_to, "") << "before the limit nothing is rolled";
    rig.run(100);
    EXPECT_EQ(rig.led_to, "still") << "at the limit the attack is rolled, as if it had stood";
}

TEST(cockpit_layout, an_approach_before_the_limit_leads_on_as_it_does_without_one) {
    meeting_rig rig("", 10, 150);
    rig.run(3, "key:=");
    rig.run(40);
    EXPECT_EQ(rig.led_to, "approach");
}

TEST(cockpit_layout, the_probe_key_hails_the_fleet_and_other_keys_do_not) {
    meeting_rig rig("", 0);
    rig.run(3, "key:return");
    rig.run(3, "key:space");
    EXPECT_EQ(rig.led_to, "");
    rig.run(3, "key:p");
    EXPECT_EQ(rig.led_to, "hail");
}

TEST(cockpit_layout, a_cockpit_with_no_meeting_numbers_holds_for_the_fixed_time_as_it_did) {
    auto c = cockpit_of(games::screens::original_cockpit_layout(), 0, 0);
    std::string led_to;
    c->screen->pass_by(
        "A fleet goes by",
        [&]() -> std::unique_ptr<games::ui::screen> {
            led_to = "key";
            return nullptr;
        },
        [&]() -> std::unique_ptr<games::ui::screen> {
            led_to = "time";
            return nullptr;
        });
    EXPECT_FALSE(c->screen->meeting());
    render::indexed_renderer scratch(games::screens::original_cockpit_layout().space);
    games::ui::screen_context ctx{scratch, c->input, c->font, c->theme};
    c->input.handle({input::input_event::kind::button, "key:return", true, 0, 0});
    (void)c->screen->update(ctx);
    EXPECT_EQ(led_to, "key") << "any key still hails in a meeting that is not flown";
}

TEST(cockpit_layout, a_meter_crosses_or_fuel_gauge_left_out_leaves_the_picture_as_it_is) {
    // A panel all of the lit light's colour, the gun waiting its longest, no missiles, the tank
    // half full: shown, the meter goes dark, the crosses go dark and the gauge is cut in.
    const auto compose = [](const cockpit_layout& l) {
        cockpit_compositor c(l);
        const std::vector<std::uint8_t> panel(320 * 200, 174);
        content::image picture;
        picture.width = 320, picture.height = 200;
        picture.pixels.assign(320 * 200, 99);
        c.compose_panel(panel, picture, {.gun_wait = 780, .missiles = 0, .speed = 0, .fuel = 250},
                        {73, 168, 174, 13});
        return c;
    };
    const auto changed = [](cockpit_compositor& c, const cockpit_rect& r) {
        int count = 0;
        for (int y = r.y; y < r.y + r.h; ++y)
            for (int x = r.x; x < r.x + r.w; ++x)
                count += c.at(x, y) != 174 ? 1 : 0;
        return count;
    };
    const auto& original = games::screens::original_cockpit_layout();
    const cockpit_rect fuel{original.fuel.x, original.slider.top, original.fuel.w, original.fuel.h};
    auto shown = compose(original);
    EXPECT_GT(changed(shown, original.meter), 0);
    EXPECT_GT(changed(shown, original.crosses), 0);
    EXPECT_GT(changed(shown, fuel), 0);
    EXPECT_NE(shown.at(original.fuel.line_x, original.slider.top), 174);
    // Each left out alone: its place is the panel's, and the others are drawn as before.
    for (int which = 0; which < 3; ++which) {
        auto l = original;
        (which == 0 ? l.meter_shown : which == 1 ? l.crosses_shown : l.fuel_shown) = false;
        auto c = compose(l);
        EXPECT_EQ(changed(c, original.meter), which == 0 ? 0 : changed(shown, original.meter));
        EXPECT_EQ(changed(c, original.crosses), which == 1 ? 0 : changed(shown, original.crosses));
        EXPECT_EQ(changed(c, fuel), which == 2 ? 0 : changed(shown, fuel));
        EXPECT_EQ(c.at(original.fuel.line_x, original.slider.top) == 174, which == 2);
    }
    // The record: "shown": false in each object, read back as written; left out it is true.
    const auto read = games::screens::read_cockpit_layout(
        R"({"meter": {"shown": false}, "crosses": {"shown": false}, "fuel": {"shown": false}})",
        "c.json");
    ASSERT_TRUE(read) << read.error().message;
    EXPECT_FALSE(read->meter_shown);
    EXPECT_FALSE(read->crosses_shown);
    EXPECT_FALSE(read->fuel_shown);
    EXPECT_EQ(read->meter, original.meter); // (the places are the defaults still)
    const auto plain = games::screens::read_cockpit_layout("{}", "c.json");
    ASSERT_TRUE(plain);
    EXPECT_TRUE(plain->meter_shown && plain->crosses_shown && plain->fuel_shown);
    EXPECT_EQ(*plain, original);
    const auto back =
        games::screens::read_cockpit_layout(games::screens::write_cockpit_layout(*read), "c.json");
    ASSERT_TRUE(back);
    EXPECT_EQ(*back, *read);
    // The original's record says nothing of them.
    EXPECT_EQ(games::screens::write_cockpit_layout(original).find("shown"), std::string::npos);
    // One left out is drawn nowhere, so its place is not judged: it may lie outside the space (or
    // be too small for the missiles), where one that is shown may not.
    for (const char* hidden :
         {R"({"meter": {"x": 4000, "y": 4000, "shown": false}})",
          R"({"crosses": {"x": 4000, "y": 0, "w": 4, "h": 4, "shown": false}})",
          R"({"fuel": {"x": 4000, "line_x": 4000, "max_y": 4000, "shown": false}})"}) {
        const auto taken = games::screens::read_cockpit_layout(hidden, "c.json");
        EXPECT_TRUE(taken) << hidden << ": " << taken.error().message;
        std::string shown_too(hidden);
        shown_too.replace(shown_too.find("false"), 5, "true");
        EXPECT_FALSE(games::screens::read_cockpit_layout(shown_too, "c.json")) << shown_too;
    }
    for (const char* bad : {R"({"meter": {"shown": 0}})", R"({"crosses": {"shown": "no"}})",
                            R"({"fuel": {"shown": null}})"}) {
        const auto refused = games::screens::read_cockpit_layout(bad, "c.json");
        ASSERT_FALSE(refused) << bad;
        EXPECT_NE(refused.error().message.find("'shown' must be true or false"), std::string::npos)
            << refused.error().message;
    }
}

TEST(cockpit_layout, the_hoist_is_read_back_as_written_and_a_wrong_one_is_refused_with_an_example) {
    cockpit_layout made;
    made.hoist = {{12, 60, 20, 30}, "hold", "down"};
    const auto text = games::screens::write_cockpit_layout(made);
    const auto back = games::screens::read_cockpit_layout(text, "layouts/cockpit.json");
    ASSERT_TRUE(back) << back.error().message;
    ASSERT_TRUE(back->hoist);
    EXPECT_EQ(back->hoist->area.x, 12);
    EXPECT_EQ(back->hoist->area.h, 30);
    EXPECT_EQ(back->hoist->room, "hold");
    EXPECT_EQ(back->hoist->entry, "down");
    for (const auto& [key, wrong] : std::vector<std::pair<std::string, nlohmann::json>>{
             {"room", nullptr}, {"room", "The Hold"}, {"room", 3}, {"entry", ""}}) {
        auto doc = nlohmann::json::parse(text);
        if (wrong.is_null())
            doc["hoist"].erase(key);
        else
            doc["hoist"][key] = wrong;
        const auto read = games::screens::read_cockpit_layout(doc.dump(), "layouts/cockpit.json");
        ASSERT_FALSE(read) << key << " " << wrong;
        EXPECT_NE(read.error().message.find("for example"), std::string::npos)
            << read.error().message;
    }
    auto number = nlohmann::json::parse(text);
    number["hoist"] = 3;
    const auto no_object =
        games::screens::read_cockpit_layout(number.dump(), "layouts/cockpit.json");
    ASSERT_FALSE(no_object);
    EXPECT_NE(no_object.error().message.find("hoist: must be an object with the hoist's place"),
              std::string::npos)
        << no_object.error().message;
    auto outside = nlohmann::json::parse(text);
    outside["hoist"]["area"]["x"] = 5000;
    const auto read = games::screens::read_cockpit_layout(outside.dump(), "layouts/cockpit.json");
    ASSERT_FALSE(read);
    EXPECT_NE(read.error().message.find("hoist"), std::string::npos) << read.error().message;
}

TEST(cockpit_layout, a_bar_reads_the_games_variable_it_names) {
    const std::string start = R"({"bars": [{"area": {"x": 0, "y": 0, "w": 10, "h": 5}, "colour": 1,
        "back": 2, "full": 100, "source": )";
    const auto read = games::screens::read_cockpit_layout(
        start + R"("variable", "variable": "story.heat"}]})", "layouts/cockpit.json");
    ASSERT_TRUE(read) << read.error().message;
    const auto again = games::screens::read_cockpit_layout(
        games::screens::write_cockpit_layout(*read), "layouts/cockpit.json");
    ASSERT_TRUE(again) << again.error().message;
    EXPECT_EQ(*again, *read);
    const games::combat::ship_systems systems;
    const auto ship = games::combat::original_ship_model(systems);
    EXPECT_EQ(games::screens::bar_readings(
                  *read, ship, 0, 0, 0, 0,
                  [](std::string_view name) { return name == "story.heat" ? 40 : -1; }),
              std::vector<int>{40});
    EXPECT_EQ(games::screens::bar_readings(*read, ship, 0), std::vector<int>{0});
    EXPECT_FALSE(games::screens::read_cockpit_layout(start + R"("variable"}]})", "cockpit.json"));
    EXPECT_FALSE(games::screens::read_cockpit_layout(
        start + R"("power", "variable": "story.heat"}]})", "cockpit.json"));
}
