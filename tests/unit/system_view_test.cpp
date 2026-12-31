// The system view laid out by its layout record: the record's reader, a pack's record reaching the
// page, every element moved, and the page in a space of 1280 by 720.
#include "formats/modern/png.h"
#include "games/common/campaign/campaign.h"
#include "games/common/hooks/screen_catalog.h"
#include "games/common/present/presentation.h"
#include "games/common/screens/screens.h"
#include "games/common/screens/system_view_layout.h"
#include "games/common/session.h"
#include "games/common/ui/colour_places.h"
#include "games/common/ui/ui.h"
#include "games/common/world/components.h"
#include "games/dos16/present/original_presentation.h"
#include "games/wide/pack/pack_content.h"
#include "games/wide/pack/pack_game.h"
#include "games/wide/present/mesh_painter.h"
#include "games/wide/supply/system_view_layout_json.h"
#include "render/indexed_renderer.h"
#include "temp_root.h"
#include "vfs/vfs.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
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
using namespace starspeed::games;
using layout = screens::system_view_layout;

namespace {

/// A font whose every glyph has ink in its top-left pixel.
content::font test_font() {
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

/// What a drawing call was asked for.
struct call {
    enum class what { clear, line, rect, text, sprite } kind;
    int x = 0, y = 0, x1 = 0, y1 = 0;
    render::color_index colour = 0;
    std::string text;
    int font_height = 0; ///< the height of the font a text was drawn in
};

/// A renderer that notes the calls it is asked for, and draws them on an indexed renderer.
class recording_renderer final : public render::renderer {
public:
    std::vector<call> calls;

    void begin_frame(const core::layout_space& space) override { below_.begin_frame(space); }
    render::page_id create_page() override { return below_.create_page(); }
    void destroy_page(render::page_id page) override { below_.destroy_page(page); }
    void clear(render::page_id page, const render::ink& color) override {
        calls.push_back({call::what::clear, 0, 0, 0, 0, color.entry(), {}});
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
        calls.push_back({call::what::line, x0, y0, x1, y1, p.color.entry(), {}});
        below_.line(v, p, x0, y0, x1, y1);
    }
    void fill_spans(const render::view& v, const render::ink& color, int y0, int y1,
                    std::span<const std::uint16_t> left,
                    std::span<const std::uint16_t> right) override {
        below_.fill_spans(v, color, y0, y1, left, right);
    }
    void fill_rect(const render::view& v, const render::pen& p, const render::rect& r) override {
        calls.push_back({call::what::rect, r.x, r.y, r.w, r.h, p.color.entry(), {}});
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
        calls.push_back({call::what::sprite, x, y, sprite.width, sprite.height, 0, {}});
        return below_.draw_sprite(v, x, y, sprite);
    }
    std::optional<render::rect> draw_sprite_scaled(const render::view& v, int x, int y, int w,
                                                   int h, const content::image& sprite) override {
        return below_.draw_sprite_scaled(v, x, y, w, h, sprite);
    }
    int draw_text(const render::view& v, const content::font& font, render::text_style& style,
                  int x, int y, std::string_view text, unsigned clipping) override {
        calls.push_back(
            {call::what::text, x, y, 0, 0, style.fg.entry(), std::string(text), font.height});
        return below_.draw_text(v, font, style, x, y, text, clipping);
    }
    int text_width(const content::font& font, std::string_view text) const override {
        return below_.text_width(font, text);
    }
    const content::image& screen_image() override { return below_.screen_image(); }
    content::image snapshot() override { return below_.snapshot(); }

    /// The text call whose words start with `start` (the `nth` such).
    const call* text(std::string_view start, int nth = 0) const {
        for (const auto& c : calls)
            if (c.kind == call::what::text && c.text.starts_with(start) && nth-- == 0)
                return &c;
        return nullptr;
    }

private:
    render::indexed_renderer below_;
};

/// A cluster of one system with deposits in `slots`, and another, with the ship at the first.
struct world_of_one {
    entt::registry world;
    content::string_table strings;
    std::vector<entt::entity> systems;
    explicit world_of_one(std::vector<std::pair<int, int>> slots) {
        strings.set("species.name.3", "FEL");
        content::cluster cl;
        content::star_system s;
        s.name = "HERE";
        s.x = 1, s.y = 2, s.z = 3;
        s.species = 5;
        s.trailer = {0, 0, 0, 0, 0, 2};
        s.deposits.assign(11, 0xFF);
        for (const auto& [slot, byte] : slots)
            s.deposits[static_cast<std::size_t>(slot)] = static_cast<std::uint8_t>(byte);
        content::star_system t = s;
        t.name = "THERE";
        cl.systems = {s, t};
        systems = spawn_cluster(world, cl);
        ensure_player(world, systems[0]);
    }
    std::unique_ptr<screens::system_screen> page() {
        const auto none = []() -> std::unique_ptr<ui::screen> { return nullptr; };
        return std::make_unique<screens::system_screen>(
            screens::environment{world, strings}, systems[0],
            [](int) -> std::unique_ptr<ui::screen> { return nullptr; }, nullptr, none, none);
    }
};

/// Every element of the original's record moved, each by an offset of its own.
layout moved_layout() {
    layout l = screens::original_system_view_layout();
    l.title = {13, 250, 19};
    l.frame = {17, 31, 283, 107};
    l.owner = {23, 33};
    l.status = {31, 42};
    l.position = {25, 61};
    l.deposits_heading = {37, 71};
    l.deposits = {{41, 83}, 3, 97, 11};
    l.nothing = {29, 91};
    l.message = {43, 139};
    l.menu = {{53, 157}, 131, 13};
    l.colours = {3, 4, 5, 6, 7, 8};
    return l;
}

/// Checks a text call is at (x, y) in `colour`.
void expect_text(const recording_renderer& r, std::string_view start, int x, int y,
                 render::color_index colour, int nth = 0) {
    const auto* c = r.text(start, nth);
    ASSERT_NE(c, nullptr) << start;
    EXPECT_EQ(c->x, x) << start;
    EXPECT_EQ(c->y, y) << start;
    EXPECT_EQ(c->colour, colour) << start;
}

/// Whether the frame `f` was drawn, its four sides, in `colour`.
bool frame_drawn(const recording_renderer& r, const render::rect& f, render::color_index colour) {
    const int right = f.x + f.w - 1, bottom = f.y + f.h - 1;
    const std::vector<std::array<int, 4>> sides{{f.x, f.y, right, f.y},
                                                {f.x, bottom, right, bottom},
                                                {f.x, f.y, f.x, bottom},
                                                {right, f.y, right, bottom}};
    return std::ranges::all_of(sides, [&](const std::array<int, 4>& s) {
        return std::ranges::any_of(r.calls, [&](const call& c) {
            return c.kind == call::what::line && c.x == s[0] && c.y == s[1] && c.x1 == s[2] &&
                   c.y1 == s[3] && c.colour == colour;
        });
    });
}

core::result<layout> read(std::string_view text) {
    return supply::read_system_view_layout(text, "layouts/system_view.json");
}

} // namespace

TEST(system_view_layout, reads_every_field_and_keeps_the_originals_for_the_rest) {
    const auto empty = read("{}");
    ASSERT_TRUE(empty) << empty.error().message;
    EXPECT_EQ(empty->frame, screens::original_system_view_layout().frame);
    EXPECT_EQ(empty->menu, screens::original_system_view_layout().menu);
    EXPECT_EQ(empty->space, core::layout_space{});

    const auto full = read(R"({"space": [1280, 720], "shape": "square",
        "title": {"x": 13, "width": 250, "y": 19},
        "frame": {"x": 17, "y": 31, "width": 283, "height": 107},
        "owner": {"x": 23, "y": 33}, "status": {"x": 31, "y": 42}, "position": {"x": 25, "y": 61},
        "deposits_heading": {"x": 37, "y": 71},
        "deposits": {"x": 41, "y": 83, "columns": 3, "across": 97, "down": 11},
        "nothing": {"x": 29, "y": 91}, "message": {"x": 43, "y": 139},
        "menu": {"x": 53, "y": 157, "width": 131, "step": 13},
        "colours": {"background": 3, "text": 4, "dim": 5, "highlight": 6, "highlight_text": 7,
                    "frame": 8}})");
    ASSERT_TRUE(full) << full.error().message;
    auto want = moved_layout();
    want.space = {1280, 720, core::layout_space::pixel_shape::square};
    EXPECT_EQ(full->space, want.space);
    EXPECT_EQ(full->title, want.title);
    EXPECT_EQ(full->frame, want.frame);
    EXPECT_EQ(full->owner, want.owner);
    EXPECT_EQ(full->status, want.status);
    EXPECT_EQ(full->position, want.position);
    EXPECT_EQ(full->deposits_heading, want.deposits_heading);
    EXPECT_EQ(full->deposits, want.deposits);
    EXPECT_EQ(full->nothing, want.nothing);
    EXPECT_EQ(full->message, want.message);
    EXPECT_EQ(full->menu, want.menu);
    EXPECT_EQ(full->colours, want.colours);
}

TEST(system_view_layout, refuses_what_it_does_not_know_naming_the_file_and_the_place) {
    const std::vector<std::pair<std::string, std::string>> cases{
        {"[]", "must be an object"},
        {"not json", "is not JSON"},
        {R"({"where": 1})", "there is nothing called 'where'"},
        {R"({"owner": {"x": 1, "z": 2}})", "'owner': there is nothing called 'z'"},
        {R"({"owner": {"x": "1"}})", "'owner': 'x' must be a whole number"},
        {R"({"owner": {"x": -1}})", "'owner': 'x' must be a whole number from 0"},
        {R"({"owner": {"x": 320}})", "'owner': lies outside the space (320 by 200)"},
        {R"({"menu": {"y": 4097}})", "'menu': 'y' must be a whole number from 0 to 4096"},
        {R"({"menu": {"x": 250}})", "'menu': goes beyond the space"},
        {R"({"frame": {"width": 0}})", "'frame': 'width' must be a whole number from 1"},
        {R"({"frame": {"x": 30}})", "'frame': goes beyond the space"},
        {R"({"title": {"x": 1}})", "'title': goes beyond the space"},
        {R"({"deposits": {"columns": 0}})",
         "'deposits': 'columns' must be a whole number from 1 to 11"},
        {R"({"deposits": {"across": 400}})", "'deposits': goes beyond the space"},
        {R"({"colours": {"text": 256}})", "'colours': 'text' must be a colour"},
        {R"({"colours": {"ink": 2}})", "'colours': there is nothing called 'ink'"},
        {R"({"space": [8, 8]})", "'space' must be two whole numbers from 16 to 4096"},
        {R"({"space": [100, 100]})", "'title': goes beyond the space (100 by 100)"},
        {R"({"shape": "round"})", "'shape' must be"},
    };
    for (const auto& [text, said] : cases) {
        const auto r = read(text);
        ASSERT_FALSE(r) << text;
        EXPECT_NE(r.error().message.find("layouts/system_view.json"), std::string::npos)
            << r.error().message;
        EXPECT_NE(r.error().message.find(said), std::string::npos)
            << text << " said: " << r.error().message;
    }
}

TEST(system_view_layout, draws_every_element_where_a_moved_record_puts_it) {
    for (const bool with_deposits : {true, false}) {
        world_of_one w(
            with_deposits
                ? std::vector<std::pair<int, int>>{{0, 1}, {2, 0x12}, {3, 3}, {5, 4}, {9, 0}}
                : std::vector<std::pair<int, int>>{});
        session s{test_font(), ui::default_bindings()};
        const auto l = moved_layout();
        auto made = w.page();
        made->set_layout(l);
        auto* page = made.get();
        s.screens().push(std::move(made));
        if (with_deposits)
            s.tap("key:return"); // (the cursor starts on MINE: a deposit is mined, and said)
        recording_renderer r;
        input::bindings b = ui::default_bindings();
        input::input_state in(b);
        ui::theme theme;
        const auto font = test_font();
        ui::screen_context ctx{r, in, font, theme, 9};
        page->draw(ctx);

        ASSERT_FALSE(r.calls.empty());
        EXPECT_EQ(r.calls.front().kind, call::what::clear);
        EXPECT_EQ(r.calls.front().colour, 3);
        const int name_w = r.text_width(font, "HERE");
        expect_text(r, "HERE", 13 + (250 - name_w) / 2, 19, 6);
        EXPECT_TRUE(frame_drawn(r, l.frame, 8));
        expect_text(r, "OWNER: ", 23, 33, 4);
        expect_text(r, "STATUS: ", 31, 42, 4);
        expect_text(r, "POSITION: ", 25, 61, 5);
        expect_text(r, "DEPOSITS:", 37, 71, 4);
        if (with_deposits) {
            for (int k = 0; k < 5; ++k)
                expect_text(r, "TYPE ", 41 + (k % 3) * 97, 83 + (k / 3) * 11, 4, k);
            EXPECT_EQ(r.text("NOTHING"), nullptr);
            expect_text(r, "MINED TYPE 1", 43, 139, 6);
        } else {
            expect_text(r, "NOTHING", 29, 91, 5);
            EXPECT_EQ(r.text("MINED"), nullptr);
        }
        // The menu: its lines `step` apart, the chosen one (MINE) on the bar, those not open dim.
        const std::vector<std::string> lines{"TALK TO ", "TRADE WITH ", "MINE A DEPOSIT",
                                             "FLY",      "VIEW SHIP",   "LEAVE"};
        for (int i = 0; i < 6; ++i)
            expect_text(r, lines[static_cast<std::size_t>(i)], 53, 157 + 13 * i,
                        i == 2  ? 7
                        : i < 2 ? 5
                                : 4,
                        0);
        EXPECT_TRUE(std::ranges::any_of(r.calls, [](const call& c) {
            return c.kind == call::what::rect && c.x == 51 && c.y == 157 + 26 - 1 && c.x1 == 131 &&
                   c.y1 == 13 && c.colour == 6;
        })) << "the menu's bar";
        // In the frame too: the owner's first letter, the frame's corner and the menu's bar.
        EXPECT_EQ(r.get_pixel(0, 23, 33), 4);
        EXPECT_EQ(r.get_pixel(0, 17, 31), 8);
        EXPECT_EQ(r.get_pixel(0, 51, 182), 6);
        // The keys work as before: down to the last line, and Return leaves.
        for (int i = 0; i < 3; ++i)
            s.tap("key:down");
        s.tap("key:return");
        EXPECT_TRUE(s.screens().empty());
    }
}

namespace {

/// The original's layout, each place and size four times larger, in a 1280 by 720 space.
layout wide_layout() {
    layout l;
    l.space = {1280, 720, core::layout_space::pixel_shape::square};
    l.title = {0, 1280, 32};
    l.frame = {48, 80, 1184, 480};
    l.owner = {80, 112};
    l.status = {80, 152};
    l.position = {80, 192};
    l.deposits_heading = {80, 248};
    l.deposits = {{104, 288}, 2, 560, 36};
    l.nothing = {104, 288};
    l.message = {80, 528};
    l.menu = {{1000, 600}, 200, 18};
    return l;
}

} // namespace

TEST(system_view_layout, lays_out_a_page_of_1280_by_720_on_either_renderer) {
    for (const int per_unit : {1, 2}) {
        auto drawing = per_unit == 1 ? present::make_original_presentation()
                                     : present::make_truecolour_presentation(2, {}, nullptr);
        world_of_one w({{4, 2}});
        session s{test_font(), ui::default_bindings(), {}, drawing.get()};
        auto made = w.page();
        made->set_layout(wide_layout());
        s.screens().push(std::move(made));
        EXPECT_EQ(s.screens().layout().width, 1280);
        s.tap("key:return"); // (mines the deposit)
        const auto& shown = s.draw();
        EXPECT_EQ(shown.width, 1280 * per_unit);
        EXPECT_EQ(shown.height, 720 * per_unit);
        const ui::theme t;
        auto& r = s.renderer();
        EXPECT_EQ(r.get_pixel(0, 48, 80), t.frame);
        EXPECT_EQ(r.get_pixel(0, 1231, 559), t.frame);
        EXPECT_EQ(r.get_pixel(0, 80, 112), t.text);       // (the owner)
        EXPECT_EQ(r.get_pixel(0, 104, 288), t.text);      // (the deposit)
        EXPECT_EQ(r.get_pixel(0, 80, 528), t.highlight);  // (what mining said)
        EXPECT_EQ(r.get_pixel(0, 998, 635), t.highlight); // (the bar on MINE, the third line)
        EXPECT_EQ(r.get_pixel(0, 1000, 636), t.highlight_text);
        EXPECT_EQ(r.get_pixel(0, 1000, 690), t.text); // (LEAVE)
        // The keys move through the menu and leave as at 320 by 200.
        for (int i = 0; i < 3; ++i)
            s.tap("key:down");
        s.tap("key:return");
        EXPECT_TRUE(s.screens().empty()) << per_unit;
    }
}

TEST(system_view_layout, a_packs_record_reaches_the_page_and_a_bad_one_stops_the_game) {
    const auto saves = starspeed::test_files::temp_root() / "starspeed_system_view_test";
    std::filesystem::remove_all(saves);
    for (const bool good : {true, false}) {
        vfs::vfs files;
        auto source =
            vfs::directory_source::open(std::string(STARSPEED_SOURCE_DIR) + "/tests/fixtures/pack");
        ASSERT_TRUE(source);
        files.mount("pack", std::move(*source));
        auto more = std::make_unique<vfs::memory_source>();
        more->add("layouts/system_view.json",
                  good
                      ? std::string_view(R"({"space": [1280, 720], "menu": {"x": 1000, "y": 600}})")
                      : std::string_view(R"({"menu": {"x": 1000}})"));
        files.mount("mod:layout", std::move(more));
        auto loaded = pack::load_pack(files, saves);
        if (!good) {
            ASSERT_FALSE(loaded);
            EXPECT_NE(loaded.error().message.find("layouts/system_view.json: 'menu'"),
                      std::string::npos)
                << loaded.error().message;
            continue;
        }
        ASSERT_TRUE(loaded) << loaded.error().message;
        auto& game = *loaded->campaign;
        EXPECT_EQ(game.content_of_game().system_view().menu.at.x, 1000);
        ASSERT_TRUE(game.begin_new_game(1));
        const auto page = game.make_page_here();
        auto* view = dynamic_cast<screens::system_screen*>(page.get());
        ASSERT_NE(view, nullptr);
        EXPECT_EQ(view->layout().width, 1280);
        EXPECT_EQ(view->layout_record().menu.at, (layout::place{1000, 600}));
        EXPECT_EQ(view->layout_record().frame, screens::original_system_view_layout().frame);
    }
    // A pack without the file has the original's.
    vfs::vfs plain;
    auto source =
        vfs::directory_source::open(std::string(STARSPEED_SOURCE_DIR) + "/tests/fixtures/pack");
    ASSERT_TRUE(source);
    plain.mount("pack", std::move(*source));
    const auto content = pack::read_pack_content(plain);
    ASSERT_TRUE(content) << content.error().message;
    EXPECT_EQ((*content)->system_view().menu, screens::original_system_view_layout().menu);
    EXPECT_EQ((*content)->system_view().space, core::layout_space{});
}

TEST(system_view_layout, reads_a_picture_a_description_and_a_font_and_refuses_what_is_wrong) {
    const auto none = read("{}");
    ASSERT_TRUE(none);
    EXPECT_FALSE(none->picture);
    EXPECT_FALSE(none->description);
    EXPECT_EQ(none->font, layout::body_font::large);

    const auto full = read(R"({"space": [640, 400], "picture": {"x": 300, "y": 20, "width": 320,
        "height": 200, "folder": "systems"},
        "description": {"x": 10, "y": 300, "width": 200, "lines": 3, "step": 12},
        "font": {"size": "small"}})");
    ASSERT_TRUE(full) << full.error().message;
    ASSERT_TRUE(full->picture);
    EXPECT_EQ(full->picture->area, (render::rect{300, 20, 320, 200}));
    EXPECT_EQ(full->picture->folder, "systems");
    ASSERT_TRUE(full->description);
    EXPECT_EQ(*full->description, (layout::description_lines{{10, 300}, 200, 3, 12}));
    EXPECT_EQ(full->font, layout::body_font::small);
    // (The lines of a description are one and the step the font's own unless given.)
    const auto bare = read(R"({"description": {"x": 1, "y": 2, "width": 3}})");
    ASSERT_TRUE(bare);
    EXPECT_EQ(*bare->description, (layout::description_lines{{1, 2}, 3, 1, 0}));
    EXPECT_EQ(read(R"({"font": {"size": "large"}})")->font, layout::body_font::large);

    const std::vector<std::pair<std::string, std::string>> cases{
        {R"({"picture": {"x": 0, "y": 0, "width": 8, "height": 8}})",
         "'picture': 'folder' is needed"},
        {R"({"picture": {"x": 0, "y": 0, "width": 8, "height": 8, "folder": "a/b"}})",
         "'picture': 'folder' must be a plain name"},
        {R"({"picture": {"x": 0, "y": 0, "width": 8, "height": 8, "folder": ".."}})",
         "'picture': 'folder' must be a plain name"},
        {R"({"picture": {"x": 0, "y": 0, "width": 0, "height": 8, "folder": "s"}})",
         "'picture': 'width' must be a whole number from 1"},
        {R"({"picture": {"x": 0, "y": 0, "width": 8, "height": 8, "folder": "s", "z": 1}})",
         "'picture': there is nothing called 'z'"},
        {R"({"picture": {"x": 300, "y": 0, "width": 40, "height": 8, "folder": "s"}})",
         "'picture': goes beyond the space (320 by 200)"},
        {R"({"picture": {"x": 0, "y": 195, "width": 4, "height": 8, "folder": "s"}})",
         "'picture': goes beyond the space"},
        {R"({"description": {"x": 1, "y": 2}})", "'description': 'width' is needed"},
        {R"({"description": {"x": 1, "y": 2, "width": 3, "lines": 17}})",
         "'description': 'lines' must be a whole number from 1 to 16"},
        {R"({"description": {"x": 1, "y": 2, "width": 3, "lines": 0}})",
         "'description': 'lines' must be a whole number from 1 to 16"},
        {R"({"description": {"x": 400, "y": 2, "width": 3}})",
         "'description': lies outside the space"},
        {R"({"description": {"x": 300, "y": 2, "width": 40}})",
         "'description': goes beyond the space"},
        {R"({"font": {"size": "huge"}})", "'font': 'size' must be \"large\" or \"small\""},
        {R"({"font": {}})", "'font': 'size' is needed"},
        {R"({"font": "small"})", "'font': must be an object"},
    };
    for (const auto& [text, said] : cases) {
        const auto r = read(text);
        ASSERT_FALSE(r) << text;
        EXPECT_NE(r.error().message.find("layouts/system_view.json"), std::string::npos)
            << r.error().message;
        EXPECT_NE(r.error().message.find(said), std::string::npos)
            << text << " said: " << r.error().message;
    }
}

namespace {

/// A picture of `w` by `h` pixels, every pixel `index` (a palette picture).
std::shared_ptr<const content::image> flat_picture(int w, int h, std::uint8_t index) {
    auto image = std::make_shared<content::image>();
    image->width = w, image->height = h;
    image->pixels.assign(static_cast<std::size_t>(w) * static_cast<std::size_t>(h), index);
    return image;
}

/// What a page draws when drawn once with `font` (and `small` as the cockpit's lettering, if any).
recording_renderer drawn(screens::system_screen& page, const content::font& font,
                         const content::font* small = nullptr) {
    recording_renderer r;
    input::bindings b = ui::default_bindings();
    input::input_state in(b);
    ui::theme theme;
    ui::screen_context ctx{r, in, font, theme, 9};
    ctx.cockpit_font = small;
    page.draw(ctx);
    return r;
}

} // namespace

TEST(system_view_layout, draws_the_picture_first_where_the_record_puts_it_and_the_rest_over_it) {
    world_of_one w({{0, 1}});
    layout l = screens::original_system_view_layout();
    l.picture = layout::picture_area{{200, 30, 4, 3}, "systems"};
    const auto font = test_font();
    for (const bool given : {true, false}) {
        auto made = w.page();
        made->set_layout(l);
        if (given)
            made->set_picture(flat_picture(4, 3, 7));
        auto r = drawn(*made, font);
        const auto sprite = std::ranges::find_if(
            r.calls, [](const call& c) { return c.kind == call::what::sprite; });
        if (!given) {
            EXPECT_EQ(sprite, r.calls.end()) << "no picture, nothing drawn";
            continue;
        }
        ASSERT_NE(sprite, r.calls.end());
        EXPECT_EQ(sprite->x, 200);
        EXPECT_EQ(sprite->y, 30);
        EXPECT_EQ(sprite->x1, 4);
        EXPECT_EQ(sprite->y1, 3);
        // (It comes after the clearing, before the page's words.)
        EXPECT_EQ(r.calls.front().kind, call::what::clear);
        EXPECT_LT(sprite - r.calls.begin(), std::ranges::find_if(r.calls, [](const call& c) {
                                                return c.kind == call::what::text;
                                            }) - r.calls.begin());
        // The pixels are the picture's.
        const auto& shown = r.screen_image();
        EXPECT_EQ(shown.pixels[static_cast<std::size_t>(31) * 320 + 201], 7);
    }
    // A picture given to a page whose layout has no place for one is not drawn.
    auto plain = w.page();
    plain->set_picture(flat_picture(4, 3, 7));
    const auto r = drawn(*plain, font);
    EXPECT_TRUE(
        std::ranges::none_of(r.calls, [](const call& c) { return c.kind == call::what::sprite; }));
}

TEST(system_view_layout, writes_the_description_wrapped_and_cut_to_its_lines) {
    world_of_one w({});
    layout l = screens::original_system_view_layout();
    const std::string text = "aaa bbb ccc ddd eee fff";
    const auto font = test_font();
    // (The test font is 4 wide with 1 more between letters: 'aaa bbb' is as wide as 7 glyphs.)
    for (const auto& [lines, width, want] :
         std::vector<std::tuple<int, int, std::vector<std::string>>>{
             {3, 40, {"aaa bbb", "ccc ddd", "eee fff"}},
             {2, 40, {"aaa bbb", "ccc ddd"}},
             {1, 400, {"aaa bbb ccc ddd eee fff"}}}) {
        l.description = layout::description_lines{{20, 100}, width, lines, 11};
        auto made = w.page();
        made->set_layout(l);
        made->set_description(text);
        const auto r = drawn(*made, font);
        for (std::size_t i = 0; i < want.size(); ++i)
            expect_text(r, want[i], 20, 100 + 11 * static_cast<int>(i), ui::theme{}.text.entry());
        EXPECT_EQ(r.text("eee fff") != nullptr, lines == 3) << "cut after its lines";
    }
    // Without a description place, or without the game's line, nothing is written.
    for (const bool place : {false, true}) {
        layout k = screens::original_system_view_layout();
        if (place)
            k.description = layout::description_lines{{20, 100}, 80, 3, 0};
        auto made = w.page();
        made->set_layout(k);
        if (!place)
            made->set_description(text);
        EXPECT_EQ(drawn(*made, font).text("aaa"), nullptr) << place;
    }
    // A step of 0 is the context's line height.
    l.description = layout::description_lines{{20, 100}, 40, 2, 0};
    auto made = w.page();
    made->set_layout(l);
    made->set_description(text);
    expect_text(drawn(*made, font), "ccc ddd", 20, 109, ui::theme{}.text.entry());
}

TEST(system_view_layout, the_small_font_sets_the_whole_page_in_the_cockpits_lettering) {
    world_of_one w({{0, 1}});
    auto small = test_font();
    small.height = 3;
    const auto large = test_font();
    for (const bool use_small : {false, true}) {
        layout l = screens::original_system_view_layout();
        l.description = layout::description_lines{{20, 100}, 200, 1, 0};
        if (use_small)
            l.font = layout::body_font::small;
        auto made = w.page();
        made->set_layout(l);
        made->set_description("A word");
        const auto r = drawn(*made, large, &small);
        int texts = 0;
        for (const auto& c : r.calls)
            if (c.kind == call::what::text) {
                ++texts;
                EXPECT_EQ(c.font_height, use_small ? 3 : 5) << c.text;
            }
        EXPECT_GT(texts, 8) << "the title, the facts, the description and the menu";
        // (Without a cockpit font the large one is used.)
        for (const auto& c : drawn(*made, large).calls)
            if (c.kind == call::what::text) {
                EXPECT_EQ(c.font_height, 5);
            }
    }
}

TEST(system_view_layout,
     a_packs_pictures_by_system_name_reach_the_page_and_a_missing_one_is_told_once) {
    const auto saves = starspeed::test_files::temp_root() / "starspeed_system_view_picture";
    std::filesystem::remove_all(saves);
    vfs::vfs files;
    auto source =
        vfs::directory_source::open(std::string(STARSPEED_SOURCE_DIR) + "/tests/fixtures/pack");
    ASSERT_TRUE(source);
    files.mount("pack", std::move(*source));
    auto more = std::make_unique<vfs::memory_source>();
    more->add("layouts/system_view.json",
              R"({"space": [1280, 720], "picture": {"x": 640, "y": 100, "width": 6, "height": 4,
                  "folder": "systems"},
                  "description": {"x": 40, "y": 400, "width": 500, "lines": 2}})");
    // (A synthetic picture of 6 by 4 pixels for the first system only, in a palette.)
    content::image tiny;
    tiny.width = 6, tiny.height = 4;
    tiny.pixels.assign(24, 9);
    tiny.pal = content::palette{};
    auto png = formats::encode_png(tiny);
    ASSERT_TRUE(png);
    more->add("pictures/systems/alpha.png", std::move(*png));
    more->add("content/screen_words.json",
              R"({"system_page": {"descriptions": ["First light.", "", "Third."]}})");
    files.mount("mod:pictures", std::move(more));
    auto loaded = pack::load_pack(files, saves);
    ASSERT_TRUE(loaded) << loaded.error().message;
    auto& game = *loaded->campaign;
    ASSERT_TRUE(game.begin_new_game(1));
    testing::internal::CaptureStderr();
    EXPECT_FALSE(game.make_named("system_view", {})) << "it needs a system";
    int with = 0, without = 0;
    for (const auto e : game.world().view<star_system_info>()) {
        const auto& info = game.world().get<star_system_info>(e);
        hooks::screen_args args;
        args.system = e;
        auto page = game.make_named("system_view", args);
        auto* view = dynamic_cast<screens::system_screen*>(page.get());
        ASSERT_NE(view, nullptr);
        EXPECT_EQ(view->description(), info.index == 0   ? "First light."
                                       : info.index == 1 ? ""
                                                         : "Third.");
        if (info.name == "Alpha") {
            ASSERT_NE(view->picture(), nullptr);
            EXPECT_EQ(view->picture()->width, 6);
            EXPECT_EQ(view->picture()->height, 4);
            ++with;
        } else {
            EXPECT_EQ(view->picture(), nullptr) << info.name;
            ++without;
        }
        (void)game.make_named("system_view", args); // (asked again: not told again)
    }
    const auto told = testing::internal::GetCapturedStderr();
    EXPECT_EQ(with, 1);
    EXPECT_EQ(without, 2);
    EXPECT_NE(told.find("pictures/systems/beta.png"), std::string::npos) << told;
    EXPECT_NE(told.find("pictures/systems/gamma.png"), std::string::npos) << told;
    EXPECT_EQ(told.find("alpha.png"), std::string::npos) << told;
    EXPECT_EQ(told.find("beta.png"), told.rfind("beta.png")) << "told once";
}

TEST(system_view_layout, the_schema_names_every_key_the_reader_knows) {
    std::ifstream in(std::string(STARSPEED_SOURCE_DIR) +
                     "/docs/modding/schemas/system_view_layout.schema.json");
    ASSERT_TRUE(in);
    const auto schema = nlohmann::json::parse(in);
    const auto& top = schema.at("properties");
    EXPECT_EQ(top.size(), 24u); // (the 22 there were, `show_closed_lines` and `fuel`)
    EXPECT_TRUE(top.contains("fuel"));
    EXPECT_TRUE(top.contains("show_closed_lines"));
    const auto keys = [&](const char* part) {
        std::vector<std::string> out;
        for (const auto& [key, value] : top.at(part).at("properties").items())
            out.push_back(key);
        return out;
    };
    EXPECT_EQ(keys("title"), (std::vector<std::string>{"width", "x", "y"}));
    EXPECT_EQ(keys("frame"), (std::vector<std::string>{"height", "width", "x", "y"}));
    EXPECT_EQ(keys("deposits"), (std::vector<std::string>{"across", "columns", "down", "x", "y"}));
    EXPECT_EQ(keys("menu"), (std::vector<std::string>{"step", "width", "x", "y"}));
    EXPECT_EQ(keys("pointer"), (std::vector<std::string>{"step", "width", "x", "y"}));
    EXPECT_EQ(keys("picture"), (std::vector<std::string>{"folder", "height", "width", "x", "y"}));
    EXPECT_EQ(keys("description"), (std::vector<std::string>{"lines", "step", "width", "x", "y"}));
    EXPECT_EQ(keys("font"), (std::vector<std::string>{"size"}));
    EXPECT_EQ(keys("colours"), (std::vector<std::string>{"background", "dim", "frame", "highlight",
                                                         "highlight_text", "text"}));
    // Each key the schema names is one the reader takes (and the reader refuses any other).
    for (const auto& [key, value] : top.items()) {
        if (key == "space" || key == "shape" || key == "picture" || key == "description" ||
            key == "font" || key == "menu_without" || key == "hide_unvisited" ||
            key == "hide_unscanned" || key == "scan_probes" || key == "leave_by_flow" ||
            key == "show_closed_lines")
            continue; // (the last three have their own test: their keys are needed)
        const auto& props = value.contains("properties")
                                ? value.at("properties")
                                : schema.at("$defs").at("place").at("properties");
        nlohmann::json one = nlohmann::json::object();
        for (const auto& [field, kind] : props.items())
            one[field] = field == "width" || field == "height" || field == "columns" ? 1 : 0;
        const auto r = read(nlohmann::json{{key, one}}.dump());
        EXPECT_TRUE(r) << key << ": " << (r ? "" : r.error().message);
    }
    EXPECT_TRUE(read(R"({"space": [640, 400], "shape": "square"})"));
}

TEST(system_view, a_smaller_space_alone_is_refused_naming_the_title) {
    // (The places a file leaves out keep the original's, laid out for 320 units across.)
    const auto read =
        supply::read_system_view_layout(R"({"space": [200, 150]})", "layouts/system_view.json");
    ASSERT_FALSE(read);
    EXPECT_NE(read.error().message.find("layouts/system_view.json: 'title'"), std::string::npos)
        << read.error().message;
}

namespace {

/// A page of 1280 by 720 with the menu where the wide layout puts it (the bar of line `n` is 200
/// across from (998, 599 + 18 n)), the pointer on or off, on either renderer.
struct pointed_page {
    std::unique_ptr<present::presentation> drawing;
    world_of_one w{{{4, 2}, {5, 3}}};
    std::unique_ptr<session> s;
    int k;

    pointed_page(int per_unit, const std::optional<layout::pointer_lines>& pointer) : k(per_unit) {
        drawing = per_unit == 1 ? present::make_original_presentation()
                                : present::make_truecolour_presentation(per_unit, {}, nullptr);
        s = std::make_unique<session>(test_font(), ui::default_bindings(), content::font{},
                                      drawing.get());
        auto made = w.page();
        auto l = wide_layout();
        l.pointer = pointer;
        made->set_layout(l);
        s->screens().push(std::move(made));
        s->tick();
    }
    /// The pointer moved to (x, y) of the page (in units), and a tick seen.
    void go(int x, int y) {
        s->feed({input::input_event::kind::pointer, {}, false, 0, 0});
        s->tick();
        s->feed({input::input_event::kind::pointer, {}, false, x * k, y * k});
        s->tick();
    }
    /// Whether the bar of menu line `n` is the one drawn chosen.
    bool chosen(int n) {
        s->draw();
        return s->renderer().get_pixel(0, 998, 599 + 18 * n) == ui::theme{}.highlight;
    }
    /// How many deposits have been mined.
    int mined() {
        int out = 0;
        for (const auto slot : w.world.get<system_deposits>(w.systems[0]).slots)
            out += slot != 0xFF && (slot & 0x10) != 0;
        return out;
    }
};

} // namespace

TEST(system_view_layout,
     a_pointer_over_the_menu_chooses_a_line_and_a_click_takes_it_on_either_renderer) {
    for (const int k : {1, 2}) {
        pointed_page p(k, screens::pointer_places_of(wide_layout().menu));
        EXPECT_TRUE(p.chosen(2)) << k << " (the first line that can be chosen is mine)";
        EXPECT_EQ(p.mined(), 0);
        // Over the last line, the bar follows; it is not taken until it is clicked.
        p.go(1100, 600 + 18 * 5 + 3);
        EXPECT_TRUE(p.chosen(5)) << k;
        EXPECT_FALSE(p.chosen(2)) << k;
        // Both ends of the area, and just outside it, belong or not.
        p.go(998, 600 + 18 * 2);
        EXPECT_TRUE(p.chosen(2)) << k;
        p.go(997, 600 + 18 * 5);
        EXPECT_TRUE(p.chosen(2)) << k << " (one unit left of the bars)";
        p.go(1197, 599 + 18 * 5);
        EXPECT_TRUE(p.chosen(5)) << k;
        p.go(1198, 600 + 18 * 2);
        EXPECT_TRUE(p.chosen(5)) << k << " (one unit right of the bars)";
        // A dimmed line (talk) is not chosen by the pointer, and a click on it does nothing.
        p.go(1100, 600 + 3);
        EXPECT_TRUE(p.chosen(5)) << k;
        p.s->tap("mouse:left");
        EXPECT_FALSE(p.s->screens().empty()) << k;
        EXPECT_EQ(p.mined(), 0);
        // A click beside the lines does nothing, though a key is ready to take the chosen line.
        p.go(100, 100);
        p.s->tap("mouse:left");
        EXPECT_FALSE(p.s->screens().empty()) << k;
        EXPECT_TRUE(p.chosen(5)) << k;
        // A click on the mining line mines, and the screen stays; one on LEAVE leaves.
        p.go(1100, 600 + 18 * 2 + 5);
        p.s->tap("mouse:left");
        EXPECT_EQ(p.mined(), 1) << k;
        EXPECT_FALSE(p.s->screens().empty()) << k;
        p.go(1100, 600 + 18 * 5 + 5);
        p.s->tap("mouse:left");
        EXPECT_TRUE(p.s->screens().empty()) << k;
    }
}

TEST(system_view_layout, the_keys_work_as_before_when_there_are_places_for_the_pointer) {
    pointed_page p(1, screens::pointer_places_of(wide_layout().menu));
    p.s->tap("key:return");
    EXPECT_EQ(p.mined(), 1);
    for (int i = 0; i < 3; ++i)
        p.s->tap("key:down");
    EXPECT_TRUE(p.chosen(5));
    p.s->tap("key:return");
    EXPECT_TRUE(p.s->screens().empty());
}

TEST(system_view_layout, without_places_for_the_pointer_it_does_nothing_as_in_the_original_games) {
    for (const int k : {1, 2}) {
        pointed_page p(k, std::nullopt);
        p.go(1100, 600 + 18 * 5 + 5);
        EXPECT_TRUE(p.chosen(2)) << k;
        // (A click is the select key's, as ever: it takes the line the keys chose, wherever the
        // pointer is.)
        p.s->tap("mouse:left");
        EXPECT_FALSE(p.s->screens().empty()) << k;
        EXPECT_EQ(p.mined(), 1);
        EXPECT_TRUE(p.chosen(2)) << k;
    }
    EXPECT_FALSE(screens::original_system_view_layout().pointer);
}

TEST(system_view_layout, places_given_apart_from_the_bars_are_the_ones_the_pointer_has) {
    // Areas 60 across from (100, 100), 20 high: the lines' bars are not places.
    for (const int k : {1, 2}) {
        pointed_page p(k, layout::pointer_lines{{100, 100}, 60, 20});
        p.go(1100, 600 + 18 * 5 + 5);
        EXPECT_TRUE(p.chosen(2)) << k << " (the bars are not places)";
        p.go(130, 100 + 20 * 5 + 19);
        EXPECT_TRUE(p.chosen(5)) << k;
        p.go(130, 100 + 20 * 6);
        p.s->tap("mouse:left"); // (beyond the sixth line)
        EXPECT_FALSE(p.s->screens().empty()) << k;
        p.go(130, 100 + 20 * 2);
        p.s->tap("mouse:left");
        EXPECT_EQ(p.mined(), 1) << k;
    }
    // A step of none is the screens' line height (9 units).
    pointed_page p(1, layout::pointer_lines{{100, 100}, 60, 0});
    p.go(130, 100 + 9 * 2 + 1);
    p.s->tap("mouse:left");
    EXPECT_EQ(p.mined(), 1);
}

TEST(system_view_layout, reads_the_places_of_the_pointer_and_refuses_what_is_wrong_with_them) {
    const auto menu = R"("menu": {"x": 53, "y": 157, "width": 131, "step": 13})";
    EXPECT_FALSE(read("{}")->pointer);
    EXPECT_FALSE(read(R"({"pointer": false})")->pointer);
    // (true follows the menu, whichever comes first in the file)
    for (const std::string& text : {std::string("{") + menu + R"(, "pointer": true})",
                                    std::string(R"({"pointer": true, )") + menu + "}"}) {
        const auto r = read(text);
        ASSERT_TRUE(r) << r.error().message;
        ASSERT_TRUE(r->pointer);
        EXPECT_EQ(*r->pointer, (layout::pointer_lines{{51, 156}, 131, 13}));
        EXPECT_EQ(*r->pointer, screens::pointer_places_of(r->menu));
    }
    // (a menu at the edge gives places that are not negative)
    const auto edge =
        read(R"({"menu": {"x": 1, "y": 0, "width": 40, "step": 9}, "pointer": true})");
    ASSERT_TRUE(edge) << edge.error().message;
    EXPECT_EQ(*edge->pointer, (layout::pointer_lines{{0, 0}, 40, 9}));
    // (a key left out follows the menu, too)
    const auto part = read(std::string("{") + menu + R"(, "pointer": {"x": 7}})");
    ASSERT_TRUE(part) << part.error().message;
    EXPECT_EQ(*part->pointer, (layout::pointer_lines{{7, 156}, 131, 13}));
    const auto full = read(R"({"pointer": {"x": 1, "y": 2, "width": 3, "step": 4}})");
    ASSERT_TRUE(full) << full.error().message;
    EXPECT_EQ(*full->pointer, (layout::pointer_lines{{1, 2}, 3, 4}));

    const std::vector<std::pair<std::string, std::string>> cases{
        {R"({"pointer": 3})", "'pointer'"},
        {R"({"pointer": "yes"})", "'pointer'"},
        {R"({"pointer": {"z": 1}})", "'pointer': there is nothing called 'z'"},
        {R"({"pointer": {"width": 0}})", "'pointer': 'width' must be a whole number from 1"},
        {R"({"pointer": {"x": -1}})", "'pointer': 'x' must be a whole number from 0"},
        {R"({"pointer": {"x": 320}})", "'pointer': lies outside the space (320 by 200)"},
        {R"({"pointer": {"x": 300, "width": 40}})",
         "'pointer': goes beyond the space (320 by 200)"},
    };
    for (const auto& [text, why] : cases) {
        const auto r = read(text);
        ASSERT_FALSE(r) << text;
        EXPECT_NE(r.error().message.find("layouts/system_view.json: " + why), std::string::npos)
            << text << ": " << r.error().message;
    }
}

TEST(system_view_mining,
     a_game_with_its_own_kinds_gets_what_the_kind_yields_and_a_stock_of_its_kinds) {
    using trade_kind = games::trade::item_kind;
    auto made = games::trade::item_table::make({{"plate", "parts", "", trade_kind::fitted, false},
                                                {"ore", "goods", "", trade_kind::carried, false},
                                                {"gas", "goods", "", trade_kind::carried, false}});
    ASSERT_TRUE(made);
    const auto items = std::make_shared<const games::trade::item_table>(std::move(*made));
    // Slot 0 holds a deposit of kind 0 (yields nothing); slot 1 one of kind 1 (yields the gas).
    world_of_one w{{{0, 0}, {1, 1}}};
    const auto player = ensure_player(w.world, w.systems[0]);
    w.world.emplace<games::trade::ship_cargo>(
        player, games::trade::ship_cargo{games::trade::holdings(items)});
    session s(test_font(), ui::default_bindings(), content::font{}, nullptr);
    auto page = w.page();
    page->set_starting_pods(2);
    page->set_deposit_yields({-1, items->find("gas"), -1});
    s.screens().push(std::move(page));
    s.tick();
    s.tap("key:return"); // kind 0: mined, yields nothing
    const auto& hold = w.world.get<games::survey::mining_hold>(player);
    EXPECT_EQ(hold.stock.size(), 3u);
    EXPECT_EQ(hold.pods, 1);
    const auto& goods = w.world.get<games::trade::ship_cargo>(player).goods;
    EXPECT_EQ(goods.resources, (std::vector<std::int32_t>{0, 0}));
    s.tap("key:return"); // kind 1: one gas
    EXPECT_EQ(goods.resources, (std::vector<std::int32_t>{0, 1}));
    EXPECT_EQ(hold.stock, (std::vector<int>{1, 1, 0}));
}

TEST(system_view_words, a_game_that_gives_its_own_words_has_them_on_the_page_and_in_the_menu) {
    for (const bool with_deposits : {true, false}) {
        world_of_one w(with_deposits ? std::vector<std::pair<int, int>>{{0, 1}, {2, 0x12}}
                                     : std::vector<std::pair<int, int>>{});
        w.world.get<star_system_info>(w.systems[0]).kind = 2;
        supply::system_page_words words;
        words.owner = "Held by: ";
        words.status = "Place: ";
        words.position = "At: ";
        words.deposits = "Seams:";
        words.nothing = "Bare";
        words.kinds = {"Seat", "Outpost", "Empty"};
        words.deposit_kinds = {"", "Cold ore", "Dust"};
        words.mined_mark = " (gone)";
        words.menu = {"Speak to ", "", "Dig", "", "Look", "Go"};
        words.messages = {"Dug.", "No pod.", "Dry.", "No."};
        auto made = w.page();
        made->set_words(words);
        auto* page = made.get();
        session s{test_font(), ui::default_bindings()};
        s.screens().push(std::move(made));
        // (The cursor starts on mining: a deposit is mined, and said.)
        if (with_deposits)
            s.tap("key:return");
        recording_renderer r;
        input::bindings b = ui::default_bindings();
        input::input_state in(b);
        ui::theme theme;
        const auto font = test_font();
        ui::screen_context ctx{r, in, font, theme, 9};
        page->draw(ctx);
        EXPECT_NE(r.text("Held by: FEL"), nullptr);
        EXPECT_NE(r.text("Place: Seat"), nullptr) << "the owner's kind is home";
        EXPECT_NE(r.text("At: 1, 2, 3"), nullptr);
        EXPECT_NE(r.text("Seams:"), nullptr);
        // (A line left empty, and a kind with no word, are the original's.)
        EXPECT_NE(r.text("TRADE WITH FEL"), nullptr);
        EXPECT_NE(r.text("FLY"), nullptr);
        EXPECT_NE(r.text("Speak to FEL"), nullptr);
        EXPECT_NE(r.text("Dig"), nullptr);
        EXPECT_NE(r.text("Look"), nullptr);
        EXPECT_NE(r.text("Go"), nullptr);
        EXPECT_EQ(r.text("TALK TO"), nullptr);
        EXPECT_EQ(r.text("MINE A DEPOSIT"), nullptr);
        if (with_deposits) {
            EXPECT_NE(r.text("Cold ore (gone)"), nullptr) << "kind 1, which was mined";
            EXPECT_NE(r.text("Dust (gone)"), nullptr);
            EXPECT_NE(r.text("Dug."), nullptr);
            EXPECT_EQ(r.text("Bare"), nullptr);
        } else {
            EXPECT_NE(r.text("Bare"), nullptr);
            EXPECT_EQ(r.text("NOTHING"), nullptr);
        }
    }
}

TEST(system_view_words, a_place_with_no_owner_is_named_by_the_games_word_for_nobody) {
    world_of_one w({});
    w.world.get<star_system_info>(w.systems[0]).species = 0;
    for (const bool own : {false, true}) {
        supply::system_page_words words;
        if (own)
            words.nobody = "Nobody";
        auto made = w.page();
        made->set_words(words);
        auto* page = made.get();
        recording_renderer r;
        input::bindings b = ui::default_bindings();
        input::input_state in(b);
        ui::theme theme;
        const auto font = test_font();
        ui::screen_context ctx{r, in, font, theme, 9};
        page->draw(ctx);
        EXPECT_NE(r.text(own ? "OWNER: Nobody" : "OWNER: NONE"), nullptr) << own;
    }
}

TEST(system_view_words,
     a_place_with_no_owner_can_have_a_line_of_its_own_and_no_lines_that_name_one) {
    world_of_one w({});
    w.world.get<star_system_info>(w.systems[0]).species = 0;
    for (const bool own : {false, true}) {
        supply::system_page_words words;
        words.menu = {"Talk to ", "Trade with ", "Mine"};
        if (own)
            words.unheld = "Uninhabited";
        auto page = w.page();
        page->set_words(words);
        recording_renderer r;
        input::bindings b = ui::default_bindings();
        input::input_state in(b);
        ui::theme theme;
        const auto font = test_font();
        ui::screen_context ctx{r, in, font, theme, 9};
        page->draw(ctx);
        EXPECT_EQ(r.text("Uninhabited") != nullptr, own);
        for (const char* line : {"OWNER: NONE", "Talk to NONE", "Trade with NONE"})
            EXPECT_EQ(r.text(line) == nullptr, own) << line;
        EXPECT_NE(r.text("Mine"), nullptr);
    }
}

namespace {

/// A page of the first system of a world of one, with a talk and a trade that are alert screens
/// named for them, a flight view and a ship view that are alerts too.
std::unique_ptr<screens::system_screen> page_with_lines(world_of_one& w) {
    const auto alert = [](const char* what) {
        return [what](auto&&...) -> std::unique_ptr<ui::screen> {
            return std::make_unique<screens::alert_screen>(what, 1000, nullptr, nullptr);
        };
    };
    return std::make_unique<screens::system_screen>(
        screens::environment{w.world, w.strings}, w.systems[0],
        [alert](int) { return alert("talk")(); }, [alert](int) { return alert("trade")(); },
        alert("ship"), alert("flight"));
}

/// Draws a page, with what it asked the renderer for.
void draw_page(screens::system_screen& page, recording_renderer& r) {
    input::bindings b = ui::default_bindings();
    input::input_state in(b);
    ui::theme theme;
    const auto font = test_font();
    ui::screen_context ctx{r, in, font, theme, 9};
    page.draw(ctx);
}

} // namespace

TEST(system_view_layout, reads_hiding_a_place_not_visited_and_the_lines_left_out) {
    EXPECT_FALSE(screens::original_system_view_layout().hide_unvisited);
    EXPECT_TRUE(screens::original_system_view_layout().left_out.empty());
    const auto both = read(R"({"hide_unvisited": true, "menu_without": ["ship", "mine"]})");
    ASSERT_TRUE(both) << both.error().message;
    EXPECT_TRUE(both->hide_unvisited);
    EXPECT_EQ(both->left_out, (std::vector<int>{4, 2}));
    for (const char* bad : {R"({"hide_unvisited": 1})", R"({"menu_without": "ship"})",
                            R"({"menu_without": ["leave"]})",
                            R"({"menu_without": ["ship", "ship"]})", R"({"menu_without": [3]})"}) {
        const auto r = read(bad);
        ASSERT_FALSE(r) << bad;
        EXPECT_NE(r.error().message.find("layouts/system_view.json"), std::string::npos)
            << r.error().message;
    }
}

TEST(system_view_layout, reads_how_many_probes_a_scan_takes) {
    EXPECT_EQ(screens::original_system_view_layout().scan_probes, 2);
    const auto one = read(R"({"hide_unscanned": true, "scan_probes": 1})");
    ASSERT_TRUE(one) << one.error().message;
    EXPECT_EQ(one->scan_probes, 1);
    const auto two = read(R"({"scan_probes": 2})");
    ASSERT_TRUE(two) << two.error().message;
    EXPECT_EQ(two->scan_probes, 2);
    for (const char* bad : {R"({"scan_probes": 0})", R"({"scan_probes": 3})",
                            R"({"scan_probes": "1"})", R"({"scan_probes": 1.5})"}) {
        const auto r = read(bad);
        ASSERT_FALSE(r) << bad;
        EXPECT_NE(r.error().message.find("layouts/system_view.json"), std::string::npos)
            << r.error().message;
    }
}

TEST(system_view_hidden,
     a_place_not_visited_shows_where_it_lies_and_closes_its_talk_trade_and_mine) {
    world_of_one w({{0, 1}});
    auto layout = screens::original_system_view_layout();
    layout.hide_unvisited = true;
    layout.left_out = {4};
    supply::system_page_words words;
    words.unvisited = {"Unknown.", "them"};
    session s{test_font(), ui::default_bindings()};
    auto made = page_with_lines(w);
    made->set_layout(layout);
    made->set_words(words);
    auto* page = made.get();
    s.screens().push(std::move(made));
    s.tick();
    {
        recording_renderer r;
        draw_page(*page, r);
        EXPECT_NE(r.text("POSITION: 1, 2, 3"), nullptr);
        EXPECT_NE(r.text("Unknown."), nullptr);
        EXPECT_EQ(r.text("OWNER"), nullptr);
        EXPECT_EQ(r.text("STATUS"), nullptr);
        EXPECT_EQ(r.text("DEPOSITS"), nullptr);
        EXPECT_EQ(r.text("TYPE"), nullptr);
        // (The owner is not given away by the lines; the ship's line is gone; the rest stay.)
        EXPECT_NE(r.text("TALK TO them"), nullptr);
        EXPECT_NE(r.text("TRADE WITH them"), nullptr);
        EXPECT_NE(r.text("FLY"), nullptr);
        EXPECT_NE(r.text("LEAVE"), nullptr);
        EXPECT_EQ(r.text("VIEW SHIP"), nullptr);
        EXPECT_EQ(r.text("FEL"), nullptr);
    }
    // The cursor starts past them, and the keys never reach them (the lines are five: 0 to 4).
    EXPECT_EQ(page->chosen_line(), 4);
    for (const char* code : {"key:up", "key:up", "key:down", "key:down", "key:down"}) {
        s.tap(code);
        EXPECT_GE(page->chosen_line(), 3) << code;
    }
    s.tap("key:return");
    EXPECT_TRUE(s.screens().empty() || std::string(s.screens().top()->name()) == "alert")
        << "Fly or Leave: no talk or trade opens";
    // Once the ship has been there, the page shows it all and opens on the talk.
    w.world.get<star_system_info>(w.systems[0]).trailer[1] = 1;
    session t{test_font(), ui::default_bindings()};
    auto again = page_with_lines(w);
    again->set_layout(layout);
    again->set_words(words);
    auto* shown = again.get();
    t.screens().push(std::move(again));
    t.tick();
    recording_renderer r;
    draw_page(*shown, r);
    EXPECT_NE(r.text("OWNER: FEL"), nullptr);
    EXPECT_NE(r.text("DEPOSITS:"), nullptr);
    EXPECT_NE(r.text("TALK TO FEL"), nullptr);
    EXPECT_EQ(shown->chosen_line(), 0);
}

TEST(system_view_hidden, the_original_games_show_every_place_whether_visited_or_not) {
    world_of_one w({{0, 1}});
    session s{test_font(), ui::default_bindings()};
    auto made = page_with_lines(w);
    auto* page = made.get();
    s.screens().push(std::move(made));
    recording_renderer r;
    draw_page(*page, r);
    EXPECT_NE(r.text("OWNER: FEL"), nullptr);
    EXPECT_NE(r.text("VIEW SHIP"), nullptr);
    EXPECT_EQ(page->chosen_line(), 0);
}

TEST(system_view_hidden, flying_takes_the_page_s_place_when_the_game_gives_a_screen_for_it) {
    world_of_one w({});
    for (const bool given : {false, true}) {
        session s{test_font(), ui::default_bindings()};
        auto made = page_with_lines(w);
        if (given)
            made->set_fly_leaves([]() -> std::unique_ptr<ui::screen> {
                return std::make_unique<screens::alert_screen>("elsewhere", 1000, nullptr, nullptr);
            });
        s.screens().push(std::move(made));
        s.tick();
        for (int i = 0; i < 3; ++i)
            s.tap("key:down");
        s.tap("key:return");
        // (Fly is the fourth line: the flight view opens over the page, or the game's screen
        // takes its place.)
        ASSERT_FALSE(s.screens().empty());
        EXPECT_EQ(s.screens().top()->name(), "alert") << given;
        s.screens().pop();
        EXPECT_EQ(s.screens().empty(), given) << given;
    }
}

TEST(system_view_layout, colours_of_no_entry_are_read_and_drawn_over_a_picture_as_it_was) {
    const content::rgb gold{240, 201, 61}, rust{151, 71, 41};
    const ui::colour_names names{{"gold", gold}};
    const auto file = [&](const std::string& text) {
        return supply::read_system_view_layout(
            R"({"picture": {"x": 200, "y": 30, "width": 16, "height": 15, "folder": "systems"},
                "colours": {"text": )" +
                text + R"(, "background": [151, 71, 41]}})",
            "layouts/system_view.json", &names);
    };
    EXPECT_FALSE(file(R"("tin")"));
    const auto l = file(R"("gold")");
    ASSERT_TRUE(l) << l.error().message;
    // (A picture that uses 240 entries, each a shade of its own.)
    auto picture = std::make_shared<content::image>();
    picture->width = 16, picture->height = 15;
    picture->pal.emplace();
    for (int i = 0; i < 240; ++i) {
        picture->pixels.push_back(static_cast<std::uint8_t>(i));
        picture->pal->colors[static_cast<std::size_t>(i)] = {static_cast<std::uint8_t>(i), 3, 5};
    }
    picture->pixels[7] = 6, picture->pixels[9] = 6; // (two entries nothing is drawn in)
    world_of_one w({{0, 1}});
    auto page = w.page();
    page->set_layout(*l);
    page->set_picture(picture);
    auto r = drawn(*page, test_font());
    const auto& shown = r.screen_image();
    const auto at = [&](int x, int y) {
        return shown.pal->colors[shown.pixels[static_cast<std::size_t>(y * shown.width + x)]];
    };
    EXPECT_EQ(at(0, 199), rust);
    EXPECT_EQ(at(200 + 4, 30 + 6), picture->pal->colors[100]);
    EXPECT_EQ(at(200 + 15, 30 + 14), picture->pal->colors[239]);
    int words = 0;
    for (int y = 0; y < 200; ++y)
        for (int x = 0; x < 320; ++x)
            words += at(x, y) == gold;
    EXPECT_GT(words, 0);
}
