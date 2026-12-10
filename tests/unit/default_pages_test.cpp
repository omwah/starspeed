// The pages a pack gets for the screens it gives no layout for: laid out for the frame the game
// runs at, offering only what the game has, and moved with the arrow keys alone.
#include "games/common/campaign/campaign.h"
#include "games/common/host/game_host.h"
#include "games/common/module/builtin_module.h"
#include "games/common/pack/pack_game.h"
#include "games/common/pack/pack_module.h"
#include "games/common/screens/chart_screen.h"
#include "games/common/screens/default_pages.h"
#include "games/common/screens/screens.h"
#include "games/common/session.h"
#include "games/common/ui/ui.h"
#include "games/common/world/components.h"
#include "render/indexed_renderer.h"
#include "temp_root.h"
#include "vfs/vfs.h"

#include <algorithm>
#include <cstdlib>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <gtest/gtest.h>
#include <memory>
#include <set>
#include <sstream>
#include <string>
#include <string_view>
#include <vector>

namespace starspeed::games::common {
void load_module(hooks::mod_host& host);
}

using namespace starspeed;
using namespace starspeed::games;

namespace {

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
    void clear(render::page_id page, render::color_index color) override {
        calls.push_back({call::what::clear, 0, 0, 0, 0, color, {}});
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
        calls.push_back({call::what::line, x0, y0, x1, y1, p.color, {}});
        below_.line(v, p, x0, y0, x1, y1);
    }
    void fill_spans(const render::view& v, render::color_index color, int y0, int y1,
                    std::span<const std::uint16_t> left,
                    std::span<const std::uint16_t> right) override {
        below_.fill_spans(v, color, y0, y1, left, right);
    }
    void fill_rect(const render::view& v, const render::pen& p, const render::rect& r) override {
        calls.push_back({call::what::rect, r.x, r.y, r.w, r.h, p.color, {}});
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
        calls.push_back({call::what::sprite, x, y, sprite.width, sprite.height, 0, {}});
        return below_.draw_sprite(v, x, y, sprite);
    }
    std::optional<render::rect> draw_sprite_scaled(const render::view& v, int x, int y, int w,
                                                   int h, const content::image& sprite) override {
        return below_.draw_sprite_scaled(v, x, y, w, h, sprite);
    }
    int draw_text(const render::view& v, const content::font& font, render::text_style& style,
                  int x, int y, std::string_view text, unsigned clipping) override {
        calls.push_back({call::what::text, x, y, 0, 0, style.fg, std::string(text), font.height});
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

namespace fs = std::filesystem;

/// A copy of the test pack that is files alone (tests/fixtures/own_data_pack) with `game.toml`
/// replaced by `toml`, and `clusters/1.json` by `cluster` when that is not empty.
fs::path make_pack(const std::string& name, const std::string& toml, const std::string& cluster = {}) {
    const auto dir = test_files::temp_root() / ("default_pages_" + name);
    fs::remove_all(dir);
    fs::copy(fs::path(STARSPEED_SOURCE_DIR) / "tests/fixtures/own_data_pack", dir,
             fs::copy_options::recursive);
    std::ofstream(dir / "game.toml") << toml;
    if (!cluster.empty())
        std::ofstream(dir / "clusters/1.json") << cluster;
    return dir;
}

const std::string head =
    "id = \"salt-run\"\nname = \"Salt Run\"\napi = 1\n";
const std::string hd_display =
    "\n[display]\nwidth = 1920\nheight = 1080\ntruecolour = true\nsmooth = true\n";

/// The pack in `dir`, loaded, with a new game begun.
struct loaded {
    vfs::vfs files;
    std::unique_ptr<games::host::game_host> host;
    games::common::campaign* game = nullptr;
    explicit loaded(const fs::path& dir) {
        auto source = vfs::directory_source::open(dir.string());
        EXPECT_TRUE(source);
        files.mount("pack", std::move(*source));
        const auto manifest = pack::read_manifest(files);
        EXPECT_TRUE(manifest) << (manifest ? "" : manifest.error().message);
        if (!manifest)
            return;
        host = host::game_host::open_pack(files, pack::module_of(*manifest));
        EXPECT_TRUE(pack::apply_pack_options(host->data_to_set(), *manifest));
        // (What a game of files alone gives, read as the launcher reads it.)
        EXPECT_TRUE(pack::read_pack_numbers(files, host->data_to_set()));
        EXPECT_TRUE(pack::read_pack_species_fields(files, host->data_to_set()));
        EXPECT_TRUE(pack::read_pack_systems(files, host->data_to_set()));
        const auto given = pack::read_pack_game_data(files, host->data_to_set(), *manifest);
        EXPECT_TRUE(given) << (given ? "" : given.error().message);
        const builtin_module table[] = {{common_module_id, common::load_module},
                                        {pack::pack_module_id, pack::load_module}};
        EXPECT_TRUE(host->load_modules(table));
        auto pack = pack::load_pack(files, *manifest, dir / "saves", host->random());
        EXPECT_TRUE(pack) << (pack ? "" : pack.error().message);
        if (!pack)
            return;
        game = host->keep(std::move(pack->campaign));
        game->use_services(host->services());
        game->use_events(host->events());
        game->use_game_data(host->data());
        EXPECT_TRUE(game->begin_new_game(1));
    }
    /// Puts the ship at the system called `name`.
    void go_to(const std::string& name) {
        for (const auto [system, info] : game->world().view<star_system_info>().each())
            if (info.name == name)
                for (const auto p : game->world().view<player_tag, location>())
                    game->world().get<location>(p).system = system;
    }
    /// The words drawn by `page`, and where.
    std::vector<call> draw(ui::screen& page, std::vector<call>* all = nullptr) {
        recording_renderer r;
        input::bindings b = ui::default_bindings();
        input::input_state in(b);
        ui::theme theme;
        ui::screen_context ctx{r, in, game->font(), theme, 9};
        ctx.layout = page.layout();
        page.draw(ctx);
        if (all)
            *all = r.calls;
        std::vector<call> words;
        for (const auto& c : r.calls)
            if (c.kind == call::what::text)
                words.push_back(c);
        return words;
    }
};

bool drawn(const std::vector<call>& words, std::string_view start) {
    return std::ranges::any_of(words, [&](const call& c) { return c.text.starts_with(start); });
}

/// Whether the rectangle (x, y, w, h) lies inside a space of `space`.
bool inside(const core::layout_space& space, int x, int y, int w, int h) {
    return x >= 0 && y >= 0 && w >= 0 && h >= 0 && x + w <= space.width && y + h <= space.height;
}

const std::string_view menu_words[6] = {"TALK TO ", "TRADE WITH ", "MINE A DEPOSIT",
                                        "FLY",      "VIEW SHIP",   "LEAVE"};

/// A cluster of `n` systems, the first the player's home.
std::string cluster_of(int n) {
    std::ostringstream out;
    out << "{\"systems\": [\n";
    for (int i = 0; i < n; ++i)
        out << (i ? ",\n" : "") << "  {\"name\": \"System" << i << "\", \"position\": [" << 10 + i * 5
            << ", " << 20 + (i % 7) * 9 << ", " << i % 11 << "], \"species\": " << (i == 0 ? 1 : 2 + i % 2)
            << ", \"kind\": \"" << (i == 0 ? "home" : "colony") << "\"}";
    out << "\n]}";
    return out.str();
}

} // namespace

TEST(default_pages, the_system_page_of_a_1920_by_1080_pack_is_laid_out_for_that_frame) {
    const std::string toml = head + "subsystems = [\"chart\", \"travel\", \"trade\", \"talks\"]\n" + hd_display;
    loaded run(make_pack("hd", toml));
    ASSERT_NE(run.game, nullptr);
    run.go_to("Brine");
    const auto page = run.game->make_page_here();
    auto* view = dynamic_cast<screens::system_screen*>(page.get());
    ASSERT_NE(view, nullptr);
    const auto& l = view->layout_record();
    // Not the original games' 320 by 200 units drawn five pixels to a unit.
    EXPECT_GE(l.space.width, 480);
    EXPECT_GE(l.space.height, 270);
    EXPECT_LE(l.space.width, 1920);
    const int text = run.game->font().rows_in_units();
    const int step = std::max(l.menu.step, text);
    // Every element lies in the page, and the six menu lines (the most it ever has) do not run off
    // it or into each other.
    EXPECT_TRUE(inside(l.space, l.frame.x, l.frame.y, l.frame.w, l.frame.h));
    EXPECT_TRUE(inside(l.space, l.menu.at.x, l.menu.at.y, l.menu.width, 6 * step));
    EXPECT_TRUE(inside(l.space, l.title.x, l.title.y, l.title.width, text));
    for (const auto& at : {l.owner, l.status, l.position, l.deposits_heading, l.message})
        EXPECT_TRUE(inside(l.space, at.x, at.y, 1, text));
    EXPECT_GE(step, text) << "menu lines overlap";
    // The menu is not drawn over the facts' frame.
    const bool beside = l.menu.at.x >= l.frame.x + l.frame.w;
    const bool below = l.menu.at.y >= l.frame.y + l.frame.h;
    EXPECT_TRUE(beside || below) << "the menu overlaps the frame of the facts";
}

TEST(default_pages, the_page_fits_its_frame_whatever_the_frame_and_the_most_lines_it_has) {
    struct frame {
        int w, h;
        bool truecolour;
    };
    for (const auto f : {frame{320, 200, false}, frame{640, 360, true}, frame{1280, 720, true},
                         frame{1920, 1080, true}, frame{3840, 2160, true}}) {
        const std::string display = f.truecolour
                                        ? "\n[display]\nwidth = " + std::to_string(f.w) + "\nheight = " +
                                              std::to_string(f.h) + "\ntruecolour = true\n"
                                        : std::string();
        // (Every subsystem the pack can have without models, so that the menu has what it can.)
        loaded run(make_pack("fit" + std::to_string(f.w), head + "subsystems = [\"chart\", \"travel\", \"trade\", \"talks\", \"mining\"]\n" + display));
        ASSERT_NE(run.game, nullptr);
        run.go_to("Brine");
        const auto page = run.game->make_page_here();
        auto* view = dynamic_cast<screens::system_screen*>(page.get());
        ASSERT_NE(view, nullptr);
        const auto& l = view->layout_record();
        const int text = run.game->font().rows_in_units();
        const int step = std::max(l.menu.step, text);
        SCOPED_TRACE(std::to_string(f.w) + "x" + std::to_string(f.h));
        EXPECT_TRUE(inside(l.space, l.menu.at.x, l.menu.at.y, l.menu.width, 6 * step))
            << "the six menu lines run off the page: " << l.menu.at.y << " + 6 * " << step << " > "
            << l.space.height;
        EXPECT_TRUE(inside(l.space, l.frame.x, l.frame.y, l.frame.w, l.frame.h));
        // Each line of the page is drawn inside it, and no two lines of words are on top of each other.
        std::vector<call> words = run.draw(*view);
        for (const auto& w : words)
            EXPECT_TRUE(inside(l.space, w.x, w.y, 1, text)) << w.text << " at " << w.x << "," << w.y;
        for (std::size_t i = 0; i < words.size(); ++i)
            for (std::size_t j = i + 1; j < words.size(); ++j)
                if (words[i].x == words[j].x)
                    EXPECT_TRUE(std::abs(words[i].y - words[j].y) >= text)
                        << words[i].text << " and " << words[j].text << " overlap";
    }
}

TEST(default_pages, a_page_offers_only_the_actions_the_game_has) {
    // A game of a chart and travel alone: nobody to talk to, nothing to trade, mine or fly, no
    // ship to look at. The page has its one line, and it is the way out.
    {
        loaded run(make_pack("bare", head + "subsystems = [\"chart\", \"travel\"]\n" + hd_display));
        ASSERT_NE(run.game, nullptr);
        run.go_to("Brine");
        const auto page = run.game->make_page_here();
        auto* view = dynamic_cast<screens::system_screen*>(page.get());
        ASSERT_NE(view, nullptr);
        const auto words = run.draw(*view);
        for (const auto w : {0, 1, 2, 3, 4})
            EXPECT_FALSE(drawn(words, menu_words[w])) << menu_words[w] << " is offered";
        EXPECT_TRUE(drawn(words, "LEAVE"));
        EXPECT_EQ(view->chosen_action(), 5) << "what is highlighted does nothing";
    }
    // With trade and talks, the species' system offers trading (the pack has prices for it), and no
    // mining, flying or ship, which the game lacks; and the highlighted line is the trade.
    {
        loaded run(make_pack("trade", head + "subsystems = [\"chart\", \"travel\", \"trade\", \"talks\"]\n"));
        ASSERT_NE(run.game, nullptr);
        run.go_to("Brine");
        const auto page = run.game->make_page_here();
        auto* view = dynamic_cast<screens::system_screen*>(page.get());
        ASSERT_NE(view, nullptr);
        const auto words = run.draw(*view);
        EXPECT_TRUE(drawn(words, "TRADE WITH "));
        EXPECT_FALSE(drawn(words, "MINE A DEPOSIT")) << "the game has no mining";
        EXPECT_FALSE(drawn(words, "FLY")) << "the game has no cockpit";
        EXPECT_FALSE(drawn(words, "VIEW SHIP")) << "the game has no ship models";
        EXPECT_FALSE(drawn(words, "TALK TO ")) << "no species has a conversation in this game";
        EXPECT_TRUE(drawn(words, "LEAVE"));
        EXPECT_EQ(view->chosen_action(), 1);
        // The home system of the player's own people has nobody to trade with: only the way out.
        run.go_to("Alpha");
        const auto home = run.game->make_page_here();
        auto* here = dynamic_cast<screens::system_screen*>(home.get());
        ASSERT_NE(here, nullptr);
        const auto at_home = run.draw(*here);
        EXPECT_FALSE(drawn(at_home, "TALK TO "));
        EXPECT_FALSE(drawn(at_home, "TRADE WITH "));
        EXPECT_TRUE(drawn(at_home, "LEAVE"));
    }
    // A game that has mining shows it, and it is offered where the ship is.
    {
        loaded run(make_pack("mine", head + "subsystems = [\"chart\", \"travel\", \"trade\", \"mining\"]\n"));
        ASSERT_NE(run.game, nullptr);
        run.go_to("Alpha");
        const auto page = run.game->make_page_here();
        auto* view = dynamic_cast<screens::system_screen*>(page.get());
        ASSERT_NE(view, nullptr);
        EXPECT_TRUE(drawn(run.draw(*view), "MINE A DEPOSIT"));
    }
}

TEST(default_pages, a_page_for_a_game_with_every_part_still_offers_every_line) {
    // The page of a game with all its parts: someone to talk and trade with, the ship's models for
    // the viewer and the cockpit for flying. Built by hand, as the campaign builds it.
    entt::registry world;
    content::string_table strings;
    content::cluster cluster;
    content::star_system s;
    s.name = "HERE";
    s.x = 1, s.y = 2, s.z = 3;
    s.species = 5;
    s.trailer = {0, 0, 0, 0, 0, 2};
    s.deposits.assign(11, 0xFF);
    cluster.systems = {s};
    const auto systems = spawn_cluster(world, cluster);
    ensure_player(world, systems[0]);
    const auto some = [](int) -> std::unique_ptr<ui::screen> {
        return std::make_unique<screens::alert_screen>("x", 1, nullptr, nullptr);
    };
    const auto one = []() -> std::unique_ptr<ui::screen> {
        return std::make_unique<screens::alert_screen>("x", 1, nullptr, nullptr);
    };
    screens::system_screen page(screens::environment{world, strings}, systems[0], some, some, one, one);
    page.set_fly_leaves(one);
    content::font font;
    font.first_char = 32, font.glyph_count = 95, font.height = 11, font.descender = 1, font.spacing = 1;
    font.fixed_width = 7, font.row_bytes = 1;
    for (int c = 0; c < 95; ++c)
        font.glyphs.push_back(std::vector<std::uint8_t>(12, 0xF0));
    page.set_layout(screens::default_system_view_layout(
        screens::default_metrics_for({1920, 1080, true}, font), false));
    page.set_mining_offered(true);
    recording_renderer r;
    input::bindings b = ui::default_bindings();
    input::input_state in(b);
    ui::theme theme;
    ui::screen_context ctx{r, in, font, theme, 9};
    page.draw(ctx);
    for (const auto words : menu_words)
        EXPECT_NE(r.text(words), nullptr) << words << " is missing";
}

TEST(default_pages, the_chart_is_moved_with_the_arrow_keys_alone) {
    loaded run(make_pack("chart", head + hd_display));
    ASSERT_NE(run.game, nullptr);
    session s(run.game->font(), ui::default_bindings());
    auto made = run.game->make_chart();
    auto* chart = dynamic_cast<screens::starmap_screen*>(made.get());
    ASSERT_NE(chart, nullptr);
    s.screens().push(std::move(made));
    const auto start = chart->selected();
    // The keys the original's chart was moved with do nothing here.
    for (const char* old : {"key:.", "key:,", "key:h"}) {
        s.tap(old);
        EXPECT_EQ(chart->selected(), start) << old;
    }
    s.tap("key:down");
    const auto next = chart->selected();
    EXPECT_NE(next, start);
    s.tap("key:up");
    EXPECT_EQ(chart->selected(), start);
    // The hint line names the keys, and is on the page.
    std::vector<call> all;
    const auto words = run.draw(*chart, &all);
    EXPECT_TRUE(drawn(words, "UP DOWN"));
    // Escape leaves.
    s.tap("key:escape");
    EXPECT_TRUE(s.screens().empty() || s.screens().top() != chart);
}

TEST(default_pages, a_long_list_of_systems_scrolls_and_the_chosen_one_is_always_in_view) {
    loaded run(make_pack("long", head + hd_display, cluster_of(80)));
    ASSERT_NE(run.game, nullptr);
    session s(run.game->font(), ui::default_bindings());
    auto made = run.game->make_chart();
    auto* chart = dynamic_cast<screens::starmap_screen*>(made.get());
    ASSERT_NE(chart, nullptr);
    s.screens().push(std::move(made));
    const int text = run.game->font().rows_in_units();
    std::set<entt::entity> chosen;
    for (int i = 0; i < 80; ++i) {
        chosen.insert(chart->selected());
        std::vector<call> all;
        const auto words = run.draw(*chart, &all);
        const auto space = chart->layout();
        for (const auto& w : words)
            EXPECT_TRUE(inside(space, w.x, w.y, 1, text)) << w.text << " at " << w.x << "," << w.y;
        // The chosen system is on a line of the list, marked.
        const auto& info = run.game->world().get<star_system_info>(chart->selected());
        EXPECT_TRUE(std::ranges::any_of(words, [&](const call& c) {
            return c.text.starts_with("> ") && c.text.find(info.name) != std::string::npos;
        })) << info.name << " is not on the page";
        s.tap("key:down");
    }
    // Down walked the whole list, one system at a time.
    EXPECT_EQ(chosen.size(), 80u);
}

TEST(default_pages, the_trade_page_is_moved_with_the_arrow_keys_and_has_its_buttons) {
    loaded run(make_pack("trade", head + hd_display));
    ASSERT_NE(run.game, nullptr);
    run.go_to("Brine");
    session s(run.game->font(), ui::default_bindings());
    s.screens().push(run.game->make_page_here());
    ASSERT_STREQ(std::string(s.screens().top()->name()).c_str(), "system_view");
    s.tap("key:return"); // (the first line is trading)
    auto* table = dynamic_cast<screens::trade_screen*>(s.screens().top());
    ASSERT_NE(table, nullptr);
    EXPECT_GE(table->layout().width, 480);
    const auto category = trade::category::resources;
    // Down from the last entry reaches the buttons under the lists; right twice to the third (the
    // other goods), Return switches to the resources; up goes back to the lists.
    s.tap("key:down");
    s.tap("key:right");
    s.tap("key:right");
    s.tap("key:return");
    s.tap("key:up");
    // Right to what they sell, Return asks for the first of it.
    s.tap("key:right");
    s.tap("key:return");
    ASSERT_FALSE(table->session().requested(category).empty());
    // The old keys do nothing: C does not clear the table.
    s.tap("key:c");
    EXPECT_FALSE(table->session().requested(category).empty());
    // Down to the buttons, left to Clear, Return clears.
    s.tap("key:down");
    s.tap("key:left");
    s.tap("key:return");
    EXPECT_TRUE(table->session().requested(category).empty());
    // The page's words are inside its frame.
    for (const auto& w : run.draw(*table))
        EXPECT_TRUE(inside(table->layout(), w.x, w.y, 1, run.game->font().rows_in_units()))
            << w.text << " at " << w.x << "," << w.y;
    // Escape goes back to the system page.
    s.tap("key:escape");
    EXPECT_EQ(std::string(s.screens().top()->name()), "system_view");
}

TEST(default_pages, a_pack_with_no_display_keeps_the_original_size_and_a_pack_with_a_layout_its_own) {
    loaded run(make_pack("plain", head));
    ASSERT_NE(run.game, nullptr);
    run.go_to("Brine");
    const auto page = run.game->make_page_here();
    auto* view = dynamic_cast<screens::system_screen*>(page.get());
    ASSERT_NE(view, nullptr);
    EXPECT_EQ(view->layout_record().space, core::layout_space{});
    // A layout the pack gives is used as it is: all six lines, none left out.
    const auto dir = make_pack("own", head);
    fs::create_directories(dir / "layouts");
    std::ofstream(dir / "layouts/system_view.json") << "{}";
    loaded own(dir);
    ASSERT_NE(own.game, nullptr);
    own.go_to("Brine");
    const auto own_page = own.game->make_page_here();
    auto* own_view = dynamic_cast<screens::system_screen*>(own_page.get());
    ASSERT_NE(own_view, nullptr);
    EXPECT_EQ(own_view->layout_record().menu, screens::original_system_view_layout().menu);
    EXPECT_TRUE(drawn(own.draw(*own_view), "FLY"));
}
