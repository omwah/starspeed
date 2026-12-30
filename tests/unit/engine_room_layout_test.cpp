// The engine room laid out by its record: every element is drawn and hit where the record puts
// it, in a space of any size; the record's reader refuses what it does not know; a pack gives a
// record and is offered the room.
#include "ext/context.h"
#include "ext/event_bus.h"
#include "ext/registry.h"
#include "formats/modern/png.h"
#include "games/common/campaign/campaign.h"
#include "games/common/campaign/default_rules.h"
#include "games/common/campaign/game_data_files.h"
#include "games/common/campaign/screen_parts.h"
#include "games/common/campaign/subsystem_services.h"
#include "games/common/combat/ship_model.h"
#include "games/common/hooks/game_data.h"
#include "games/common/hooks/ship_rules.h"
#include "games/common/present/presentation.h"
#include "games/common/screens/engine_room.h"
#include "games/common/screens/picture_slice.h"
#include "games/common/session.h"
#include "games/common/trade/item_table.h"
#include "games/common/ui/colour_places.h"
#include "games/common/ui/ui.h"
#include "games/dos16/present/original_presentation.h"
#include "games/dos16/supply/original_engine_room.h"
#include "games/wide/pack/pack_content.h"
#include "games/wide/pack/pack_game.h"
#include "games/wide/pack/withheld_screens.h"
#include "games/wide/present/mesh_painter.h"
#include "render/indexed_renderer.h"
#include "render/two_plane_renderer.h"
#include "temp_root.h"
#include "vfs/vfs.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <functional>
#include <gtest/gtest.h>
#include <memory>
#include <nlohmann/json.hpp>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>
#include <vector>

using namespace starspeed;
namespace sc = starspeed::games::screens;
using layout = sc::engine_room_layout;

namespace {

/// A font of 4-pixel-wide glyphs, every pixel set.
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

constexpr int a_pictures = 16, b_pictures = 8;

/// Picture `i` of a sheet is `3 + i` wide and `h` high, side by side from the left, so a drawn
/// picture's size says which it is.
std::vector<layout::cut> cuts(int count, int h) {
    std::vector<layout::cut> out;
    int x = 0;
    for (int i = 0; i < count; ++i) {
        out.push_back({x, 0, 3 + i, h});
        x += 3 + i;
    }
    return out;
}

/// A sheet whose every pixel is drawn (no index 0).
std::shared_ptr<const content::image> sheet(int w, int h, int colour) {
    content::image i;
    i.width = w, i.height = h;
    i.pixels.assign(static_cast<std::size_t>(w * h), static_cast<std::uint8_t>(colour));
    return std::make_shared<const content::image>(std::move(i));
}

/// A room laid out in 320x200 with every kind of element: places of each style (one with a line),
/// places that can be lit up, lights, the eleven columns, picks of three groups and two named
/// parts. Each element is at a place of its own, at least 40 units from the right and bottom.
layout plain_layout() {
    layout l;
    l.pictures = {"room", "parts", "marks", {}};
    l.text_font = {"body", 0};
    l.clear = 0;
    l.backdrop_at = {0, 0};
    l.cuts_a = cuts(a_pictures, 2);
    l.cuts_b = cuts(b_pictures, 3);
    l.offset_a = {1, 1};
    l.offset_b = {1, 1};
    // Lists of one frame each: list n stands at picture 2n and moves through 2n + 1.
    for (int n = 0; n < 4; ++n)
        l.lists.push_back({2 * n, 0, {2 * n + 1}});
    const auto place = [](int group, int slot, int x, int y, layout::style how, int ghost) {
        layout::place p;
        p.group = group, p.slot = slot, p.at = {x, y}, p.how = how, p.ghost = ghost;
        return p;
    };
    auto p0 = place(1, 0, 10, 10, layout::style::animated, 0);
    p0.checked = true, p0.flash = 0, p0.lists = {0, -1, -1};
    auto p1 = place(1, 1, 50, 10, layout::style::animated, 1);
    p1.lists = {0, -1, -1};
    p1.rule = layout::line{50, 60, 30, 7};
    auto p2 = place(2, 0, 90, 10, layout::style::kinds, 2);
    p2.checked = true, p2.lists = {1, 2, 3};
    auto p3 = place(2, 1, 130, 10, layout::style::fixed, 3);
    p3.fixed = 8;
    auto p4 = place(4, 6, 170, 10, layout::style::animated, 4);
    p4.only_one = true, p4.flash = 1, p4.lists = {0, -1, -1};
    l.board = {p0, p1, p2, p3, p4};
    l.flash_lit = 5, l.flash_hit = 6;
    l.lights.places = {{10, 60}, {30, 60}, {50, 60}};
    l.lights.lit = {{10, 60}, {50, 60}};
    l.lights.off = 9, l.lights.on = 10, l.lights.cycle = 4;
    for (int c = 0; c < layout::spare_columns; ++c) {
        auto& column = l.columns[static_cast<std::size_t>(c)];
        // (Next columns are 30 apart down, so that none moved lies over another.)
        const int x = 10 + 26 * c, y = 70 + (c % 2) * 30;
        column.area = layout::box{x, y, x + 9, y + 9};
        for (int r = 0; r < layout::spare_rows; ++r)
            column.cells[static_cast<std::size_t>(r)] = layout::cell{{x, 130 + 12 * r}, 11 + r};
        column.tiers = {{"bolt ", "bolts"}};
    }
    l.columns[1].tiers = {{"nut ", "nuts"}, {"cog ", "cogs"}};
    l.columns[5].follows_row = true;
    l.picks[1] = {{{10, 150, 19, 159}, 0, 0}, {{30, 150, 39, 159}, 1, 1}};
    l.picks[2] = {{{50, 150, 59, 159}, 0, 2}};
    l.picks[4] = {{{70, 150, 79, 159}, 6, 3}};
    l.pick_order = {1, 2, 3, 4, 0};
    l.zones = {{{250, 10, 259, 19}, "HULL"}, {{250, 40, 259, 49}, "CORE"}};
    l.zone_name = {100, 60, 150, 3};
    l.listing = {{100, 140}, 6, 2, 10, " ... "};
    l.key_step = 7;
    l.pointer_start = {5, 5};
    return l;
}

/// The offset of the `n`th element: each different, none a multiple of the others or of the
/// key step, and larger than a pick's box (so a box moved is clear of where it was).
layout::point offset(int n) {
    return {11 + (n * 7) % 23, 11 + (n * 5) % 17};
}

layout::point moved(layout::point p, int n) {
    return {p.x + offset(n).x, p.y + offset(n).y};
}
layout::box moved(layout::box b, int n) {
    return {b.x0 + offset(n).x, b.y0 + offset(n).y, b.x1 + offset(n).x, b.y1 + offset(n).y};
}

/// The same room with every element moved by an offset of its own, and the sheets' offsets and
/// the key step changed.
layout moved_layout() {
    auto l = plain_layout();
    int n = 0;
    l.backdrop_at = moved(l.backdrop_at, n++);
    l.offset_a = {2, 3};
    l.offset_b = {3, 2};
    for (auto& p : l.board) {
        p.at = moved(p.at, n++);
        if (p.rule) {
            const auto o = offset(n++);
            p.rule =
                layout::line{p.rule->x0 + o.x, p.rule->x1 + o.x, p.rule->y + o.y, p.rule->colour};
        }
    }
    for (auto& p : l.lights.places)
        p = moved(p, n++);
    for (auto& p : l.lights.lit)
        p = moved(p, n++);
    // (A lit light stays on one of the lights.)
    l.lights.lit = {l.lights.places[0], l.lights.places[2]};
    for (auto& c : l.columns) {
        c.area = moved(*c.area, n++);
        for (auto& cell : c.cells)
            cell->at = moved(cell->at, n++);
    }
    for (auto& group : l.picks)
        for (auto& p : group)
            p.area = moved(p.area, n++);
    for (auto& z : l.zones)
        z.area = moved(z.area, n++);
    const auto z = offset(n++);
    l.zone_name.x += z.x, l.zone_name.y += z.y;
    l.listing.at = moved(l.listing.at, n++);
    l.listing.step = 9;
    l.key_step = 5;
    l.pointer_start = moved(l.pointer_start, n++);
    return l;
}

sc::engine_room::assets loaded(const layout& l) {
    sc::engine_room::assets a;
    static_cast<layout&>(a) = l;
    a.backdrop = sheet(8, 8, 1);
    a.sheet_a = sheet(400, 4, 20);
    a.sheet_b = sheet(400, 4, 30);
    for (int i = 0; i < 256; ++i)
        a.palette.colors[static_cast<std::size_t>(i)] = {static_cast<std::uint8_t>(i),
                                                         static_cast<std::uint8_t>(255 - i),
                                                         static_cast<std::uint8_t>(i / 2)};
    a.font = small_font();
    return a;
}

/// One thing drawn: a picture (its corner and size), a line or words.
struct drawn {
    char what;
    int x, y, w, h;
    std::string text;
    friend bool operator<(const drawn& a, const drawn& b) {
        return std::tie(a.what, a.x, a.y, a.w, a.h, a.text) <
               std::tie(b.what, b.x, b.y, b.w, b.h, b.text);
    }
    friend bool operator==(const drawn&, const drawn&) = default;
};

/// The indexed renderer, noting each picture, line and piece of words drawn.
class recording_renderer final : public render::renderer {
public:
    std::vector<drawn> seen;
    std::vector<content::image> pictures; ///< every picture drawn, as it was given

    void begin_frame(const core::layout_space& space) override { below_.begin_frame(space); }
    render::page_id create_page() override { return below_.create_page(); }
    void destroy_page(render::page_id page) override { below_.destroy_page(page); }
    void clear(render::page_id page, render::color_index color) override {
        below_.clear(page, color);
    }
    void show(render::page_id page) override { below_.show(page); }
    void swap_with_screen(render::page_id page) override { below_.swap_with_screen(page); }
    void set_palette(int first, std::span<const content::rgb> colors) override {
        below_.set_palette(first, colors);
    }
    const content::palette& palette() const override { return below_.palette(); }
    render::color_index get_pixel(render::page_id page, int x, int y) const override {
        return below_.get_pixel(page, x, y);
    }
    void plot(const render::view& v, const render::pen& p, int x, int y) override {
        below_.plot(v, p, x, y);
    }
    void line(const render::view& v, const render::pen& p, int x0, int y0, int x1,
              int y1) override {
        seen.push_back({'l', x0, y0, x1, y1, std::to_string(p.color)});
        below_.line(v, p, x0, y0, x1, y1);
    }
    void fill_spans(const render::view& v, render::color_index color, int y0, int y1,
                    std::span<const std::uint16_t> left,
                    std::span<const std::uint16_t> right) override {
        below_.fill_spans(v, color, y0, y1, left, right);
    }
    void fill_rect(const render::view& v, const render::pen& p, const render::rect& r) override {
        below_.fill_rect(v, p, r);
    }
    void replace_color(const render::view& v, const render::rect& r, render::color_index from,
                       render::color_index to) override {
        below_.replace_color(v, r, from, to);
    }
    void copy_rect(const render::view& src, int sx, int sy, int w, int h, const render::view& dst,
                   int dx, int dy) override {
        below_.copy_rect(src, sx, sy, w, h, dst, dx, dy);
    }
    std::optional<render::rect> draw_sprite(const render::view& v, int x, int y,
                                            const content::image& sprite) override {
        seen.push_back({'p', x, y, sprite.width, sprite.height, {}});
        pictures.push_back(sprite);
        return below_.draw_sprite(v, x, y, sprite);
    }
    std::optional<render::rect> draw_sprite_scaled(const render::view& v, int x, int y, int w,
                                                   int h, const content::image& sprite) override {
        return below_.draw_sprite_scaled(v, x, y, w, h, sprite);
    }
    int draw_text(const render::view& v, const content::font& font, render::text_style& style,
                  int x, int y, std::string_view text, unsigned clipping) override {
        seen.push_back({'t', x, y, style.fg, 0, std::string(text)});
        return below_.draw_text(v, font, style, x, y, text, clipping);
    }
    int text_width(const content::font& font, std::string_view text) const override {
        return below_.text_width(font, text);
    }
    const content::image& screen_image() override { return below_.screen_image(); }
    content::image snapshot() override { return below_.snapshot(); }

private:
    render::indexed_renderer below_;
};

/// Sets every slot of the ship's groups.
void every_slot(games::combat::ship_systems& ship, int fitted, int working, int stamp) {
    for (int g = 0; g < games::combat::ship_systems::group_count; ++g)
        for (int s = 0; s < games::combat::ship_systems::group_size[static_cast<std::size_t>(g)];
             ++s) {
            ship.fitted_at(g, s) = static_cast<std::uint8_t>(fitted);
            ship.working_at(g, s) = static_cast<std::uint8_t>(working);
            ship.stamp_at(g, s) = static_cast<std::uint8_t>(stamp);
        }
}

/// A picture of the first or second sheet drawn at a place.
drawn picture_a(const layout& l, layout::point at, int picture) {
    return {'p', at.x + l.offset_a.x, at.y + l.offset_a.y, 3 + picture, 2, {}};
}
drawn picture_b(const layout& l, layout::point at, int picture) {
    return {'p', at.x + l.offset_b.x, at.y + l.offset_b.y, 3 + picture, 3, {}};
}

/// What the room of `l` must draw, for each of three ships, in its first three frames: the
/// backdrop, the board's places, the line, the lights and the spares.
std::vector<drawn> expected(const layout& l, int state, int frame_no) {
    std::vector<drawn> out{{'p', l.backdrop_at.x, l.backdrop_at.y, 8, 8, {}}};
    const auto& b = l.board;
    if (state == 0) { // every slot fitted with kind 1 and working
        out.push_back(picture_a(l, b[0].at, 1));
        out.push_back(picture_a(l, b[1].at, 1));
        out.push_back(picture_a(l, b[2].at, 3));
        out.push_back(picture_a(l, b[3].at, 8));
        out.push_back(picture_a(l, b[4].at, 1));
    } else if (state == 1) {                     // every slot fitted with kind 2 and not working
        out.push_back(picture_a(l, b[0].at, 0)); // (checked: stands still)
        out.push_back(picture_a(l, b[1].at, 1));
        out.push_back(picture_a(l, b[2].at, 4)); // (the second kind's list, standing)
        out.push_back(picture_a(l, b[3].at, 8));
        out.push_back(picture_b(l, b[4].at, l.flash_hit)); // (only kind 1 is shown: knocked out)
    } else { // nothing fitted, every slot hit, the first place lit up
        out.push_back(picture_b(l, b[0].at, l.flash_lit));
        out.push_back(picture_b(l, b[1].at, b[1].ghost));
        out.push_back(picture_b(l, b[2].at, b[2].ghost));
        out.push_back(picture_b(l, b[3].at, b[3].ghost));
        out.push_back(picture_b(l, b[4].at, l.flash_hit));
    }
    out.push_back({'l', b[1].rule->x0, b[1].rule->y, b[1].rule->x1, b[1].rule->y,
                   std::to_string(b[1].rule->colour)});
    for (const auto& p : l.lights.places)
        out.push_back(picture_a(l, p, l.lights.off));
    if (frame_no < static_cast<int>(l.lights.lit.size()))
        out.push_back(picture_a(l, l.lights.lit[static_cast<std::size_t>(frame_no)], l.lights.on));
    for (const auto& c : l.columns) // (row 0 of each column holds one)
        out.push_back(picture_a(l, c.cells[0]->at, c.cells[0]->picture));
    return out;
}

games::combat::ship_systems ship_in(int state) {
    games::combat::ship_systems ship;
    if (state == 0)
        every_slot(ship, 1, 1, 0);
    else if (state == 1)
        every_slot(ship, 2, 0, 1);
    else
        every_slot(ship, 0, 0, 1);
    for (int c = 0; c < layout::spare_columns; ++c)
        ship.spares[static_cast<std::size_t>(c)] = 1;
    ship.spares[1 + layout::spare_columns] = 4; // (the second tier of the second column: four)
    return ship;
}

std::vector<drawn> sorted(std::vector<drawn> v) {
    std::sort(v.begin(), v.end());
    return v;
}

layout::point centre(const layout::box& b) {
    return {(b.x0 + b.x1) / 2, (b.y0 + b.y1) / 2};
}

/// Draws the room's first frames for each ship and checks what is drawn, and checks the words
/// under the pointer and what each pick and column is hit at.
void check_drawn_and_hit(const layout& l) {
    const sc::engine_room room(loaded(l));
    for (int state = 0; state < 3; ++state) {
        auto ship = ship_in(state);
        auto an = room.start();
        an.flash[0] = state == 2 ? 1 : 0;
        for (int f = 0; f < 3; ++f) {
            recording_renderer r;
            room.draw(r, ship, an, -100, -100);
            EXPECT_EQ(sorted(r.seen), sorted(expected(l, state, f)))
                << "ship " << state << " frame " << f;
        }
    }
    // The words: a column of one tier, one of two, one that follows its row, and a named part.
    auto ship = ship_in(0);
    const auto words_at = [&](layout::point p) {
        auto an = room.start();
        recording_renderer r;
        room.draw(r, ship, an, p.x, p.y);
        std::vector<drawn> words;
        for (const auto& d : r.seen)
            if (d.what == 't')
                words.push_back(d);
        return words;
    };
    const auto& li = l.listing;
    EXPECT_EQ(words_at(centre(*l.columns[0].area)),
              (std::vector<drawn>{
                  {'t', li.at.x, li.at.y, li.shown_colour, 0, "1" + li.separator + "bolt "}}));
    EXPECT_EQ(words_at(centre(*l.columns[1].area)),
              (std::vector<drawn>{
                  {'t', li.at.x, li.at.y, li.shown_colour, 0, "1" + li.separator + "nut "},
                  {'t', li.at.x, li.at.y + li.step, li.colour, 0, "4" + li.separator + "cogs"}}));
    EXPECT_EQ(words_at(centre(*l.columns[5].area)),
              (std::vector<drawn>{
                  {'t', li.at.x, li.at.y, li.shown_colour, 0, "1" + li.separator + "bolt "}}));
    const int width = render::indexed_renderer{}.text_width(small_font(), "CORE");
    EXPECT_EQ(words_at(centre(l.zones[1].area)),
              (std::vector<drawn>{{'t', l.zone_name.x + (l.zone_name.width - width) / 2,
                                   l.zone_name.y, l.zone_name.colour, 0, "CORE"}}));
    EXPECT_TRUE(words_at({l.space.width - 1, l.space.height - 1}).empty());
    // The hits.
    for (int g = 0; g < layout::groups; ++g)
        for (const auto& p : l.picks[static_cast<std::size_t>(g)]) {
            const auto hit = room.at(centre(p.area).x, centre(p.area).y);
            EXPECT_EQ(hit.what, sc::engine_room::target::kind::slot);
            EXPECT_EQ(hit.group, g);
            EXPECT_EQ(hit.slot, p.slot);
            EXPECT_EQ(hit.column, p.column);
            // (Both corners are in.)
            EXPECT_EQ(room.at(p.area.x0, p.area.y0).slot, p.slot);
            EXPECT_EQ(room.at(p.area.x1, p.area.y1).slot, p.slot);
            EXPECT_EQ(room.at(p.area.x1 + 1, p.area.y1).what, sc::engine_room::target::kind::none);
        }
    for (int c = 0; c < layout::spare_columns; ++c) {
        const auto at = centre(*l.columns[static_cast<std::size_t>(c)].area);
        const auto hit = room.at(at.x, at.y);
        EXPECT_EQ(hit.what, sc::engine_room::target::kind::spares);
        EXPECT_EQ(hit.column, c);
    }
}

} // namespace

TEST(engine_room_layout, each_element_is_drawn_and_hit_where_the_record_puts_it) {
    check_drawn_and_hit(plain_layout());
}

TEST(engine_room_layout,
     each_element_moved_by_an_offset_of_its_own_is_drawn_and_hit_at_its_new_place) {
    const auto plain = plain_layout(), moved = moved_layout();
    check_drawn_and_hit(moved);
    // Nothing is where it was: a pick, a column or a part named is not found at its old place.
    const sc::engine_room room(loaded(moved));
    for (int g = 0; g < layout::groups; ++g)
        for (const auto& p : plain.picks[static_cast<std::size_t>(g)]) {
            const auto hit = room.at(centre(p.area).x, centre(p.area).y);
            EXPECT_FALSE(hit.what == sc::engine_room::target::kind::slot && hit.group == g &&
                         hit.slot == p.slot);
        }
    for (int c = 0; c < layout::spare_columns; ++c) {
        const auto at = centre(*plain.columns[static_cast<std::size_t>(c)].area);
        const auto hit = room.at(at.x, at.y);
        EXPECT_FALSE(hit.what == sc::engine_room::target::kind::spares && hit.column == c);
    }
    // And every element's place differs from the plain one's.
    for (std::size_t i = 0; i < plain.board.size(); ++i)
        EXPECT_NE(plain.board[i].at, moved.board[i].at);
    EXPECT_NE(plain.listing.at, moved.listing.at);
    EXPECT_NE(plain.zone_name.x, moved.zone_name.x);
}

namespace {

/// A session of `per_unit` pixels to a unit showing the room of `l` for `ship`.
struct room_run {
    std::unique_ptr<games::present::presentation> drawing;
    std::unique_ptr<games::session> session;
    int per_unit;

    room_run(const layout& l, games::combat::ship_systems& ship,
             std::unique_ptr<games::present::presentation> with, int k)
        : drawing(std::move(with)), per_unit(k) {
        session = std::make_unique<games::session>(small_font(), games::ui::default_bindings(),
                                                   content::font{}, drawing.get());
        session->screens().push(std::make_unique<sc::engine_room_screen>(
            std::make_shared<const sc::engine_room>(loaded(l)), ship));
    }
    void point(int x, int y) {
        // (The first position seen is not a move: one is seen first.)
        session->feed({input::input_event::kind::pointer, {}, false, 0, 0});
        session->tick();
        session->feed({input::input_event::kind::pointer, {}, false, x * per_unit, y * per_unit});
        session->tick();
    }
    void click() {
        session->feed({input::input_event::kind::button, "mouse:left", true, 0, 0});
        session->tick();
        session->feed({input::input_event::kind::button, "mouse:left", false, 0, 0});
        session->tick();
    }
    void key(const char* code, int times) {
        for (int i = 0; i < times; ++i)
            session->tap(code);
    }
};

/// Picks a fitting with the pointer and with the keys: the first pick of the second group is
/// filled from its column of spares by a click at its place, taken off again, then filled by the
/// keys walking the pointer there from where it starts.
void pick_with_pointer_and_keys(const layout& l,
                                std::unique_ptr<games::present::presentation> (*make)(int),
                                int per_unit) {
    games::combat::ship_systems ship;
    ship.spares[0] = 2;
    room_run run(l, ship, make(per_unit), per_unit);
    const auto& pick = l.picks[1][0];
    const auto at = centre(pick.area);
    run.point(at.x, at.y);
    run.click();
    EXPECT_EQ(ship.fitted_at(1, pick.slot), 1) << "a click at the pick's place fits it";
    EXPECT_EQ(ship.spares[0], 1);
    run.click();
    EXPECT_EQ(ship.fitted_at(1, pick.slot), 0) << "a second click takes it off";
    EXPECT_EQ(ship.spares[0], 2);
    // The keys, from the start (a fresh room), a step at a time.
    games::combat::ship_systems ship2;
    ship2.spares[0] = 2;
    room_run keys(l, ship2, make(per_unit), per_unit);
    int x = l.pointer_start.x, y = l.pointer_start.y, across = 0, down = 0;
    while (x < pick.area.x0)
        x += l.key_step, ++across;
    while (x > pick.area.x1)
        x -= l.key_step, --across;
    while (y < pick.area.y0)
        y += l.key_step, ++down;
    ASSERT_GE(x, pick.area.x0) << "the test's pick must be reachable in steps";
    ASSERT_LE(y, pick.area.y1);
    ASSERT_GT(down, 0);
    const char* sideways = across < 0 ? "key:left" : "key:right";
    keys.key(sideways, std::abs(across));
    keys.key("key:down", down);
    keys.key("key:return", 1);
    EXPECT_EQ(ship2.fitted_at(1, pick.slot), 1) << "the keys walk the pointer to the pick";
    // A step short is not on it.
    games::combat::ship_systems ship3;
    ship3.spares[0] = 2;
    room_run short_of(l, ship3, make(per_unit), per_unit);
    short_of.key(sideways, std::abs(across));
    short_of.key("key:down", down - 1);
    short_of.key("key:return", 1);
    EXPECT_EQ(ship3.fitted_at(1, pick.slot), 0);
}

std::unique_ptr<games::present::presentation> original(int) {
    return games::present::make_original_presentation();
}
std::unique_ptr<games::present::presentation> truecolour(int k) {
    return games::present::make_truecolour_presentation(k, {});
}

/// The plain room laid out in 1280x720: everything four times as far, the lights and a column in
/// the far corner.
layout wide_layout() {
    auto l = plain_layout();
    l.space = {1280, 720, core::layout_space::pixel_shape::square};
    const auto far = [](layout::point p) { return layout::point{p.x * 4, p.y * 4}; };
    const auto far_box = [](layout::box b) {
        return layout::box{b.x0 * 4, b.y0 * 4, b.x0 * 4 + 9, b.y0 * 4 + 9};
    };
    for (auto& p : l.board) {
        p.at = far(p.at);
        if (p.rule)
            p.rule = layout::line{p.rule->x0 * 4, p.rule->x1 * 4, p.rule->y * 4, p.rule->colour};
    }
    for (auto& p : l.lights.places)
        p = far(p);
    for (auto& p : l.lights.lit)
        p = far(p);
    for (auto& c : l.columns) {
        c.area = far_box(*c.area);
        for (auto& cell : c.cells)
            cell->at = far(cell->at);
    }
    l.columns[10].area = layout::box{1260, 700, 1279, 719};
    for (auto& group : l.picks)
        for (auto& p : group)
            p.area = far_box(p.area);
    for (auto& z : l.zones)
        z.area = far_box(z.area);
    l.zone_name = {800, 300, 650, 3};
    l.listing.at = {800, 660};
    l.key_step = 16;
    l.pointer_start = {640, 360};
    return l;
}

} // namespace

TEST(engine_room_layout, a_pick_is_made_with_the_pointer_and_the_keys_at_its_moved_place) {
    pick_with_pointer_and_keys(moved_layout(), original, 1);
}

TEST(engine_room_layout, a_room_of_1280_by_720_is_drawn_alike_at_one_and_two_pixels_to_a_unit) {
    const auto l = wide_layout();
    const sc::engine_room room(loaded(l));
    auto ship = ship_in(0);
    auto an1 = room.start(), an2 = room.start();
    render::indexed_renderer one(l.space);
    one.set_palette(0, room.palette().colors);
    const auto pointer = centre(*l.columns[10].area);
    room.draw(one, ship, an1, pointer.x, pointer.y);
    render::two_plane_renderer two(2, l.space);
    two.set_palette(0, room.palette().colors);
    room.draw(two, ship, an2, pointer.x, pointer.y);
    const auto units = one.pixels(0);
    ASSERT_EQ(units.size(), std::size_t{1280} * 720);
    const auto fine = two.indices(0);
    ASSERT_EQ(fine.size(), std::size_t{2560} * 1440);
    std::size_t differ = 0;
    for (int y = 0; y < 720; ++y)
        for (int x = 0; x < 1280; ++x)
            for (const auto& [dx, dy] : {std::pair{0, 0}, std::pair{1, 1}})
                differ += fine[static_cast<std::size_t>((2 * y + dy) * 2560 + 2 * x + dx)] !=
                          units[static_cast<std::size_t>(y * 1280 + x)];
    EXPECT_EQ(differ, 0u);
    // The far corner's column is drawn there, and its listing is up under the pointer.
    const auto cell = l.columns[9].cells[0]->at;
    EXPECT_EQ(units[static_cast<std::size_t>((cell.y + 1) * 1280 + cell.x + 1)], 20);
    EXPECT_EQ(units[static_cast<std::size_t>(l.listing.at.y * 1280 + l.listing.at.x)],
              l.listing.shown_colour);
    // The far corner is hit there.
    EXPECT_EQ(room.at(1279, 719).column, 10);
}

TEST(engine_room_layout, a_room_of_1280_by_720_takes_the_pointer_and_the_keys_in_its_units) {
    pick_with_pointer_and_keys(wide_layout(), original, 1);
    for (const int k : {1, 2})
        pick_with_pointer_and_keys(wide_layout(), truecolour, k);
    // The screen says its space, and the pointer's edge is the space's: past the picture's corner
    // it is on the far column, whose listing is up.
    const auto l = wide_layout();
    games::combat::ship_systems ship;
    ship.spares[10] = 1;
    room_run run(l, ship, truecolour(2), 2);
    EXPECT_EQ(run.session->screens().top()->layout(), l.space);
    run.point(5000, 5000);
    const auto& frame = run.session->draw();
    ASSERT_EQ(frame.width, 2560);
    ASSERT_EQ(frame.height, 1440);
    ASSERT_EQ(frame.format, content::pixel_format::rgba8);
    const auto at = (static_cast<std::size_t>(l.listing.at.y * 2) * 2560 +
                     static_cast<std::size_t>(l.listing.at.x * 2)) *
                    4;
    EXPECT_EQ(frame.pixels[at], l.listing.shown_colour);
    EXPECT_EQ(frame.pixels[at + 1], 255 - l.listing.shown_colour);
}

// --- The record's reader ---

namespace {

nlohmann::json point_json(layout::point p) {
    return {p.x, p.y};
}
nlohmann::json box_json(layout::box b) {
    return {b.x0, b.y0, b.x1, b.y1};
}

/// The record as a pack's file says it.
nlohmann::json to_json(const layout& l) {
    using nlohmann::json;
    json out;
    out["space"] = {l.space.width, l.space.height};
    out["shape"] = l.space.shape == core::layout_space::pixel_shape::square ? "square" : "tall";
    out["pictures"] = {{"backdrop", l.pictures.backdrop},
                       {"sheet_a", l.pictures.sheet_a},
                       {"sheet_b", l.pictures.sheet_b}};
    out["font"] = {{"name", l.text_font.name}, {"index", l.text_font.index}};
    if (!l.pictures.fans.empty()) {
        out["pictures"]["fans"] = l.pictures.fans;
        out["fans"] = json::array();
        for (const auto& f : l.fans) {
            json frames = json::array();
            for (const auto& c : f.frames)
                frames.push_back({c.x, c.y, c.w, c.h});
            out["fans"].push_back({{"at", point_json(f.at)},
                                   {"frames", frames},
                                   {"hold", f.hold},
                                   {"start", f.start}});
        }
    }
    out["rows"] = l.rows;
    out["clear"] = l.clear;
    out["backdrop_at"] = point_json(l.backdrop_at);
    for (const auto* key : {"cuts_a", "cuts_b"}) {
        out[key] = json::array();
        for (const auto& c : std::string(key) == "cuts_a" ? l.cuts_a : l.cuts_b)
            out[key].push_back({c.x, c.y, c.w, c.h});
    }
    out["offset_a"] = point_json(l.offset_a);
    out["offset_b"] = point_json(l.offset_b);
    out["lists"] = json::array();
    for (const auto& li : l.lists)
        out["lists"].push_back({{"still", li.still}, {"start", li.start}, {"frames", li.frames}});
    out["board"] = json::array();
    for (const auto& p : l.board) {
        json place{{"group", p.group},
                   {"slot", p.slot},
                   {"at", point_json(p.at)},
                   {"ghost", p.ghost},
                   {"style", p.how == layout::style::animated ? "animated"
                             : p.how == layout::style::kinds  ? "kinds"
                                                              : "fixed"},
                   {"checked", p.checked},
                   {"only_one", p.only_one},
                   {"flash", p.flash},
                   {"picture", p.fixed}};
        json lists = json::array();
        for (const int n : p.lists)
            if (n >= 0)
                lists.push_back(n);
        place["lists"] = lists;
        // (Only a place that has them names its broken pictures.)
        if (p.broken != std::array<int, 3>{-1, -1, -1})
            place["broken"] = p.broken;
        if (p.outline >= 0)
            place["outline"] = {{"picture", p.outline}, {"at", point_json(p.outline_at)}};
        if (p.rule)
            place["line"] = {{"from", p.rule->x0},
                             {"to", p.rule->x1},
                             {"y", p.rule->y},
                             {"colour", p.rule->colour}};
        out["board"].push_back(place);
    }
    out["flash_pictures"] = {{"lit", l.flash_lit}, {"hit", l.flash_hit}};
    json places = json::array(), lit = json::array();
    for (const auto& p : l.lights.places)
        places.push_back(point_json(p));
    for (const auto& p : l.lights.lit)
        lit.push_back(point_json(p));
    out["lights"] = {{"places", places},
                     {"lit", lit},
                     {"off", l.lights.off},
                     {"on", l.lights.on},
                     {"cycle", l.lights.cycle}};
    out["columns"] = json::array();
    for (const auto& c : l.columns) {
        json column{{"follows_row", c.follows_row}};
        if (c.area)
            column["area"] = box_json(*c.area);
        json cells = json::array();
        for (const auto& cell : c.cells)
            cells.push_back(!cell ? json(nullptr)
                            : !l.rack.cells.empty()
                                ? json{{"picture", cell->picture}}
                                : json{{"at", point_json(cell->at)}, {"picture", cell->picture}});
        column["cells"] = cells;
        json tiers = json::array();
        for (const auto& t : c.tiers)
            tiers.push_back({{"one", t.one}, {"many", t.many}});
        column["tiers"] = tiers;
        if (!c.about.empty())
            column["about"] = c.about;
        out["columns"].push_back(column);
    }
    out["picks"] = json::array();
    for (const auto& group : l.picks) {
        json g = json::array();
        for (const auto& p : group)
            g.push_back({{"area", box_json(p.area)}, {"slot", p.slot}, {"column", p.column}});
        out["picks"].push_back(g);
    }
    out["pick_order"] = l.pick_order;
    out["zones"] = json::array();
    for (const auto& z : l.zones)
        out["zones"].push_back({{"area", box_json(z.area)}, {"name", z.name}});
    out["zone_name"] = {{"x", l.zone_name.x},
                        {"width", l.zone_name.width},
                        {"y", l.zone_name.y},
                        {"colour", l.zone_name.colour}};
    out["listing"] = {{"at", point_json(l.listing.at)},
                      {"step", l.listing.step},
                      {"colour", l.listing.colour},
                      {"shown_colour", l.listing.shown_colour},
                      {"separator", l.listing.separator}};
    if (l.tip.present)
        out["tip"] = {{"x", l.tip.x},           {"y", l.tip.y},
                      {"width", l.tip.width},   {"step", l.tip.step},
                      {"lines", l.tip.lines},   {"name_colour", l.tip.name_colour},
                      {"colour", l.tip.colour}, {"joiner", l.tip.joiner},
                      {"empty", l.tip.empty},   {"empty_about", l.tip.empty_about}};
    if (!l.tip.also_takes.empty())
        out["tip"]["also_takes"] = l.tip.also_takes;
    if (l.unpictured.present)
        out["unpictured"] = {{"fitted", l.unpictured.fitted},
                             {"spare", l.unpictured.spare},
                             {"broken", l.unpictured.broken}};
    if (!l.keepsakes.slots.empty()) {
        json slots = json::array();
        for (const auto& k : l.keepsakes.slots) {
            json slot{{"item", k.item}, {"glyph", k.glyph}, {"name", k.name}, {"about", k.about}};
            if (l.rack.cells.empty())
                slot["area"] = box_json(k.area);
            if (k.picture >= 0)
                slot["picture"] = k.picture;
            if (k.count)
                slot["count"] = true;
            slots.push_back(slot);
        }
        out["keepsakes"] = {{"frame", l.keepsakes.frame},
                            {"fill", l.keepsakes.fill},
                            {"glyph", l.keepsakes.glyph},
                            {"text", l.keepsakes.text},
                            {"slots", slots}};
    }
    if (l.spare_count.present)
        out["spare_count"] = {{"colour", l.spare_count.colour}, {"fill", l.spare_count.fill}};
    if (!l.rack.cells.empty()) {
        json cells = json::array();
        for (const auto& cell : l.rack.cells)
            cells.push_back(box_json(cell));
        out["rack"] = {{"cells", cells},
                       {"up", box_json(l.rack.up)},
                       {"down", box_json(l.rack.down)},
                       {"arrow", l.rack.arrow},
                       {"dim", l.rack.dim}};
        if (l.rack.choose >= 0)
            out["rack"]["choose"] = l.rack.choose;
    }
    if (l.refit.present)
        out["refit"] = {{"area", box_json(l.refit.area)}, {"label", l.refit.label},
                        {"about", l.refit.about},         {"colour", l.refit.colour},
                        {"fill", l.refit.fill},           {"frame", l.refit.frame}};
    if (l.hull.present)
        out["hull"] = {
            {"area", box_json(l.hull.area)},
            {"bar", box_json(l.hull.bar)},
            {"segments", l.hull.segments},
            {"gap", l.hull.gap},
            {"low", l.hull.low},
            {"number",
             {{"x", l.hull.number.x}, {"width", l.hull.number.width}, {"y", l.hull.number.y}}},
            {"label", l.hull.label},
            {"about", l.hull.about},
            {"fill", l.hull.fill},
            {"warn", l.hull.warn},
            {"dim", l.hull.dim},
            {"frame", l.hull.frame},
            {"point", l.hull.point},
            {"armed", l.hull.armed},
            {"text", l.hull.number.colour}};
    if (!l.leave_actions.empty())
        out["leave_actions"] = l.leave_actions;
    out["key_step"] = l.key_step;
    out["pointer_start"] = point_json(l.pointer_start);
    return out;
}

} // namespace

TEST(engine_room_layout, the_reader_reads_back_every_part_of_a_record) {
    for (const auto& l : {plain_layout(), moved_layout(), wide_layout()}) {
        const auto read =
            sc::read_engine_room_layout(to_json(l).dump(), "layouts/engine_room.json");
        ASSERT_TRUE(read) << read.error().message;
        EXPECT_TRUE(*read == l);
    }
}

TEST(engine_room_layout, the_reader_reads_keepsakes_and_refuses_the_wrong_ones) {
    auto with = plain_layout();
    with.keepsakes.frame = 3, with.keepsakes.fill = 4, with.keepsakes.glyph = 5,
    with.keepsakes.text = 6;
    with.keepsakes.slots.push_back({"token", {10, 10, 60, 30}, -1, "chart", "A token", "Words."});
    with.keepsakes.slots.push_back({"seal", {10, 40, 60, 60}, 0, "", "A seal", ""});
    with.keepsakes.slots.push_back({"ice", {10, 70, 60, 90}, -1, "ice", "Ice", "", true});
    with.spare_count = {true, 7, 8};
    with.refit = {true, {1, 2, 40, 12}, "Refit", "Words.", 3, 4, 5};
    with.leave_actions = {"flight.engine_room"};
    const auto read = sc::read_engine_room_layout(to_json(with).dump(), "layouts/engine_room.json");
    ASSERT_TRUE(read) << read.error().message;
    EXPECT_TRUE(*read == with);
    // A record with none has none (the originals' rooms are the records they were).
    const auto none = sc::read_engine_room_layout(to_json(plain_layout()).dump(), "x.json");
    ASSERT_TRUE(none);
    EXPECT_TRUE(none->keepsakes.slots.empty());
    EXPECT_FALSE(none->spare_count.present);
    EXPECT_FALSE(none->refit.present);
    struct bad_case {
        std::function<void(nlohmann::json&)> change;
        const char* said;
    };
    const std::vector<bad_case> cases{
        {[](nlohmann::json& j) { j["keepsakes"]["slots"][0]["glyph"] = "star"; },
         "'glyph' must be"},
        {[](nlohmann::json& j) { j["keepsakes"]["slots"][1]["item"] = "token"; },
         "an item is shown once"},
        {[](nlohmann::json& j) { j["keepsakes"]["slots"][1]["picture"] = 99; },
         "'picture' must be one of the pictures of 'cuts_a'"},
        {[](nlohmann::json& j) { j["keepsakes"]["slots"][0]["area"] = {9, 9, 1, 1}; },
         "'area' must not end before it starts"},
        {[](nlohmann::json& j) { j["keepsakes"]["slots"][0]["size"] = 1; },
         "there is nothing called 'size'"},
        {[](nlohmann::json& j) { j["keepsakes"].erase("frame"); }, "'frame'"},
        {[](nlohmann::json& j) { j["keepsakes"]["slots"][0]["item"] = "a b"; },
         "'item' must be a plain name"},
        {[](nlohmann::json& j) { j["keepsakes"]["slots"][2]["count"] = 3; }, "'count'"},
        {[](nlohmann::json& j) { j["keepsakes"]["slots"][2]["tile"] = true; },
         "there is nothing called 'tile'"},
        {[](nlohmann::json& j) { j["spare_count"].erase("fill"); }, "'fill'"},
        {[](nlohmann::json& j) { j["spare_count"]["size"] = 1; }, "there is nothing called 'size'"},
        {[](nlohmann::json& j) { j["refit"].erase("label"); }, "'label'"},
        {[](nlohmann::json& j) { j["refit"]["area"] = {9, 9, 1, 1}; },
         "'area' must not end before it starts"},
        {[](nlohmann::json& j) { j["refit"]["size"] = 1; }, "there is nothing called 'size'"},
        {[](nlohmann::json& j) { j["leave_actions"] = {"a b"}; }, "plain name"},
        {[](nlohmann::json& j) { j["leave_actions"] = {"a", "b", "c", "d", "e"}; },
         "'leave_actions'"},
    };
    for (const auto& c : cases) {
        auto j = to_json(with);
        c.change(j);
        const auto bad = sc::read_engine_room_layout(j.dump(), "layouts/engine_room.json");
        ASSERT_FALSE(bad) << c.said;
        EXPECT_NE(bad.error().message.find(c.said), std::string::npos) << bad.error().message;
    }
}

TEST(engine_room_layout, a_counted_keepsake_names_how_many_are_held_and_others_do_not) {
    auto l = plain_layout();
    l.keepsakes.frame = 3, l.keepsakes.fill = 4, l.keepsakes.glyph = 5, l.keepsakes.text = 6;
    l.keepsakes.slots.push_back({"ice", {250, 20, 300, 40}, -1, "ice", "Ice", "Cold.", true});
    l.keepsakes.slots.push_back({"seal", {250, 50, 300, 70}, -1, "", "Seal", "Wax."});
    const sc::engine_room room(loaded(l));
    auto ship = ship_in(0);
    const auto words = [&](int ice) {
        auto an = room.start();
        an.kept = {ice > 0, true};
        an.counts = {ice, 1};
        recording_renderer r;
        room.draw(r, ship, an, l.space.width - 1, l.space.height - 1);
        std::vector<std::string> out;
        for (const auto& d : r.seen)
            if (d.what == 't')
                out.push_back(d.text);
        return out;
    };
    EXPECT_EQ(words(1), (std::vector<std::string>{"Ice x1", "Seal"}));
    EXPECT_EQ(words(12), (std::vector<std::string>{"Ice x12", "Seal"}));
    EXPECT_EQ(words(0), std::vector<std::string>{"Seal"});
}

TEST(engine_room_layout, a_keepsake_is_drawn_and_told_of_only_while_it_is_held_and_is_not_picked) {
    auto l = plain_layout();
    l.tip = {true, 2, 90, 200, 10, 2, 7, 8, " - ", "Empty", "Nothing.", {}};
    l.keepsakes.frame = 3, l.keepsakes.fill = 4, l.keepsakes.glyph = 5, l.keepsakes.text = 6;
    l.keepsakes.slots.push_back({"token", {250, 20, 300, 40}, -1, "chart", "A token", "Words."});
    l.keepsakes.slots.push_back({"seal", {250, 50, 300, 70}, 0, "", "A seal", "Wax."});
    const sc::engine_room room(loaded(l));
    auto ship = ship_in(0);
    const auto words_with = [&](std::vector<bool> kept, layout::point at) {
        auto an = room.start();
        an.kept = std::move(kept);
        recording_renderer r;
        room.draw(r, ship, an, at.x, at.y);
        std::vector<std::string> words;
        for (const auto& d : r.seen)
            if (d.what == 't')
                words.push_back(d.text);
        return words;
    };
    const layout::point away{l.space.width - 1, l.space.height - 1};
    // Nothing held: nothing of them is drawn, and pointing at where they would be tells of nothing.
    EXPECT_TRUE(words_with({false, false}, away).empty());
    EXPECT_TRUE(words_with({}, {260, 25}).empty());
    EXPECT_TRUE(words_with({false, false}, {260, 25}).empty());
    // One held: its name is drawn, and the other's is not.
    EXPECT_EQ(words_with({true, false}, away), std::vector<std::string>{"A token"});
    EXPECT_EQ(words_with({false, true}, away), std::vector<std::string>{"A seal"});
    // Pointed at, a held one is named and told of in the tip.
    const auto told = words_with({true, true}, {260, 25});
    EXPECT_NE(std::ranges::find(told, "A token"), told.end());
    EXPECT_NE(std::ranges::find(told, "Words."), told.end());
    EXPECT_EQ(std::ranges::find(told, "Wax."), told.end());
    // A click on one changes nothing and makes no sound.
    auto an = room.start();
    sc::engine_room::sources from{};
    auto before = ship_in(0);
    auto after = ship_in(0);
    EXPECT_TRUE(room.click(after, an, from, 260, 25).empty());
    EXPECT_EQ(room.at(260, 25).what, sc::engine_room::target::kind::keepsake);
    EXPECT_EQ(before.spares, after.spares);
    // A room with none draws what it always drew.
    auto bare = plain_layout();
    EXPECT_EQ(sc::engine_room(loaded(bare)).at(260, 25).what, sc::engine_room::target::kind::none);
}

TEST(engine_room_layout, the_reader_refuses_what_it_does_not_know_naming_the_file_and_the_place) {
    struct bad_case {
        std::function<void(nlohmann::json&)> change;
        const char* said;
    };
    const std::vector<bad_case> cases{
        {[](nlohmann::json& j) { j["colours"] = 1; },
         "layouts/engine_room.json: there is nothing called 'colours'"},
        {[](nlohmann::json& j) { j["board"][2]["sprite"] = 1; },
         "board 2: there is nothing called 'sprite'"},
        {[](nlohmann::json& j) { j["board"][0]["at"] = "here"; },
         "board 0: 'at' must be 2 whole numbers"},
        {[](nlohmann::json& j) { j["board"][0]["slot"] = 12; },
         "board 0: 'slot' must be a whole number from 0 to 11"},
        {[](nlohmann::json& j) { j["board"][0]["style"] = "spinning"; },
         "board 0: 'style' must be"},
        {[](nlohmann::json& j) { j["board"][0]["flash"] = 8; },
         "'flash' must be a whole number from -1 to 7"},
        {[](nlohmann::json& j) { j["board"][3]["picture"] = 99; },
         "board 3: 'picture' must be one of the pictures"},
        {[](nlohmann::json& j) { j["board"][0]["lists"] = {7}; },
         "board 0: 'lists' names a list there is not"},
        {[](nlohmann::json& j) { j["lists"][0]["start"] = 1; },
         "lists 0: 'start' must be a whole number from 0 to 0"},
        {[](nlohmann::json& j) { j["lists"][0]["frames"] = nlohmann::json::array(); },
         "lists 0: 'frames' must have"},
        {[](nlohmann::json& j) { j["cuts_a"][0] = {0, 0, -1, 2}; },
         "cuts_a 0: a picture is four whole numbers"},
        {[](nlohmann::json& j) { j["columns"].erase(0); }, "'columns' must be a list of 11"},
        {[](nlohmann::json& j) { j["columns"][3]["cells"][0]["picture"] = 200; },
         "columns 3 cell 0: 'picture'"},
        {[](nlohmann::json& j) { j["columns"][1]["follows_row"] = true; },
         "columns 1: a column that follows its row has one tier"},
        {[](nlohmann::json& j) { j["columns"][0]["area"] = {5, 5, 4, 4}; },
         "columns 0: 'area' must not end before it starts"},
        {[](nlohmann::json& j) { j["picks"][4][0]["slot"] = 7; },
         "picks 4 0: 'slot' must be a whole number from 0 to 6"},
        {[](nlohmann::json& j) { j["picks"][1][0]["column"] = 11; },
         "'column' must be a whole number from 0 to 10"},
        {[](nlohmann::json& j) { j["pick_order"] = {1, 1, 2, 3, 4}; },
         "'pick_order' must name each group once"},
        {[](nlohmann::json& j) { j["space"] = {8, 8}; },
         "'space' must be two whole numbers from 16 to 4096"},
        {[](nlohmann::json& j) { j["pointer_start"] = {320, 0}; },
         "'pointer_start' must be inside the space"},
        {[](nlohmann::json& j) { j["key_step"] = 0; }, "'key_step' must be a whole number from 1"},
        {[](nlohmann::json& j) { j["lights"]["cycle"] = 0; },
         "lights: 'cycle' must be a whole number from 1"},
        {[](nlohmann::json& j) { j["listing"]["colour"] = 256; },
         "listing: 'colour' must be a colour"},
        {[](nlohmann::json& j) { j.erase("pictures"); }, "'pictures' is needed"},
        {[](nlohmann::json& j) { j["pictures"]["backdrop"] = "../room"; },
         "'backdrop' must be a plain name"},
        {[](nlohmann::json& j) { j["zones"][0]["name"] = 3; }, "zones 0: 'name' must be words"},
    };
    for (const auto& c : cases) {
        auto j = to_json(plain_layout());
        c.change(j);
        const auto read = sc::read_engine_room_layout(j.dump(), "layouts/engine_room.json");
        ASSERT_FALSE(read) << c.said;
        EXPECT_NE(read.error().message.find(c.said), std::string::npos) << read.error().message;
        EXPECT_EQ(read.error().message.rfind("layouts/engine_room.json: ", 0), 0u)
            << read.error().message;
    }
    EXPECT_FALSE(sc::read_engine_room_layout("{", "x.json"));
}

// --- A pack's room ---

namespace {

std::filesystem::path fresh_dir(const char* name) {
    const auto dir = starspeed::test_files::temp_root() / name;
    std::filesystem::remove_all(dir);
    std::filesystem::create_directories(dir);
    return dir;
}

core::byte_vector png(int w, int h, bool with_palette) {
    content::image i;
    i.width = w, i.height = h;
    i.pixels.assign(static_cast<std::size_t>(w * h), 20);
    if (with_palette) {
        content::palette p;
        p.colors[20] = {40, 80, 120};
        i.pal = p;
    }
    auto bytes = formats::encode_png(i);
    return bytes ? *bytes : core::byte_vector{};
}

/// The test pack, with what `more` adds over it.
struct pack_files {
    vfs::vfs files;
    explicit pack_files(std::unique_ptr<vfs::memory_source> more) {
        auto source =
            vfs::directory_source::open(std::string(STARSPEED_SOURCE_DIR) + "/tests/fixtures/pack");
        if (source)
            files.mount("pack", std::move(*source));
        if (more)
            files.mount("more", std::move(more));
    }
};

std::unique_ptr<vfs::memory_source> room_files(const std::string& json_text) {
    auto more = std::make_unique<vfs::memory_source>();
    more->add("layouts/engine_room.json", core::byte_vector(json_text.begin(), json_text.end()));
    more->add("pictures/room.png", png(320, 200, true));
    more->add("pictures/parts.png", png(400, 4, false));
    more->add("pictures/marks.png", png(400, 4, false));
    return more;
}

} // namespace

TEST(engine_room_layout, a_pack_that_gives_a_record_is_offered_its_room) {
    {
        pack_files without(nullptr);
        const auto content = games::pack::read_pack_content(without.files);
        ASSERT_TRUE(content) << content.error().message;
        EXPECT_FALSE(games::pack::content_makes(**content, "engine_room"));
    }
    pack_files with(room_files(to_json(moved_layout()).dump()));
    const auto content = games::pack::read_pack_content(with.files);
    ASSERT_TRUE(content) << content.error().message;
    EXPECT_TRUE(games::pack::content_makes(**content, "engine_room"));
    ASSERT_TRUE((*content)->engine_room());
    EXPECT_TRUE((*content)->engine_room()->layout == moved_layout());
    // The game loads the room with its pictures and font, and it is shown in its space.
    auto loaded_pack =
        games::pack::load_pack(with.files, fresh_dir("starspeed_engine_room_pack_test"));
    ASSERT_TRUE(loaded_pack) << loaded_pack.error().message;
    const auto* assets = loaded_pack->campaign->engine_room_assets();
    ASSERT_NE(assets, nullptr);
    EXPECT_EQ(assets->backdrop->width, 320);
    EXPECT_FALSE(assets->font.glyphs.empty());
    EXPECT_EQ(assets->palette.colors[20].g, 80);
    games::combat::ship_systems ship;
    sc::engine_room_screen screen(std::make_shared<const sc::engine_room>(*assets), ship);
    EXPECT_EQ(screen.layout(), moved_layout().space);
}

TEST(engine_room_layout, a_pack_whose_record_is_wrong_or_names_what_it_lacks_stops) {
    auto bad = to_json(plain_layout());
    bad["board"][0]["group"] = 5;
    pack_files wrong(room_files(bad.dump()));
    const auto refused = games::pack::read_pack_content(wrong.files);
    ASSERT_FALSE(refused);
    EXPECT_NE(refused.error().message.find("layouts/engine_room.json: board 0: 'group'"),
              std::string::npos)
        << refused.error().message;
    auto lacking = to_json(plain_layout());
    lacking["pictures"]["sheet_b"] = "nowhere";
    pack_files missing(room_files(lacking.dump()));
    const auto refused_too = games::pack::read_pack_content(missing.files);
    ASSERT_FALSE(refused_too);
    EXPECT_NE(refused_too.error().message.find("there is no picture 'nowhere'"), std::string::npos)
        << refused_too.error().message;
    auto no_font = to_json(plain_layout());
    no_font["font"]["name"] = "small";
    pack_files fontless(room_files(no_font.dump()));
    EXPECT_FALSE(games::pack::read_pack_content(fontless.files));
}

TEST(engine_room_layout, a_pack_whose_keepsake_is_not_an_item_of_the_game_stops) {
    const auto original = games::trade::item_table::original();
    auto known = plain_layout();
    known.keepsakes.slots.push_back({original->at(0).id, {10, 10, 60, 30}, -1, "", "A", ""});
    pack_files fine(room_files(to_json(known).dump()));
    const auto accepted = games::pack::read_pack_content(fine.files);
    EXPECT_TRUE(accepted) << (accepted ? "" : accepted.error().message);
    auto unknown = plain_layout();
    unknown.keepsakes.slots.push_back({"no_such_item", {10, 10, 60, 30}, -1, "", "A", ""});
    pack_files wrong(room_files(to_json(unknown).dump()));
    const auto refused = games::pack::read_pack_content(wrong.files);
    ASSERT_FALSE(refused);
    EXPECT_NE(refused.error().message.find(
                  "layouts/engine_room.json: keepsakes.slots[0]: \"no_such_item\" is not an item"),
              std::string::npos)
        << refused.error().message;
}

TEST(engine_room_layout, the_schema_names_every_key_the_reader_knows) {
    std::ifstream in(std::string(STARSPEED_SOURCE_DIR) +
                     "/docs/modding/schemas/engine_room_layout.schema.json");
    ASSERT_TRUE(in);
    const auto schema = nlohmann::json::parse(in);
    // Every key of a record the reader takes is named where the schema says it goes.
    auto with_tip = plain_layout();
    with_tip.tip = {true, 1, 2, 3, 4, 5, 6, 7, " - ", "a", "b", "{}"};
    with_tip.unpictured = {true, 1, 2, 3};
    with_tip.columns[0].about = "words";
    with_tip.keepsakes.slots.push_back({"token", {1, 2, 30, 20}, 0, "chart", "A token", "Words."});
    with_tip.keepsakes.slots.back().count = true;
    with_tip.spare_count = {true, 1, 2};
    with_tip.refit = {true, {1, 2, 40, 12}, "Refit", "Words.", 3, 4, 5};
    with_tip.leave_actions = {"a"};
    with_tip.board[0].outline = 2, with_tip.board[0].outline_at = {3, 4};
    with_tip.hull = {true,
                     {200, 150, 259, 189},
                     {204, 154, 253, 163},
                     10,
                     1,
                     30,
                     {200, 60, 168, 9},
                     "Hull",
                     "Words.",
                     41,
                     42,
                     43,
                     44,
                     45,
                     46};
    with_tip.pictures.fans = "fans";
    with_tip.fans = {{{1, 2}, {{0, 0, 4, 4}}, 2, 0}};
    const auto record = to_json(with_tip);
    const auto& top = schema.at("properties");
    for (const auto& [key, value] : record.items())
        EXPECT_TRUE(top.contains(key)) << key;
    // (A rack is for a record of one row, which this is not: it is looked at below.)
    EXPECT_EQ(top.size(), record.size() + 1);
    const auto has_all = [](const nlohmann::json& properties, const nlohmann::json& of,
                            const std::string& where) {
        for (const auto& [key, value] : of.items())
            EXPECT_TRUE(properties.contains(key)) << where << " " << key;
    };
    const auto& board = top.at("board").at("items").at("properties");
    has_all(board, record.at("board")[1], "board");
    has_all(board.at("line").at("properties"), record.at("board")[1].at("line"), "line");
    has_all(top.at("lists").at("items").at("properties"), record.at("lists")[0], "lists");
    has_all(top.at("columns").at("items").at("properties"), record.at("columns")[0], "columns");
    has_all(top.at("picks").at("items").at("items").at("properties"), record.at("picks")[1][0],
            "picks");
    has_all(top.at("zones").at("items").at("properties"), record.at("zones")[0], "zones");
    has_all(top.at("refit").at("properties"), record.at("refit"), "refit");
    has_all(top.at("fans").at("items").at("properties"), record.at("fans")[0], "fans");
    has_all(top.at("hull").at("properties"), record.at("hull"), "hull");
    has_all(top.at("hull").at("properties").at("number").at("properties"),
            record.at("hull").at("number"), "hull number");
    has_all(top.at("board").at("items").at("properties").at("outline").at("properties"),
            record.at("board")[0].at("outline"), "board outline");
    has_all(top.at("pictures").at("properties"), record.at("pictures"), "pictures");
    auto racked_record = with_tip;
    racked_record.rack = {{{1, 2, 30, 20}}, {1, 1, 4, 4}, {1, 21, 4, 24}, 1, 2, 3};
    ASSERT_TRUE(top.contains("rack"));
    has_all(top.at("rack").at("properties"), to_json(racked_record).at("rack"), "rack");
    has_all(top.at("keepsakes").at("properties"), record.at("keepsakes"), "keepsakes");
    has_all(top.at("keepsakes").at("properties").at("slots").at("items").at("properties"),
            record.at("keepsakes").at("slots")[0], "keepsake");
    for (const char* key : {"pictures", "font", "flash_pictures", "lights", "zone_name", "listing",
                            "tip", "unpictured"})
        has_all(top.at(key).at("properties"), record.at(key), key);
}

TEST(engine_room_layout, the_pages_example_is_a_record_the_reader_takes) {
    std::ifstream in(std::string(STARSPEED_SOURCE_DIR) +
                     "/docs/modding/experimental/layouts-engine_room.md");
    ASSERT_TRUE(in);
    std::string line, example;
    bool in_example = false;
    while (std::getline(in, line)) {
        if (line == "## An example")
            in_example = true;
        else if (in_example && line.rfind("    ", 0) == 0)
            example += line.substr(4) + "\n";
    }
    ASSERT_FALSE(example.empty());
    const auto read = sc::read_engine_room_layout(example, "example");
    ASSERT_TRUE(read) << read.error().message;
    EXPECT_EQ(read->columns[0].tiers[0].many, "Shields");
    EXPECT_EQ(read->pointer_start, (layout::point{160, 100}));
}

// --- The original games' record, from their tables ---

namespace {

void put_word(core::byte_vector& v, std::size_t at, int value) {
    if (v.size() < at + 2)
        v.resize(at + 2);
    v[at] = static_cast<std::uint8_t>(value & 0xFF);
    v[at + 1] = static_cast<std::uint8_t>((value >> 8) & 0xFF);
}

/// Tables in the original's form: one picture on each sheet, eighteen lists of two frames, eleven
/// places, a pick of the second group, a named part and forty words.
games::supply::original_engine_room_tables tables() {
    games::supply::original_engine_room_tables t;
    t.backdrop = "room", t.sheet_a = "parts", t.sheet_b = "marks";
    for (auto* rects : {&t.rects_a, &t.rects_b})
        for (const auto& [at, v] :
             {std::pair{0, 10}, std::pair{2, 20}, std::pair{4, 15}, std::pair{6, 24}})
            put_word(*rects, static_cast<std::size_t>(at), v);
    for (const int at : {0x00, 0x0C, 0x1E, 0x30, 0x42, 0x52, 0x62, 0x94, 0xC6, 0xD4, 0xE0, 0xF2,
                         0xFE, 0x108, 0x15A, 0x1AC, 0x1C4, 0x1DC}) {
        const auto from = static_cast<std::size_t>(at);
        put_word(t.frames, from, 2);     // (two frames)
        put_word(t.frames, from + 2, 4); // (at the second)
        put_word(t.frames, from + 4, 5); // (standing at 5)
        put_word(t.frames, from + 6, at);
        put_word(t.frames, from + 8, at + 1);
    }
    for (int c = 0; c < 11; ++c) {
        const auto rec = static_cast<std::size_t>(c) * 16;
        put_word(t.places, rec, c);
        put_word(t.places, rec + 2, 2 * c);
        put_word(t.places, rec + 4, c + 5);
        put_word(t.places, rec + 6, 2 * c + 5);
        put_word(t.places, rec + 14, 0);
        t.places[rec + 8] = static_cast<std::uint8_t>(40 + c);
    }
    for (int i = 0; i < 33; ++i)
        t.cells.push_back(static_cast<std::uint8_t>(i % 11));
    for (const auto& [at, v] :
         {std::pair{0, 1}, std::pair{2, 2}, std::pair{4, 3}, std::pair{6, 4}, std::pair{14, 7}})
        put_word(t.hits[1], static_cast<std::size_t>(at), v);
    t.hits[1].resize(16);
    for (int i = 0; i < 40; ++i)
        t.words.push_back("w" + std::to_string(i));
    for (const auto& [at, v] :
         {std::pair{0, 50}, std::pair{2, 60}, std::pair{4, 70}, std::pair{6, 80}})
        put_word(t.zones, static_cast<std::size_t>(at), v);
    t.zones.resize(10);
    t.zone_names = {"HULL", "unused"};
    return t;
}

} // namespace

TEST(engine_room_layout, the_originals_record_is_made_from_their_tables) {
    const auto l = games::supply::original_engine_room_layout(tables());
    ASSERT_TRUE(l);
    EXPECT_EQ(l->space, core::layout_space{});
    EXPECT_EQ(l->pictures, (layout::picture_names{"room", "parts", "marks", {}}));
    EXPECT_EQ(l->text_font, (layout::font_ref{"body", 0}));
    // The first sheet's pictures start a row in, the second's a row and a column; both are drawn a
    // pixel right of and below their place.
    EXPECT_EQ(l->cuts_a, (std::vector<layout::cut>{{10, 21, 4, 3}}));
    EXPECT_EQ(l->cuts_b, (std::vector<layout::cut>{{11, 21, 4, 3}}));
    EXPECT_EQ(l->offset_a, (layout::point{1, 1}));
    EXPECT_EQ(l->offset_b, (layout::point{1, 1}));
    // A list's place counts its words: the fourth word is its first frame.
    ASSERT_EQ(l->lists.size(), 18u);
    EXPECT_EQ(l->lists[1], (layout::frame_list{5, 1, {0x0C, 0x0D}}));
    EXPECT_EQ(l->board.size(), 55u);
    EXPECT_EQ(
        std::ranges::count_if(l->board, [](const layout::place& p) { return p.rule.has_value(); }),
        2);
    // The places: the first eleven are also where the columns are clicked; a cell names its place.
    EXPECT_EQ(l->columns[3].area, (layout::box{3, 6, 8, 11}));
    EXPECT_EQ(l->columns[3].cells[2], (layout::cell{{3, 6}, 43}));
    // The names of the spares, one of them and more, from the words.
    EXPECT_EQ(l->columns[0].tiers, (std::vector<layout::tier>{{"w0 ", "w0s"}}));
    EXPECT_EQ(l->columns[1].tiers.size(), 3u);
    EXPECT_EQ(l->columns[4].tiers[0], (layout::tier{"w16w14", "w16w15"}));
    for (int c = 0; c < 11; ++c)
        EXPECT_EQ(l->columns[static_cast<std::size_t>(c)].follows_row, c >= 5 && c <= 7) << c;
    // A pick's slot is the original's for its place in the list.
    EXPECT_EQ(l->picks[1], (std::vector<layout::pick>{{{1, 2, 3, 4}, 2, 7}}));
    EXPECT_EQ(l->pick_order, (std::vector<int>{1, 2, 3, 4, 0}));
    EXPECT_EQ(l->zones, (std::vector<layout::zone>{{{50, 60, 70, 80}, "HULL"}}));
    EXPECT_EQ(l->key_step, 8);
    EXPECT_EQ(l->pointer_start, (layout::point{300, 100}));
    // A list whose place is past its frames does not hold together.
    auto broken = tables();
    put_word(broken.frames, 0x0C + 2, 9);
    EXPECT_FALSE(games::supply::original_engine_room_layout(broken));
}

TEST(engine_room_layout, a_sheet_of_full_colour_pixels_is_cut_with_its_four_bytes_a_pixel) {
    // Sheet a in full colour: pixel (x, y) is the bytes x, y, x + y, 255.
    const auto l = plain_layout();
    auto a = loaded(l);
    auto rgba = std::make_shared<content::image>();
    rgba->format = content::pixel_format::rgba8;
    rgba->width = 400, rgba->height = 4;
    for (int y = 0; y < 4; ++y)
        for (int x = 0; x < 400; ++x)
            for (const int b : {x & 0xFF, y, (x + y) & 0xFF, 255})
                rgba->pixels.push_back(static_cast<std::uint8_t>(b));
    a.sheet_a = rgba;
    const sc::engine_room room(std::move(a));
    auto ship = ship_in(0);
    auto an = room.start();
    recording_renderer r;
    room.draw(r, ship, an, -100, -100);
    int checked = 0;
    for (const auto& p : r.pictures) {
        if (p.format != content::pixel_format::rgba8)
            continue;
        ASSERT_TRUE(p.valid());
        // Which cut it is: its width says (3 + i), its place on the sheet follows.
        const int i = p.width - 3;
        ASSERT_GE(i, 0);
        ASSERT_LT(i, a_pictures);
        const auto& c = l.cuts_a[static_cast<std::size_t>(i)];
        for (int y = 0; y < p.height; ++y)
            for (int x = 0; x < p.width; ++x) {
                const auto at = static_cast<std::size_t>((y * p.width + x) * 4);
                EXPECT_EQ(p.pixels[at], (c.x + x) & 0xFF);
                EXPECT_EQ(p.pixels[at + 1], c.y + y);
                EXPECT_EQ(p.pixels[at + 3], 255);
            }
        ++checked;
    }
    EXPECT_GT(checked, 0) << "pieces of sheet a were drawn";
}

TEST(engine_room_layout, a_cut_larger_than_its_sheet_is_no_larger_than_the_sheet) {
    content::image small;
    small.width = 4, small.height = 3;
    for (int i = 0; i < 12; ++i)
        small.pixels.push_back(static_cast<std::uint8_t>(i + 1));
    const auto piece = sc::slice_of(small, 1, 1, 4096, 4096);
    EXPECT_EQ(piece.width, 4);
    EXPECT_EQ(piece.height, 3);
    EXPECT_EQ(piece.pixels.size(), 12u);
    // What lies on the sheet is cut; what lies past it is clear.
    EXPECT_EQ(piece.pixels[0], 6);
    EXPECT_EQ(piece.pixels[2], 8);
    EXPECT_EQ(piece.pixels[3], 0);
    EXPECT_EQ(piece.pixels[8], 0);
}

TEST(engine_room_layout, a_pack_whose_room_would_not_load_stops_naming_what_is_wrong) {
    // A backdrop without colours of its own, a sheet that does not decode, a font index past the
    // font's end.
    const auto read = [](const std::function<void(nlohmann::json&, vfs::memory_source&)>& change) {
        auto j = to_json(plain_layout());
        auto more = std::make_unique<vfs::memory_source>();
        change(j, *more);
        auto files = room_files(j.dump());
        for (const auto& path : more->list())
            files->add(path, *more->read(path));
        pack_files pack(std::move(files));
        const auto content = games::pack::read_pack_content(pack.files);
        return content ? std::string() : content.error().message;
    };
    EXPECT_EQ(read([](nlohmann::json&, vfs::memory_source& m) {
                  m.add("pictures/room.png", png(320, 200, false));
              }),
              "layouts/engine_room.json: the backdrop 'room' (pictures/room.png) is a grey picture "
              "with no palette; the room takes its colours from its backdrop, which must be an "
              "8-bit palette PNG on the pack's palette, which starspeed-pack picture makes");
    EXPECT_EQ(read([](nlohmann::json&, vfs::memory_source& m) {
                  m.add("pictures/parts.png", core::byte_vector{1, 2, 3});
              }),
              "layouts/engine_room.json: the picture 'parts' is not there or cannot be read");
    EXPECT_EQ(read([](nlohmann::json& j, vfs::memory_source&) { j["font"]["index"] = 7; }),
              "layouts/engine_room.json: the font 'body' has no font 7");
    EXPECT_EQ(read([](nlohmann::json&, vfs::memory_source&) {}), "");
}

TEST(engine_room_layout, the_catalogue_offers_the_room_only_while_what_it_is_made_from_loads) {
    pack_files with(room_files(to_json(plain_layout()).dump()));
    const auto content = games::pack::read_pack_content(with.files);
    ASSERT_TRUE(content) << content.error().message;
    EXPECT_TRUE(games::pack::content_makes(**content, "engine_room"));
    EXPECT_TRUE(games::common::engine_room_parts(**content));
    // A sheet that no longer decodes (put over the pack's own): the room is not offered.
    auto broken = std::make_unique<vfs::memory_source>();
    broken->add("pictures/marks.png", core::byte_vector{9, 9, 9});
    with.files.mount("broken", std::move(broken));
    EXPECT_FALSE(games::pack::content_makes(**content, "engine_room"));
    const auto parts = games::common::engine_room_parts(**content);
    ASSERT_FALSE(parts);
    EXPECT_EQ(parts.error().message, "the picture 'marks' is not there or cannot be read");
}

TEST(engine_room_layout, a_room_that_cannot_be_made_leaves_the_hold_and_the_spares_as_they_were) {
    pack_files without(nullptr);
    auto loaded = games::pack::load_pack(without.files, fresh_dir("starspeed_engine_room_hold"));
    ASSERT_TRUE(loaded) << loaded.error().message;
    auto& game = *loaded->campaign;
    ASSERT_TRUE(game.begin_new_game(1));
    auto& world = game.world();
    games::trade::ship_cargo* cargo = nullptr;
    for (const auto p : world.view<games::player_tag>())
        cargo = world.try_get<games::trade::ship_cargo>(p);
    ASSERT_NE(cargo, nullptr);
    for (std::size_t i = 0; i < cargo->goods.components.size(); ++i)
        cargo->goods.components[i] = static_cast<int>(i + 3);
    const auto hold = cargo->goods.components;
    const auto spares = game.player_ship().spares;
    EXPECT_EQ(game.make_named("engine_room", {}), nullptr);
    EXPECT_EQ(cargo->goods.components, hold);
    EXPECT_EQ(game.player_ship().spares, spares);
}

// --- A room for a ship of the game's own shape ---

namespace {

/// Six parts a ship fits (coil, bell, lens, cell, eye and vane: columns 0 to 5), the tank's
/// contents and a carried good.
const char* const own_items = R"({"items": [
  {"id": "coil", "family": "parts", "kind": "fitted"},
  {"id": "bell", "family": "parts", "kind": "fitted"},
  {"id": "lens", "family": "parts", "kind": "fitted"},
  {"id": "cell", "family": "parts", "kind": "fitted"},
  {"id": "eye", "family": "parts", "kind": "fitted"},
  {"id": "vane", "family": "parts", "kind": "fitted"},
  {"id": "fuel", "family": "parts", "kind": "tank"},
  {"id": "ice", "family": "goods", "kind": "carried"}]})";

/// Three bays of 4, 3 and 2 sockets, fitted in all but the third of the lance's.
const char* const own_ship = R"({
  "bays": [
    {"name": "drive", "sockets": [{"takes": ["coil", "bell"], "repeat": 4}]},
    {"name": "lance", "sockets": [{"takes": ["lens"], "repeat": 2}, {"takes": ["lens", "eye"]}]},
    {"name": "power", "sockets": [{"takes": ["cell"]}, {"takes": ["cell", "vane"]}]}
  ],
  "new_ship": {
    "fitted": {"drive": ["coil", "bell", "coil", "bell"], "lance": ["lens", "lens"], "power": ["cell", "vane"]},
    "spares": {"coil": 2, "lens": 1},
    "plating": 3
  }
})";

games::hooks::game_data own_ship_data() {
    games::hooks::game_data data;
    EXPECT_TRUE(games::common::add_game_data(data, games::common::items_file, own_items));
    const auto added = games::common::add_game_data(data, games::common::ship_file, own_ship);
    EXPECT_TRUE(added) << (added ? "" : added.error().message);
    return data;
}

/// The room of the ship above: a group for each bay, a column for each of the six parts and one
/// row of spares. The picks: the drive's sockets from a coil, a bell, the first part taken that
/// the hold has, and (a lens, which the socket does not take); the lance's from a lens, a lens,
/// the first taken, and an eye; the power bay's from a cell and a vane.
layout ship_room_layout() {
    auto l = plain_layout();
    l.rows = 1;
    const auto place = [](int group, int slot, int x, int y, layout::style how, int ghost) {
        layout::place p;
        p.group = group, p.slot = slot, p.at = {x, y}, p.how = how, p.ghost = ghost;
        return p;
    };
    auto p0 = place(0, 0, 10, 10, layout::style::kinds, 0);
    p0.checked = true, p0.lists = {1, 2, 3};
    auto p1 = place(0, 1, 50, 10, layout::style::animated, 1);
    p1.lists = {0, -1, -1};
    auto p2 = place(1, 2, 90, 10, layout::style::animated, 2);
    p2.lists = {0, -1, -1};
    auto p3 = place(2, 0, 130, 10, layout::style::fixed, 3);
    p3.fixed = 8;
    l.board = {p0, p1, p2, p3};
    l.columns.assign(6, {});
    for (int c = 0; c < 6; ++c) {
        auto& column = l.columns[static_cast<std::size_t>(c)];
        const int x = 10 + 26 * c;
        column.area = layout::box{x, 70, x + 9, 79};
        column.cells.assign(1, layout::cell{{x, 130}, 11});
        column.tiers = {{"part ", "parts"}};
    }
    l.picks.assign(3, {});
    l.picks[0] = {{{10, 150, 19, 159}, 0, 0},
                  {{30, 150, 39, 159}, 1, 1},
                  {{50, 150, 59, 159}, 2, -1},
                  {{70, 150, 79, 159}, 3, 2}};
    l.picks[1] = {{{10, 170, 19, 179}, 0, 2},
                  {{30, 170, 39, 179}, 1, 2},
                  {{50, 170, 59, 179}, 2, -1},
                  {{70, 170, 79, 179}, 2, 4}};
    l.picks[2] = {{{10, 188, 19, 197}, 0, 3}, {{30, 188, 39, 197}, 1, 5}};
    l.pick_order = {0, 1, 2};
    return l;
}

/// The click at the middle of the pick `n` of group `g`.
games::cues::name click_pick(const sc::engine_room& room, const layout& l,
                             games::combat::declared_ship& ship, sc::engine_room::animation& an,
                             int g, int n) {
    const auto at = centre(l.picks[static_cast<std::size_t>(g)][static_cast<std::size_t>(n)].area);
    return room.click(ship, an, at.x, at.y);
}

} // namespace

TEST(engine_room_layout,
     a_record_for_a_ship_of_its_own_shape_has_its_own_bounds_and_is_checked_against_it) {
    const auto data = own_ship_data();
    auto l = ship_room_layout();
    const auto text = to_json(l).dump();
    // Read for the ship it has the groups and columns it names; read as the original games' it is
    // refused for them.
    const auto read = sc::read_engine_room_layout(text, "layouts/engine_room.json", true);
    ASSERT_TRUE(read) << read.error().message;
    EXPECT_TRUE(*read == l);
    EXPECT_EQ(read->picks.size(), 3u);
    EXPECT_EQ(read->columns.size(), 6u);
    EXPECT_EQ(read->rows, 1);
    EXPECT_FALSE(sc::read_engine_room_layout(text, "layouts/engine_room.json"));
    EXPECT_EQ(read->fits(*data.ship_layout), "");
    // A record of the original games' room is no room for it, and the other way about.
    EXPECT_NE(plain_layout().fits(*data.ship_layout), "");
    EXPECT_TRUE(sc::read_engine_room_layout(to_json(plain_layout()).dump(), "x.json"));
    // What the ship does not have is refused, naming what it is.
    auto more_groups = l;
    more_groups.picks.push_back({});
    more_groups.pick_order = {0, 1, 2, 3};
    EXPECT_NE(more_groups.fits(*data.ship_layout).find("3 bays"), std::string::npos);
    auto far_slot = l;
    far_slot.picks[2][0].slot = 2;
    EXPECT_NE(far_slot.fits(*data.ship_layout).find("slot 2"), std::string::npos);
    EXPECT_EQ(far_slot.fits(*data.ship_layout),
              "a pick of group 2 is of slot 2, and bay \"power\" has 2 sockets");
    auto far_place = l;
    far_place.board[1].slot = 4;
    EXPECT_NE(far_place.fits(*data.ship_layout).find("slot 4"), std::string::npos);
    auto many_columns = l;
    many_columns.columns.resize(7);
    EXPECT_NE(many_columns.fits(*data.ship_layout).find("7 columns"), std::string::npos);
    auto rows = l;
    rows.rows = 3;
    EXPECT_NE(rows.fits(*data.ship_layout), "");
    // The reader is bounded where the ship is not known.
    const auto refused = [&](const std::function<void(nlohmann::json&)>& change) {
        auto j = to_json(l);
        change(j);
        const auto bad = sc::read_engine_room_layout(j.dump(), "layouts/engine_room.json", true);
        return bad ? std::string() : bad.error().message;
    };
    EXPECT_NE(refused([](auto& j) { j["board"][0]["group"] = 16; }).find("board 0: 'group'"),
              std::string::npos);
    EXPECT_NE(refused([](auto& j) { j["board"][0]["slot"] = 64; }).find("'slot'"),
              std::string::npos);
    EXPECT_NE(refused([](auto& j) { j["rows"] = 4; }).find("'rows'"), std::string::npos);
    EXPECT_NE(refused([](auto& j) { j["picks"][0][0]["column"] = 6; }).find("'column'"),
              std::string::npos);
    EXPECT_NE(refused([](auto& j) { j["picks"][0][0]["column"] = -2; }).find("'column'"),
              std::string::npos);
    EXPECT_NE(refused([](auto& j) {
                  for (int i = 0; i < 64; ++i)
                      j["columns"].push_back(j["columns"][0]);
              }).find("'columns'"),
              std::string::npos);
    EXPECT_NE(refused([](auto& j) { j["pick_order"] = {0, 0, 1}; }).find("'pick_order'"),
              std::string::npos);
    EXPECT_NE(refused([](auto& j) { j["pick_order"] = {0, 1}; }).find("'pick_order'"),
              std::string::npos);
    EXPECT_EQ(refused([](auto&) {}), "");
}

TEST(engine_room_layout, the_original_ships_room_is_drawn_and_picked_alike_through_the_ship_model) {
    const sc::engine_room room(loaded(plain_layout()));
    for (int state = 0; state < 3; ++state) {
        auto ship = ship_in(state);
        games::combat::original_ship_model model(ship);
        auto an1 = room.start(), an2 = room.start();
        for (int f = 0; f < 3; ++f) {
            recording_renderer a, b;
            room.draw(a, ship, an1, 0, 0);
            room.draw(b, *model.systems(), an2, 0, 0);
            EXPECT_EQ(a.seen, b.seen);
        }
        // The screen made from the model holds the original's ship, not a copy of it.
        sc::engine_room_screen screen(
            std::make_shared<const sc::engine_room>(loaded(plain_layout())), model);
        EXPECT_EQ(screen.layout(), plain_layout().space);
    }
}

TEST(engine_room_layout, a_room_of_another_shape_moves_a_part_between_hold_and_socket) {
    const auto data = own_ship_data();
    const auto services = games::common::default_rules(nullptr, nullptr, nullptr, false);
    games::combat::declared_ship_model model(
        data.ship_layout, *ext::service_ref<games::hooks::ship_rules>(*services));
    auto& ship = *model.declared();
    const auto l = ship_room_layout();
    const sc::engine_room room(loaded(l));
    auto an = room.start();
    room.turn_spares(ship, an);
    ASSERT_EQ(an.row.size(), 6u);
    EXPECT_EQ(ship.spares[0], 2); // (two coils in the hold)
    // A click on a fitted socket gives the part back to the hold ...
    EXPECT_EQ(click_pick(room, l, ship, an, 0, 0), games::cues::confirm);
    EXPECT_EQ(ship.bays[0][0].part, -1);
    EXPECT_EQ(ship.spares[0], 3);
    EXPECT_EQ(ship.fitted_count(), 7);
    // ... and a click on the empty one fits it from the column of the pick again.
    EXPECT_EQ(click_pick(room, l, ship, an, 0, 0), games::cues::confirm);
    EXPECT_EQ(ship.bays[0][0].part, 0);
    EXPECT_EQ(ship.spares[0], 2);
    // A pick of no column fits the first part its socket takes of which the hold has one: the
    // drive's third socket is empty after it gave its part back, and takes a coil or a bell, of
    // which only coils are in the hold.
    EXPECT_EQ(click_pick(room, l, ship, an, 0, 2),
              games::cues::confirm); // (gives its coil back: 3)
    EXPECT_EQ(ship.bays[0][2].part, -1);
    ship.spares[0] = 0;
    ship.spares[1] = 1; // (one bell)
    EXPECT_EQ(click_pick(room, l, ship, an, 0, 2), games::cues::confirm);
    EXPECT_EQ(ship.bays[0][2].part, 1);
    EXPECT_EQ(ship.spares[1], 0);
    // The lance's third socket is empty: a pick of no column fits the lens in the hold, and the
    // eye (none) is refused.
    EXPECT_EQ(click_pick(room, l, ship, an, 1, 3), games::cues::refused);
    EXPECT_EQ(ship.bays[1][2].part, -1);
    EXPECT_EQ(click_pick(room, l, ship, an, 1, 2), games::cues::confirm);
    EXPECT_EQ(ship.bays[1][2].part, 2);
    EXPECT_EQ(ship.spares[2], 0);
    // A socket does not take a part it is not made for: the drive's fourth takes no lens, and a
    // lens in the hold does not go there. Nothing is changed.
    EXPECT_EQ(click_pick(room, l, ship, an, 0, 3), games::cues::confirm); // (empties it)
    ship.spares[2] = 5;
    const auto before = games::combat::write_ship(ship);
    EXPECT_EQ(click_pick(room, l, ship, an, 0, 3), games::cues::refused);
    EXPECT_EQ(games::combat::write_ship(ship), before);
    // A part the hold has none of is refused too, and a hit mark on the empty socket goes.
    ship.bays[2][0].part = -1;
    ship.bays[2][0].hit = true;
    ship.refresh();
    EXPECT_EQ(ship.spares[3], 0);
    EXPECT_EQ(click_pick(room, l, ship, an, 2, 0), games::cues::refused);
    EXPECT_FALSE(ship.bays[2][0].hit);
    // What is not a pick does nothing; a column of spares has one row and nothing to turn.
    EXPECT_TRUE(room.click(ship, an, 319, 199).empty());
    const auto column = centre(*l.columns[0].area);
    EXPECT_TRUE(room.click(ship, an, column.x, column.y).empty());
    EXPECT_EQ(an.row[0], 0);
    // A part is not given back where the hold already has as many of its kind as it can count: it
    // would be lost, so the click is refused and the part stays fitted.
    ship.bays[0][1].part = 1;
    ship.spares[1] = games::combat::ship_shape::most_count;
    EXPECT_EQ(click_pick(room, l, ship, an, 0, 1), games::cues::refused);
    EXPECT_EQ(ship.bays[0][1].part, 1);
    EXPECT_EQ(ship.spares[1], games::combat::ship_shape::most_count);
}

TEST(engine_room_layout, a_room_of_another_shape_is_drawn_from_its_ship) {
    const auto data = own_ship_data();
    const auto services = games::common::default_rules(nullptr, nullptr, nullptr, false);
    games::combat::declared_ship_model model(
        data.ship_layout, *ext::service_ref<games::hooks::ship_rules>(*services));
    auto& ship = *model.declared();
    const auto l = ship_room_layout();
    const sc::engine_room room(loaded(l));
    const auto drawn_now = [&] {
        auto an = room.start();
        recording_renderer r;
        room.draw(r, ship, an, -100, -100);
        return r.seen;
    };
    const auto has = [&](const std::vector<drawn>& seen, const drawn& d) {
        return std::ranges::find(seen, d) != seen.end();
    };
    auto seen = drawn_now();
    // A coil is the first part its socket takes, so the first list of the three; a bell the
    // second's; a place with a part fixed shows its picture; the empty socket shows nothing.
    EXPECT_TRUE(has(seen, picture_a(l, l.board[0].at, 3)));
    EXPECT_TRUE(has(seen, picture_a(l, l.board[1].at, 1)));
    EXPECT_TRUE(has(seen, picture_a(l, l.board[3].at, 8)));
    for (const auto& d : seen)
        EXPECT_FALSE(d == picture_a(l, l.board[2].at, 1) || d == picture_b(l, l.board[2].at, 2));
    // The spares: a coil and a lens are in the hold, and nothing else (so there are two cells).
    EXPECT_TRUE(has(seen, picture_a(l, l.columns[0].cells[0]->at, 11)));
    EXPECT_TRUE(has(seen, picture_a(l, l.columns[2].cells[0]->at, 11)));
    EXPECT_FALSE(has(seen, picture_a(l, l.columns[1].cells[0]->at, 11)));
    // A bell is the second part the first socket takes: the second kind's list.
    ship.bays[0][0].part = 1;
    ship.refresh();
    EXPECT_TRUE(has(drawn_now(), picture_a(l, l.board[0].at, 5)));
    // A part knocked out by a hit leaves its mark, and a part that does not work stands still.
    ship.bays[0][1].part = -1;
    ship.bays[0][1].hit = true;
    ship.bays[0][0].working = false;
    seen = drawn_now();
    EXPECT_TRUE(has(seen, picture_b(l, l.board[1].at, l.board[1].ghost)));
    EXPECT_TRUE(has(seen, picture_a(l, l.board[0].at, 4)));
    // A column of spares is named while the pointer is on it: with its count.
    auto an = room.start();
    recording_renderer r;
    const auto at = centre(*l.columns[0].area);
    room.draw(r, ship, an, at.x, at.y);
    std::vector<std::string> words;
    for (const auto& d : r.seen)
        if (d.what == 't')
            words.push_back(d.text);
    ASSERT_EQ(words.size(), 1u);
    EXPECT_EQ(words[0], "2" + l.listing.separator + "parts");
}

namespace {

/// The words of the tip drawn with the pointer at a place: the lines in the order drawn.
std::vector<drawn> tip_words(const sc::engine_room& room, games::combat::declared_ship& ship, int x,
                             int y) {
    auto an = room.start();
    recording_renderer r;
    room.draw(r, ship, an, x, y);
    std::vector<drawn> out;
    for (const auto& d : r.seen)
        if (d.what == 't')
            out.push_back(d);
    return out;
}

} // namespace

TEST(engine_room_layout, a_tip_names_the_part_pointed_at_and_tells_what_it_is_in_wrapped_lines) {
    const auto data = own_ship_data();
    const auto services = games::common::default_rules(nullptr, nullptr, nullptr, false);
    games::combat::declared_ship_model model(
        data.ship_layout, *ext::service_ref<games::hooks::ship_rules>(*services));
    auto& ship = *model.declared();
    auto l = ship_room_layout();
    l.zones = {{{0, 140, 99, 199}, "BAY"}};
    l.columns[0].about = "A coil that spins up the drive. Without one the drive cannot fly.";
    l.columns[0].tiers = {{"coil  ", "coils"}};
    l.tip = {true, 7, 205, 190, 9, 2, 5, 6, " / ", "Empty socket", "Click to fit a part.", {}};
    const sc::engine_room room(loaded(l));
    // The words are broken into lines no wider than the tip's width, and no more than its lines
    // are written.
    recording_renderer measure;
    const auto lines = room.wrap(measure, "one two three four five six seven", 50);
    ASSERT_GE(lines.size(), 3u);
    for (const auto& line : lines)
        EXPECT_LE(measure.text_width(room.data().font, line), 50) << line;
    // A part in its socket: the bay, the part's name (spaces trimmed) and its words under it.
    ASSERT_EQ(ship.bays[0][0].part, 0);
    const auto socket = centre(l.picks[0][0].area);
    const auto words = tip_words(room, ship, socket.x, socket.y);
    ASSERT_EQ(words.size(), 3u);
    EXPECT_EQ(words[0].text, "BAY / coil");
    EXPECT_EQ(words[0].x, 7);
    EXPECT_EQ(words[0].y, 205);
    EXPECT_EQ(words[1].y, 214);
    EXPECT_EQ(words[2].y, 223);
    EXPECT_EQ(words[1].text + " " + words[2].text,
              "A coil that spins up the drive. Without one the drive cannot fly.");
    // An empty socket says so and says what a click does.
    ship.bays[0][0].part = -1;
    ship.refresh();
    const auto empty = tip_words(room, ship, socket.x, socket.y);
    ASSERT_EQ(empty.size(), 2u);
    EXPECT_EQ(empty[0].text, "BAY / Empty socket");
    EXPECT_EQ(empty[1].text, "Click to fit a part.");
    // A column of spares: its count line as ever, and its words under at the tip's place.
    const auto column = centre(*l.columns[0].area);
    const auto spare = tip_words(room, ship, column.x, column.y);
    ASSERT_GE(spare.size(), 2u);
    EXPECT_TRUE(std::ranges::any_of(
        spare, [&](const drawn& d) { return d.text == "2" + l.listing.separator + "coils"; }));
    EXPECT_TRUE(std::ranges::any_of(spare, [](const drawn& d) { return d.y == 214; }));
    // Nothing pointed at, nothing written; a record without a tip writes the bay as it did.
    EXPECT_TRUE(tip_words(room, ship, 319, 199).empty());
    auto without = l;
    without.tip = {};
    const sc::engine_room plain(loaded(without));
    const auto bay = tip_words(plain, ship, socket.x, socket.y);
    ASSERT_EQ(bay.size(), 1u);
    EXPECT_EQ(bay[0].text, "BAY");
}

TEST(engine_room_layout, the_reader_reads_a_tip_and_a_columns_words_and_refuses_a_wrong_one) {
    auto l = ship_room_layout();
    l.columns[1].about = "Words.";
    l.tip = {true, 1, 2, 300, 20, 3, 4, 5, " - ", "Empty", "Fit one.", {}};
    const auto text = to_json(l).dump();
    const auto read = sc::read_engine_room_layout(text, "layouts/engine_room.json", true);
    ASSERT_TRUE(read) << read.error().message;
    EXPECT_TRUE(*read == l);
    auto j = to_json(l);
    j["tip"]["lines"] = 17;
    const auto many = sc::read_engine_room_layout(j.dump(), "layouts/engine_room.json", true);
    ASSERT_FALSE(many);
    EXPECT_NE(many.error().message.find("tip: 'lines' must be a whole number from 0 to 16"),
              std::string::npos)
        << many.error().message;
    j = to_json(l);
    j["tip"].erase("colour");
    EXPECT_FALSE(sc::read_engine_room_layout(j.dump(), "layouts/engine_room.json", true));
    j = to_json(l);
    j["tip"]["size"] = 1;
    EXPECT_FALSE(sc::read_engine_room_layout(j.dump(), "layouts/engine_room.json", true));
    j = to_json(l);
    j["columns"][0]["about"] = 5;
    EXPECT_FALSE(sc::read_engine_room_layout(j.dump(), "layouts/engine_room.json", true));
}

namespace {

/// A copy of the fixture pack in a directory of its own, with what `more` writes added.
std::filesystem::path pack_with_own_ship(const char* name, const std::string& room) {
    const auto dir = fresh_dir(name);
    std::filesystem::copy(std::string(STARSPEED_SOURCE_DIR) + "/tests/fixtures/pack", dir,
                          std::filesystem::copy_options::recursive);
    std::filesystem::create_directories(dir / "rules");
    std::filesystem::create_directories(dir / "layouts");
    std::ofstream(dir / "rules" / "items.json") << own_items;
    std::ofstream(dir / "rules" / "ship.json") << own_ship;
    std::ofstream(dir / "layouts" / "engine_room.json") << room;
    const auto write = [&](const char* file, const core::byte_vector& bytes) {
        std::ofstream(dir / "pictures" / file, std::ios::binary)
            .write(reinterpret_cast<const char*>(bytes.data()),
                   static_cast<std::streamsize>(bytes.size()));
    };
    write("room.png", png(320, 200, true));
    write("parts.png", png(400, 4, false));
    write("marks.png", png(400, 4, false));
    return dir;
}

} // namespace

TEST(engine_room_layout,
     a_pack_with_its_own_ship_opens_its_room_and_saves_and_loads_what_was_moved) {
    const auto dir =
        pack_with_own_ship("starspeed_ship_room_pack_test", to_json(ship_room_layout()).dump());
    vfs::vfs files;
    auto source = vfs::directory_source::open(dir.string());
    ASSERT_TRUE(source);
    files.mount("pack", std::move(*source));
    auto loaded_pack = games::pack::load_pack(files, fresh_dir("starspeed_ship_room_saves"));
    ASSERT_TRUE(loaded_pack) << loaded_pack.error().message;
    auto& game = *loaded_pack->campaign;
    auto* ships = dynamic_cast<games::common::ship_access*>(game.subsystem("ship"));
    ASSERT_NE(ships, nullptr);
    ASSERT_NE(ships->player_model().declared(), nullptr);
    // The room opens, laid out for this ship, and a click on it moves a part into the hold.
    auto room = game.make_named("engine_room", {});
    ASSERT_NE(room, nullptr);
    EXPECT_EQ(room->name(), "engine_room");
    auto drawing = games::present::make_original_presentation();
    games::session session(small_font(), games::ui::default_bindings(), content::font{},
                           drawing.get());
    session.screens().push(std::move(room));
    const auto l = ship_room_layout();
    const auto at = centre(l.picks[0][0].area);
    session.feed({input::input_event::kind::pointer, {}, false, 0, 0});
    session.tick();
    session.feed({input::input_event::kind::pointer, {}, false, at.x, at.y});
    session.tick();
    session.feed({input::input_event::kind::button, "mouse:left", true, 0, 0});
    session.tick();
    session.feed({input::input_event::kind::button, "mouse:left", false, 0, 0});
    session.tick();
    EXPECT_EQ(ships->player_model().declared()->bays[0][0].part, -1);
    EXPECT_EQ(ships->player_model().declared()->spares[0], 3);
    // Saved and read back, the ship is as it was left.
    const auto file = dir / "saved.json";
    const auto saved = game.save_to(file);
    ASSERT_TRUE(saved) << saved.error().message;
    const auto written = games::combat::write_ship(*ships->player_model().declared());
    ships->player_model() = ships->escape_model();
    EXPECT_NE(games::combat::write_ship(*ships->player_model().declared()), written);
    const auto read = game.load_from(file);
    ASSERT_TRUE(read) << read.error().message;
    EXPECT_EQ(games::combat::write_ship(*ships->player_model().declared()), written);
}

TEST(engine_room_layout, a_pack_whose_room_does_not_fit_its_ship_stops) {
    // The original games' room for a ship of three bays.
    auto room = to_json(plain_layout());
    const auto dir = pack_with_own_ship("starspeed_ship_room_wrong_test", room.dump());
    vfs::vfs files;
    auto source = vfs::directory_source::open(dir.string());
    ASSERT_TRUE(source);
    files.mount("pack", std::move(*source));
    const auto refused =
        games::pack::load_pack(files, fresh_dir("starspeed_ship_room_wrong_saves"));
    ASSERT_FALSE(refused);
    EXPECT_NE(refused.error().message.find("layouts/engine_room.json"), std::string::npos)
        << refused.error().message;
}

// --- A rack: one column that what is held stands in, and scrolls ---

namespace {

constexpr int rack_places = 3;

/// The room of the ship of the game's own shape with a rack of three places down the right, in
/// which stand the six columns of spares and two keepsakes (a token and a seal).
layout rack_room_layout() {
    auto l = ship_room_layout();
    l.tip = {true, 2, 90, 200, 10, 2, 7, 8, " - ", "Empty", "Nothing.", {}};
    for (std::size_t c = 0; c < l.columns.size(); ++c) {
        auto& column = l.columns[c];
        column.area.reset();
        column.cells.assign(1, layout::cell{{}, static_cast<int>(c)});
        column.tiers = {{"part" + std::to_string(c), "part" + std::to_string(c) + "s"}};
    }
    l.keepsakes.frame = 3, l.keepsakes.fill = 4, l.keepsakes.glyph = 5, l.keepsakes.text = 6;
    l.keepsakes.slots.push_back({"token", {}, 6, "", "A token", "Words.", true});
    l.keepsakes.slots.push_back({"seal", {}, -1, "chart", "A seal", "Wax.", true});
    l.spare_count = {true, 12, 13};
    for (int i = 0; i < rack_places; ++i)
        l.rack.cells.push_back({280, 20 + 30 * i, 309, 20 + 30 * i + 23});
    l.rack.up = {280, 8, 309, 17};
    l.rack.down = {280, 110, 309, 119};
    l.rack.arrow = 14, l.rack.dim = 9;
    return l;
}

/// The name of a thing of the rack: "s2" the column 2 of spares, "k0" the keepsake 0, "-" none.
std::string name_of(const sc::engine_room::target& t) {
    if (t.what == sc::engine_room::target::kind::spares)
        return "s" + std::to_string(t.column);
    if (t.what == sc::engine_room::target::kind::keepsake)
        return "k" + std::to_string(t.column);
    return "-";
}

/// What stands in the rack, in order.
std::vector<std::string> racked(const sc::engine_room::animation& an) {
    std::vector<std::string> out;
    for (const auto& t : an.racked)
        out.push_back(name_of(t));
    return out;
}

/// What the pointer finds in each place of the rack.
std::vector<std::string> shown(const sc::engine_room& room, const layout& l,
                               const sc::engine_room::animation& an) {
    std::vector<std::string> out;
    for (const auto& cell : l.rack.cells) {
        const auto at = centre(cell);
        out.push_back(name_of(room.at(at.x, at.y, an)));
    }
    return out;
}

std::vector<std::string> written(const recording_renderer& r) {
    std::vector<std::string> words;
    for (const auto& d : r.seen)
        if (d.what == 't')
            words.push_back(d.text);
    return words;
}

struct rack_fixture {
    games::hooks::game_data data = own_ship_data();
    std::shared_ptr<ext::registry> services =
        games::common::default_rules(nullptr, nullptr, nullptr, false);
    games::combat::declared_ship_model model{
        data.ship_layout, *ext::service_ref<games::hooks::ship_rules>(*services)};
    games::combat::declared_ship& ship = *model.declared();
    layout l = rack_room_layout();
    sc::engine_room room{loaded(l)};
    sc::engine_room::animation an = room.start();
    void hold(int token, int seal) {
        an.counts = {token, seal};
        an.kept = {token > 0, seal > 0};
        room.turn_spares(ship, an);
    }
};

using strings = std::vector<std::string>;

} // namespace

TEST(engine_room_layout, the_reader_reads_a_rack_and_refuses_the_wrong_ones) {
    const auto with = rack_room_layout();
    const auto read =
        sc::read_engine_room_layout(to_json(with).dump(), "layouts/engine_room.json", true);
    ASSERT_TRUE(read) << read.error().message;
    EXPECT_TRUE(*read == with);
    EXPECT_EQ(read->rack.choose, -1);
    auto choosing = rack_room_layout();
    choosing.rack.choose = 15;
    const auto chooses =
        sc::read_engine_room_layout(to_json(choosing).dump(), "layouts/engine_room.json", true);
    ASSERT_TRUE(chooses) << chooses.error().message;
    EXPECT_TRUE(*chooses == choosing);
    const auto none = sc::read_engine_room_layout(to_json(ship_room_layout()).dump(), "x", true);
    ASSERT_TRUE(none);
    EXPECT_TRUE(none->rack.cells.empty());
    struct bad_case {
        std::function<void(nlohmann::json&)> change;
        const char* said;
    };
    const std::vector<bad_case> cases{
        {[](nlohmann::json& j) { j["rack"]["cells"] = nlohmann::json::array(); }, "'cells'"},
        {[](nlohmann::json& j) {
             for (int i = 0; i < 32; ++i)
                 j["rack"]["cells"].push_back(j["rack"]["cells"][0]);
         },
         "'cells'"},
        {[](nlohmann::json& j) { j["rack"]["cells"][0] = {5, 5, 1, 1}; },
         "must not end before it starts"},
        {[](nlohmann::json& j) { j["rack"].erase("up"); }, "'up'"},
        {[](nlohmann::json& j) { j["rack"].erase("down"); }, "'down'"},
        {[](nlohmann::json& j) { j["rack"].erase("arrow"); }, "'arrow'"},
        {[](nlohmann::json& j) { j["rack"].erase("dim"); }, "'dim'"},
        {[](nlohmann::json& j) { j["rack"]["choose"] = 256; }, "'choose'"},
        {[](nlohmann::json& j) { j["rack"]["size"] = 1; }, "there is nothing called 'size'"},
        {[](nlohmann::json& j) { j["columns"][0]["area"] = {1, 1, 5, 5}; }, "the rack places it"},
        {[](nlohmann::json& j) { j["columns"][0]["cells"][0]["at"] = {1, 1}; },
         "the rack places it"},
        {[](nlohmann::json& j) { j["keepsakes"]["slots"][0]["area"] = {1, 1, 5, 5}; },
         "the rack places it"},
    };
    for (const auto& c : cases) {
        auto j = to_json(with);
        c.change(j);
        const auto bad = sc::read_engine_room_layout(j.dump(), "layouts/engine_room.json", true);
        ASSERT_FALSE(bad) << c.said;
        EXPECT_NE(bad.error().message.find(c.said), std::string::npos) << bad.error().message;
    }
    // The original games' room has three rows to a column and no rack.
    auto original = to_json(plain_layout());
    original["rack"] = to_json(with)["rack"];
    const auto refused = sc::read_engine_room_layout(original.dump(), "layouts/engine_room.json");
    ASSERT_FALSE(refused);
    EXPECT_NE(refused.error().message.find("'rows' is 1"), std::string::npos)
        << refused.error().message;
}

TEST(engine_room_layout, a_rack_stacks_what_is_held_from_the_top_spares_first) {
    rack_fixture f;
    // Coils and a lens are loose: two places, and the third is empty.
    f.hold(0, 0);
    EXPECT_EQ(racked(f.an), (strings{"s0", "s2"}));
    EXPECT_EQ(shown(f.room, f.l, f.an), (strings{"s0", "s2", "-"}));
    // The keepsakes come after every column, in their order; a kind at none takes no place.
    f.hold(0, 1);
    EXPECT_EQ(racked(f.an), (strings{"s0", "s2", "k1"}));
    f.ship.spares[0] = 0;
    f.ship.spares[5] = 1;
    f.hold(4, 1);
    EXPECT_EQ(racked(f.an), (strings{"s2", "s5", "k0", "k1"}));
    EXPECT_EQ(shown(f.room, f.l, f.an), (strings{"s2", "s5", "k0"}));
    // Each place shows how many.
    recording_renderer r;
    f.room.draw(r, f.ship, f.an, 0, 0);
    EXPECT_EQ(written(r), (strings{"1", "1", "4"}));
}

TEST(engine_room_layout, a_rack_scrolls_when_more_is_held_than_it_has_places) {
    rack_fixture f;
    f.hold(0, 0);
    const auto up = centre(f.l.rack.up), down = centre(f.l.rack.down);
    // Nothing to scroll to: no arrows.
    EXPECT_EQ(f.room.at(down.x, down.y, f.an).what, sc::engine_room::target::kind::none);
    EXPECT_FALSE(f.room.scroll_rack(f.an, 1));
    for (int c = 0; c < 6; ++c)
        f.ship.spares[static_cast<std::size_t>(c)] = c + 1;
    f.hold(7, 8);
    EXPECT_EQ(shown(f.room, f.l, f.an), (strings{"s0", "s1", "s2"}));
    EXPECT_EQ(f.room.at(up.x, up.y, f.an).what, sc::engine_room::target::kind::rack_up);
    EXPECT_EQ(f.room.at(down.x, down.y, f.an).what, sc::engine_room::target::kind::rack_down);
    const auto before = games::combat::write_ship(f.ship);
    EXPECT_TRUE(f.room.click(f.ship, f.an, up.x, up.y).empty());
    EXPECT_EQ(f.an.scroll, 0);
    f.room.click(f.ship, f.an, down.x, down.y);
    EXPECT_EQ(f.an.scroll, 1);
    EXPECT_EQ(shown(f.room, f.l, f.an), (strings{"s1", "s2", "s3"}));
    f.room.click(f.ship, f.an, up.x, up.y);
    EXPECT_EQ(f.an.scroll, 0);
    for (int i = 0; i < 20; ++i)
        f.room.click(f.ship, f.an, down.x, down.y);
    EXPECT_EQ(f.an.scroll, 8 - rack_places);
    EXPECT_EQ(shown(f.room, f.l, f.an), (strings{"s5", "k0", "k1"}));
    EXPECT_EQ(games::combat::write_ship(f.ship), before);
    // The listing is of what stands where the pointer is.
    const auto first = centre(f.l.rack.cells[0]);
    recording_renderer r;
    f.room.draw(r, f.ship, f.an, first.x, first.y);
    const auto words = written(r);
    EXPECT_NE(std::ranges::find(words, "6 ... part5s"), words.end());
    // What is held less than before is not scrolled past.
    for (int c = 3; c < 6; ++c)
        f.ship.spares[static_cast<std::size_t>(c)] = 0;
    f.hold(7, 8);
    EXPECT_EQ(f.an.scroll, 2);
    f.hold(0, 0);
    EXPECT_EQ(f.an.scroll, 0);
    // The wheel scrolls it over its places and its arrows, not over the board.
    EXPECT_TRUE(f.room.over_rack(first.x, first.y));
    EXPECT_TRUE(f.room.over_rack(up.x, up.y));
    EXPECT_TRUE(f.room.over_rack(down.x, down.y));
    EXPECT_FALSE(f.room.over_rack(15, 155));
}

TEST(engine_room_layout, the_keys_step_a_place_at_a_time_in_a_rack_and_scroll_it_at_its_ends) {
    rack_fixture f;
    for (int c = 0; c < 6; ++c)
        f.ship.spares[static_cast<std::size_t>(c)] = 1;
    f.hold(1, 1);
    const int x = centre(f.l.rack.cells[0]).x;
    const auto middle = [&](int i) {
        return centre(f.l.rack.cells[static_cast<std::size_t>(i)]).y;
    };
    int y = middle(0) + 3;
    EXPECT_TRUE(f.room.step_rack(f.an, x, y, 1));
    EXPECT_EQ(y, middle(1));
    EXPECT_TRUE(f.room.step_rack(f.an, x, y, 1));
    EXPECT_EQ(y, middle(2));
    // At the last place the rack scrolls and the pointer stays.
    for (int i = 1; i <= 8 - rack_places; ++i) {
        EXPECT_TRUE(f.room.step_rack(f.an, x, y, 1));
        EXPECT_EQ(y, middle(2));
        EXPECT_EQ(f.an.scroll, i);
    }
    // At the end of what is held the pointer is free to leave.
    EXPECT_FALSE(f.room.step_rack(f.an, x, y, 1));
    EXPECT_TRUE(f.room.step_rack(f.an, x, y, -1));
    EXPECT_TRUE(f.room.step_rack(f.an, x, y, -1));
    EXPECT_EQ(y, middle(0));
    EXPECT_TRUE(f.room.step_rack(f.an, x, y, -1));
    EXPECT_EQ(f.an.scroll, 8 - rack_places - 1);
    while (f.an.scroll > 0)
        EXPECT_TRUE(f.room.step_rack(f.an, x, y, -1));
    EXPECT_FALSE(f.room.step_rack(f.an, x, y, -1));
    // Off the rack the keys are not its.
    int off = 100;
    EXPECT_FALSE(f.room.step_rack(f.an, 10, off, 1));
    EXPECT_EQ(off, 100);
}

TEST(engine_room_layout, parts_move_between_the_sockets_and_a_rack_that_closes_up) {
    rack_fixture f;
    f.ship.spares[0] = 0;
    f.ship.spares[2] = 1;
    f.hold(1, 0);
    EXPECT_EQ(racked(f.an), (strings{"s2", "k0"}));
    // The drive's first coil comes out of its socket to the top of the rack ...
    EXPECT_EQ(click_pick(f.room, f.l, f.ship, f.an, 0, 0), games::cues::confirm);
    f.hold(1, 0);
    EXPECT_EQ(racked(f.an), (strings{"s0", "s2", "k0"}));
    // ... and goes back into it, leaving the rack closed up again.
    EXPECT_EQ(click_pick(f.room, f.l, f.ship, f.an, 0, 0), games::cues::confirm);
    f.hold(1, 0);
    EXPECT_EQ(racked(f.an), (strings{"s2", "k0"}));
    // The lens, the last of its kind, goes into the lance's empty socket.
    EXPECT_EQ(click_pick(f.room, f.l, f.ship, f.an, 1, 2), games::cues::confirm);
    f.hold(1, 0);
    EXPECT_EQ(racked(f.an), (strings{"k0"}));
    // What is no part of the ship goes into no socket: with only the token held, an empty socket
    // is refused.
    f.ship.bays[1][2].part = -1;
    f.ship.refresh();
    EXPECT_EQ(click_pick(f.room, f.l, f.ship, f.an, 1, 2), games::cues::refused);
    EXPECT_EQ(f.ship.bays[1][2].part, -1);
    // A click on a place of the rack changes nothing, whatever stands in it.
    f.ship.spares[0] = 1;
    f.hold(1, 1);
    const auto before = games::combat::write_ship(f.ship);
    for (const auto& cell : f.l.rack.cells) {
        const auto at = centre(cell);
        EXPECT_TRUE(f.room.click(f.ship, f.an, at.x, at.y).empty());
    }
    EXPECT_EQ(games::combat::write_ship(f.ship), before);
}

TEST(engine_room_layout, a_part_chosen_in_the_rack_is_the_one_an_empty_socket_takes) {
    rack_fixture f;
    f.l.rack.choose = 15;
    const sc::engine_room room{loaded(f.l)};
    auto an = room.start();
    // A coil, a bell and a lens are loose, and the drive's third socket is empty.
    f.ship.spares[0] = 1;
    f.ship.spares[1] = 1;
    f.ship.bays[0][2].part = -1;
    f.ship.refresh();
    room.turn_spares(f.ship, an);
    const auto click_place = [&](std::size_t i) {
        const auto at = centre(f.l.rack.cells[i]);
        return room.click(f.ship, an, at.x, at.y);
    };
    // A click on a part in the rack chooses it, and another lets it go again.
    EXPECT_EQ(click_place(1), games::cues::confirm);
    EXPECT_EQ(an.chosen, 1);
    EXPECT_EQ(click_place(1), games::cues::confirm);
    EXPECT_EQ(an.chosen, -1);
    click_place(1);
    // The empty socket takes the bell, though the coil comes first of what it takes; the last one
    // gone, nothing is chosen.
    EXPECT_EQ(click_pick(room, f.l, f.ship, an, 0, 2), games::cues::confirm);
    EXPECT_EQ(f.ship.bays[0][2].part, 1);
    EXPECT_EQ(an.chosen, -1);
    // A part chosen that the socket does not take is passed over, and stays chosen.
    EXPECT_EQ(click_pick(room, f.l, f.ship, an, 0, 2), games::cues::confirm);
    room.turn_spares(f.ship, an);
    EXPECT_EQ(click_place(2), games::cues::confirm);
    EXPECT_EQ(an.chosen, 2);
    EXPECT_EQ(click_pick(room, f.l, f.ship, an, 0, 2), games::cues::confirm);
    EXPECT_EQ(f.ship.bays[0][2].part, 0);
    EXPECT_EQ(an.chosen, 2);
}

TEST(engine_room_layout, a_part_knocked_out_shows_its_broken_picture_where_the_record_has_one) {
    const auto data = own_ship_data();
    const auto services = games::common::default_rules(nullptr, nullptr, nullptr, false);
    games::combat::declared_ship_model model(
        data.ship_layout, *ext::service_ref<games::hooks::ship_rules>(*services));
    auto& ship = *model.declared();
    // The drive's first socket takes a coil or a bell and has a broken picture of each; its
    // second has none, as no place of a record written before there were any has.
    auto l = ship_room_layout();
    l.board[0].broken = {9, 10, -1};
    const auto read =
        sc::read_engine_room_layout(to_json(l).dump(), "layouts/engine_room.json", true);
    ASSERT_TRUE(read) << read.error().message;
    EXPECT_TRUE(*read == l);
    EXPECT_EQ(read->board[1].broken, (std::array<int, 3>{-1, -1, -1}));
    const sc::engine_room room(loaded(l));
    const auto drawn_now = [&] {
        auto an = room.start();
        recording_renderer r;
        room.draw(r, ship, an, -100, -100);
        return r.seen;
    };
    const auto has = [&](const std::vector<drawn>& seen, const drawn& d) {
        return std::ranges::find(seen, d) != seen.end();
    };
    const auto ghost0 = picture_b(l, l.board[0].at, l.board[0].ghost);
    // Whole, neither the broken pictures nor the outline are drawn.
    auto seen = drawn_now();
    EXPECT_TRUE(has(seen, picture_a(l, l.board[0].at, 3)));
    EXPECT_FALSE(has(seen, picture_a(l, l.board[0].at, 9)));
    EXPECT_FALSE(has(seen, picture_a(l, l.board[0].at, 10)));
    EXPECT_FALSE(has(seen, ghost0));
    // A hit knocks out the drive's parts: the first socket lost a coil and shows the coil broken,
    // and not the outline; the second, without a broken picture, shows its outline as before.
    core::msc_lcg rng(3);
    for (int tries = 0; tries < 200 && (ship.bays[0][0].part >= 0 || ship.bays[0][1].part >= 0);
         ++tries)
        games::combat::standard_ship::hit(ship, games::combat::hit_effect::breaks, 1, rng);
    ASSERT_TRUE(ship.bays[0][0].hit);
    ASSERT_TRUE(ship.bays[0][1].hit);
    EXPECT_EQ(ship.bays[0][0].lost, 0);
    EXPECT_EQ(ship.bays[0][1].lost, 1);
    seen = drawn_now();
    EXPECT_TRUE(has(seen, picture_a(l, l.board[0].at, 9)));
    EXPECT_FALSE(has(seen, picture_a(l, l.board[0].at, 10)));
    EXPECT_FALSE(has(seen, ghost0));
    EXPECT_FALSE(has(seen, picture_a(l, l.board[0].at, 3)));
    EXPECT_TRUE(has(seen, picture_b(l, l.board[1].at, l.board[1].ghost)));
    // A bell lost there shows the bell broken.
    ship.bays[0][0].lost = 1;
    seen = drawn_now();
    EXPECT_TRUE(has(seen, picture_a(l, l.board[0].at, 10)));
    EXPECT_FALSE(has(seen, picture_a(l, l.board[0].at, 9)));
    // (What was lost is saved with the ship, when it is not the first part the socket takes.)
    const auto back = games::combat::read_ship(data.ship_layout, games::combat::write_ship(ship));
    ASSERT_TRUE(back) << back.error().message;
    EXPECT_EQ(back->bays[0][0].lost, 1);
    EXPECT_EQ(games::combat::write_ship(*back), games::combat::write_ship(ship));
    // A ship that does not say what was lost (one saved before that was kept) shows the first
    // part the socket takes, broken.
    ship.bays[0][0].lost = -1;
    seen = drawn_now();
    EXPECT_TRUE(has(seen, picture_a(l, l.board[0].at, 9)));
    EXPECT_FALSE(has(seen, ghost0));
    // Repaired (a spare coil clicked into the socket) it is the part whole again.
    auto an = room.start();
    EXPECT_EQ(click_pick(room, l, ship, an, 0, 0), games::cues::confirm);
    seen = drawn_now();
    EXPECT_TRUE(has(seen, picture_a(l, l.board[0].at, 3)));
    EXPECT_FALSE(has(seen, picture_a(l, l.board[0].at, 9)));
    EXPECT_FALSE(has(seen, picture_a(l, l.board[0].at, 10)));
    EXPECT_FALSE(has(seen, ghost0));
    // A record with a broken picture of the first kind only draws it for a part of another kind
    // lost too, and not the outline.
    auto first_only = l;
    first_only.board[0].broken = {9, -1, -1};
    const sc::engine_room sparse(loaded(first_only));
    ship.bays[0][0].part = -1;
    ship.bays[0][0].hit = true;
    for (const int lost : {1, 2}) {
        ship.bays[0][0].lost = static_cast<std::int8_t>(lost);
        auto shown = sparse.start();
        recording_renderer r;
        sparse.draw(r, ship, shown, -100, -100);
        EXPECT_TRUE(has(r.seen, picture_a(first_only, first_only.board[0].at, 9))) << lost;
        EXPECT_FALSE(has(r.seen, ghost0)) << lost;
    }
    // A broken picture that is none of the first sheet's is refused, and so are more than three.
    auto bad = to_json(l);
    bad["board"][0]["broken"] = {9, 4000};
    EXPECT_FALSE(sc::read_engine_room_layout(bad.dump(), "layouts/engine_room.json", true));
    bad["board"][0]["broken"] = {9, static_cast<int>(l.cuts_a.size())};
    EXPECT_FALSE(sc::read_engine_room_layout(bad.dump(), "layouts/engine_room.json", true));
    bad["board"][0]["broken"] = {9, 9, 9, 9};
    EXPECT_FALSE(sc::read_engine_room_layout(bad.dump(), "layouts/engine_room.json", true));
}

TEST(engine_room_layout, a_part_without_a_picture_is_drawn_as_the_plain_one) {
    rack_fixture f;
    // The drive's first socket has pictures of its first kind only, and the bell, its second, has
    // none among the spares either.
    f.l.board[0].lists = {1, -1, -1};
    f.l.board[0].broken = {9, -1, -1};
    f.l.unpictured = {true, 12, 13, 14};
    f.l.zones = {{f.l.picks[0][0].area, "DRIVE"}};
    f.l.tip.also_takes = "It also takes: {}.";
    auto record = to_json(f.l);
    record["columns"][1].erase("cells");
    record["columns"][2].erase("cells");
    record["columns"][2].erase("tiers");
    record["keepsakes"]["slots"][0].erase("picture");
    const auto read_record = [](const nlohmann::json& j, bool own = true) {
        return sc::read_engine_room_layout(j.dump(), "layouts/engine_room.json", own);
    };
    const auto read = read_record(record);
    ASSERT_TRUE(read) << read.error().message;
    ASSERT_TRUE(read->columns[1].cells.front());
    EXPECT_EQ(read->columns[1].cells.front()->picture, 13);
    // A column without a name is of a part shown elsewhere, and stays out of the rack; a keepsake
    // with a mark of its own keeps it.
    EXPECT_FALSE(read->columns[2].cells.front());
    EXPECT_EQ(read->keepsakes.slots[0].picture, 13);
    EXPECT_EQ(read->keepsakes.slots[1].picture, -1);
    const sc::engine_room room(loaded(*read));
    const auto drawn_now = [&] {
        auto an = room.start();
        room.turn_spares(f.ship, an);
        recording_renderer r;
        room.draw(r, f.ship, an, -100, -100);
        return r.seen;
    };
    const auto at = f.l.board[0].at;
    const auto has = [&](const std::vector<drawn>& seen, int picture) {
        return std::ranges::find(seen, picture_a(f.l, at, picture)) != seen.end();
    };
    auto& socket = f.ship.bays[0][0];
    socket.part = 0;
    f.ship.refresh();
    EXPECT_FALSE(has(drawn_now(), 12));
    socket.part = 1;
    f.ship.refresh();
    EXPECT_TRUE(has(drawn_now(), 12));
    // Knocked out, it is the plain wreck and not that of the socket's first part.
    socket.part = -1, socket.hit = true, socket.lost = 1;
    auto seen = drawn_now();
    EXPECT_TRUE(has(seen, 14));
    EXPECT_FALSE(has(seen, 9));
    socket.lost = 0;
    seen = drawn_now();
    EXPECT_FALSE(has(seen, 14));
    EXPECT_TRUE(has(seen, 9));
    // (Of a first part without pictures too, which a ship does not say was lost.)
    {
        auto bare = *read;
        bare.board[0].lists[0] = bare.board[0].broken[0] = -1;
        const sc::engine_room other(loaded(bare));
        socket.lost = -1;
        auto an = other.start();
        recording_renderer r;
        other.draw(r, f.ship, an, -100, -100);
        EXPECT_TRUE(has(r.seen, 14));
    }
    // The empty socket names what it takes beside its first part.
    socket.hit = false, socket.lost = -1;
    const auto words =
        tip_words(room, f.ship, centre(f.l.picks[0][0].area).x, centre(f.l.picks[0][0].area).y);
    std::string said;
    for (const auto& d : words)
        said += d.text + " ";
    EXPECT_NE(said.find("It also takes: part1."), std::string::npos) << said;

    // Of a part that comes in outlines the item's own is drawn.
    auto outlined = record;
    outlined["unpictured"]["outlines"] = {
        {"round", {{"fitted", 5}, {"spare", 6}, {"broken", 7}, {"bays", {0}}}},
        {"square", {{"fitted", 12}, {"spare", 13}, {"broken", 14}}}};
    auto with = read_record(outlined);
    ASSERT_TRUE(with) << with.error().message;
    std::vector<games::trade::item> items;
    for (const auto& id : f.ship.layout->item_ids)
        items.push_back({id, "ship", id, games::trade::item_kind::fitted});
    items[1].outline = "round";
    const auto taken = [&] {
        return with->take_items(*games::trade::item_table::make(items), *f.ship.layout);
    };
    EXPECT_EQ(taken(), "");
    EXPECT_EQ(with->columns[1].cells.front()->picture, 6);
    const auto shown_by = [&](const layout& l) {
        const sc::engine_room other(loaded(l));
        auto an = other.start();
        recording_renderer r;
        other.draw(r, f.ship, an, -100, -100);
        return r.seen;
    };
    socket.part = 1;
    EXPECT_TRUE(has(shown_by(*with), 5));
    socket.part = -1, socket.hit = true, socket.lost = 1;
    EXPECT_TRUE(has(shown_by(*with), 7));
    items[1].outline = "star";
    EXPECT_NE(taken().find("has none of that name. It has: round, square"), std::string::npos)
        << taken();
    items[1].outline.clear();
    // Where a place names whose its pictures are, the order the socket takes its parts in does not
    // matter: its first may be one without a picture, and is so broken too where the ship does not
    // say what was lost.
    outlined["board"][0]["lists"] = {1};
    outlined["board"][0]["broken"] = {9};
    outlined["board"][0]["parts"] = {f.ship.layout->item_ids[1]};
    with = read_record(outlined);
    ASSERT_TRUE(with) << with.error().message;
    EXPECT_EQ(taken(), "");
    socket.lost = -1;
    seen = shown_by(*with);
    EXPECT_TRUE(has(seen, 14));
    EXPECT_FALSE(has(seen, 9));
    socket.lost = 1;
    EXPECT_TRUE(has(shown_by(*with), 9));
    socket.hit = false, socket.lost = -1, socket.part = 0;
    EXPECT_TRUE(has(shown_by(*with), 12));
    socket.part = -1;
    outlined["board"][0]["parts"] = {"nothing"};
    with = read_record(outlined);
    ASSERT_TRUE(with);
    EXPECT_NE(taken().find("the ship has no such part"), std::string::npos) << taken();

    // What a record cannot say.
    auto wrong = outlined;
    wrong["board"][0]["parts"] = nlohmann::json::array();
    EXPECT_FALSE(read_record(wrong));
    wrong = outlined;
    wrong["unpictured"]["outlines"]["round"].erase("spare");
    EXPECT_FALSE(read_record(wrong));
    wrong = record;
    wrong["unpictured"]["spare"] = static_cast<int>(f.l.cuts_a.size());
    auto why = read_record(wrong);
    ASSERT_FALSE(why);
    EXPECT_NE(why.error().message.find("'cuts_a'"), std::string::npos) << why.error().message;
    wrong = record;
    wrong["tip"]["also_takes"] = "It takes more.";
    why = read_record(wrong);
    ASSERT_FALSE(why);
    EXPECT_NE(why.error().message.find("must have {}"), std::string::npos) << why.error().message;
    wrong = to_json(plain_layout());
    wrong["unpictured"] = record["unpictured"];
    why = read_record(wrong, false);
    ASSERT_FALSE(why);
    EXPECT_NE(why.error().message.find("rules/ship.json"), std::string::npos);
}

TEST(engine_room_layout, clicks_go_through_the_parts_a_socket_takes_where_its_pick_names_one) {
    rack_fixture f;
    f.l.rack = {};
    f.l.unpictured = {true, 12, 13, 14};
    f.l.board[0].how = layout::style::animated;
    f.l.board[0].lists = {1, -1, -1};
    f.l.picks[0][0].column = 0;
    const sc::engine_room room(loaded(f.l));
    auto& socket = f.ship.bays[0][0];
    socket.part = -1, socket.hit = false;
    for (auto& count : f.ship.spares)
        count = 0;
    f.ship.spares[1] = 1;
    f.ship.refresh();
    auto an = room.start();
    // Without the part its pick names in the hold it is given the other that it takes, and shown
    // with the plain picture, not as the first.
    EXPECT_EQ(click_pick(room, f.l, f.ship, an, 0, 0), games::cues::confirm);
    EXPECT_EQ(socket.part, 1);
    recording_renderer r;
    room.draw(r, f.ship, an, -100, -100);
    EXPECT_NE(std::ranges::find(r.seen, picture_a(f.l, f.l.board[0].at, 12)), r.seen.end());
    f.ship.spares[0] = 1;
    for (const int next : {-1, 0, -1, 1, -1, 0}) {
        EXPECT_EQ(click_pick(room, f.l, f.ship, an, 0, 0), games::cues::confirm);
        EXPECT_EQ(socket.part, next);
    }
}

// --- The fans ---

namespace {

/// The plain room with two fans clear of everything else in it: the first of three pictures of
/// 6 x 6, each shown for two ticks, from the second; the other of two of 4 x 4, three ticks each.
layout fan_layout() {
    auto l = plain_layout();
    l.pictures.fans = "fans";
    l.fans = {{{280, 100}, {{0, 0, 6, 6}, {6, 0, 6, 6}, {12, 0, 6, 6}}, 2, 1},
              {{290, 120}, {{0, 6, 4, 4}, {4, 6, 4, 4}}, 3, 0}};
    return l;
}

/// The colour of a fan's picture on the sheet below.
int fan_colour(int fan, int frame) {
    return 40 + 10 * fan + frame;
}

/// The fans' sheet: each picture of one colour of its own, its first pixel left clear.
sc::engine_room::assets loaded_with_fans(const layout& l) {
    auto a = loaded(l);
    content::image sheet;
    sheet.width = 18, sheet.height = 10;
    sheet.pixels.assign(18 * 10, 0);
    for (std::size_t f = 0; f < l.fans.size(); ++f)
        for (std::size_t k = 0; k < l.fans[f].frames.size(); ++k) {
            const auto& c = l.fans[f].frames[k];
            for (int y = c.y; y < c.y + c.h; ++y)
                for (int x = c.x; x < c.x + c.w; ++x)
                    sheet.pixels[static_cast<std::size_t>(y * 18 + x)] = static_cast<std::uint8_t>(
                        fan_colour(static_cast<int>(f), static_cast<int>(k)));
            sheet.pixels[static_cast<std::size_t>(c.y * 18 + c.x)] = 0;
        }
    a.fan_sheet = std::make_shared<const content::image>(std::move(sheet));
    return a;
}

/// The room as it is drawn when it has been open for `ticks`, everything else as at first.
std::vector<std::uint8_t> room_after(const sc::engine_room& room, int ticks) {
    auto ship = ship_in(0);
    auto an = room.start();
    an.fan_ticks = ticks;
    render::indexed_renderer r(room.data().space);
    r.set_palette(0, room.palette().colors);
    room.draw(r, ship, an, -100, -100);
    const auto pixels = r.pixels(0);
    return {pixels.begin(), pixels.end()};
}

} // namespace

TEST(engine_room_layout, the_fans_turn_with_the_clock_and_nothing_else_of_the_room_changes) {
    const auto l = fan_layout();
    const sc::engine_room room(loaded_with_fans(l));
    const sc::engine_room still(loaded(plain_layout()));
    const int across = l.space.width;
    const auto first = room_after(room, 0);
    const auto bare = room_after(still, 0);
    ASSERT_EQ(first.size(), bare.size());
    const auto in_a_fan = [&](int x, int y) {
        return std::ranges::any_of(l.fans, [&](const layout::fan& f) {
            return x >= f.at.x && y >= f.at.y && x < f.at.x + f.frames[0].w &&
                   y < f.at.y + f.frames[0].h;
        });
    };
    int changed = 0;
    for (int ticks = 0; ticks < 40; ++ticks) {
        const auto now = room_after(room, ticks);
        for (std::size_t f = 0; f < l.fans.size(); ++f) {
            const auto& fan = l.fans[f];
            const int frame = (ticks / fan.hold + fan.start) % static_cast<int>(fan.frames.size());
            // The picture the ticks have turned it to, and under its clear pixel the backdrop.
            EXPECT_EQ(now[static_cast<std::size_t>((fan.at.y + 1) * across + fan.at.x + 1)],
                      fan_colour(static_cast<int>(f), frame))
                << "fan " << f << " after " << ticks << " ticks";
            EXPECT_EQ(now[static_cast<std::size_t>(fan.at.y * across + fan.at.x)],
                      bare[static_cast<std::size_t>(fan.at.y * across + fan.at.x)]);
        }
        // Outside the fans the room is what it is without them, whatever the time.
        for (int y = 0; y < l.space.height; ++y)
            for (int x = 0; x < across; ++x)
                if (!in_a_fan(x, y)) {
                    ASSERT_EQ(now[static_cast<std::size_t>(y * across + x)],
                              bare[static_cast<std::size_t>(y * across + x)])
                        << x << ", " << y << " after " << ticks << " ticks";
                }
        changed += now != first;
    }
    EXPECT_GT(changed, 20) << "the fans turn";
    // A turn comes round: the first fan's after six ticks, the second's too, so both after six.
    EXPECT_EQ(room_after(room, 6), first);
    EXPECT_NE(room_after(room, 2), first);
    EXPECT_NE(room_after(room, 3), room_after(room, 2));
}

TEST(engine_room_layout, a_room_without_fans_is_drawn_the_same_whatever_the_time) {
    for (const auto& l : {plain_layout(), moved_layout(), wide_layout()}) {
        const sc::engine_room room(loaded(l));
        EXPECT_EQ(room_after(room, 0), room_after(room, 1));
        EXPECT_EQ(room_after(room, 0), room_after(room, 977));
        // Nothing more is drawn than was: the same pictures, lines and words.
        auto ship = ship_in(0);
        auto an = room.start();
        recording_renderer r;
        room.draw(r, ship, an, -100, -100);
        EXPECT_EQ(sorted(r.seen), sorted(expected(l, 0, 0)));
    }
}

TEST(engine_room_layout, the_screen_turns_the_fans_a_step_each_tick_and_not_each_drawing) {
    const auto l = fan_layout();
    games::combat::ship_systems ship;
    const auto drawing = games::present::make_original_presentation();
    games::session session(small_font(), games::ui::default_bindings(), content::font{},
                           drawing.get());
    session.screens().push(std::make_unique<sc::engine_room_screen>(
        std::make_shared<const sc::engine_room>(loaded_with_fans(l)), ship));
    const auto& fan = l.fans[0];
    const auto shown = [&] {
        const auto& frame = session.draw();
        return frame.pixels[static_cast<std::size_t>((fan.at.y + 1) * frame.width + fan.at.x + 1)];
    };
    const int count = static_cast<int>(fan.frames.size());
    const auto frame_of = [&](int colour) { return colour - fan_colour(0, 0); };
    const int at_first = frame_of(shown());
    ASSERT_GE(at_first, 0);
    ASSERT_LT(at_first, count);
    // Drawing again does not turn it.
    for (int i = 0; i < 5; ++i)
        EXPECT_EQ(frame_of(shown()), at_first);
    // Each `hold` ticks it is a picture on, and comes round.
    int before = at_first;
    for (int step = 1; step <= 2 * count; ++step) {
        for (int i = 0; i < fan.hold; ++i)
            session.tick();
        const int now = frame_of(shown());
        EXPECT_EQ(now, (before + 1) % count) << "after " << step * fan.hold << " ticks";
        before = now;
    }
    EXPECT_EQ(before, at_first);
}

TEST(engine_room_layout, the_reader_reads_fans_and_refuses_the_wrong_ones) {
    const auto l = fan_layout();
    const auto read = sc::read_engine_room_layout(to_json(l).dump(), "layouts/engine_room.json");
    ASSERT_TRUE(read) << read.error().message;
    EXPECT_TRUE(*read == l);
    EXPECT_EQ(read->fans[0].hold, 2);
    EXPECT_EQ(read->fans[0].start, 1);
    // Left out, a fan is shown a tick a picture from its first.
    auto plainer = to_json(l);
    plainer["fans"][1].erase("hold");
    plainer["fans"][1].erase("start");
    const auto defaults = sc::read_engine_room_layout(plainer.dump(), "layouts/engine_room.json");
    ASSERT_TRUE(defaults) << defaults.error().message;
    EXPECT_EQ(defaults->fans[1].hold, 1);
    EXPECT_EQ(defaults->fans[1].start, 0);
    const auto none =
        sc::read_engine_room_layout(to_json(plain_layout()).dump(), "layouts/engine_room.json");
    ASSERT_TRUE(none);
    EXPECT_TRUE(none->fans.empty());
    EXPECT_TRUE(none->pictures.fans.empty());
    struct bad_case {
        std::function<void(nlohmann::json&)> change;
        const char* said;
    };
    const std::vector<bad_case> cases{
        {[](nlohmann::json& j) { j["pictures"].erase("fans"); }, "go together"},
        {[](nlohmann::json& j) { j.erase("fans"); }, "go together"},
        {[](nlohmann::json& j) { j["fans"][0]["hold"] = 0; }, "fans 0: 'hold'"},
        {[](nlohmann::json& j) { j["fans"][0]["start"] = 3; }, "fans 0: 'start'"},
        {[](nlohmann::json& j) { j["fans"][1]["frames"] = nlohmann::json::array(); },
         "fans 1: 'frames' must be 1 to 64 pictures"},
        {[](nlohmann::json& j) { j["fans"][1]["frames"][0] = {1, 2, 3}; }, "four whole numbers"},
        {[](nlohmann::json& j) { j["fans"][1].erase("at"); }, "fans 1: 'at' is needed"},
        {[](nlohmann::json& j) { j["fans"][0]["speed"] = 1; },
         "fans 0: there is nothing called 'speed'"},
        {[](nlohmann::json& j) {
             for (int i = 0; i < 8; ++i)
                 j["fans"].push_back(j["fans"][0]);
         },
         "'fans' must be a list of at most 8"},
    };
    for (const auto& c : cases) {
        auto record = to_json(l);
        c.change(record);
        const auto refused = sc::read_engine_room_layout(record.dump(), "layouts/engine_room.json");
        ASSERT_FALSE(refused) << c.said;
        EXPECT_NE(refused.error().message.find(c.said), std::string::npos)
            << refused.error().message;
    }
}

TEST(engine_room_layout, a_pack_whose_fans_picture_is_not_there_stops) {
    pack_files lacking(room_files(to_json(fan_layout()).dump()));
    const auto refused = games::pack::read_pack_content(lacking.files);
    ASSERT_FALSE(refused);
    EXPECT_NE(refused.error().message.find("there is no picture 'fans'"), std::string::npos)
        << refused.error().message;
}

// --- The sockets' outlines ---

namespace {

/// The plain room with an outline round its first three places: the second sheet's pictures 7, 7
/// and 4, each a little up and left of its place.
layout outlined_layout() {
    auto l = plain_layout();
    for (const auto& [place, picture] : {std::pair{0, 7}, std::pair{1, 7}, std::pair{2, 4}}) {
        auto& p = l.board[static_cast<std::size_t>(place)];
        p.outline = picture;
        p.outline_at = {p.at.x - 4, p.at.y - 5};
    }
    return l;
}

} // namespace

TEST(engine_room_layout, a_sockets_outline_is_drawn_whatever_is_fitted_and_under_every_fitting) {
    const auto l = outlined_layout();
    const auto plain = plain_layout();
    const sc::engine_room room(loaded(l));
    for (const int state : {0, 1, 2}) {
        auto ship = ship_in(state);
        auto an = room.start();
        recording_renderer r;
        room.draw(r, ship, an, -100, -100);
        // Everything the room without outlines draws, and the three outlines besides.
        auto wanted = expected(plain, state, 0);
        for (const int place : {0, 1, 2}) {
            const auto& p = l.board[static_cast<std::size_t>(place)];
            wanted.push_back(picture_b(l, p.outline_at, p.outline));
        }
        // (Of the ship with nothing fitted only the outlines are looked for.)
        if (state != 2) {
            EXPECT_EQ(sorted(r.seen), sorted(wanted)) << "state " << state;
        }
        // They come first after the backdrop: before any fitting, so that none is drawn over.
        ASSERT_GE(r.seen.size(), 4u);
        for (const int place : {0, 1, 2}) {
            const auto& p = l.board[static_cast<std::size_t>(place)];
            EXPECT_EQ(r.seen[static_cast<std::size_t>(1 + place)],
                      picture_b(l, p.outline_at, p.outline))
                << "state " << state;
        }
    }
}

TEST(engine_room_layout, the_reader_reads_outlines_and_refuses_the_wrong_ones) {
    const auto l = outlined_layout();
    const auto read = sc::read_engine_room_layout(to_json(l).dump(), "layouts/engine_room.json");
    ASSERT_TRUE(read) << read.error().message;
    EXPECT_TRUE(*read == l);
    EXPECT_EQ(read->board[2].outline, 4);
    EXPECT_EQ(read->board[2].outline_at, (layout::point{l.board[2].at.x - 4, l.board[2].at.y - 5}));
    EXPECT_EQ(read->board[3].outline, -1);
    struct bad_case {
        std::function<void(nlohmann::json&)> change;
        const char* said;
    };
    const std::vector<bad_case> cases{
        {[](nlohmann::json& j) { j["board"][0]["outline"]["picture"] = b_pictures; },
         "board 0 outline: 'picture' must be one of the pictures of 'cuts_b'"},
        {[](nlohmann::json& j) { j["board"][1]["outline"].erase("picture"); },
         "board 1 outline: 'picture' is needed"},
        {[](nlohmann::json& j) { j["board"][1]["outline"].erase("at"); },
         "board 1 outline: 'at' is needed"},
        {[](nlohmann::json& j) { j["board"][2]["outline"]["colour"] = 3; },
         "board 2 outline: there is nothing called 'colour'"},
    };
    for (const auto& c : cases) {
        auto record = to_json(l);
        c.change(record);
        const auto refused = sc::read_engine_room_layout(record.dump(), "layouts/engine_room.json");
        ASSERT_FALSE(refused) << c.said;
        EXPECT_NE(refused.error().message.find(c.said), std::string::npos)
            << refused.error().message;
    }
}

// --- The hull's gauge ---

namespace {

/// The plain room with a gauge of the hull in a clear part of it: ten lamps of four units, one
/// apart, the number under them; a tip, to tell of it.
layout gauge_layout() {
    auto l = plain_layout();
    l.hull = {true,
              {200, 150, 259, 189},
              {204, 154, 253, 163},
              10,
              1,
              30,
              {200, 60, 168, 9},
              "Hull",
              "Words.",
              41,
              42,
              43,
              44,
              45,
              46};
    l.tip = {true, 4, 170, 300, 6, 2, 7, 8, " - ", "Empty", "Nothing.", {}};
    return l;
}

/// The room drawn with the hull at `value`, the pointer at a place.
std::vector<std::uint8_t> room_with_hull(const sc::engine_room& room, int value, int x = -100,
                                         int y = -100, bool armed = false,
                                         std::vector<std::string>* words = nullptr) {
    auto ship = ship_in(0);
    auto an = room.start();
    an.hull = value, an.hull_armed = armed;
    recording_renderer r;
    r.begin_frame(room.data().space);
    r.set_palette(0, room.palette().colors);
    room.draw(r, ship, an, x, y);
    if (words)
        for (const auto& d : r.seen)
            if (d.what == 't')
                words->push_back(d.text);
    const auto& image = r.screen_image();
    return image.pixels;
}

} // namespace

TEST(engine_room_layout, the_hulls_gauge_lights_its_lamps_by_the_hundredths_and_warns_when_low) {
    const auto l = gauge_layout();
    const auto& h = l.hull;
    const sc::engine_room room(loaded(l));
    const sc::engine_room without(loaded([] {
        auto plain = gauge_layout();
        plain.hull = {};
        return plain;
    }()));
    const int across = l.space.width;
    const auto bare = room_with_hull(without, 100);
    const auto lamp = [&](const std::vector<std::uint8_t>& p, int i) {
        return p[static_cast<std::size_t>((h.bar.y0 + 2) * across + h.bar.x0 + i * 5 + 1)];
    };
    const auto frame = [&](const std::vector<std::uint8_t>& p) {
        return p[static_cast<std::size_t>(h.area.y0 * across + h.area.x0 + 10)];
    };
    struct want {
        int value, lit;
        bool low;
    };
    for (const auto& w : {want{100, 10, false}, want{95, 10, false}, want{60, 6, false},
                          want{31, 4, false}, want{30, 3, true}, want{7, 1, true}, want{1, 1, true},
                          want{0, 0, true}, want{250, 10, false}, want{-5, 0, true}}) {
        std::vector<std::string> words;
        const auto now = room_with_hull(room, w.value, -100, -100, false, &words);
        for (int i = 0; i < 10; ++i)
            EXPECT_EQ(lamp(now, i), i < w.lit ? (w.low ? h.warn : h.fill) : h.dim)
                << "lamp " << i << " at " << w.value;
        // (Between two lamps the room shows through.)
        EXPECT_EQ(now[static_cast<std::size_t>((h.bar.y0 + 2) * across + h.bar.x0 + 4)],
                  bare[static_cast<std::size_t>((h.bar.y0 + 2) * across + h.bar.x0 + 4)]);
        EXPECT_EQ(frame(now), w.low ? h.warn : h.frame) << w.value;
        const auto said = std::to_string(std::clamp(w.value, 0, 100)) + "%";
        EXPECT_NE(std::ranges::find(words, said), words.end()) << said;
        // Nothing outside the gauge's box is drawn any differently for it, whatever it shows.
        for (int y = 0; y < l.space.height; ++y)
            for (int x = 0; x < across; ++x)
                if (x < h.area.x0 || x > h.area.x1 || y < h.area.y0 || y > h.area.y1) {
                    ASSERT_EQ(now[static_cast<std::size_t>(y * across + x)],
                              bare[static_cast<std::size_t>(y * across + x)])
                        << x << ", " << y << " at " << w.value;
                }
    }
    EXPECT_NE(room_with_hull(room, 100), room_with_hull(room, 60));
    EXPECT_NE(room_with_hull(room, 60), room_with_hull(room, 30));
    EXPECT_NE(room_with_hull(room, 30), room_with_hull(room, 0));
    // A room that is told nothing shows a whole hull.
    auto an = room.start();
    EXPECT_EQ(an.hull, 100);
}

TEST(engine_room_layout, the_hulls_gauge_is_pointed_at_told_of_and_clicked) {
    const auto l = gauge_layout();
    const auto& h = l.hull;
    const sc::engine_room room(loaded(l));
    const int across = l.space.width;
    const auto at = centre(h.area);
    const auto frame = [&](const std::vector<std::uint8_t>& p) {
        return p[static_cast<std::size_t>(h.area.y0 * across + h.area.x0 + 10)];
    };
    EXPECT_EQ(room.at(at.x, at.y, room.start()).what, sc::engine_room::target::kind::hull);
    EXPECT_NE(room.at(h.area.x0 - 1, at.y, room.start()).what, sc::engine_room::target::kind::hull);
    // Pointed at, its frame is the pointer's colour and the tip names it with its number; armed,
    // and not pointed at, the frame says a click would mend.
    std::vector<std::string> words;
    EXPECT_EQ(frame(room_with_hull(room, 60, at.x, at.y, false, &words)), h.point);
    EXPECT_NE(std::ranges::find(words, "Hull - 60%"), words.end());
    EXPECT_NE(std::ranges::find(words, "Words."), words.end());
    EXPECT_EQ(frame(room_with_hull(room, 60, -100, -100, true)), h.armed);
    EXPECT_EQ(frame(room_with_hull(room, 20, -100, -100, true)), h.armed);
    EXPECT_EQ(frame(room_with_hull(room, 20, at.x, at.y, true)), h.point);
    // The screen asks the game for the number before each drawing, and a click on the gauge
    // (with the pointer or the keys' choosing key) does what the game says, and nothing else.
    games::combat::ship_systems ship;
    ship.spares[0] = 2;
    const auto drawing = games::present::make_original_presentation();
    games::session session(small_font(), games::ui::default_bindings(), content::font{},
                           drawing.get());
    auto screen = std::make_unique<sc::engine_room_screen>(
        std::make_shared<const sc::engine_room>(loaded(l)), ship);
    int hull = 55, mended = 0;
    screen->set_hull([&] { return hull; },
                     [&] {
                         ++mended, hull = std::min(100, hull + 10);
                         return games::cues::confirm;
                     },
                     [&] { return hull < 100; });
    session.screens().push(std::move(screen));
    const auto lamp = [&](int i) {
        const auto& shown = session.draw();
        return shown
            .pixels[static_cast<std::size_t>((h.bar.y0 + 2) * shown.width + h.bar.x0 + i * 5 + 1)];
    };
    EXPECT_EQ(lamp(5), h.fill);
    EXPECT_EQ(lamp(6), h.dim);
    session.feed({input::input_event::kind::pointer, {}, false, 0, 0});
    session.tick();
    session.feed({input::input_event::kind::pointer, {}, false, at.x, at.y});
    session.tick();
    session.feed({input::input_event::kind::button, "mouse:left", true, 0, 0});
    session.tick();
    session.feed({input::input_event::kind::button, "mouse:left", false, 0, 0});
    session.tick();
    EXPECT_EQ(mended, 1);
    EXPECT_EQ(lamp(6), h.fill);
    session.tap("key:return");
    EXPECT_EQ(mended, 2);
    EXPECT_EQ(ship.spares[0], 2) << "the click is the gauge's alone";
    // Elsewhere a click is not the gauge's.
    session.feed({input::input_event::kind::pointer, {}, false, h.area.x0 - 3, at.y});
    session.tick();
    session.tap("key:return");
    EXPECT_EQ(mended, 2);
}

TEST(engine_room_layout, the_reader_reads_a_hull_gauge_and_refuses_a_wrong_one) {
    const auto l = gauge_layout();
    const auto read = sc::read_engine_room_layout(to_json(l).dump(), "layouts/engine_room.json");
    ASSERT_TRUE(read) << read.error().message;
    EXPECT_TRUE(*read == l);
    const auto none =
        sc::read_engine_room_layout(to_json(plain_layout()).dump(), "layouts/engine_room.json");
    ASSERT_TRUE(none);
    EXPECT_FALSE(none->hull.present);
    struct bad_case {
        std::function<void(nlohmann::json&)> change;
        const char* said;
    };
    const std::vector<bad_case> cases{
        {[](nlohmann::json& j) { j["hull"].erase("area"); }, "hull: 'area' is needed"},
        {[](nlohmann::json& j) { j["hull"].erase("number"); }, "hull: 'number' is needed"},
        {[](nlohmann::json& j) { j["hull"]["number"].erase("y"); }, "hull number: 'y'"},
        {[](nlohmann::json& j) { j["hull"].erase("warn"); }, "'warn'"},
        {[](nlohmann::json& j) { j["hull"].erase("label"); }, "'label'"},
        {[](nlohmann::json& j) { j["hull"]["low"] = 101; }, "hull: 'low'"},
        {[](nlohmann::json& j) { j["hull"]["segments"] = 0; }, "hull: 'segments'"},
        {[](nlohmann::json& j) { j["hull"]["segments"] = 60; }, "'bar' is too short"},
        {[](nlohmann::json& j) { j["hull"]["needle"] = 1; },
         "hull: there is nothing called 'needle'"},
    };
    for (const auto& c : cases) {
        auto record = to_json(l);
        c.change(record);
        const auto refused = sc::read_engine_room_layout(record.dump(), "layouts/engine_room.json");
        ASSERT_FALSE(refused) << c.said;
        EXPECT_NE(refused.error().message.find(c.said), std::string::npos)
            << refused.error().message;
    }
}

TEST(engine_room_layout, colours_of_no_entry_are_read_and_drawn_over_its_pictures_as_they_were) {
    const content::rgb gold{240, 201, 61}, rust{151, 71, 41};
    const games::ui::colour_names names{{"gold", gold}};
    auto j = to_json(wide_layout());
    j["clear"] = {rust.r, rust.g, rust.b};
    j["listing"]["shown_colour"] = "gold";
    const auto read = sc::read_engine_room_layout(j.dump(), "x.json", false, &names);
    ASSERT_TRUE(read) << read.error().message;
    j["listing"]["shown_colour"] = "tin";
    EXPECT_FALSE(sc::read_engine_room_layout(j.dump(), "x.json", false, &names));
    const auto& l = *read;
    const auto was = loaded(l).palette;
    const sc::engine_room room(loaded(l));
    auto ship = ship_in(0);
    auto an = room.start();
    render::indexed_renderer r(l.space);
    r.set_palette(0, room.palette().colors);
    const auto pointer = centre(*l.columns[10].area);
    room.draw(r, ship, an, pointer.x, pointer.y);
    const auto units = r.pixels(0);
    const auto at = [&](int x, int y) {
        return room.palette().colors[units[static_cast<std::size_t>(y * l.space.width + x)]];
    };
    EXPECT_EQ(at(l.listing.at.x, l.listing.at.y), gold);
    const auto cell = l.columns[9].cells[0]->at;
    EXPECT_EQ(at(cell.x + 1, cell.y + 1), was.colors[20]);
    EXPECT_EQ(std::ranges::count(room.palette().colors, rust), 1);
}
