// The star chart laid out by its layout record: read from a pack's `layouts/chart.json`, every
// element drawn where the record puts it, and the chart at 1280 by 720.
#include "games/common/campaign/campaign.h"
#include "games/common/sequence/front_json.h"
#include "games/common/ui/colour_places.h"
#include "games/wide/pack/pack_game.h"
#include "games/wide/screens/cockpit_layout_json.h"
#include "games/wide/supply/chart_layout_json.h"
#include "render/indexed_renderer.h"
#include "render/two_plane_renderer.h"
#include "temp_root.h"
#include "unit/chart_rig.h"
#include "vfs/vfs.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <functional>
#include <gtest/gtest.h>
#include <map>
#include <memory>
#include <nlohmann/json.hpp>
#include <optional>
#include <set>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

using namespace starspeed;
using namespace starspeed::games;
using screens::chart_layout;

namespace {

// ------------------------------------------------------------------ a renderer that notes its
// calls

/// One call made of the renderer, with the places it was given.
struct call {
    std::string kind;        ///< clear, palette, plot, line, fill, sprite, text
    int vx = 0, vy = 0;      ///< the view's origin
    std::array<int, 4> at{}; ///< x, y (and x1, y1 of a line, or the size of a rect or sprite)
    int colour = 0;
    std::string text;
    friend bool operator==(const call&, const call&) = default;
};

std::ostream& operator<<(std::ostream& out, const call& c) {
    return out << c.kind << " view " << c.vx << "," << c.vy << " at " << c.at[0] << "," << c.at[1]
               << "," << c.at[2] << "," << c.at[3] << " colour " << c.colour << " '" << c.text
               << "'";
}

/// An indexed renderer that notes each call made of it.
class recording_renderer final : public render::renderer {
public:
    explicit recording_renderer(const core::layout_space& space) : below_(space) {}
    std::vector<call> calls;

    void begin_frame(const core::layout_space& space) override { below_.begin_frame(space); }
    render::page_id create_page() override { return below_.create_page(); }
    void destroy_page(render::page_id page) override { below_.destroy_page(page); }
    void clear(render::page_id page, const render::ink& color) override {
        calls.push_back({"clear", 0, 0, {}, color.entry(), {}});
        below_.clear(page, color);
    }
    void show(render::page_id page) override { below_.show(page); }
    void swap_with_screen(render::page_id page) override { below_.swap_with_screen(page); }
    void set_palette(int first, std::span<const content::rgb> colors) override {
        calls.push_back({"palette", 0, 0, {first, static_cast<int>(colors.size()), 0, 0}, 0, {}});
        below_.set_palette(first, colors);
    }
    const content::palette& palette() const override { return below_.palette(); }
    render::color_index get_pixel(render::page_id page, int x, int y) const override {
        return below_.get_pixel(page, x, y);
    }
    void plot(const render::view& v, const render::pen& p, int x, int y) override {
        calls.push_back({"plot", v.origin_x, v.origin_y, {x, y, 0, 0}, p.color.entry(), {}});
        below_.plot(v, p, x, y);
    }
    void line(const render::view& v, const render::pen& p, int x0, int y0, int x1,
              int y1) override {
        calls.push_back({"line", v.origin_x, v.origin_y, {x0, y0, x1, y1}, p.color.entry(), {}});
        below_.line(v, p, x0, y0, x1, y1);
    }
    void fill_spans(const render::view& v, const render::ink& color, int y0, int y1,
                    std::span<const std::uint16_t> left,
                    std::span<const std::uint16_t> right) override {
        below_.fill_spans(v, color, y0, y1, left, right);
    }
    void fill_rect(const render::view& v, const render::pen& p, const render::rect& r) override {
        calls.push_back(
            {"fill", v.origin_x, v.origin_y, {r.x, r.y, r.w, r.h}, p.color.entry(), {}});
        below_.fill_rect(v, p, r);
    }
    void replace_color(const render::view& v, const render::rect& r, const render::ink& from,
                       const render::ink& to) override {
        below_.replace_color(v, r, from, to);
    }
    void copy_rect(const render::view& src, int sx, int sy, int w, int h, const render::view& dst,
                   int dx, int dy) override {
        below_.copy_rect(src, sx, sy, w, h, dst, dx, dy);
    }
    std::optional<render::rect> draw_sprite(const render::view& v, int x, int y,
                                            const content::image& sprite) override {
        calls.push_back(
            {"sprite", v.origin_x, v.origin_y, {x, y, sprite.width, sprite.height}, 0, {}});
        return below_.draw_sprite(v, x, y, sprite);
    }
    std::optional<render::rect> draw_sprite_scaled(const render::view& v, int x, int y, int w,
                                                   int h, const content::image& sprite) override {
        return below_.draw_sprite_scaled(v, x, y, w, h, sprite);
    }
    int draw_text(const render::view& v, const content::font& font, render::text_style& style,
                  int x, int y, std::string_view text, unsigned clipping) override {
        calls.push_back(
            {"text", v.origin_x, v.origin_y, {x, y, 0, 0}, style.fg.entry(), std::string(text)});
        return below_.draw_text(v, font, style, x, y, text, clipping);
    }
    int text_width(const content::font& font, std::string_view text) const override {
        return below_.text_width(font, text);
    }
    content::image snapshot() override { return below_.snapshot(); }
    const content::image& screen_image() override { return below_.screen_image(); }

private:
    render::indexed_renderer below_;
};

/// The calls `draw` makes of a recording renderer of the chart's space.
std::vector<call> record(screens::starmap_screen& map, const content::font& font) {
    recording_renderer r(map.layout());
    r.begin_frame(map.layout());
    const input::bindings keys;
    input::input_state in(keys);
    const ui::theme colours;
    ui::screen_context ctx{r, in, font, colours};
    ctx.layout = map.layout();
    map.draw(ctx);
    return std::move(r.calls);
}

// ------------------------------------------------------------------ the moved layout

/// The original's layout with every element moved by an offset of its own (none a multiple of
/// another), every size, step and colour changed, in a space of another size.
chart_layout moved_layout() {
    chart_layout l = screens::original_chart_layout();
    l.space = {400, 260, core::layout_space::pixel_shape::tall};
    l.cockpit = {13, 7};
    l.view.x += 17, l.view.y += 11;
    l.centre.x += 3, l.centre.y -= 5;
    l.bar.x += 23, l.bar.y += 37, l.bar_width += 10, l.bar_colour = 0x12;
    l.fuel_required = {{0x26 + 9, 0x62 + 41}, 0x33};
    l.fuel_onboard = {{0xDB + 19, 0x62 + 29}, 0x34};
    l.clear_colour = 0x0B;
    l.course_colour = 0x91, l.track_colour = 0x17, l.ship_box = 0x22, l.start_box = 0x27,
    l.chosen_box = 0x24;
    l.box_half = 3;
    auto& b = l.below;
    b.at.x += 31, b.at.y += 47;
    b.middle += 3, b.row_y += 2, b.star_gap += 4, b.planet_offset += 5, b.planet_step += 1,
        b.span += 2, b.span_step += 1;
    auto& i = l.information;
    i.clear_colour = 0x0C, i.colour = 0x9D, i.shadow_colour = 0x83;
    i.shadow = {2, 3};
    i.picture.x += 7, i.picture.y += 13;
    auto shift = [](chart_layout::point& p, int dx, int dy) { p.x += dx, p.y += dy; };
    shift(i.star_kind.label, 5, 51);
    shift(i.star_kind.value, 6, 53);
    shift(i.base, 8, 57);
    shift(i.planet_kind.label, 10, 59);
    shift(i.planet_kind.value, 11, 61);
    shift(i.temperature.label, 12, 67);
    shift(i.temperature.value, 14, 71);
    shift(i.atmosphere.label, 15, 73);
    shift(i.atmosphere.value, 16, 79);
    shift(i.deposit.label, 18, 83);
    shift(i.deposit.value, 20, 89);
    auto& p = l.plain;
    shift(p.title, 5, 3);
    shift(p.list, 7, 9);
    shift(p.help, 9, 41);
    p.list_bottom = 230, p.list_step = 11;
    p.title_words = "CHART", p.help_words = "HELP", p.chosen_mark = "* ", p.other_mark = "- ";
    l.key_turn += 333, l.key_zoom += 7, l.pointer_turn += 4, l.body_motion += 21;
    return l;
}

/// The place a sphere of the below piece has its middle, as the layout says, for a system whose
/// last planet is `last`: the star (`planet` -1) or a planet.
chart_layout::point sphere_at(const chart_layout& l, int last, int planet) {
    const auto& b = l.below;
    const int span = last * b.span_step + b.span;
    if (planet < 0)
        return {b.middle - span - b.star_gap, b.row_y};
    return {b.middle - span + planet * b.planet_step + b.planet_offset, b.row_y};
}

/// What the call of the original layout `o` becomes with the moved layout `m`, by the element it
/// draws. `walk` keeps what the calls so far have said (which say of the information page, which
/// line of a box).
struct translator {
    const chart_layout& o;
    const chart_layout& m;
    bool star_page = true;
    int last_planet = 9;
    std::map<int, int>
        planet_of_colour; ///< the first shade of a planet's look -> its place in the row
    bool informing = false;
    int says = 0, sprites = 0, lines = 0, box_line = 0, lines_in_frame = 0;
    chart_layout::point box_middle;

    static chart_layout::point plus(chart_layout::point a, chart_layout::point b) {
        return {a.x + b.x, a.y + b.y};
    }
    static chart_layout::point minus(chart_layout::point a, chart_layout::point b) {
        return {a.x - b.x, a.y - b.y};
    }

    std::optional<call> operator()(call c) {
        if (c.kind == "clear") {
            c.colour = c.colour == o.clear_colour ? m.clear_colour : c.colour;
        } else if (c.kind == "sprite") {
            const auto shift = ++sprites == 1 ? minus(m.cockpit, o.cockpit)
                                              : minus(m.information.picture, o.information.picture);
            c.at[0] += shift.x, c.at[1] += shift.y;
        } else if (c.kind == "fill") {
            informing = true;
            c.at = {m.view.x, m.view.y, m.view.width, m.view.height};
            c.colour = m.information.clear_colour;
        } else if (c.kind == "text" && informing) {
            const auto& oi = o.information;
            const auto& mi = m.information;
            const std::vector<std::pair<chart_layout::point, chart_layout::point>> star{
                {oi.star_kind.label, mi.star_kind.label},
                {oi.star_kind.value, mi.star_kind.value},
                {oi.base, mi.base}};
            const std::vector<std::pair<chart_layout::point, chart_layout::point>> planet{
                {oi.planet_kind.label, mi.planet_kind.label},
                {oi.planet_kind.value, mi.planet_kind.value},
                {oi.temperature.label, mi.temperature.label},
                {oi.temperature.value, mi.temperature.value},
                {oi.atmosphere.label, mi.atmosphere.label},
                {oi.atmosphere.value, mi.atmosphere.value},
                {oi.deposit.label, mi.deposit.label},
                {oi.deposit.value, mi.deposit.value}};
            const auto& places = star_page ? star : planet;
            const auto which = static_cast<std::size_t>(says / 2);
            const bool shadow = says % 2 == 0;
            ++says;
            if (which >= places.size())
                return std::nullopt;
            EXPECT_EQ((chart_layout::point{c.at[0], c.at[1]}),
                      shadow ? plus(places[which].first, oi.shadow) : places[which].first)
                << "say " << which;
            const auto to = shadow ? plus(places[which].second, mi.shadow) : places[which].second;
            c.at[0] = to.x, c.at[1] = to.y;
            c.colour = shadow ? mi.shadow_colour : mi.colour;
        } else if (c.kind == "text") {
            if (c.text.rfind("FUEL REQUIRED ", 0) == 0) {
                c.at[0] += m.fuel_required.at.x - o.fuel_required.at.x,
                    c.at[1] += m.fuel_required.at.y - o.fuel_required.at.y;
                c.colour = m.fuel_required.colour;
            } else if (c.text.rfind("ONBOARD ", 0) == 0) {
                c.at[0] += m.fuel_onboard.at.x - o.fuel_onboard.at.x,
                    c.at[1] += m.fuel_onboard.at.y - o.fuel_onboard.at.y;
                c.colour = m.fuel_onboard.colour;
            } else { // the bar: centred in it
                c.at[0] += m.bar.x - o.bar.x + (m.bar_width - o.bar_width) / 2,
                    c.at[1] += m.bar.y - o.bar.y;
                c.colour = m.bar_colour;
            }
        } else if (c.kind == "line") {
            informing = false;
            EXPECT_EQ(c.vx, o.view.x);
            c.vx = m.view.x, c.vy = m.view.y;
            const auto dc = minus(m.centre, o.centre);
            const int at = lines++;
            if (lines_in_frame == 14 && at < 2) { // the course, then the way come
                c.colour = at == 0 ? m.course_colour : m.track_colour;
                c.at = {c.at[0] + dc.x, c.at[1] + dc.y, c.at[2] + dc.x, c.at[3] + dc.y};
            } else { // a box's sides, the first from its bottom left
                if (box_line % 4 == 0)
                    box_middle = {c.at[0] + o.box_half, c.at[1] - o.box_half};
                const int box = box_line++ / 4;
                c.colour = box == 0 ? m.ship_box : box == 1 ? m.start_box : m.chosen_box;
                for (int k = 0; k < 4; k += 2) {
                    const int sx = c.at[static_cast<std::size_t>(k)] - box_middle.x,
                              sy = c.at[static_cast<std::size_t>(k + 1)] - box_middle.y;
                    EXPECT_EQ(std::abs(sx), o.box_half);
                    c.at[static_cast<std::size_t>(k)] =
                        box_middle.x + dc.x + sx / o.box_half * m.box_half;
                    c.at[static_cast<std::size_t>(k + 1)] =
                        box_middle.y + dc.y + sy / o.box_half * m.box_half;
                }
            }
        } else if (c.kind == "plot") {
            informing = false;
            if (c.vx == o.view.x && c.vy == o.view.y)
                return std::nullopt; // (a star of the cluster: compared on its own)
            EXPECT_EQ(c.vx, o.below.at.x);
            c.vx = m.below.at.x, c.vy = m.below.at.y;
            const int planet =
                c.colour >= o.below.star_colours ? -1 : planet_of_colour.at(c.colour & 0xE0);
            const auto shift =
                minus(sphere_at(m, last_planet, planet), sphere_at(o, last_planet, planet));
            c.at[0] += shift.x, c.at[1] += shift.y;
        }
        return c;
    }
};

/// The stars of the cluster as plotted (relative to the view's middle), those that would show in
/// both views.
std::set<std::pair<int, int>> cluster_points(const std::vector<call>& calls, const chart_layout& l,
                                             const chart_layout& a, const chart_layout& b) {
    std::set<std::pair<int, int>> out;
    for (const auto& c : calls) {
        if (c.kind != "plot" || c.vx != l.view.x || c.vy != l.view.y)
            continue;
        const int x = c.at[0] - l.centre.x, y = c.at[1] - l.centre.y;
        const bool in_both = x >= -std::min(a.centre.x, b.centre.x) &&
                             y >= -std::min(a.centre.y, b.centre.y) &&
                             x < std::min(a.view.width - a.centre.x, b.view.width - b.centre.x) &&
                             y < std::min(a.view.height - a.centre.y, b.view.height - b.centre.y);
        if (in_both)
            out.insert({x, y});
    }
    return out;
}

/// Two charts of the rig, one laid out as the original and one by `moved`, driven alike.
struct two_charts {
    test::chart_rig rig[2];
    session s[2]{session(test::chart_font(), ui::default_bindings()),
                 session(test::chart_font(), ui::default_bindings())};
    screens::starmap_screen* map[2]{};
    explicit two_charts(const chart_layout& moved, bool plain = false) {
        for (int i = 0; i < 2; ++i) {
            auto chart = rig[i].chart(i == 0 ? screens::original_chart_layout() : moved, plain);
            map[i] = chart.get();
            s[i].screens().push(std::move(chart));
        }
    }
    void ticks(int n) {
        for (int k = 0; k < n; ++k)
            for (auto& one : s)
                one.tick();
    }
    void tap(const std::string& code) {
        for (auto& one : s)
            one.tap(code);
    }
};

/// The calls of the two charts as they are now, and the check that each of the moved chart's is
/// the original's moved as its element is.
void expect_moved(two_charts& t, const chart_layout& moved, bool star_page, bool view,
                  const char* what) {
    const auto& o = screens::original_chart_layout();
    const auto font = test::chart_font();
    const auto a = record(*t.map[0], font);
    const auto b = record(*t.map[1], font);
    translator move{
        .o = o, .m = moved, .star_page = star_page, .planet_of_colour = {}, .box_middle = {}};
    // The rig's home system: planets 1, 2, 3, 5 and 10 of classes 0, 1, 2, 3 and past the list.
    move.planet_of_colour = {{0xA0, 0}, {0xC0, 1}, {0x40, 2}, {0x80, 2}, {0x60, 4}, {0x20, 9}};
    move.lines_in_frame =
        static_cast<int>(std::ranges::count_if(a, [](const call& c) { return c.kind == "line"; }));
    std::vector<call> expected;
    for (const auto& c : a)
        if (auto e = move(c))
            expected.push_back(*e);
    std::vector<call> got;
    for (const auto& c : b)
        if (!(c.kind == "plot" && c.vx == moved.view.x && c.vy == moved.view.y))
            got.push_back(c);
    ASSERT_EQ(got.size(), expected.size()) << what;
    for (std::size_t k = 0; k < got.size(); ++k)
        ASSERT_EQ(got[k], expected[k]) << what << ", call " << k;
    EXPECT_EQ(cluster_points(a, o, o, moved), cluster_points(b, moved, o, moved)) << what;
    EXPECT_EQ(cluster_points(a, o, o, moved).empty(), !view) << what;
}

} // namespace

// ------------------------------------------------------------------ every element at its new place

TEST(chart_layout, every_element_is_drawn_where_a_moved_layout_puts_it) {
    const auto moved = moved_layout();
    two_charts t(moved);
    EXPECT_EQ(t.map[1]->layout(), moved.space);
    expect_moved(t, moved, true, false, "the wait for the data");
    t.ticks(80);
    expect_moved(t, moved, true, true, "the view");
    // The ship on the way from the home system (still chosen): the course and the way come are
    // drawn too.
    for (auto& r : t.rig)
        r.ship = {40, 30, 12};
    t.ticks(4);
    expect_moved(t, moved, true, true, "the course");
    t.tap("key:s"); // a refusal in the bar
    t.ticks(2);
    expect_moved(t, moved, true, true, "a refusal");
    t.tap("key:i");
    t.ticks(2);
    ASSERT_TRUE(t.map[1]->informing());
    expect_moved(t, moved, true, false, "the star's information");
    for (int body = 0; body < 3; ++body) {
        t.tap("key:.");
        t.ticks(2);
        ASSERT_EQ(t.map[0]->body(), t.map[1]->body());
        expect_moved(t, moved, false, false, "a planet's information");
    }
}

TEST(chart_layout, the_plain_chart_is_drawn_where_a_moved_layout_puts_it) {
    const auto moved = moved_layout();
    test::chart_rig rig;
    auto map = rig.chart(moved, true);
    const auto font = test::chart_font();
    const auto calls = record(*map, font);
    std::vector<call> texts;
    std::ranges::copy_if(calls, std::back_inserter(texts),
                         [](const call& c) { return c.kind == "text"; });
    ASSERT_EQ(texts.size(), rig.systems.size() + 2);
    EXPECT_EQ(texts.front().text, "CHART");
    EXPECT_EQ(texts.front().at[0], moved.plain.title.x);
    EXPECT_EQ(texts.front().at[1], moved.plain.title.y);
    for (std::size_t k = 1; k + 1 < texts.size(); ++k) {
        EXPECT_EQ(texts[k].at[0], moved.plain.list.x);
        EXPECT_EQ(texts[k].at[1],
                  moved.plain.list.y + static_cast<int>(k - 1) * moved.plain.list_step);
        EXPECT_EQ(texts[k].text.substr(0, 2), k == 1 ? "* " : "- ");
    }
    EXPECT_EQ(texts.back().text, "HELP");
    EXPECT_EQ(texts.back().at[0], moved.plain.help.x);
    EXPECT_EQ(texts.back().at[1], moved.plain.help.y);
    // The list stops above its bottom.
    auto shorter = moved;
    shorter.plain.list_bottom = moved.plain.list.y + 2 * moved.plain.list_step;
    auto cut = rig.chart(shorter, true);
    const auto cut_calls = record(*cut, font);
    EXPECT_EQ(std::ranges::count_if(cut_calls, [](const call& c) { return c.kind == "text"; }), 4);
}

TEST(chart_layout, the_keys_and_the_pointer_turn_the_view_by_the_layouts_steps) {
    const auto& o = screens::original_chart_layout();
    // (In the original's space, where a unit the pointer moves is a unit of steering.)
    auto moved = o;
    moved.key_turn += 333, moved.key_zoom += 7, moved.pointer_turn += 4, moved.body_motion += 21;
    two_charts t(moved);
    t.ticks(75);
    // How the view turned (yaw, pitch, zoom) and how many times round the loop it went, while
    // `act`.
    auto turned = [&](int i, const std::function<void()>& act) {
        const auto before = t.map[i]->camera();
        const int loops = t.map[i]->loops();
        act();
        const auto after = t.map[i]->camera();
        return std::array<int, 4>{static_cast<std::uint16_t>(after.yaw - before.yaw),
                                  static_cast<std::uint16_t>(after.pitch - before.pitch),
                                  after.zoom - before.zoom, t.map[i]->loops() - loops};
    };
    // A key held for seven ticks (two times round the loop), and seven more for it to be let go.
    auto held = [&](int i, const char* key) {
        test::hold(t.s[i], key, 7);
        for (int k = 0; k < 7; ++k)
            t.s[i].tick();
    };
    std::array<std::array<int, 4>, 2> by_key{}, by_zoom{}, by_pointer{};
    for (int i = 0; i < 2; ++i) {
        by_key[static_cast<std::size_t>(i)] = turned(i, [&] { held(i, "key:left"); });
        by_zoom[static_cast<std::size_t>(i)] = turned(i, [&] { held(i, "key:z"); });
        test::point(t.s[i], 100, 100);
        t.s[i].tick();
        t.s[i].tick();
        t.s[i].tick();
        t.s[i].tick();
        by_pointer[static_cast<std::size_t>(i)] = turned(i, [&] {
            test::point(t.s[i], 110, 103);
            for (int k = 0; k < 7; ++k)
                t.s[i].tick();
        });
    }
    // The spin is the same in both; each time round with the key held turns by the layout's step.
    const int spin = by_key[0][3] * 300;
    ASSERT_EQ(by_key[0][3], by_key[1][3]);
    const int turns = static_cast<std::uint16_t>(spin - by_key[0][0]) / o.key_turn;
    EXPECT_GE(turns, 2);
    EXPECT_EQ(static_cast<std::uint16_t>(spin - by_key[0][0]), turns * o.key_turn);
    EXPECT_EQ(static_cast<std::uint16_t>(spin - by_key[1][0]), turns * moved.key_turn);
    const int zooms = by_zoom[0][2] / o.key_zoom;
    EXPECT_GE(zooms, 2);
    EXPECT_EQ(by_zoom[0][2], zooms * o.key_zoom);
    EXPECT_EQ(by_zoom[1][2], zooms * moved.key_zoom);
    EXPECT_EQ(static_cast<std::uint16_t>(by_pointer[1][0] - by_pointer[0][0]),
              10 * (moved.pointer_turn - o.pointer_turn));
    EXPECT_EQ(by_pointer[1][1] - by_pointer[0][1], 3 * (moved.pointer_turn - o.pointer_turn));
    // On the information page, a movement past the original's least, short of the moved one, steps
    // only the original's.
    t.tap("key:i");
    t.ticks(2);
    for (int i = 0; i < 2; ++i) {
        test::point(t.s[i], 10, 100);
        t.s[i].tick();
        t.s[i].tick();
        t.s[i].tick();
        t.s[i].tick();
    }
    ASSERT_EQ(t.map[0]->body(), 0);
    for (int i = 0; i < 2; ++i) {
        test::point(t.s[i], 10 + o.body_motion + 5, 100);
        for (int k = 0; k < 4; ++k)
            t.s[i].tick();
    }
    EXPECT_NE(t.map[0]->body(), 0);
    EXPECT_EQ(t.map[1]->body(), 0);
}

// ------------------------------------------------------------------ the record read from a file

namespace {

std::string read_text(const std::string& path) {
    std::ifstream in(path);
    return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

const std::string source_dir = STARSPEED_SOURCE_DIR;

/// The original's layout with every place moved by (dx, dy), in a space of 1280 by 720.
chart_layout shifted_original(int dx, int dy) {
    auto l = screens::original_chart_layout();
    l.space = {1280, 720, core::layout_space::pixel_shape::square};
    auto shift = [&](chart_layout::point& p) { p.x += dx, p.y += dy; };
    for (auto* p :
         {&l.cockpit, &l.bar, &l.fuel_required.at, &l.fuel_onboard.at, &l.information.picture,
          &l.information.star_kind.label, &l.information.star_kind.value, &l.information.base,
          &l.information.planet_kind.label, &l.information.planet_kind.value,
          &l.information.temperature.label, &l.information.temperature.value,
          &l.information.atmosphere.label, &l.information.atmosphere.value,
          &l.information.deposit.label, &l.information.deposit.value, &l.plain.title, &l.plain.list,
          &l.plain.help})
        shift(*p);
    l.view.x += dx, l.view.y += dy;
    l.below.at.x += dx, l.below.at.y += dy;
    l.plain.list_bottom += dy;
    return l;
}

chart_layout the_1280_layout() {
    auto read = supply::read_chart_layout(
        read_text(source_dir + "/tests/fixtures/layouts/chart_1280.json"), "layouts/chart.json");
    EXPECT_TRUE(read) << read.error().message;
    return read ? *read : chart_layout{};
}

} // namespace

TEST(chart_layout, a_file_gives_every_field_and_keeps_the_originals_where_it_says_nothing) {
    EXPECT_EQ(the_1280_layout(), shifted_original(480, 260));
    auto empty = supply::read_chart_layout("{}", "layouts/chart.json");
    ASSERT_TRUE(empty) << empty.error().message;
    EXPECT_EQ(*empty, screens::original_chart_layout());
    auto some = supply::read_chart_layout(
        R"({"marks": {"course": 9}, "steps": {"pointer_turn": 30}})", "x.json");
    ASSERT_TRUE(some) << some.error().message;
    auto expected = screens::original_chart_layout();
    expected.course_colour = 9, expected.pointer_turn = 30;
    EXPECT_EQ(*some, expected);
}

TEST(chart_layout, a_maps_pointer_is_read_with_its_defaults_and_refused_when_out_of_range) {
    auto read = supply::read_chart_layout(
        R"({"map": {"picture": "table", "pointer": {"colour": 9, "reach": 40}}})", "x.json");
    ASSERT_TRUE(read) << read.error().message;
    ASSERT_TRUE(read->map && read->map->pointer);
    EXPECT_EQ(read->map->pointer->colour, 9);
    EXPECT_EQ(read->map->pointer->reach, 40);
    EXPECT_EQ(read->map->pointer->size, 12) << "a size left out is the default";
    read = supply::read_chart_layout(R"({"map": {"picture": "table", "pointer": {}}})", "x.json");
    ASSERT_TRUE(read) << read.error().message;
    EXPECT_FALSE(read->map->pointer->colour) << "a colour left out is the screen's own";
    read = supply::read_chart_layout(R"({"map": {"picture": "table"}})", "x.json");
    ASSERT_TRUE(read);
    EXPECT_FALSE(read->map->pointer) << "no pointer key, no roaming pointer";
    for (const char* bad :
         {R"({"reach": 0})", R"({"size": 5000})", R"({"colour": 300})", R"({"speed": 1})"}) {
        const auto refused = supply::read_chart_layout(
            std::string(R"({"map": {"picture": "table", "pointer": )") + bad + "}}", "x.json");
        EXPECT_FALSE(refused) << bad;
    }
}

TEST(chart_layout, a_maps_dim_picture_is_read_with_its_reach_and_refused_when_wrong) {
    auto read = supply::read_chart_layout(
        R"({"map": {"picture": "table", "dim": {"picture": "table_dim", "reach": 30}}})", "x.json");
    ASSERT_TRUE(read) << read.error().message;
    ASSERT_TRUE(read->map && read->map->dim);
    EXPECT_EQ(read->map->dim->picture, "table_dim");
    EXPECT_EQ(read->map->dim->reach, 30);
    read = supply::read_chart_layout(R"({"map": {"picture": "table", "dim": {"picture": "d"}}})",
                                     "x.json");
    ASSERT_TRUE(read) << read.error().message;
    EXPECT_EQ(read->map->dim->reach, 64) << "a reach left out is the default";
    read = supply::read_chart_layout(R"({"map": {"picture": "table"}})", "x.json");
    ASSERT_TRUE(read);
    EXPECT_FALSE(read->map->dim) << "no dim key, no dim";
    for (const char* bad : {R"({})", R"({"picture": "a/b"})", R"({"picture": "d", "reach": 0})",
                            R"({"picture": "d", "reach": 5000})", R"({"picture": "d", "x": 1})"}) {
        const auto refused = supply::read_chart_layout(
            std::string(R"({"map": {"picture": "table", "dim": )") + bad + "}}", "x.json");
        EXPECT_FALSE(refused) << bad;
    }
}

TEST(chart_layout, a_maps_tide_is_read_with_its_defaults_and_refused_when_out_of_range) {
    auto read = supply::read_chart_layout(
        R"({"map": {"picture": "table", "tide": {"colour": 9, "spacing": 12, "picture": "water"}}})",
        "x.json");
    ASSERT_TRUE(read) << read.error().message;
    ASSERT_TRUE(read->map && read->map->tide);
    EXPECT_EQ(read->map->tide->colour, 9);
    EXPECT_EQ(read->map->tide->spacing, 12);
    EXPECT_EQ(read->map->tide->picture, "water");
    read = supply::read_chart_layout(R"({"map": {"picture": "table", "tide": {"colour": 4}}})",
                                     "x.json");
    ASSERT_TRUE(read) << read.error().message;
    EXPECT_EQ(read->map->tide->spacing, 8) << "a spacing left out is the default";
    EXPECT_TRUE(read->map->tide->picture.empty()) << "lines, not a picture";
    read = supply::read_chart_layout(R"({"map": {"picture": "table"}})", "x.json");
    ASSERT_TRUE(read);
    EXPECT_FALSE(read->map->tide) << "no tide key, no tide";
    for (const char* bad : {R"({"colour": 300})", R"({"colour": 1, "spacing": 1})",
                            R"({"colour": 1, "spacing": 300})", R"({"colour": 1, "depth": 3})",
                            R"({"colour": 1, "picture": "a/b"})", R"({})"}) {
        const auto refused = supply::read_chart_layout(
            std::string(R"({"map": {"picture": "table", "tide": )") + bad + "}}", "x.json");
        EXPECT_FALSE(refused) << bad;
    }
}

TEST(chart_layout, a_maps_dial_is_read_with_its_defaults_and_refused_when_wrong) {
    auto read = supply::read_chart_layout(
        R"({"space": [1920, 1080], "map": {"picture": "table", "dial": {"x": 1556, "y": 744, "sheet": "needles",
            "frame": [160, 150], "frames": 41, "columns": 8, "source": "ebb_days", "full": 40}}})",
        "x.json");
    ASSERT_TRUE(read) << read.error().message;
    ASSERT_TRUE(read->map && read->map->dial);
    const auto& d = *read->map->dial;
    EXPECT_EQ(d.at.x, 1556);
    EXPECT_EQ(d.at.y, 744);
    EXPECT_EQ(d.sheet, "needles");
    EXPECT_EQ(d.frame_w, 160);
    EXPECT_EQ(d.frame_h, 150);
    EXPECT_EQ(d.frames, 41);
    EXPECT_EQ(d.columns, 8);
    EXPECT_EQ(d.full, 40);
    EXPECT_EQ(d.source, chart_layout::map_look::dial_look::source_kind::ebb_days);
    // Columns left out: every frame in one row. No dial key, no dial.
    read = supply::read_chart_layout(
        R"({"space": [1920, 1080], "map": {"picture": "t", "dial": {"x": 0, "y": 0, "sheet": "n",
            "frame": [8, 8], "frames": 41, "source": "ebb_days", "full": 40}}})",
        "x.json");
    ASSERT_TRUE(read) << read.error().message;
    EXPECT_EQ(read->map->dial->columns, 41);
    read = supply::read_chart_layout(R"({"map": {"picture": "table"}})", "x.json");
    ASSERT_TRUE(read);
    EXPECT_FALSE(read->map->dial) << "no dial key, no dial";
    const auto whole = nlohmann::json::parse(
        R"({"x": 10, "y": 10, "sheet": "n", "frame": [8, 8], "frames": 41, "source": "ebb_days", "full": 40})");
    const auto refused = [&](const nlohmann::json& dial) {
        const nlohmann::json in{{"space", {320, 200}}, {"map", {{"picture", "t"}, {"dial", dial}}}};
        return !supply::read_chart_layout(in.dump(), "x.json");
    };
    EXPECT_FALSE(refused(whole)) << "the whole record is read";
    for (const auto& [key, value] : whole.items()) {
        auto in = whole;
        in.erase(key);
        EXPECT_TRUE(refused(in)) << key << " is needed";
    }
    for (const char* bad :
         {R"({"source": "fuel"})", R"({"source": 3})", R"({"frames": 1})", R"({"frames": 5000})",
          R"({"full": 0})", R"({"full": 70000})", R"({"frame": [8]})", R"({"frame": [0, 8]})",
          R"({"frame": [8, 8, 8]})", R"({"frame": ["a", 8]})", R"({"columns": 0})",
          R"({"columns": 42})", R"({"sheet": "a/b"})", R"({"x": -1})", R"({"x": 313})",
          R"({"y": 193})", R"({"depth": 3})"}) {
        auto in = whole;
        for (const auto whole = nlohmann::json::parse(bad);
             const auto& [key, value] : whole.items())
            in[key] = value;
        EXPECT_TRUE(refused(in)) << bad;
    }
}

TEST(chart_layout, a_file_with_an_unknown_key_a_wrong_kind_or_a_place_outside_is_refused_by_name) {
    for (const auto& [text, place] : std::vector<std::pair<std::string, std::string>>{
             {R"({"colour": 3})", "'colour'"},
             {R"({"marks": {"course": 9, "curse": 1}})", "marks: there is nothing called 'curse'"},
             {R"({"view": {"x": "left", "y": 1, "width": 2, "height": 2}})", "view: 'x'"},
             {R"({"bar": {"colour": 256}})", "bar: 'colour' must be a colour"},
             {R"({"below": {"planets": []}})", "below: 'planets'"},
             {R"({"below": {"planets": [{"colours": 240, "radius": 3}]}})",
              "below.planets.0: 'colours'"},
             {R"({"below": {"x": 3}})", "below: 'y' is needed"},
             {R"({"stars": [{"from": [1, 2], "to": [0, 0, 0]}]})", "stars.0: 'from'"},
             {R"({"stars": [{"to": [0, 0, 0]}]})", "stars.0: 'from' is needed"},
             {R"({"information": {"base": {"x": 1}, "shadow": {"x": 40}}})",
              "information.shadow: 'x'"},
             {R"({"plain": {"title": {"words": 5}}})", "plain.title: 'words'"},
             {R"({"space": [200, 100]})", "bar: lies outside 200 by 100"},
             {R"({"view": {"x": 100, "y": 1, "width": 256, "height": 106}})",
              "view: does not lie within"},
             {R"({"cockpit": {"x": 330, "y": 0}})", "cockpit: lies outside 320 by 200"},
             {R"({"centre": {"x": 300, "y": 0}})", "centre: lies outside 256 by 106"},
             {R"({"plain": {"list": {"bottom": 900}}})", "plain.list: 'bottom'"},
             {R"([1])", "must be an object"},
             {"not json", "is not JSON"}}) {
        const auto read = supply::read_chart_layout(text, "layouts/chart.json");
        ASSERT_FALSE(read) << text;
        EXPECT_EQ(read.error().message.rfind("layouts/chart.json: ", 0), 0u)
            << read.error().message;
        EXPECT_NE(read.error().message.find(place), std::string::npos) << read.error().message;
    }
}

TEST(chart_layout, the_schema_names_every_key_the_reader_knows) {
    const auto schema = nlohmann::json::parse(
        read_text(source_dir + "/docs/modding/schemas/chart_layout.schema.json"));
    const auto example =
        nlohmann::json::parse(read_text(source_dir + "/tests/fixtures/layouts/chart_1280.json"));
    // Every key of the example (which gives every key the reader knows) has a place in the
    // schema, and each object of the schema has no key the example lacks.
    std::function<void(const nlohmann::json&, const nlohmann::json&, const std::string&)> walk =
        [&](const nlohmann::json& value, const nlohmann::json& shape, const std::string& where) {
            const nlohmann::json* s = &shape;
            if (s->contains("$ref")) {
                const auto ref = s->at("$ref").get<std::string>();
                if (ref.rfind("#/", 0) != 0)
                    return; // (another schema's: the space and the shape)
                s = &schema.at("$defs").at(ref.substr(ref.rfind('/') + 1));
            }
            if (value.is_object()) {
                ASSERT_TRUE(s->contains("properties")) << where;
                EXPECT_EQ(s->at("additionalProperties"), false) << where;
                for (const auto& [key, inner] : value.items()) {
                    ASSERT_TRUE(s->at("properties").contains(key)) << where << "." << key;
                    walk(inner, s->at("properties").at(key), where + "." + key);
                }
                const bool in_a_list = where.find("[]") != std::string::npos;
                // (The eye's depth, the map and the mode are not the original games': the example,
                // which is their chart, leaves them out, and they have a test of their own.)
                for (const auto& [key, inner] : s->at("properties").items())
                    EXPECT_TRUE(value.contains(key) || in_a_list || key == "upper" ||
                                key == "zoom" || key == "map" || key == "mode" || key == "adrift" || key == "distance" ||
                                key == "fuel_required" || key == "fuel_onboard" ||
                                key == "warning_colour")
                        << where << " lacks " << key;
            } else if (value.is_array() && s->contains("items") && s->at("items").is_object()) {
                for (const auto& item : value)
                    walk(item, s->at("items"), where + "[]");
            }
        };
    walk(example, schema, "");
    for (const char* key : {"upper", "middle"}) // (given in some items of the lists only)
        EXPECT_NE(example.dump().find(std::string("\"") + key + "\""), std::string::npos) << key;
}

TEST(chart_layout, a_pack_lays_its_chart_out_by_its_file_and_a_bad_file_stops_it) {
    const auto dir = starspeed::test_files::temp_root() / "starspeed_chart_layout_test";
    std::filesystem::remove_all(dir);
    std::filesystem::create_directories(dir);
    auto mount = [&](vfs::vfs& files, const std::string& layout) {
        auto own = vfs::directory_source::open(source_dir + "/tests/fixtures/pack");
        ASSERT_TRUE(own);
        files.mount("pack", std::move(*own));
        if (layout.empty())
            return;
        auto extra = std::make_unique<vfs::memory_source>();
        extra->add("layouts/chart.json", layout);
        files.mount("pack.layouts", std::move(extra));
    };
    {
        vfs::vfs files;
        mount(files, read_text(source_dir + "/tests/fixtures/layouts/chart_1280.json"));
        auto loaded = pack::load_pack(files, dir);
        ASSERT_TRUE(loaded) << loaded.error().message;
        EXPECT_EQ(loaded->campaign->content_of_game().chart_layout(), shifted_original(480, 260));
        const auto chart = loaded->campaign->begin_new_game(1);
        ASSERT_TRUE(chart);
        EXPECT_EQ(chart->name(), "chart");
        EXPECT_EQ(chart->layout(),
                  (core::layout_space{1280, 720, core::layout_space::pixel_shape::square}));
    }
    {
        vfs::vfs files;
        mount(files, R"({"view": {"wide": 3}})");
        const auto loaded = pack::load_pack(files, dir);
        ASSERT_FALSE(loaded);
        EXPECT_NE(
            loaded.error().message.find("layouts/chart.json: view: there is nothing called 'wide'"),
            std::string::npos)
            << loaded.error().message;
    }
    {
        vfs::vfs files; // (a pack without the file has the original's)
        mount(files, "");
        auto loaded = pack::load_pack(files, dir);
        ASSERT_TRUE(loaded) << loaded.error().message;
        EXPECT_EQ(loaded->campaign->content_of_game().chart_layout(),
                  screens::original_chart_layout());
    }
}

// ------------------------------------------------------------------ the chart at 1280 by 720

namespace {

/// A chart of the original layout and one of the 1280 by 720 layout, driven alike.
struct small_and_wide {
    chart_layout wide = the_1280_layout();
    two_charts t{wide};
};

void draw_on(render::renderer& r, screens::starmap_screen& map, const content::font& font) {
    r.begin_frame(map.layout());
    const input::bindings keys;
    input::input_state in(keys);
    const ui::theme colours;
    ui::screen_context ctx{r, in, font, colours};
    ctx.layout = map.layout();
    map.draw(ctx);
}

} // namespace

TEST(chart_layout, at_1280_by_720_the_chart_is_the_originals_where_its_layout_puts_it) {
    small_and_wide c;
    auto& t = c.t;
    const auto font = test::chart_font();
    auto compare = [&](const char* what) {
        render::indexed_renderer small;
        draw_on(small, *t.map[0], font);
        const auto original = small.screen_image();
        render::indexed_renderer one(c.wide.space);
        draw_on(one, *t.map[1], font);
        const auto& at_one = one.screen_image();
        ASSERT_EQ(at_one.width, 1280);
        ASSERT_EQ(at_one.height, 720);
        // The original's picture where the layout puts it, and nothing else.
        for (int y = 0; y < 720; ++y)
            for (int x = 0; x < 1280; ++x) {
                const bool inside = x >= 480 && x < 800 && y >= 260 && y < 460;
                const auto got = at_one.pixels[static_cast<std::size_t>(y * 1280 + x)];
                const auto want =
                    inside ? original.pixels[static_cast<std::size_t>((y - 260) * 320 + x - 480)]
                           : 0;
                ASSERT_EQ(got, want) << what << " at " << x << "," << y;
            }
        // Two pixels to a unit on the two-plane renderer: the index plane reduces to the same.
        render::two_plane_renderer two(2, c.wide.space);
        draw_on(two, *t.map[1], font);
        const auto indices = two.indices(0);
        ASSERT_EQ(indices.size(), std::size_t{2560} * 1440);
        for (int y = 0; y < 720; ++y)
            for (int x = 0; x < 1280; ++x)
                ASSERT_EQ(indices[static_cast<std::size_t>(2 * y * 2560 + 2 * x)],
                          at_one.pixels[static_cast<std::size_t>(y * 1280 + x)])
                    << what << " at " << x << "," << y;
        EXPECT_TRUE(two.palette().colors == one.palette().colors);
    };
    compare("the wait");
    t.ticks(80);
    compare("the view");
    t.tap("key:i");
    t.ticks(1);
    compare("the star's information");
    t.tap("key:.");
    t.ticks(1);
    compare("a planet's information");
    // The session draws the chart's whole space.
    EXPECT_EQ(t.s[1].draw().width, 1280);
}

TEST(chart_layout,
     at_1280_by_720_the_pointer_steers_by_the_same_share_of_the_screen_and_the_keys_alike) {
    small_and_wide c;
    auto& t = c.t;
    t.ticks(75);
    auto ticks = [&](int i, int n) {
        for (int k = 0; k < n; ++k)
            t.s[i].tick();
    };
    // A movement across a tenth of the screen turns both views alike: 32 units of 320, 128 of 1280.
    for (int i = 0; i < 2; ++i) {
        const int per = i == 0 ? 1 : 4;
        test::point(t.s[i], 100 * per, 100 * per);
        ticks(i, 7);
        test::point(t.s[i], 132 * per, 108 * per);
        ticks(i, 7);
    }
    EXPECT_EQ(t.map[0]->camera().yaw, t.map[1]->camera().yaw);
    EXPECT_EQ(t.map[0]->camera().pitch, t.map[1]->camera().pitch);
    // Keys turn and zoom alike.
    for (const char* key : {"key:left", "key:up", "key:z"})
        for (auto& one : t.s)
            test::hold(one, key, 7);
    t.ticks(7);
    EXPECT_EQ(t.map[0]->camera().yaw, t.map[1]->camera().yaw);
    EXPECT_EQ(t.map[0]->camera().pitch, t.map[1]->camera().pitch);
    EXPECT_EQ(t.map[0]->camera().zoom, t.map[1]->camera().zoom);
    // On the information page, a sideways movement steps through the bodies by the same share.
    t.tap("key:i");
    for (int i = 0; i < 2; ++i) {
        const int per = i == 0 ? 1 : 4;
        test::point(t.s[i], 60 * per, 100 * per);
        ticks(i, 7);
        test::point(t.s[i], 105 * per, 100 * per);
        ticks(i, 7);
    }
    EXPECT_EQ(t.map[0]->body(), 1);
    EXPECT_EQ(t.map[1]->body(), 1);
    // A movement of 45 units of 1280 is short of the step there.
    test::point(t.s[1], 105 * 4 + 45, 400);
    ticks(1, 7);
    EXPECT_EQ(t.map[1]->body(), 1);
}

TEST(chart_layout, a_sphere_given_a_second_range_turns_to_it_past_the_middle_shade) {
    const flight::flight_math math(space3d::computed_sine_table());
    std::set<int> one, two;
    for (int y = -8; y <= 8; ++y) {
        screens::chart::sphere_shader plain(math, screens::chart::sphere_light, 8, 0x50);
        screens::chart::sphere_shader split(math, screens::chart::sphere_light, 8, 0x50, 0x80);
        for (int x = -8; x <= 8; ++x) {
            one.insert(plain.colour(x, y) & 0xF0);
            two.insert(split.colour(x, y) & 0xF0);
        }
    }
    EXPECT_EQ(one, (std::set<int>{0x50, 0x60})); // one range of 32
    EXPECT_EQ(two, (std::set<int>{0x50, 0x90})); // the bright half from the second
}

TEST(chart_layout, a_cockpit_of_1280_by_720_is_drawn_whole_under_the_chart) {
    // A cockpit laid out at 1280 x 720 with a picture of that size: the chart draws all of it.
    test::chart_rig rig;
    auto map = rig.chart(the_1280_layout(), true);
    auto a = rig.assets();
    const auto wide = screens::read_cockpit_layout(R"({"space": [1280, 720]})", "cockpit.json");
    ASSERT_TRUE(wide) << wide.error().message;
    a.cockpit.layout = *wide;
    auto picture = std::make_shared<content::image>();
    picture->width = 1280, picture->height = 720;
    picture->pixels.assign(static_cast<std::size_t>(1280 * 720), std::uint8_t{0x31});
    a.cockpit.picture = picture;
    map->set_assets(std::move(a));
    const auto calls = record(*map, test::chart_font());
    const auto sprite = std::find_if(calls.begin(), calls.end(), [](const call& c) {
        return c.kind == "sprite" && c.at[2] >= 320;
    });
    ASSERT_NE(sprite, calls.end()) << "the cockpit was drawn";
    EXPECT_EQ(sprite->at[2], 1280);
    EXPECT_EQ(sprite->at[3], 720);
}

TEST(chart_layout, a_smaller_space_alone_is_refused_naming_the_first_place_it_leaves_out) {
    // (The places a file leaves out keep the original's, laid out for 320 units across.)
    const auto read = supply::read_chart_layout(R"({"space": [200, 150]})", "layouts/chart.json");
    ASSERT_FALSE(read);
    EXPECT_EQ(read.error().message, "layouts/chart.json: fuel_onboard: lies outside 200 by 150");
}

// ------------------------------------------------------------------ the eye, and the chart as a
// map

namespace {

/// A layout that draws the chart as a map: a view seen from straight above that keeps still, a
/// picture, the systems' names, and every place and colour its own.
chart_layout map_layout() {
    chart_layout l = screens::original_chart_layout();
    l.space = {800, 600, core::layout_space::pixel_shape::square};
    l.view = {40, 50, 600, 400};
    l.centre = {300, 200};
    l.bar = {100, 500}, l.bar_width = 400, l.bar_colour = 0x21;
    l.fuel_required = {{660, 60}, 0x31};
    l.fuel_onboard = {{660, 90}, 0x32};
    l.clear_colour = 3;
    l.course_colour = 0x61, l.track_colour = 0x62, l.ship_box = 0x63, l.start_box = 0x64,
    l.chosen_box = 0x65;
    l.box_half = 9;
    l.plain.title = {50, 10}, l.plain.title_words = "MAP";
    l.plain.help = {420, 560}, l.plain.help_words = "KEYS";
    l.key_turn = 0, l.key_zoom = 0, l.pointer_turn = 0, l.spin = 0;
    l.eye.yaw = 0, l.eye.pitch = 49152, l.eye.zoom = -4000, l.eye.lens = 40;
    l.eye.at = {50, 50, 20};
    auto& m = l.map.emplace();
    m.picture = "map";
    m.at = {4, 6};
    m.names = chart_layout::map_look::name_marks{{3, -20}, 0x41, 0x42};
    m.title_colour = 0x51, m.help_colour = 0x52;
    return l;
}

/// What a map is drawn from: a picture of 100 by 80 with the colours 1 to 200 its own.
screens::starmap_screen::map_assets map_parts(const test::chart_rig& rig) {
    screens::starmap_screen::map_assets parts;
    auto picture = std::make_shared<content::image>();
    picture->width = 100, picture->height = 80;
    picture->pixels.assign(100u * 80u, 7);
    picture->pal.emplace();
    picture->pal_first = 1, picture->pal_last = 200;
    parts.picture = std::move(picture);
    parts.math = rig.math;
    parts.fuel_required = "NEED ";
    parts.fuel_onboard = "HAVE ";
    return parts;
}

int width_of(const content::font& font, std::string_view words) {
    render::indexed_renderer r;
    return r.text_width(font, words);
}

} // namespace

TEST(chart_map, a_maps_overlay_draws_the_tide_the_rings_and_the_words_of_its_marks) {
    auto l = map_layout();
    l.map->tide = chart_layout::map_look::tide_look{0x73, 100, {}};
    test::chart_rig rig;
    auto map = rig.chart(l, true);
    map->set_map(map_parts(rig));
    const auto font = test::chart_font();
    // With nothing put over it, the chart is what it was: no line of the tide, no mark.
    const auto bare = record(*map, font);
    EXPECT_EQ(std::ranges::count_if(bare, [](const call& c) { return c.colour == 0x73; }), 0);
    // A tide half the view high and a mark by the second system.
    screens::chart_overlay put;
    put.tide = 50;
    put.marks.push_back({rig.systems[1], "ABC", 0x74, 5, 0x75});
    put.marks.push_back({entt::null, "NOWHERE", 0x76, 5, 0x76}); // (not a system: left out)
    map->set_overlay([&put] { return put; });
    const auto calls = record(*map, font);
    // The tide: lines 100 units apart over the lower half of the view (400 units high), which
    // is drawn from 200 units down.
    std::vector<call> tide;
    std::ranges::copy_if(calls, std::back_inserter(tide),
                         [](const call& c) { return c.colour == 0x73; });
    ASSERT_EQ(tide.size(), 2u);
    EXPECT_EQ(tide[0], (call{"line", 40, 50 + 200, {0, 0, 599, 0}, 0x73, {}}));
    EXPECT_EQ(tide[1], (call{"line", 40, 50 + 200, {0, 100, 599, 100}, 0x73, {}}));
    // The ring: a box round the system's place, five units each way.
    const auto at = *map->shown_at(rig.systems[1]);
    std::vector<call> ring;
    std::ranges::copy_if(calls, std::back_inserter(ring),
                         [](const call& c) { return c.kind == "line" && c.colour == 0x74; });
    ASSERT_EQ(ring.size(), 4u);
    EXPECT_EQ(ring[0], (call{"line", 40, 50, {at.x - 5, at.y + 5, at.x + 5, at.y + 5}, 0x74, {}}));
    EXPECT_EQ(ring[3], (call{"line", 40, 50, {at.x - 5, at.y - 5, at.x - 5, at.y + 5}, 0x74, {}}));
    // The words stand under the system's name (which is where the layout puts it), and the name
    // is in the mark's colour; the others' are the layout's.
    const int line = font.units(font.rows()) + 2;
    std::vector<call> texts;
    std::ranges::copy_if(calls, std::back_inserter(texts),
                         [](const call& c) { return c.kind == "text"; });
    const auto words = std::ranges::find(texts, "ABC", &call::text);
    ASSERT_NE(words, texts.end());
    EXPECT_EQ(words->colour, 0x74);
    EXPECT_EQ(words->at[0], 40 + at.x + 3 - width_of(font, "ABC") / 2);
    EXPECT_EQ(words->at[1], 50 + at.y - 20 + line);
    const auto& named = rig.world.get<star_system_info>(rig.systems[1]);
    const auto name = std::ranges::find(texts, named.name, &call::text);
    ASSERT_NE(name, texts.end());
    EXPECT_EQ(name->colour, 0x75);
    EXPECT_EQ(std::ranges::find(texts, "NOWHERE", &call::text), texts.end());
    // A tide of nothing draws nothing, and a map whose layout has no tide shows none.
    put.tide = 0;
    EXPECT_EQ(
        std::ranges::count_if(record(*map, font), [](const call& c) { return c.colour == 0x73; }),
        0);
    auto dry = map_layout();
    auto second = rig.chart(dry, true);
    second->set_map(map_parts(rig));
    put.tide = 100;
    second->set_overlay([&put] { return put; });
    EXPECT_EQ(std::ranges::count_if(record(*second, font),
                                    [](const call& c) { return c.colour == 0x73; }),
              0);
}

TEST(chart_map,
     a_dim_mark_dims_the_chosen_systems_name_too_and_draws_the_dim_picture_at_its_place) {
    auto l = map_layout();
    l.map->dim = chart_layout::map_look::dim_look{"d", 20};
    test::chart_rig rig;
    auto map = rig.chart(l, true);
    auto parts = map_parts(rig);
    auto dim = std::make_shared<content::image>(*parts.picture);
    parts.dim_picture = dim;
    map->set_map(parts);
    const auto font = test::chart_font();
    ASSERT_TRUE(map->select(rig.systems[1]));
    const auto& named = rig.world.get<star_system_info>(rig.systems[1]);
    const auto colour_of_name = [&](const std::vector<call>& calls) {
        const auto name = std::ranges::find_if(
            calls, [&](const call& c) { return c.kind == "text" && c.text == named.name; });
        return name == calls.end() ? -1 : static_cast<int>(name->colour);
    };
    const auto sprites = [](const std::vector<call>& calls) {
        return std::ranges::count_if(calls, [](const call& c) { return c.kind == "sprite"; });
    };
    screens::chart_overlay put;
    put.marks.push_back({rig.systems[1], "", 0x74, 0, 0x75});
    map->set_overlay([&put] { return put; });
    const auto before = record(*map, font);
    EXPECT_EQ(colour_of_name(before), l.map->names->chosen_colour)
        << "a mark without dim leaves the chosen name its own colour, as it always did";
    put.marks[0].dim = true;
    const auto after = record(*map, font);
    EXPECT_EQ(colour_of_name(after), 0x75) << "a dim system's name is dim even when chosen";
    EXPECT_EQ(sprites(after), sprites(before) + 1)
        << "and its place is drawn again from the dim picture";
    // (A map with no dim picture draws no more than it did.)
    auto plain = rig.chart(map_layout(), true);
    plain->set_map(map_parts(rig));
    plain->set_overlay([&put] { return put; });
    EXPECT_EQ(sprites(record(*plain, font)), sprites(before));
}

TEST(chart_map, a_maps_dial_draws_the_needle_frame_of_the_day_in_its_place_and_nothing_without_it) {
    auto l = map_layout();
    l.map->dial = chart_layout::map_look::dial_look{
        {700, 400}, "needles", 20, 10,
        41,         8,         40, chart_layout::map_look::dial_look::source_kind::ebb_days};
    test::chart_rig rig;
    auto map = rig.chart(l, true);
    auto parts = map_parts(rig);
    auto sheet = std::make_shared<content::image>();
    sheet->width = 8 * 20, sheet->height = 6 * 10;
    sheet->pixels.assign(160u * 60u, 0);
    parts.dial_sheet = sheet;
    map->set_map(parts);
    const auto font = test::chart_font();
    screens::chart_overlay put;
    map->set_overlay([&put] { return put; });
    const auto dial_calls = [&](int day) {
        put.day = day;
        const auto calls = record(*map, font);
        std::vector<call> out;
        std::ranges::copy_if(calls, std::back_inserter(out),
                             [](const call& c) { return c.kind == "sprite" && c.at[2] == 160; });
        return out;
    };
    // Day 0 is the first frame, day 20 the twenty-first (row 2, column 4), day 40 the last, and
    // a day past the last holds at it; each is the sheet laid so that frame shows in its place.
    EXPECT_EQ(dial_calls(0), (std::vector<call>{{"sprite", 700, 400, {0, 0, 160, 60}, 0, {}}}));
    EXPECT_EQ(dial_calls(20),
              (std::vector<call>{{"sprite", 700, 400, {-80, -20, 160, 60}, 0, {}}}));
    EXPECT_EQ(dial_calls(40), (std::vector<call>{{"sprite", 700, 400, {0, -50, 160, 60}, 0, {}}}));
    EXPECT_EQ(dial_calls(99), dial_calls(40));
    EXPECT_EQ(dial_calls(-3), dial_calls(0));
    // Without the dial in the layout, or without its sheet, only the picture is drawn.
    const auto sprites = [](const std::vector<call>& calls) {
        return std::ranges::count_if(calls, [](const call& c) { return c.kind == "sprite"; });
    };
    auto plain = rig.chart(map_layout(), true);
    plain->set_map(map_parts(rig));
    plain->set_overlay([&put] { return put; });
    EXPECT_EQ(sprites(record(*plain, font)), 1);
    auto bare = rig.chart(l, true);
    bare->set_map(map_parts(rig));
    bare->set_overlay([&put] { return put; });
    EXPECT_EQ(sprites(record(*bare, font)), 1)
        << "a layout with a dial and no sheet shows no needle";
}

TEST(chart_map, the_needle_frame_of_a_gauge_is_the_nearest_one_held_to_its_range) {
    EXPECT_EQ(screens::gauge_needle_frame(0, 40, 41), 0);
    EXPECT_EQ(screens::gauge_needle_frame(20, 40, 41), 20);
    EXPECT_EQ(screens::gauge_needle_frame(40, 40, 41), 40);
    EXPECT_EQ(screens::gauge_needle_frame(-5, 40, 41), 0);
    EXPECT_EQ(screens::gauge_needle_frame(90, 40, 41), 40);
    // (The cockpit's clock: 64 frames over the 40 days, day 40 the last.)
    EXPECT_EQ(screens::gauge_needle_frame(0, 40, 64), 0);
    EXPECT_EQ(screens::gauge_needle_frame(40, 40, 64), 63);
    EXPECT_EQ(screens::gauge_needle_frame(20, 40, 64), 32);
}

TEST(chart_map, the_original_layout_spins_looks_from_the_originals_eye_and_has_no_map) {
    const auto& o = screens::original_chart_layout();
    EXPECT_EQ(o.spin, 300);
    EXPECT_EQ(o.eye, chart_layout::eye_start{});
    EXPECT_EQ(o.eye.lens, 1);
    EXPECT_FALSE(o.eye.zoom);
    EXPECT_FALSE(o.map);
    // The eye of a chart of the original layout: not turned, pulled back by the cluster's reach.
    test::chart_rig rig;
    const auto map = rig.chart(o);
    EXPECT_EQ(map->camera().yaw, 0);
    EXPECT_EQ(map->camera().pitch, 0);
    EXPECT_EQ(map->camera().zoom, -2 * 2000 - 0x32);
    // A lens of one is the projection as it was.
    const auto matrix = flight::matrix_from_angles(*rig.math, 9000, 3000, 0);
    for (const auto& [x, y, z] : {std::array{100, 0, 30}, std::array{-300, 50, 200}}) {
        const auto plain = screens::chart::project(matrix, -700, x, y, z, 127, 52);
        const auto one = screens::chart::project(matrix, -700, x, y, z, 127, 52, 1);
        EXPECT_EQ(plain.x, one.x);
        EXPECT_EQ(plain.y, one.y);
        // A lens of five shows the point five times as far from the middle (but for the rounding).
        const auto five = screens::chart::project(matrix, -700, x, y, z, 127, 52, 5);
        EXPECT_NEAR(five.x - 127, 5 * (plain.x - 127), 5);
        EXPECT_NEAR(five.y - 52, 5 * (plain.y - 52), 5);
        EXPECT_NE(five.x, plain.x);
    }
}

TEST(chart_map, a_layouts_eye_starts_the_view_turned_and_a_spin_of_nothing_keeps_it_still) {
    auto l = map_layout();
    l.eye.yaw = 1234;
    test::chart_rig rig;
    session s(test::chart_font(), ui::default_bindings());
    auto chart = rig.chart(l, true);
    chart->set_map(map_parts(rig));
    auto* const map = chart.get();
    s.screens().push(std::move(chart));
    EXPECT_EQ(map->camera().yaw, 1234);
    EXPECT_EQ(map->camera().pitch, 49152);
    EXPECT_EQ(map->camera().zoom, -4000);
    for (int k = 0; k < 40; ++k)
        s.tick();
    EXPECT_GT(map->loops(), 5);
    EXPECT_EQ(map->camera().yaw, 1234) << "the view does not turn by itself";
    // Each system is where the eye's turn, depth, lens and point put it.
    const auto matrix = flight::matrix_from_angles(*rig.math, 1234, 49152, 0);
    for (const auto system : rig.systems) {
        const auto& info = rig.world.get<star_system_info>(system);
        const auto expected = screens::chart::project(matrix, -4000, info.x - 50, info.y - 50,
                                                      info.z - 20, 300, 200, 40);
        const auto shown = map->shown_at(system);
        ASSERT_TRUE(shown);
        EXPECT_EQ(shown->x, expected.x) << info.name;
        EXPECT_EQ(shown->y, expected.y) << info.name;
    }
    // (From straight above, x runs across and y down, three quarters as far.)
    auto flat = map_layout();
    const auto above = rig.chart(flat, true);
    above->set_map(map_parts(rig));
    const auto home = *above->shown_at(rig.systems[0]), east = *above->shown_at(rig.systems[1]),
               north = *above->shown_at(rig.systems[2]);
    EXPECT_GT(east.x - home.x, 100);
    EXPECT_NEAR(east.y, home.y, 1);
    EXPECT_NEAR(north.x, home.x, 1);
    EXPECT_NEAR(north.y - home.y, (east.x - home.x) * 3 / 4, 3);
    // A spin of the layout's own turns the view by that much each time round.
    auto turning = map_layout();
    turning.spin = 70;
    session s2(test::chart_font(), ui::default_bindings());
    auto second = rig.chart(turning, true);
    auto* const turned = second.get();
    s2.screens().push(std::move(second));
    for (int k = 0; k < 40; ++k)
        s2.tick();
    EXPECT_EQ(turned->camera().yaw, turned->loops() * 70);
}

TEST(chart_map, a_map_draws_its_picture_the_marks_the_names_and_the_lines_where_its_layout_says) {
    const auto l = map_layout();
    test::chart_rig rig;
    auto map = rig.chart(l, true);
    EXPECT_FALSE(map->is_map()) << "a chart is no map until it is given its picture";
    EXPECT_FALSE(map->shown_at(rig.systems[0]));
    map->set_map(map_parts(rig));
    ASSERT_TRUE(map->is_map());
    const auto font = test::chart_font();
    const auto calls = record(*map, font);
    // The picture's own colours, the clearing, the picture.
    ASSERT_GE(calls.size(), 3u);
    EXPECT_EQ(calls[0], (call{"palette", 0, 0, {1, 200, 0, 0}, 0, {}}));
    EXPECT_EQ(calls[1], (call{"clear", 0, 0, {}, 3, {}}));
    EXPECT_EQ(calls[2], (call{"sprite", 0, 0, {4, 6, 100, 80}, 0, {}}));
    EXPECT_EQ(std::ranges::count_if(calls, [](const call& c) { return c.kind == "sprite"; }), 1);
    // The systems are the picture's: none is plotted. The three boxes are drawn in the view.
    EXPECT_EQ(std::ranges::count_if(calls, [](const call& c) { return c.kind == "plot"; }), 0);
    std::vector<call> lines, texts;
    std::ranges::copy_if(calls, std::back_inserter(lines),
                         [](const call& c) { return c.kind == "line"; });
    std::ranges::copy_if(calls, std::back_inserter(texts),
                         [](const call& c) { return c.kind == "text"; });
    ASSERT_EQ(lines.size(), 12u);
    const auto home = *map->shown_at(rig.systems[0]);
    EXPECT_EQ(lines[8],
              (call{"line", 40, 50, {home.x - 9, home.y + 9, home.x + 9, home.y + 9}, 0x65, {}}));
    // The heading, each system's name by its place (the chosen one's in its colour), the fuel,
    // the bar and the help.
    std::vector<call> expected;
    expected.push_back({"text", 0, 0, {50, 10, 0, 0}, 0x51, "MAP"});
    for (std::size_t i = 0; i < rig.systems.size(); ++i) {
        const auto& info = rig.world.get<star_system_info>(rig.systems[i]);
        const auto at = *map->shown_at(rig.systems[i]);
        expected.push_back({"text",
                            0,
                            0,
                            {40 + at.x + 3 - width_of(font, info.name) / 2, 50 + at.y - 20, 0, 0},
                            i == 0 ? 0x42 : 0x41,
                            info.name});
    }
    expected.push_back({"text", 0, 0, {660, 60, 0, 0}, 0x31, "NEED 3"});
    expected.push_back({"text", 0, 0, {660, 90, 0, 0}, 0x32, "HAVE 37"});
    expected.push_back(
        {"text", 0, 0, {100 + (400 - width_of(font, "HOME")) / 2, 500, 0, 0}, 0x21, "HOME"});
    expected.push_back({"text", 0, 0, {420, 560, 0, 0}, 0x52, "KEYS"});
    ASSERT_EQ(texts.size(), expected.size());
    for (std::size_t k = 0; k < texts.size(); ++k)
        EXPECT_EQ(texts[k], expected[k]) << "text " << k;

    // Without the colours and the names, the heading and the help are in the toolkit's colours
    // and no system is named but the chosen one, in the bar; a refusal takes the name's place.
    auto bare = map_layout();
    bare.map->names.reset(), bare.map->title_colour.reset(), bare.map->help_colour.reset();
    session s(font, ui::default_bindings());
    auto chart = rig.chart(bare, true);
    chart->set_map(map_parts(rig));
    auto* const shown = chart.get();
    s.screens().push(std::move(chart));
    s.tick();
    const ui::theme toolkit;
    auto words = [&] {
        std::vector<call> out;
        for (const auto& c : record(*shown, font))
            if (c.kind == "text")
                out.push_back(c);
        return out;
    };
    auto plain_words = words();
    ASSERT_EQ(plain_words.size(), 5u);
    EXPECT_EQ(plain_words.front().colour, toolkit.highlight);
    EXPECT_EQ(plain_words.back().colour, toolkit.dim);
    EXPECT_EQ(plain_words[3].text, "HOME");
    s.tap("key:s"); // (the drive: the rig refuses)
    s.tick();
    plain_words = words();
    ASSERT_EQ(plain_words.size(), 5u);
    EXPECT_EQ(plain_words[3].text, "TOO FAR");
    EXPECT_EQ(plain_words[3].at[0], 100 + (400 - width_of(font, "TOO FAR")) / 2);
}

TEST(chart_map, a_maps_dots_are_read_with_their_defaults_and_refused_when_wrong) {
    auto read = supply::read_chart_layout(
        R"({"map": {"picture": "table", "dots": {"colour": 9, "radius": 4}}})", "x.json");
    ASSERT_TRUE(read) << read.error().message;
    ASSERT_TRUE(read->map && read->map->dots);
    EXPECT_EQ(read->map->dots->colour, 9);
    EXPECT_EQ(read->map->dots->radius, 4);
    read = supply::read_chart_layout(R"({"map": {"picture": "table", "dots": {}}})", "x.json");
    ASSERT_TRUE(read) << read.error().message;
    EXPECT_FALSE(read->map->dots->colour) << "a colour left out is the screen's text colour";
    EXPECT_EQ(read->map->dots->radius, 3);
    read = supply::read_chart_layout(R"({"map": {"picture": "table"}})", "x.json");
    ASSERT_TRUE(read);
    EXPECT_FALSE(read->map->dots) << "no dots key, no dots";
    for (const char* bad :
         {R"({"radius": 0})", R"({"radius": 65})", R"({"colour": 300})", R"({"size": 1})"}) {
        const auto refused = supply::read_chart_layout(
            std::string(R"({"map": {"picture": "table", "dots": )") + bad + "}}", "x.json");
        EXPECT_FALSE(refused) << bad;
    }
}

TEST(chart_map, a_map_with_dots_draws_each_system_as_a_filled_dot_under_the_marks) {
    auto l = map_layout();
    l.map->dots = chart_layout::map_look::system_dots{0x77, 2};
    test::chart_rig rig;
    auto map = rig.chart(l, true);
    map->set_map(map_parts(rig));
    const auto font = test::chart_font();
    const auto calls = record(*map, font);
    std::vector<call> dots;
    std::ranges::copy_if(calls, std::back_inserter(dots),
                         [](const call& c) { return c.kind == "line" && c.colour == 0x77; });
    // A dot of radius 2 is five rows across the system's place, the middle one five wide.
    ASSERT_EQ(dots.size(), 5u * rig.systems.size());
    for (std::size_t i = 0; i < rig.systems.size(); ++i) {
        const auto at = *map->shown_at(rig.systems[i]);
        EXPECT_EQ(dots[5 * i + 2],
                  (call{"line", 40, 50, {at.x - 2, at.y, at.x + 2, at.y}, 0x77, {}}));
        EXPECT_EQ(dots[5 * i].at[1], at.y - 2);
        EXPECT_EQ(dots[5 * i + 4].at[1], at.y + 2);
    }
    // They are drawn before the boxes of the marks, which are lines of the view too.
    const auto first_box = std::ranges::find_if(
        calls, [](const call& c) { return c.kind == "line" && c.colour == 0x63; });
    ASSERT_NE(first_box, calls.end());
    EXPECT_LT(std::ranges::find(calls, dots.back()) - calls.begin(), first_box - calls.begin());
    // Left out, the colour is the toolkit's text colour.
    l.map->dots = chart_layout::map_look::system_dots{{}, 1};
    auto text_coloured = rig.chart(l, true);
    text_coloured->set_map(map_parts(rig));
    const ui::theme toolkit;
    EXPECT_EQ(std::ranges::count_if(record(*text_coloured, font),
                                    [&](const call& c) {
                                        return c.kind == "line" && c.colour == toolkit.text;
                                    }),
              3 * static_cast<long>(rig.systems.size()));
}

TEST(chart_map, a_chart_is_a_map_only_with_a_layout_that_has_one_and_a_picture_of_entries) {
    test::chart_rig rig;
    // A layout without a map takes none.
    auto no_map = map_layout();
    no_map.map.reset();
    auto plain = rig.chart(no_map, true);
    plain->set_map(map_parts(rig));
    EXPECT_FALSE(plain->is_map());
    // Nor does a chart given no picture, a picture of colours, or no angle arithmetic.
    for (int lacking = 0; lacking < 3; ++lacking) {
        auto chart = rig.chart(map_layout(), true);
        auto parts = map_parts(rig);
        if (lacking == 0)
            parts.picture.reset();
        if (lacking == 1) {
            auto coloured = std::make_shared<content::image>();
            coloured->width = 2, coloured->height = 2;
            coloured->format = content::pixel_format::rgba8;
            coloured->pixels.assign(16, 9);
            parts.picture = coloured;
        }
        if (lacking == 2)
            parts.math.reset();
        chart->set_map(std::move(parts));
        EXPECT_FALSE(chart->is_map()) << lacking;
        // (It is the plain chart: the systems are listed.)
        const auto calls = record(*chart, test::chart_font());
        EXPECT_EQ(std::ranges::count_if(calls, [](const call& c) { return c.kind == "sprite"; }),
                  0);
    }
    // A chart with the cockpit's assets is drawn in the cockpit.
    auto cockpit = rig.chart(map_layout());
    cockpit->set_map(map_parts(rig));
    EXPECT_FALSE(cockpit->is_map());
}

TEST(chart_map, on_a_map_that_does_not_turn_the_turning_keys_choose_the_next_system_and_the_last) {
    test::chart_rig rig;
    auto begin = [&](const chart_layout& l, session& s) {
        auto chart = rig.chart(l, true);
        chart->set_map(map_parts(rig));
        auto* const map = chart.get();
        s.screens().push(std::move(chart));
        s.tick();
        return map;
    };
    session still(test::chart_font(), ui::default_bindings());
    auto* const map = begin(map_layout(), still);
    const auto first = map->selected();
    ASSERT_EQ(first, rig.systems[0]);
    still.tap("key:.");
    still.tick();
    const auto next = map->selected();
    EXPECT_NE(next, first);
    still.tap("key:,");
    still.tick();
    ASSERT_EQ(map->selected(), first);
    for (const char* key : {"key:right", "key:down"}) {
        still.tap(key);
        still.tick();
        EXPECT_EQ(map->selected(), next) << key;
        still.tap(std::string(key) == "key:right" ? "key:left" : "key:up");
        still.tick();
        EXPECT_EQ(map->selected(), first) << key;
    }
    EXPECT_EQ(map->camera().yaw, 0);
    EXPECT_EQ(map->camera().pitch, 49152);
    // A map whose keys turn the view keeps them for that.
    auto turning = map_layout();
    turning.key_turn = 500;
    session turns(test::chart_font(), ui::default_bindings());
    auto* const turned = begin(turning, turns);
    test::hold(turns, "key:right", 8);
    for (int k = 0; k < 4; ++k)
        turns.tick();
    EXPECT_EQ(turned->selected(), first);
    EXPECT_NE(turned->camera().yaw, 0);
}

TEST(chart_map, a_file_gives_the_eye_the_spin_and_the_map_and_refuses_what_is_wrong_by_name) {
    const auto read = supply::read_chart_layout(
        R"({"space": [800, 600], "shape": "square",
            "view": {"x": 40, "y": 50, "width": 600, "height": 400}, "centre": {"x": 300, "y": 200},
            "bar": {"x": 100, "y": 500, "width": 400, "colour": 33},
            "fuel_required": {"x": 660, "y": 60, "colour": 49},
            "fuel_onboard": {"x": 660, "y": 90, "colour": 50}, "clear_colour": 3,
            "marks": {"course": 97, "track": 98, "ship": 99, "start": 100, "chosen": 101,
                      "box_half": 9},
            "plain": {"title": {"x": 50, "y": 10, "words": "MAP"},
                      "help": {"x": 420, "y": 560, "words": "KEYS"}},
            "steps": {"key_turn": 0, "key_zoom": 0, "pointer_turn": 0, "spin": 0},
            "eye": {"yaw": 0, "pitch": 49152, "zoom": -4000, "lens": 40, "at": [50, 50, 20]},
            "map": {"picture": "map", "x": 4, "y": 6,
                    "names": {"dx": 3, "dy": -20, "colour": 65, "chosen_colour": 66},
                    "title_colour": 81, "help_colour": 82}})",
        "layouts/chart.json");
    ASSERT_TRUE(read) << read.error().message;
    EXPECT_EQ(*read, map_layout());
    // What is left out keeps the original's eye, and a map needs only its picture.
    const auto little =
        supply::read_chart_layout(R"({"eye": {"lens": 3}, "map": {"picture": "m"}})", "x.json");
    ASSERT_TRUE(little) << little.error().message;
    auto expected = screens::original_chart_layout();
    expected.eye.lens = 3;
    expected.map.emplace().picture = "m";
    EXPECT_EQ(*little, expected);
    EXPECT_FALSE(little->map->names);
    EXPECT_FALSE(little->map->title_colour);
    for (const auto& [text, place] : std::vector<std::pair<std::string, std::string>>{
             {R"({"eye": {"lens": 0}})", "eye: 'lens' must be a whole number from 1 to 1024"},
             {R"({"eye": {"zoom": 0}})", "eye: 'zoom'"},
             {R"({"eye": {"zoom": 7}})", "eye: 'zoom' must be a whole number from -32768 to -1"},
             {R"({"eye": {"pitch": 65536}})", "eye: 'pitch'"},
             {R"({"eye": {"at": [1, 2]}})", "eye: 'at' must be three whole numbers"},
             {R"({"eye": {"at": [1, 2, 40000]}})", "eye: 'at' must be three whole numbers"},
             {R"({"eye": {"roll": 1}})", "eye: there is nothing called 'roll'"},
             {R"({"steps": {"spin": -1}})", "steps: 'spin'"},
             {R"({"map": {}})", "map: 'picture' is needed"},
             {R"({"map": {"picture": "a/b"}})", "map: 'picture'"},
             {R"({"map": {"picture": "m", "x": 400}})", "map: lies outside 320 by 200"},
             {R"({"map": {"picture": "m", "names": {"dx": 1}}})", "map.names: 'colour' is needed"},
             {R"({"map": {"picture": "m", "names": {"colour": 1, "chosen_colour": 300}}})",
              "map.names: 'chosen_colour'"},
             {R"({"map": {"picture": "m", "title_colour": 256}})", "map: 'title_colour'"},
             {R"({"map": {"picture": "m", "stars": 1}})",
              "map: there is nothing called 'stars'"}}) {
        const auto bad = supply::read_chart_layout(text, "layouts/chart.json");
        ASSERT_FALSE(bad) << text;
        EXPECT_EQ(bad.error().message.rfind("layouts/chart.json: ", 0), 0u) << bad.error().message;
        EXPECT_NE(bad.error().message.find(place), std::string::npos) << bad.error().message;
    }
}

TEST(chart_map, a_number_that_is_not_negative_is_not_within_a_range_that_ends_below_nothing) {
    // (The eye's depth is the first number of a layout that must be negative.)
    EXPECT_FALSE(sequence::whole_between(nlohmann::json(0u), -32768, -1));
    EXPECT_FALSE(sequence::whole_between(nlohmann::json(7u), -9, -1));
    EXPECT_FALSE(sequence::whole_between(nlohmann::json(18446744073709551615ull), -9, -1));
    EXPECT_TRUE(sequence::whole_between(nlohmann::json(-1), -9, -1));
    EXPECT_TRUE(sequence::whole_between(nlohmann::json(-9), -9, -1));
    EXPECT_FALSE(sequence::whole_between(nlohmann::json(-10), -9, -1));
    // (As before where the range reaches nothing or more.)
    EXPECT_TRUE(sequence::whole_between(nlohmann::json(0u), -9, 0));
    EXPECT_TRUE(sequence::whole_between(nlohmann::json(3u), -9, 5));
    EXPECT_FALSE(sequence::whole_between(nlohmann::json(6u), -9, 5));
    EXPECT_TRUE(sequence::whole_between(nlohmann::json(3u), 2, 5));
    EXPECT_FALSE(sequence::whole_between(nlohmann::json(1u), 2, 5));
}

TEST(chart_map, a_pack_whose_layout_has_a_map_is_shown_it_if_its_picture_is_there) {
    const auto dir = starspeed::test_files::temp_root() / "starspeed_chart_map_test";
    std::filesystem::remove_all(dir);
    std::filesystem::create_directories(dir);
    for (const auto& [picture, is_map] : {std::pair{"title", true}, std::pair{"nowhere", false}}) {
        vfs::vfs files;
        auto own = vfs::directory_source::open(source_dir + "/tests/fixtures/pack");
        ASSERT_TRUE(own);
        files.mount("pack", std::move(*own));
        auto extra = std::make_unique<vfs::memory_source>();
        extra->add("layouts/chart.json",
                   std::string(R"({"steps": {"spin": 0}, "map": {"picture": ")") + picture +
                       R"(", "names": {"dy": 4, "colour": 250, "chosen_colour": 252}}})");
        files.mount("pack.layouts", std::move(extra));
        auto loaded = pack::load_pack(files, dir);
        ASSERT_TRUE(loaded) << loaded.error().message;
        const auto chart = loaded->campaign->begin_new_game(1);
        ASSERT_TRUE(chart);
        EXPECT_EQ(chart->name(), "chart");
        auto* const map = dynamic_cast<screens::starmap_screen*>(chart.get());
        ASSERT_NE(map, nullptr);
        EXPECT_EQ(map->is_map(), is_map) << picture;
        // Drawn, it shows the picture or, without it, the list.
        const auto calls = record(*map, test::chart_font());
        EXPECT_EQ(std::ranges::count_if(calls, [](const call& c) { return c.kind == "sprite"; }),
                  is_map ? 1 : 0)
            << picture;
        EXPECT_FALSE(calls.empty());
    }
}

TEST(chart_map, the_schema_names_the_eyes_depth_and_every_key_of_a_map) {
    const auto schema = nlohmann::json::parse(
        read_text(source_dir + "/docs/modding/schemas/chart_layout.schema.json"));
    const auto& properties = schema.at("properties");
    EXPECT_TRUE(properties.at("eye").at("properties").contains("zoom"));
    EXPECT_TRUE(properties.at("steps").at("properties").contains("spin"));
    const auto& map = properties.at("map");
    EXPECT_EQ(map.at("additionalProperties"), false);
    const auto example = nlohmann::json::parse(
        R"({"picture": "m", "full_colour": "f", "x": 1, "y": 2, "title_colour": 3, "help_colour": 4,
            "names": {"dx": 1, "dy": 2, "colour": 3, "chosen_colour": 4},
            "pointer": {"colour": 5, "reach": 6, "size": 7},
            "dots": {"colour": 5, "radius": 6},
            "tide": {"colour": 8, "spacing": 9, "picture": "t"},
            "dim": {"picture": "d", "full_colour": "e", "reach": 10},
            "dial": {"x": 1, "y": 2, "sheet": "d", "frame": [3, 4], "frames": 5, "columns": 2,
                     "source": "ebb_days", "full": 6}})");
    // (Every key the reader takes: the file above is read.)
    ASSERT_TRUE(supply::read_chart_layout(nlohmann::json{{"map", example}}.dump(), "x.json"));
    for (const auto& [key, value] : example.items())
        EXPECT_TRUE(map.at("properties").contains(key)) << key;
    EXPECT_EQ(map.at("properties").size(), example.size());
    const auto& names = map.at("properties").at("names");
    EXPECT_EQ(names.at("additionalProperties"), false);
    for (const auto& [key, value] : example.at("names").items())
        EXPECT_TRUE(names.at("properties").contains(key)) << key;
    EXPECT_EQ(names.at("properties").size(), example.at("names").size());
    const auto& dots = map.at("properties").at("dots");
    EXPECT_EQ(dots.at("additionalProperties"), false);
    for (const auto& [key, value] : example.at("dots").items())
        EXPECT_TRUE(dots.at("properties").contains(key)) << key;
    EXPECT_EQ(dots.at("properties").size(), example.at("dots").size());
    const auto& tide = map.at("properties").at("tide");
    EXPECT_EQ(tide.at("additionalProperties"), false);
    for (const auto& [key, value] : example.at("tide").items())
        EXPECT_TRUE(tide.at("properties").contains(key)) << key;
    EXPECT_EQ(tide.at("properties").size(), example.at("tide").size());
    const auto& dim = map.at("properties").at("dim");
    EXPECT_EQ(dim.at("additionalProperties"), false);
    for (const auto& [key, value] : example.at("dim").items())
        EXPECT_TRUE(dim.at("properties").contains(key)) << key;
    EXPECT_EQ(dim.at("properties").size(), example.at("dim").size());
    const auto& dial = map.at("properties").at("dial");
    EXPECT_EQ(dial.at("additionalProperties"), false);
    for (const auto& [key, value] : example.at("dial").items())
        EXPECT_TRUE(dial.at("properties").contains(key)) << key;
    EXPECT_EQ(dial.at("properties").size(), example.at("dial").size());
}

TEST(chart_map, a_layouts_adrift_mark_is_a_cross_at_a_ship_that_is_at_no_system_and_only_there) {
    auto l = map_layout();
    l.adrift_mark = 0x66;
    test::chart_rig rig;
    const auto font = test::chart_font();
    const auto crosses = [&](test::chart_rig& r, const chart_layout& with) {
        auto map = r.chart(with, true);
        map->set_map(map_parts(r));
        std::vector<call> found;
        for (const auto& c : record(*map, font))
            if (c.kind == "line" && c.colour == 0x66)
                found.push_back(c);
        return found;
    };
    // At HOME's own place there is no cross.
    EXPECT_TRUE(crosses(rig, l).empty());
    // Half way to EAST it is drawn, centred on the ship's place and twice a box wide.
    rig.ship = {50, 0, 20};
    const auto found = crosses(rig, l);
    ASSERT_EQ(found.size(), 2u);
    EXPECT_EQ(found[0].at[2] - found[0].at[0], 36);
    EXPECT_EQ(found[1].at[3] - found[1].at[1], 36);
    EXPECT_EQ((found[0].at[0] + found[0].at[2]) / 2, found[1].at[0]);
    EXPECT_EQ(found[0].at[1], (found[1].at[1] + found[1].at[3]) / 2);
    // A layout without the mark draws none.
    l.adrift_mark.reset();
    EXPECT_TRUE(crosses(rig, l).empty());
}

// ------------------------------------------------------------------ the journey told on the plain chart

namespace {

/// The plain layout of `moved_layout` with the journey's three lines placed.
chart_layout journey_layout() {
    auto l = moved_layout();
    l.plain.fuel_required = chart_layout::point{200, 30};
    l.plain.fuel_onboard = chart_layout::point{200, 40};
    l.plain.distance = chart_layout::point{200, 50};
    return l;
}

/// What the plain chart says of the journey: the text calls that start with one of the three
/// words, by the words.
std::map<std::string, call> told(screens::starmap_screen& map) {
    std::map<std::string, call> out;
    for (const auto& c : record(map, test::chart_font()))
        if (c.kind == "text")
            for (const char* words : {"FUEL TO CROSS: ", "FUEL ABOARD: ", "DISTANCE: "})
                if (c.text.rfind(words, 0) == 0)
                    out[words] = c;
    return out;
}

} // namespace

TEST(chart_layout, a_plain_chart_tells_the_fuel_the_journey_needs_the_fuel_aboard_and_the_distance) {
    test::chart_rig rig;
    auto map = rig.chart(journey_layout(), true);
    // Where the ship is at the chosen system nothing is told.
    EXPECT_TRUE(told(*map).empty());
    // EAST is the chosen one: it costs 8, the ship holds 37 and it lies a little over 100 off.
    ASSERT_TRUE(map->select(rig.systems[1]));
    auto says = told(*map);
    ASSERT_EQ(says.size(), 3u);
    EXPECT_EQ(says["FUEL TO CROSS: "].text, "FUEL TO CROSS: 8");
    EXPECT_EQ(says["FUEL TO CROSS: "].at[0], 200);
    EXPECT_EQ(says["FUEL TO CROSS: "].at[1], 30);
    EXPECT_EQ(says["FUEL ABOARD: "].text, "FUEL ABOARD: 37");
    EXPECT_EQ(says["FUEL ABOARD: "].at[1], 40);
    EXPECT_EQ(says["DISTANCE: "].at[1], 50);
    EXPECT_EQ(says["DISTANCE: "].text,
              "DISTANCE: " + std::to_string(static_cast<int>(
                                 std::sqrt(100.0 * 100.0 + 20.0 * 20.0))));
    const ui::theme toolkit;
    EXPECT_EQ(says["FUEL TO CROSS: "].colour, toolkit.text);
    // Another system: the other cost, with the same ship (the lines follow what is chosen).
    ASSERT_TRUE(map->select(rig.systems[2]));
    EXPECT_EQ(told(*map)["FUEL TO CROSS: "].text, "FUEL TO CROSS: 3");
}

TEST(chart_layout, a_journey_the_ship_has_not_the_fuel_for_is_told_in_the_warning_colour) {
    test::chart_rig rig;
    auto layout = journey_layout();
    auto map = rig.chart(layout, true);
    ASSERT_TRUE(map->select(rig.systems[1])); // (it costs 8)
    const auto fuel_now = [&](screens::starmap_screen& chart, int fuel) {
        chart.set_state([&rig, fuel] {
            screens::starmap_screen::state s;
            s.ship = rig.ship, s.here = rig.here;
            s.instruments.fuel = fuel;
            return s;
        });
    };
    const ui::theme toolkit;
    EXPECT_NE(toolkit.warning, toolkit.text);
    EXPECT_NE(toolkit.warning, toolkit.highlight);
    fuel_now(*map, 8); // exactly enough
    EXPECT_EQ(told(*map)["FUEL TO CROSS: "].colour, toolkit.text);
    fuel_now(*map, 7);
    auto says = told(*map);
    EXPECT_EQ(says["FUEL TO CROSS: "].colour, toolkit.warning);
    EXPECT_EQ(says["FUEL TO CROSS: "].text, "FUEL TO CROSS: 8");
    // Only the fuel the journey needs is warned of.
    EXPECT_EQ(says["FUEL ABOARD: "].colour, toolkit.text);
    EXPECT_EQ(says["FUEL ABOARD: "].text, "FUEL ABOARD: 7");
    // A layout may name the colour.
    layout.plain.warning_colour = 77;
    auto own = rig.chart(layout, true);
    fuel_now(*own, 0);
    ASSERT_TRUE(own->select(rig.systems[1]));
    EXPECT_EQ(told(*own)["FUEL TO CROSS: "].colour, 77);
}

TEST(chart_layout, the_games_words_stand_before_the_numbers_of_the_journey) {
    test::chart_rig rig;
    auto map = rig.chart(journey_layout(), true);
    ASSERT_TRUE(map->select(rig.systems[1]));
    map->set_journey_words({"NEEDED ", "ABOARD ", "FAR "});
    std::map<std::string, std::string> said;
    for (const auto& c : record(*map, test::chart_font()))
        if (c.kind == "text")
            said[c.text.substr(0, c.text.find(' '))] = c.text;
    EXPECT_EQ(said["NEEDED"], "NEEDED 8");
    EXPECT_EQ(said["ABOARD"], "ABOARD 37");
    EXPECT_EQ(said["FAR"].rfind("FAR ", 0), 0u);
}

TEST(chart_layout, a_plain_layout_without_the_journey_places_tells_nothing_of_it) {
    test::chart_rig rig;
    auto map = rig.chart(moved_layout(), true);
    ASSERT_TRUE(map->select(rig.systems[1]));
    EXPECT_TRUE(told(*map).empty());
    // One place alone tells one line.
    auto only = moved_layout();
    only.plain.fuel_onboard = chart_layout::point{200, 40};
    auto one = rig.chart(only, true);
    ASSERT_TRUE(one->select(rig.systems[1]));
    const auto says = told(*one);
    ASSERT_EQ(says.size(), 1u);
    EXPECT_EQ(says.begin()->first, "FUEL ABOARD: ");
    // (The original games' layout places none of the journey's lines.)
    const auto& o = screens::original_chart_layout();
    EXPECT_FALSE(o.plain.fuel_required);
    EXPECT_FALSE(o.plain.fuel_onboard);
    EXPECT_FALSE(o.plain.distance);
    EXPECT_FALSE(o.plain.warning_colour);
}

TEST(chart_layout, a_file_places_the_journey_and_refuses_what_is_wrong_by_name) {
    const auto read = supply::read_chart_layout(
        R"({"plain": {"fuel_required": {"x": 200, "y": 30}, "fuel_onboard": {"x": 200, "y": 40},
            "distance": {"x": 5, "y": 6}, "warning_colour": 249}})",
        "layouts/chart.json");
    ASSERT_TRUE(read) << read.error().message;
    ASSERT_TRUE(read->plain.fuel_required);
    EXPECT_EQ(*read->plain.fuel_required, (chart_layout::point{200, 30}));
    EXPECT_EQ(*read->plain.fuel_onboard, (chart_layout::point{200, 40}));
    EXPECT_EQ(*read->plain.distance, (chart_layout::point{5, 6}));
    EXPECT_EQ(read->plain.warning_colour, std::optional<int>(249));
    // (A file without them has none.)
    const auto none =
        supply::read_chart_layout(R"({"plain": {"title": {"x": 1, "y": 2}}})", "a.json");
    ASSERT_TRUE(none) << none.error().message;
    EXPECT_FALSE(none->plain.fuel_required);
    EXPECT_FALSE(none->plain.warning_colour);
    for (const auto& [text, place] : std::vector<std::pair<std::string, std::string>>{
             {R"({"plain": {"fuel_required": {"x": 1}}})", "plain.fuel_required: 'y' is needed"},
             {R"({"plain": {"fuel_onboard": {"x": 1, "y": 2, "z": 3}}})",
              "plain.fuel_onboard: there is nothing called 'z'"},
             {R"({"plain": {"distance": {"x": "a", "y": 2}}})", "plain.distance: 'x'"},
             {R"({"plain": {"distance": {"x": 400, "y": 2}}})",
              "plain.distance: lies outside 320 by 200"},
             {R"({"plain": {"warning_colour": 256}})", "plain: 'warning_colour' must be a colour"},
             {R"({"plain": {"warning": 3}})", "plain: there is nothing called 'warning'"}}) {
        const auto bad = supply::read_chart_layout(text, "layouts/chart.json");
        ASSERT_FALSE(bad) << text;
        EXPECT_NE(bad.error().message.find(place), std::string::npos) << bad.error().message;
    }
}

TEST(chart_layout, the_schema_has_the_journeys_places_and_the_warning_colour_in_the_plain_chart) {
    const auto schema = nlohmann::json::parse(
        read_text(source_dir + "/docs/modding/schemas/chart_layout.schema.json"));
    const auto& plain = schema.at("properties").at("plain").at("properties");
    for (const char* key : {"fuel_required", "fuel_onboard", "distance", "warning_colour"})
        EXPECT_TRUE(plain.contains(key)) << key;
}

// ---------------------------------------------------------------------------------------------
// The chart's `mode`: which chart draws, said by the layout.
// ---------------------------------------------------------------------------------------------

namespace {

/// What a chart of the flying example pack (a cockpit, five chart labels, a map) is.
struct chart_seen {
    bool loaded = false;
    bool is_map = false;
    bool is_space = false; ///< and that in three dimensions
    long sprites = 0;
    std::string errors;
};

/// The chart of the example with the layout's `mode` left out and its keys changed by `edit`, and
/// the chart labels cut to `labels` of them (0: left as they are).
chart_seen chart_with(const std::function<void(nlohmann::json&)>& edit, std::size_t labels = 0) {
    chart_seen seen;
    const auto dir = starspeed::test_files::temp_root() / "starspeed_chart_mode_test";
    const auto copy = starspeed::test_files::temp_root() / "starspeed_chart_mode_pack";
    std::filesystem::remove_all(dir);
    std::filesystem::remove_all(copy);
    std::filesystem::create_directories(dir);
    // (A copy of the pack: the chart words are changed by a layer over them, which may not shorten the list.)
    std::filesystem::copy(source_dir + "/packs/examples/small-flight", copy,
                          std::filesystem::copy_options::recursive);
    auto layout = nlohmann::json::parse(read_text((copy / "layouts/chart.json").string()));
    layout.erase("mode");
    edit(layout);
    std::ofstream(copy / "layouts/chart.json") << layout.dump();
    if (labels != 0) {
        auto words = nlohmann::json::parse(read_text((copy / "content/screen_words.json").string()));
        auto& list = words["chart"]["labels"];
        list.erase(list.begin() + static_cast<long>(labels), list.end());
        std::ofstream(copy / "content/screen_words.json") << words.dump();
    }
    vfs::vfs files;
    auto own = vfs::directory_source::open(copy.string());
    if (!own)
        return seen;
    files.mount("pack", std::move(*own));
    testing::internal::CaptureStderr();
    auto loaded = pack::load_pack(files, dir);
    if (!loaded) {
        seen.errors = testing::internal::GetCapturedStderr() + loaded.error().message;
        return seen;
    }
    const auto chart = loaded->campaign->begin_new_game(1);
    auto* const map = dynamic_cast<screens::starmap_screen*>(chart.get());
    if (map) {
        seen.loaded = true;
        seen.is_map = map->is_map();
        seen.is_space = map->is_space();
        const auto calls = record(*map, test::chart_font());
        seen.sprites =
            std::ranges::count_if(calls, [](const call& c) { return c.kind == "sprite"; });
    }
    seen.errors = testing::internal::GetCapturedStderr();
    return seen;
}

} // namespace

TEST(chart_mode, without_a_mode_the_map_draws_when_the_layout_has_one_as_before) {
    const auto seen = chart_with([](nlohmann::json&) {});
    ASSERT_TRUE(seen.loaded) << seen.errors;
    EXPECT_TRUE(seen.is_map);
    EXPECT_EQ(seen.sprites, 1);
}

TEST(chart_mode, without_a_mode_and_a_map_the_cockpit_draws_with_four_labels_else_the_list) {
    const auto no_map = [](nlohmann::json& layout) { layout.erase("map"); };
    const auto cockpit = chart_with(no_map);
    ASSERT_TRUE(cockpit.loaded) << cockpit.errors;
    EXPECT_FALSE(cockpit.is_map);
    EXPECT_GE(cockpit.sprites, 1) << "the cockpit's picture is drawn";
    EXPECT_EQ(cockpit.errors, "") << "nothing is said of a choice nobody made";
    const auto list = chart_with(no_map, 3);
    ASSERT_TRUE(list.loaded) << list.errors;
    EXPECT_FALSE(list.is_map);
    EXPECT_EQ(list.sprites, 0);
    EXPECT_EQ(list.errors, "");
}

TEST(chart_mode, map_draws_the_map) {
    const auto seen = chart_with([](nlohmann::json& layout) { layout["mode"] = "map"; });
    ASSERT_TRUE(seen.loaded) << seen.errors;
    EXPECT_TRUE(seen.is_map);
    EXPECT_EQ(seen.sprites, 1);
}

TEST(chart_mode, space_draws_the_map_in_three_dimensions_and_says_so_when_its_picture_is_missing) {
    const auto seen = chart_with([](nlohmann::json& layout) { layout["mode"] = "space"; });
    ASSERT_TRUE(seen.loaded) << seen.errors;
    EXPECT_TRUE(seen.is_space);
    EXPECT_EQ(seen.sprites, 1);
    EXPECT_EQ(seen.errors, "");
    EXPECT_FALSE(chart_with([](nlohmann::json& layout) { layout["mode"] = "map"; }).is_space);
    const auto none = chart_with([](nlohmann::json& layout) {
        layout["mode"] = "space";
        layout["map"]["picture"] = "nowhere";
    });
    ASSERT_TRUE(none.loaded) << none.errors;
    EXPECT_FALSE(none.is_map);
    EXPECT_EQ(none.sprites, 0) << "the list";
    EXPECT_NE(none.errors.find("the chart has no picture pictures/nowhere.png"), std::string::npos)
        << none.errors;
}

TEST(chart_mode, plain_draws_the_list_though_the_game_has_a_map_and_a_cockpit) {
    const auto seen = chart_with([](nlohmann::json& layout) { layout["mode"] = "plain"; });
    ASSERT_TRUE(seen.loaded) << seen.errors;
    EXPECT_FALSE(seen.is_map);
    EXPECT_EQ(seen.sprites, 0);
    EXPECT_EQ(seen.errors, "");
}

TEST(chart_mode, cockpit_draws_the_cockpit_chart_though_the_layout_has_a_map) {
    const auto seen = chart_with([](nlohmann::json& layout) { layout["mode"] = "cockpit"; });
    ASSERT_TRUE(seen.loaded) << seen.errors;
    EXPECT_FALSE(seen.is_map);
    EXPECT_GE(seen.sprites, 1);
    EXPECT_EQ(seen.errors, "");
}

TEST(chart_mode, cockpit_with_too_few_labels_draws_the_list_and_says_so) {
    const auto seen = chart_with([](nlohmann::json& layout) { layout["mode"] = "cockpit"; }, 3);
    ASSERT_TRUE(seen.loaded) << seen.errors;
    EXPECT_FALSE(seen.is_map);
    EXPECT_EQ(seen.sprites, 0);
    EXPECT_NE(seen.errors.find("\"mode\": \"cockpit\""), std::string::npos) << seen.errors;
}

TEST(chart_mode, map_whose_picture_is_missing_draws_the_list_and_not_the_cockpit_chart) {
    const auto seen = chart_with([](nlohmann::json& layout) {
        layout["mode"] = "map";
        layout["map"]["picture"] = "nowhere";
    });
    ASSERT_TRUE(seen.loaded) << seen.errors;
    EXPECT_FALSE(seen.is_map);
    EXPECT_EQ(seen.sprites, 0);
    EXPECT_NE(seen.errors.find("the chart has no picture pictures/nowhere.png"), std::string::npos)
        << seen.errors;
    // (Without a mode the same layout falls back to the cockpit's chart, as ever.)
    const auto implicit =
        chart_with([](nlohmann::json& layout) { layout["map"]["picture"] = "nowhere"; });
    ASSERT_TRUE(implicit.loaded) << implicit.errors;
    EXPECT_GE(implicit.sprites, 1);
}

TEST(chart_mode, the_reader_takes_the_four_names_and_refuses_the_rest_by_name) {
    for (const auto& [name, kind] : {std::pair{"plain", chart_layout::mode_kind::plain},
                                     std::pair{"map", chart_layout::mode_kind::map},
                                     std::pair{"space", chart_layout::mode_kind::space},
                                     std::pair{"cockpit", chart_layout::mode_kind::cockpit}}) {
        const auto read = supply::read_chart_layout(
            std::string(R"({"map": {"picture": "m"}, "mode": ")") + name + R"("})", "a.json");
        ASSERT_TRUE(read) << name << ": " << read.error().message;
        EXPECT_EQ(read->mode, std::optional(kind));
    }
    const auto none = supply::read_chart_layout("{}", "a.json");
    ASSERT_TRUE(none);
    EXPECT_FALSE(none->mode) << "no mode is the original games' choosing";
    for (const auto& [text, place] : std::vector<std::pair<std::string, std::string>>{
             {R"({"mode": "list"})",
              "a.json: mode: must be \"plain\", \"map\", \"space\" or \"cockpit\""},
             {R"({"mode": 3})",
              "a.json: mode: must be \"plain\", \"map\", \"space\" or \"cockpit\""},
             {R"({"mode": "space"})", "a.json: mode: is \"space\" and the layout has no 'map'"},
             {R"({"mode": "map"})", "a.json: mode: is \"map\" and the layout has no 'map'"}}) {
        const auto bad = supply::read_chart_layout(text, "a.json");
        ASSERT_FALSE(bad) << text;
        EXPECT_NE(bad.error().message.find(place), std::string::npos) << bad.error().message;
    }
}

TEST(chart_mode, the_schema_names_the_mode_and_its_four_values) {
    const auto schema = nlohmann::json::parse(
        read_text(source_dir + "/docs/modding/schemas/chart_layout.schema.json"));
    const auto& mode = schema.at("properties").at("mode");
    EXPECT_EQ(mode.at("enum"), nlohmann::json::parse(R"(["plain", "map", "space", "cockpit"])"));
}

TEST(chart_map, colours_of_no_entry_are_read_and_drawn_over_the_picture_as_it_was) {
    const content::rgb gold{240, 201, 61}, rust{151, 71, 41}, teal{20, 140, 150};
    const ui::colour_names names{{"gold", gold}};
    const auto read = supply::read_chart_layout(
        R"({"marks": {"course": "gold"}, "bar": {"colour": [151, 71, 41]}})", "x.json", &names);
    ASSERT_TRUE(read) << read.error().message;
    EXPECT_EQ(read->course_colour, ui::own_colour(gold));
    EXPECT_EQ(read->bar_colour, ui::own_colour(rust));
    EXPECT_FALSE(supply::read_chart_layout(R"({"marks": {"course": "tin"}})", "x.json", &names));
    auto l = map_layout();
    l.map->title_colour = ui::own_colour(gold);
    l.bar_colour = ui::own_colour(rust);
    test::chart_rig rig;
    auto map = rig.chart(l, true);
    auto parts = map_parts(rig);
    auto picture = std::make_shared<content::image>(*parts.picture);
    for (int i = 0; i < 256; ++i)
        picture->pal->colors[static_cast<std::size_t>(i)] = {static_cast<std::uint8_t>(i), 3, 5};
    parts.picture = picture;
    map->set_map(std::move(parts));
    screens::chart_overlay put;
    put.marks.push_back({rig.systems[1], "ABC", ui::own_colour(teal), 5, 0x75});
    map->set_overlay([&put] { return put; });
    render::indexed_renderer r(l.space);
    draw_on(r, *map, test::chart_font());
    const auto& shown = r.screen_image();
    const auto count = [&](const content::rgb& c) {
        return std::ranges::count_if(shown.pixels,
                                     [&](std::uint8_t p) { return shown.pal->colors[p] == c; });
    };
    EXPECT_GT(count(gold), 0) << "the title";
    EXPECT_GT(count(teal), 0) << "the mark";
    EXPECT_EQ(shown.pal->colors[shown.pixels[std::size_t{10} * 800 + 8]], picture->pal->colors[7]);
}

TEST(chart_map, a_marks_own_colour_is_kept_by_a_saved_game_and_a_damaged_one_is_no_colour_past_it) {
    screens::chart_mark mark;
    mark.text = "SAFE", mark.colour = ui::own_colour({20, 140, 150}), mark.name_colour = 7;
    const auto text = screens::text_of_mark(mark);
    const auto back = screens::mark_of_text(text);
    EXPECT_EQ(back.colour, mark.colour);
    EXPECT_EQ(back.name_colour, 7);
    for (const char* damaged : {"999999999", "-5", "300"}) {
        auto bad = text;
        const auto own = std::to_string(mark.colour);
        ASSERT_NE(bad.find(own), std::string::npos) << text;
        bad.replace(bad.find(own), own.size(), damaged);
        const auto got = screens::mark_of_text(bad).colour;
        EXPECT_TRUE(ui::is_own_colour(got) || (got >= -1 && got <= 255)) << damaged << " " << got;
    }
}
