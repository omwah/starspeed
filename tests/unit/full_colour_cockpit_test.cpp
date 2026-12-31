// A cockpit whose pictures are in full colour alone: no palette picture beside them, for the
// panel, its dials, a craft's panel and the glows.
#include "content/content.h"
#include "games/common/screens/cockpit_compositor.h"
#include "games/common/screens/cockpit_panel.h"
#include "games/common/screens/cockpit_view.h"
#include "games/wide/screens/cockpit_layout_json.h"
#include "render/indexed_renderer.h"
#include "render/two_plane_renderer.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <gtest/gtest.h>
#include <memory>
#include <vector>

namespace {

using namespace starspeed;
using namespace starspeed::games::screens;
using games::flight::palette_blink;
using games::flight::palette_cycle;

constexpr core::layout_space space{64, 40};
constexpr content::rgb wall{200, 120, 40}, knob{10, 220, 90}, face{90, 30, 250};
constexpr std::uint8_t dark = 40, lit = 41, bar = 42;

/// A picture of `w` by `h` units, `scale` pixels to each, all `colour`.
std::shared_ptr<content::image> plain(int w, int h, const content::rgb& colour, int scale = 1,
                                      std::uint8_t alpha = 255) {
    auto out = std::make_shared<content::image>();
    out->width = w * scale, out->height = h * scale;
    out->format = content::pixel_format::rgba8;
    for (int i = 0; i < out->width * out->height; ++i)
        out->pixels.insert(out->pixels.end(), {colour.r, colour.g, colour.b, alpha});
    return out;
}

void paint(content::image& picture, const cockpit_rect& at, const content::rgb& colour, int scale) {
    for (int y = at.y * scale; y < (at.y + at.h) * scale; ++y)
        for (int x = at.x * scale; x < (at.x + at.w) * scale; ++x) {
            const auto i = static_cast<std::size_t>(y * picture.width + x) * 4;
            picture.pixels[i] = colour.r, picture.pixels[i + 1] = colour.g,
            picture.pixels[i + 2] = colour.b;
        }
}

/// The colours of the numbers: greys, but for the lamps' and those a test looks for.
content::palette colours() {
    content::palette out;
    for (std::size_t i = 0; i < 256; ++i)
        out.colors[i] = {static_cast<std::uint8_t>(i), static_cast<std::uint8_t>(i),
                         static_cast<std::uint8_t>(i)};
    out.colors[dark] = {60, 0, 0};
    out.colors[lit] = {255, 0, 0};
    out.colors[bar] = {0, 0, 255};
    out.colors[100] = wall, out.colors[101] = knob, out.colors[102] = face;
    return out;
}

cockpit_layout layout() {
    cockpit_layout l;
    l.space = space;
    l.window = {8, 2, 48, 16};
    l.meter = {4, 22, 4, 8};
    l.meter_full = 80;
    l.crosses = {10, 22, 20, 10};
    l.slider = {};
    l.slider.x = 34, l.slider.top = 20, l.slider.w = 4, l.slider.h = 4;
    l.slider.cut_x = 10, l.slider.cut_y = 4, l.slider.travel = 10, l.slider.max_y = 36;
    l.fuel_shown = false;
    l.lights.colours = {{dark, bar, lit, 13}};
    l.hull_bar.y = 38;
    l.message.clear = {0, 39, 1, 1};
    return l;
}

/// The cockpit: `wall` all over, with the slider's knob kept in the place of the window.
std::shared_ptr<cockpit_picture> art(int scale = 1) {
    auto out = plain(space.width, space.height, wall, scale);
    paint(*out, {10, 4, 4, 4}, knob, scale);
    return std::make_shared<cockpit_picture>(std::move(out), true);
}

cockpit_panel::assets panel_assets(bool full_display, int scale = 1) {
    cockpit_panel::assets a;
    a.layout = layout();
    a.view = art(scale);
    a.picture = palette_companion(*a.view->image, space, colours(), changing_entries(a.layout),
                                  full_display);
    return a;
}

/// The colour a renderer shows at the unit (`x`, `y`).
content::rgb seen(render::renderer& r, int x, int y) {
    const auto& shown = r.screen_image();
    const int k = r.pixels_per_unit();
    const auto at = static_cast<std::size_t>(y * k * shown.width + x * k);
    if (shown.format == content::pixel_format::rgba8)
        return {shown.pixels[at * 4], shown.pixels[at * 4 + 1], shown.pixels[at * 4 + 2]};
    return r.palette().colors[shown.pixels[at]];
}

void show(cockpit_panel& panel, render::renderer& r, const instrument_readings& readings,
          const cockpit_panel::shown_instead& instead = {}) {
    r.set_palette(0, colours().colors);
    r.clear(0, 0);
    content::image picture;
    picture.width = space.width, picture.height = space.height;
    picture.pixels = panel.compose(readings, instead);
    panel.show(r, picture);
}

} // namespace

TEST(full_colour_cockpit, its_instruments_are_drawn_over_the_picture_with_no_palette_picture) {
    for (const int scale : {1, 2})
        for (const int per_unit : {1, 2}) {
            cockpit_panel panel(panel_assets(true, scale), colours());
            render::two_plane_renderer r(per_unit, space);
            instrument_readings now;
            now.gun_wait = 40, now.missiles = 1, now.speed = cockpit_compositor::speed_range;
            show(panel, r, now);
            EXPECT_EQ(seen(r, 1, 1), wall) << "the picture around the window";
            EXPECT_EQ(seen(r, 20, 8), (content::rgb{0, 0, 0})) << "the window, empty";
            EXPECT_EQ(seen(r, 5, 23), colours().colors[dark]) << "the meter's dark rows";
            EXPECT_EQ(seen(r, 5, 29), wall) << "and the picture in its lit ones";
            EXPECT_EQ(seen(r, 27, 29), colours().colors[lit]) << "the missile carried";
            EXPECT_EQ(seen(r, 23, 29), colours().colors[dark]) << "a place for another";
            EXPECT_EQ(seen(r, 35, 21), knob) << "the slider at full speed";
            EXPECT_EQ(seen(r, 35, 31), wall);
            now.speed = 0;
            show(panel, r, now);
            EXPECT_EQ(seen(r, 35, 21), wall) << "its column is the picture's";
            EXPECT_EQ(seen(r, 35, 31), knob) << "the slider at rest";
        }
}

TEST(full_colour_cockpit, a_display_of_256_colours_shows_it_in_the_nearest_entries) {
    cockpit_panel panel(panel_assets(false), colours());
    render::indexed_renderer r(space);
    instrument_readings now;
    now.speed = cockpit_compositor::speed_range, now.missiles = 1;
    show(panel, r, now);
    EXPECT_EQ(r.get_pixel(0, 1, 1), 100);
    EXPECT_EQ(r.get_pixel(0, 35, 21), 101) << "the slider";
    EXPECT_EQ(r.get_pixel(0, 27, 29), lit);
    EXPECT_EQ(r.get_pixel(0, 20, 8), 0);
}

TEST(full_colour_cockpit, no_entry_whose_colour_changes_is_taken_for_the_picture) {
    auto shown = colours();
    // (The glow's entry is the wall's very colour, and must not flicker with it.)
    shown.colors[26] = wall;
    shown.colors[200] = wall; // (nor one the ships bring their colours for)
    shown.colors[100] = {190, 110, 40};
    const auto l = layout();
    const auto made = palette_companion(*art()->image, space, shown, changing_entries(l), false);
    EXPECT_EQ(made->pixels[0], 100);
}

TEST(full_colour_cockpit, a_dials_frames_in_full_colour_go_over_either_kind_of_picture) {
    for (const bool alone : {true, false}) {
        auto a = panel_assets(true);
        a.layout.dial_count = 1;
        auto& d = a.layout.dials[0];
        d.what = cockpit_dial::kind::gauge;
        d.at = {44, 22};
        d.frame_w = d.frame_h = 6;
        d.needles = 2, d.needle_columns = 2;
        d.needle_cut = {6, 0};
        d.full = 10;
        d.source = bar_source::hull;
        // (The face, then the needle at rest and at full: a clear frame with one column painted.)
        auto sheet = plain(18, 6, face, 1, 0);
        for (int i = 0; i < 6 * 18; ++i)
            if (i % 18 < 6 || i % 18 == 6 || i % 18 == 17)
                sheet->pixels[static_cast<std::size_t>(i) * 4 + 3] = 255;
        paint(*sheet, {6, 0, 12, 6}, knob, 1);
        a.dial_sheets = {sheet};
        if (!alone) {
            auto palette_picture = std::make_shared<content::image>();
            palette_picture->width = space.width, palette_picture->height = space.height;
            palette_picture->pixels.assign(static_cast<std::size_t>(space.width * space.height), 7);
            a.picture = palette_picture;
            a.view.reset();
        }
        cockpit_panel panel(std::move(a), colours());
        for (const bool full : {true, false}) {
            std::unique_ptr<render::renderer> r;
            if (full)
                r = std::make_unique<render::two_plane_renderer>(1, space);
            else
                r = std::make_unique<render::indexed_renderer>(space);
            show(panel, *r, {}, {0, {}, {}, {}});
            EXPECT_EQ(seen(*r, 44, 24), knob) << alone << full;
            EXPECT_EQ(seen(*r, 49, 24), face) << alone << full;
            show(panel, *r, {}, {100, {}, {}, {}});
            EXPECT_EQ(seen(*r, 44, 24), face) << alone << full;
            EXPECT_EQ(seen(*r, 49, 24), knob) << alone << full;
        }
    }
}

TEST(full_colour_cockpit, a_crafts_pieces_rise_on_its_panel_and_dead_systems_bars_go_dark) {
    auto l = layout();
    auto& m = l.missile;
    m.view_h = 18;
    m.show_radar = m.show_speed = m.show_charge = false;
    m.piece_w = m.piece_h = 4, m.piece_base = 36, m.gauges_max_y = 38;
    m.hull = {10, 24, 50};
    auto picture = plain(space.width, space.height, wall);
    paint(*picture, {10, 24, 4, 4}, knob, 1);
    const auto full = std::make_shared<cockpit_picture>(picture, true);
    const auto entries = palette_companion(*picture, space, colours(), {}, true);
    cockpit_view view(full, entries, {0, 0, space.width, m.view_h}, {});
    cockpit_compositor compositor(l);
    render::two_plane_renderer r(1, space);
    r.set_palette(0, colours().colors);
    r.clear(0, 0);
    view.begin();
    compositor.start_missile_panel(entries->pixels, false, nullptr, view.alone());
    const std::array<cockpit_compositor::dark_place, 1> dead{{{20, 24, 4, 4}}};
    compositor.missile_gauges(*entries, dead, {.hull_rise = 8}, nullptr, &view);
    compositor.show(r, &view);
    EXPECT_EQ(seen(r, 51, 29), knob);
    EXPECT_EQ(seen(r, 51, 37), wall);
    EXPECT_LT(seen(r, 21, 25).r, wall.r / 2) << "a bar gone dark";
    EXPECT_EQ(seen(r, 30, 25), wall);
    EXPECT_EQ(seen(r, 30, 4), (content::rgb{0, 0, 0})) << "the view";
}

TEST(full_colour_cockpit, a_glow_is_as_strong_as_its_light_and_comes_and_goes) {
    auto a = panel_assets(true);
    a.layout.glows = {{.picture = "spot", .at = {2, 34, 0, 0}, .light = cockpit_glow::kind::pulse},
                      {.picture = "run", .at = {50, 34, 3, 3}, .step = 2}};
    a.glow_pictures = {plain(3, 3, {255, 255, 255}), plain(1, 1, {255, 255, 255})};
    a.glow_shades = {0, 0, 0, 0, 0, 0};
    cockpit_panel panel(std::move(a), colours());
    render::two_plane_renderer r(1, space);
    std::vector<int> pulse, run;
    for (int i = 0; i < 12; ++i) {
        panel.tick();
        panel.frame();
        show(panel, r, {});
        pulse.push_back(seen(r, 3, 35).b), run.push_back(seen(r, 51, 35).b);
        EXPECT_EQ(seen(r, 10, 35), wall);
    }
    for (const auto& levels : {pulse, run}) {
        EXPECT_EQ(std::ranges::max(levels), 255);
        EXPECT_LT(std::ranges::min(levels), 100);
    }
}

TEST(full_colour_cockpit, a_glow_on_256_colours_is_under_the_instruments_and_in_no_changing_entry) {
    auto a = panel_assets(false);
    // (Over the wall and over a missile's cross, in the very colour of an entry that blinks.)
    const content::rgb spot{1, 200, 1};
    auto shown = colours();
    shown.colors[13] = spot, shown.colors[103] = {1, 190, 1};
    a.layout.blink = {13, 16, 17, 18};
    a.layout.glows = {{.picture = "spot", .at = {26, 28, 8, 4}, .light = cockpit_glow::kind::run}};
    a.glow_pictures = {plain(8, 4, spot)};
    a.glow_shades = {0, 0, 0, 0, 0, 0};
    cockpit_panel panel(std::move(a), shown);
    render::indexed_renderer r(space);
    instrument_readings now;
    now.missiles = 1;
    bool seen_lit = false, seen_dark = false;
    for (int i = 0; i < 12; ++i) {
        panel.tick();
        panel.frame();
        r.set_palette(0, shown.colors);
        r.clear(0, 0);
        content::image picture;
        picture.width = space.width, picture.height = space.height;
        picture.pixels = panel.compose(now);
        panel.show(r, picture);
        const int at = r.get_pixel(0, 31, 30);
        seen_lit |= at == 103, seen_dark |= at == 100;
        EXPECT_TRUE(at == 103 || at == 100) << at;
        EXPECT_EQ(r.get_pixel(0, 27, 29), lit) << "the missile carried";
    }
    EXPECT_TRUE(seen_lit && seen_dark);
}

TEST(full_colour_cockpit, a_page_may_use_the_entries_that_a_fights_ships_change) {
    auto shown = colours();
    shown.colors[200] = {255, 0, 255}, shown.colors[250] = {0, 255, 255};
    const auto ship = plain(2, 2, {255, 0, 255}), toolkit = plain(2, 2, {0, 255, 255});
    EXPECT_EQ(entries_nearest(*ship, shown, {}).pixels[0], 200);
    EXPECT_LT(entries_nearest(*ship, shown, changing_entries(layout())).pixels[0], 192);
    EXPECT_LT(entries_nearest(*toolkit, shown, {}).pixels[0], 240);
}

TEST(full_colour_cockpit, glows_are_read_and_a_wrong_one_is_told) {
    const auto read = read_cockpit_layout(
        R"({"glows": [{"picture": "spot", "at": [4, 5], "size": [6, 7], "light": "amber"},
                      {"picture": "run", "at": [8, 9], "step": 3}]})",
        "layouts/cockpit.json");
    ASSERT_TRUE(read) << read.error().message;
    ASSERT_EQ(read->glows.size(), 2u);
    EXPECT_EQ(read->glows[0], (cockpit_glow{"spot", {4, 5, 6, 7}, cockpit_glow::kind::amber, 0}));
    EXPECT_EQ(read->glows[1], (cockpit_glow{"run", {8, 9, 0, 0}, cockpit_glow::kind::run, 3}));
    const auto again = read_cockpit_layout(write_cockpit_layout(*read), "again");
    ASSERT_TRUE(again) << again.error().message;
    EXPECT_EQ(again->glows, read->glows);
    for (const char* wrong :
         {R"({"glows": {}})", R"({"glows": [{"at": [1, 1]}]})", R"({"glows": [{"picture": "a"}]})",
          R"({"glows": [{"picture": "a", "at": [1, 1], "light": "red"}]})",
          R"({"glows": [{"picture": "a", "at": [1, 1], "step": 5}]})",
          R"({"glows": [{"picture": "a", "at": [319, 1], "size": [2, 1]}]})"})
        EXPECT_FALSE(read_cockpit_layout(wrong, "layouts/cockpit.json")) << wrong;
}
