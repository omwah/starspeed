// The pages a pack gets for the screens it gives no layout for: laid out for the frame the game
// runs at, offering only what the game has, and moved with the arrow keys alone.
#include "games/builtin_modules.h"
#include "games/common/campaign/campaign.h"
#include "games/common/hooks/screen_catalog.h"
#include "games/common/host/game_host.h"
#include "games/common/module/builtin_module.h"
#include "games/common/screens/chart_screen.h"
#include "games/common/screens/default_pages.h"
#include "games/common/screens/screens.h"
#include "games/common/screens/trade_page_record.h"
#include "games/common/session.h"
#include "games/common/trade/trade_components.h"
#include "games/common/ui/controls.h"
#include "games/common/ui/ui.h"
#include "games/common/world/components.h"
#include "games/dos16/supply/original_trade_layout.h"
#include "games/wide/pack/pack_content.h"
#include "games/wide/pack/pack_game.h"
#include "games/wide/pack/pack_module.h"
#include "games/wide/supply/system_view_layout_json.h"
#include "render/indexed_renderer.h"
#include "temp_root.h"
#include "vfs/vfs.h"

#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <gtest/gtest.h>
#include <iterator>
#include <map>
#include <memory>
#include <nlohmann/json.hpp>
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
        calls.push_back({call::what::sprite, x, y, w, h, 0, {}});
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
        const auto given = pack::read_pack_game_data(files, host->data_to_set());
        EXPECT_TRUE(given) << (given ? "" : given.error().message);
        const builtin_module table[] = {{common_module_id, load_common_module},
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
        ui::install_ui_palette(r); // (as a session does as it begins)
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

/// Where the control `id` of a default page is (nothing: it is not there, or scrolled away).
render::rect area_of(const ui::control_set* controls, std::string_view id) {
    const auto* c = controls ? controls->find(id) : nullptr;
    return c && c->shown ? c->area : render::rect{};
}
std::pair<int, int> middle_of(const render::rect& r) {
    return {r.x + r.w / 2, r.y + r.h / 2};
}

/// Every control shown of a default page is inside it, and none is over another.
void expect_laid_well(const ui::control_set* controls, const core::layout_space& space) {
    ASSERT_NE(controls, nullptr);
    EXPECT_EQ(controls->error(), "");
    std::vector<const ui::placed_control*> shown;
    for (const auto& c : controls->placed())
        if (c.shown && c.node->kind != ui::control_kind::scroll &&
            c.node->kind != ui::control_kind::row && c.area.w > 0)
            shown.push_back(&c);
    for (std::size_t i = 0; i < shown.size(); ++i) {
        const auto& a = shown[i]->area;
        EXPECT_TRUE(inside(space, a.x, a.y, a.w, a.h))
            << shown[i]->id << " " << a.x << "," << a.y << " " << a.w << "x" << a.h;
        for (std::size_t j = i + 1; j < shown.size(); ++j) {
            const auto& b = shown[j]->area;
            EXPECT_TRUE(a.x + a.w <= b.x || b.x + b.w <= a.x || a.y + a.h <= b.y ||
                        b.y + b.h <= a.y)
                << shown[i]->id << " and " << shown[j]->id << " overlap";
        }
    }
}

const std::string_view page_words[6] = {"Talk to ",       "Trade with ",      "Mine a deposit",
                                        "Return to ship", "Look at the ship", "Back"};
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
    run.draw(*view);
    expect_laid_well(view->controls(), l.space);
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
        SCOPED_TRACE(std::to_string(f.w) + "x" + std::to_string(f.h));
        for (const bool trading : {false, true}) {
            // (The system page, and the trade page it opens.)
            session s(run.game->font(), ui::default_bindings());
            s.screens().push(run.game->make_page_here());
            if (trading)
                s.tap("key:return");
            auto* page = s.screens().top();
            const auto space = page->layout();
            const int text = run.game->font().rows_in_units();
            const std::vector<call> words = run.draw(*page);
            EXPECT_GT(words.size(), 5u);
            if (trading)
                expect_laid_well(dynamic_cast<screens::trade_screen&>(*page).controls(), space);
            else
                expect_laid_well(dynamic_cast<screens::system_screen&>(*page).controls(), space);
            render::indexed_renderer measuring;
            for (const auto& w : words)
                EXPECT_TRUE(
                    inside(space, w.x, w.y, measuring.text_width(run.game->font(), w.text), text))
                    << w.text << " at " << w.x << "," << w.y;
            // No two lines of words are on top of each other.
            for (std::size_t i = 0; i < words.size(); ++i)
                for (std::size_t j = i + 1; j < words.size(); ++j)
                    if (words[i].x == words[j].x) {
                        EXPECT_TRUE(std::abs(words[i].y - words[j].y) >= text)
                            << words[i].text << " and " << words[j].text << " overlap";
                    }
        }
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
            EXPECT_FALSE(drawn(words, page_words[w])) << page_words[w] << " is offered";
        EXPECT_TRUE(drawn(words, "Back"));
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
        EXPECT_TRUE(drawn(words, "Trade with "));
        EXPECT_FALSE(drawn(words, "Mine a deposit")) << "the game has no mining";
        EXPECT_FALSE(drawn(words, "Return to ship")) << "the game has no cockpit";
        EXPECT_FALSE(drawn(words, "Look at the ship")) << "the game has no ship models";
        EXPECT_FALSE(drawn(words, "Talk to ")) << "no species has a conversation in this game";
        EXPECT_TRUE(drawn(words, "Back"));
        EXPECT_EQ(view->chosen_action(), 1);
        // The home system of the player's own people has nobody to trade with: only the way out.
        run.go_to("Alpha");
        const auto home = run.game->make_page_here();
        auto* here = dynamic_cast<screens::system_screen*>(home.get());
        ASSERT_NE(here, nullptr);
        const auto at_home = run.draw(*here);
        EXPECT_FALSE(drawn(at_home, "Talk to "));
        EXPECT_FALSE(drawn(at_home, "Trade with "));
        EXPECT_TRUE(drawn(at_home, "Back"));
    }
    // A game that has mining shows it, and it is offered where the ship is.
    {
        loaded run(make_pack("mine", head + "subsystems = [\"chart\", \"travel\", \"trade\", \"mining\"]\n"));
        ASSERT_NE(run.game, nullptr);
        run.go_to("Alpha");
        const auto page = run.game->make_page_here();
        auto* view = dynamic_cast<screens::system_screen*>(page.get());
        ASSERT_NE(view, nullptr);
        EXPECT_TRUE(drawn(run.draw(*view), "Mine a deposit"));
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
    page.set_default_page(screens::default_metrics_for({1920, 1080, true}, font));
    page.set_mining_offered(true);
    recording_renderer r;
    input::bindings b = ui::default_bindings();
    input::input_state in(b);
    ui::theme theme;
    ui::screen_context ctx{r, in, font, theme, 9};
    page.draw(ctx);
    for (const auto words : page_words)
        EXPECT_NE(r.text(words), nullptr) << words << " is missing";
}

TEST(default_pages, the_system_page_opens_on_the_first_thing_to_do_and_not_on_leaving) {
    // The player's own system, with nobody to talk or trade with, in a game with a cockpit.
    entt::registry world;
    content::string_table strings;
    content::cluster cluster;
    content::star_system s;
    s.name = "HERE";
    s.species = 1;
    s.trailer = {0, 0, 0, 0, 0, 2};
    s.deposits.assign(11, 0xFF);
    cluster.systems = {s};
    const auto systems = spawn_cluster(world, cluster);
    ensure_player(world, systems[0]);
    const auto one = []() -> std::unique_ptr<ui::screen> {
        return std::make_unique<screens::alert_screen>("x", 1, nullptr, nullptr);
    };
    content::font font;
    font.height = 11, font.descender = 1, font.spacing = 1;
    screens::system_screen page(screens::environment{world, strings}, systems[0], nullptr, nullptr,
                                nullptr, one);
    page.set_default_page(screens::default_metrics_for({1920, 1080, true}, font));
    page.set_mining_offered(false);
    EXPECT_EQ(page.chosen_action(), 3) << "the line back to the ship";
    // (Words given afterwards, that leave no line out, keep it there.)
    page.set_words({});
    EXPECT_EQ(page.chosen_action(), 3);
    // With no cockpit, a line the game added is the first; with none of those, only leaving is
    // left.
    screens::system_screen bare(screens::environment{world, strings}, systems[0], nullptr, nullptr,
                                nullptr, nullptr);
    bare.set_default_page(screens::default_metrics_for({1920, 1080, true}, font));
    bare.set_mining_offered(false);
    EXPECT_EQ(bare.chosen_action(), 5);
    bare.add_line("Visit the yard", one);
    EXPECT_EQ(bare.chosen_action(), 6);
    // A page laid out by a record starts as the original games' does.
    screens::system_screen laid(screens::environment{world, strings}, systems[0], nullptr, nullptr,
                                nullptr, one);
    laid.set_layout(screens::original_system_view_layout());
    EXPECT_EQ(laid.chosen_action(), 2) << "mining, which is offered where the ship is";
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
    loaded run(make_pack("trade_keys", head + hd_display));
    ASSERT_NE(run.game, nullptr);
    run.go_to("Brine");
    session s(run.game->font(), ui::default_bindings());
    // (Room in the tank, for what is sold first.)
    for (const auto e : run.game->world().view<trade::ship_cargo>())
        run.game->world().get<trade::ship_cargo>(e).fuel = 1;
    s.screens().push(run.game->make_page_here());
    s.tap("key:return"); // (the first line is trading)
    auto* table = dynamic_cast<screens::trade_screen*>(s.screens().top());
    ASSERT_NE(table, nullptr);
    s.tick();
    const auto focus = [&] { return table->controls()->focus(); };
    // The ship holds nothing they buy, so the page opens on what they sell, on the fuel under the
    // first heading. One page: Return asks for it.
    EXPECT_EQ(focus(), "theirs/theirs:0");
    s.tap("key:return");
    ASSERT_FALSE(table->session().requested(trade::category::components).empty());
    // Down goes on to the salt, past the next family's heading; Return asks for it, on the same
    // page.
    s.tap("key:down");
    EXPECT_EQ(focus(), "theirs/theirs:1");
    s.tap("key:return");
    ASSERT_FALSE(table->session().requested(trade::category::resources).empty());
    // The old keys do nothing: C does not clear the table.
    s.tap("key:c");
    EXPECT_FALSE(table->session().requested(trade::category::resources).empty());
    // Left goes to what is on the table, where Return takes one back.
    s.tap("key:left");
    EXPECT_EQ(focus(), "take:1");
    s.tap("key:return");
    EXPECT_TRUE(table->session().requested(trade::category::resources).empty());
    EXPECT_EQ(focus(), "take:0") << "the last of a good taken back leaves the focus on the table";
    // Down from the table and from the last good of a list reaches the buttons: the deal, the
    // clear and the way out, which the keys go round.
    s.tap("key:down");
    EXPECT_EQ(focus(), "deal");
    s.tap("key:right");
    EXPECT_EQ(focus(), "clear");
    s.tap("key:return");
    EXPECT_TRUE(table->session().requested(trade::category::components).empty());
    s.tap("key:right");
    EXPECT_EQ(focus(), "leave");
    s.tap("key:right");
    EXPECT_EQ(focus(), "deal");
    // The page's words are inside its frame.
    for (const auto& w : run.draw(*table))
        EXPECT_TRUE(inside(table->layout(), w.x, w.y, 1, run.game->font().rows_in_units()))
            << w.text << " at " << w.x << "," << w.y;
    // The leaving button goes back to the system page, and so does Escape.
    s.tap("key:left");
    s.tap("key:return");
    EXPECT_EQ(std::string(s.screens().top()->name()), "system_view");
    s.tap("key:return");
    EXPECT_EQ(std::string(s.screens().top()->name()), "trade");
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
    // A layout the pack gives is used as it is (its places are the original games' here), with the
    // lines the game cannot do left out: this game has no cockpit, so no flying, unless the layout
    // says it keeps them.
    for (const bool keeps : {false, true}) {
        const auto dir = make_pack(keeps ? "own_keeps" : "own", head);
        fs::create_directories(dir / "layouts");
        std::ofstream(dir / "layouts/system_view.json")
            << (keeps ? R"({"show_closed_lines": true})" : "{}");
        loaded own(dir);
        ASSERT_NE(own.game, nullptr);
        own.go_to("Brine");
        const auto own_page = own.game->make_page_here();
        auto* own_view = dynamic_cast<screens::system_screen*>(own_page.get());
        ASSERT_NE(own_view, nullptr);
        EXPECT_EQ(own_view->layout_record().menu, screens::original_system_view_layout().menu);
        EXPECT_EQ(drawn(own.draw(*own_view), "FLY"), keeps);
    }
}

// ------------------------------------------------------------------------------ the mouse

namespace {

/// The pointer moved to (x, y) from somewhere else, in the units of the page (a session with no
/// presentation has a pixel to a unit).
void point_at(session& s, int x, int y) {
    for (const auto& to : {std::pair{1, 1}, std::pair{x, y}}) {
        s.feed({input::input_event::kind::pointer, {}, false, to.first, to.second});
        s.tick();
    }
}

/// A left click where the pointer already is.
void click(session& s) {
    s.tap("mouse:left");
    s.tick();
}

/// A notch of the wheel, pressed and let go before the tick, as the platform gives it.
void notch(session& s, const char* code) {
    s.feed({input::input_event::kind::button, code, true, 0, 0});
    s.feed({input::input_event::kind::button, code, false, 0, 0});
    s.tick();
}

screens::default_metrics metrics_for(const loaded& run) {
    return screens::default_metrics_for({1920, 1080, true}, run.game->font());
}

/// The middle of the line `k` from the top of the chart's list.
std::pair<int, int> chart_line(const loaded& run, int k) {
    const auto plain = screens::default_chart_layout(metrics_for(run)).plain;
    return {plain.list.x + 4, plain.list.y + k * plain.list_step + plain.list_step / 2};
}

/// The text call of the chart's list that is marked as chosen, if any.
const call* chosen_line(const std::vector<call>& words) {
    for (const auto& c : words)
        if (c.text.starts_with("> "))
            return &c;
    return nullptr;
}

} // namespace

TEST(default_pages_mouse, the_pointer_chooses_a_line_of_the_chart_and_a_click_travels) {
    loaded run(make_pack("chart_mouse", head + hd_display, cluster_of(6)));
    ASSERT_NE(run.game, nullptr);
    session s(run.game->font(), ui::default_bindings());
    auto made = run.game->make_chart();
    auto* chart = dynamic_cast<screens::starmap_screen*>(made.get());
    ASSERT_NE(chart, nullptr);
    s.screens().push(std::move(made));
    s.tick();
    const auto first = chart->selected();
    // Moving the pointer over the third line chooses it; keeping it there does not choose it again.
    const auto [x, y] = chart_line(run, 2);
    point_at(s, x, y);
    const auto third = chart->selected();
    EXPECT_NE(third, first);
    s.tap("key:up");
    const auto second = chart->selected();
    EXPECT_NE(second, third);
    s.tick();
    EXPECT_EQ(chart->selected(), second) << "a pointer at rest chose a line";
    // The highlight drawn is the line under the pointer.
    point_at(s, x, y);
    const auto& info = run.game->world().get<star_system_info>(chart->selected());
    EXPECT_TRUE(drawn(run.draw(*chart), "> " + info.name));
    // A click on empty space does nothing: not on the heading, not under the last line.
    const auto before = chart->selected();
    point_at(s, x, 2);
    click(s);
    EXPECT_EQ(s.screens().top(), chart);
    const auto [bx, by] = chart_line(run, 20);
    point_at(s, bx, by);
    click(s);
    EXPECT_EQ(s.screens().top(), chart);
    EXPECT_EQ(chart->selected(), before);
    // A click on a line chooses it and travels, as Return does there.
    point_at(s, x, y);
    click(s);
    EXPECT_EQ(chart->selected(), third);
    EXPECT_NE(s.screens().top(), chart) << "the click did not travel";
}

TEST(default_pages_mouse, the_wheel_scrolls_a_long_chart_list_and_the_pointer_follows_its_lines) {
    loaded run(make_pack("long_mouse", head + hd_display, cluster_of(80)));
    ASSERT_NE(run.game, nullptr);
    session s(run.game->font(), ui::default_bindings());
    auto made = run.game->make_chart();
    auto* chart = dynamic_cast<screens::starmap_screen*>(made.get());
    ASSERT_NE(chart, nullptr);
    s.screens().push(std::move(made));
    s.tick();
    // The wheel moves the chosen line three at a time, and the list follows it.
    std::vector<entt::entity> seen{chart->selected()};
    for (int i = 0; i < 20; ++i) {
        notch(s, "mouse:wheel_down");
        seen.push_back(chart->selected());
    }
    EXPECT_EQ(std::set<entt::entity>(seen.begin(), seen.end()).size(), 21u);
    notch(s, "mouse:wheel_up");
    EXPECT_EQ(chart->selected(), seen[19]);
    // So does a click on an arrow of the bar beside the list, which travels nowhere.
    const auto plain = screens::default_chart_layout(metrics_for(run)).plain;
    const auto bar = chart->plain_bar(plain.list_step);
    ASSERT_TRUE(bar.needed());
    point_at(s, bar.up().x + bar.up().w / 2, bar.up().y + bar.up().h / 2);
    EXPECT_EQ(chart->selected(), seen[19]) << "the pointer on the bar is on no line";
    click(s);
    EXPECT_EQ(chart->selected(), seen[18]);
    EXPECT_EQ(s.screens().top(), chart);
    // Two notches in a tick are two.
    const auto at = std::ranges::find(seen, chart->selected()) - seen.begin();
    ASSERT_GE(at, 6);
    for (int i = 0; i < 2; ++i) {
        s.feed({input::input_event::kind::button, "mouse:wheel_up", true, 0, 0});
        s.feed({input::input_event::kind::button, "mouse:wheel_up", false, 0, 0});
    }
    s.tick();
    EXPECT_EQ(chart->selected(), seen[static_cast<std::size_t>(at) - 2]);
    // Whatever line the pointer is over is the one the page draws at that place.
    const int step = screens::default_chart_layout(metrics_for(run)).plain.list_step;
    for (const int k : {0, 3, 8}) {
        const auto [x, y] = chart_line(run, k);
        point_at(s, x, y);
        const auto words = run.draw(*chart);
        const auto* chosen = chosen_line(words);
        ASSERT_NE(chosen, nullptr);
        EXPECT_NEAR(chosen->y + step / 2, y, step) << "line " << k;
        const auto& info = run.game->world().get<star_system_info>(chart->selected());
        EXPECT_NE(chosen->text.find(info.name), std::string::npos);
    }
    // A click in the tick of a notch takes the line last drawn under the pointer.
    const auto there = chart->selected();
    s.feed({input::input_event::kind::button, "mouse:wheel_down", true, 0, 0});
    s.feed({input::input_event::kind::button, "mouse:wheel_down", false, 0, 0});
    click(s);
    EXPECT_EQ(chart->selected(), there);
}

namespace {

/// A talk of five choices (three on the left, two on the right) of a node saying a word, and a reply.
std::shared_ptr<const formats::dialog_bin> talk_bin(const std::string& says = "HELLO",
                                                    const std::string& reply = "Z") {
    const std::vector<std::string> texts{says, "A", "B", "C", "R", "S", reply};
    std::string pool;
    std::vector<int> at;
    for (const auto& t : texts) {
        at.push_back(static_cast<int>(pool.size()));
        pool += t;
        pool.push_back('\0');
    }
    std::vector<std::uint8_t> f;
    const auto put = [&](int v) {
        f.push_back(static_cast<std::uint8_t>(v)), f.push_back(static_cast<std::uint8_t>(v >> 8));
    };
    put(2);
    const auto node = [&](std::vector<int> left, std::vector<int> right, int prose) {
        const int lc = static_cast<int>(left.size()), rc = static_cast<int>(right.size());
        left.resize(6, 0xFFFF), right.resize(2, 0xFFFF);
        for (const int w : left)
            put(w);
        for (const int w : right)
            put(w);
        put(prose), put(lc), put(rc);
    };
    node({at[1], at[2], at[3]}, {at[4], at[5]}, at[0]);
    node({}, {at[4]}, at[6]);
    put(static_cast<int>(pool.size() - 1));
    f.insert(f.end(), pool.begin(), pool.end());
    auto bin = formats::parse_dialog_bin(f);
    EXPECT_TRUE(bin);
    return std::make_shared<const formats::dialog_bin>(*bin);
}

std::shared_ptr<const dialog::conversation> talk_conversation() {
    auto c = dialog::parse_conversation(nlohmann::json::parse(R"({
      "bin": "x.bin", "start": [ { "state": "menu" } ],
      "states": {
        "menu": { "node": 0, "remember": true, "choices": [ { "target": "reply" }, { "target": "reply" },
                  { "target": "reply" }, { "target": "reply" }, { "target": "$end" } ] },
        "reply": { "node": 1, "choices": [ { "target": "$previous" } ] } } })"));
    EXPECT_TRUE(c);
    return std::make_shared<const dialog::conversation>(*c);
}

} // namespace

TEST(default_pages_mouse, the_pointer_chooses_a_reply_of_the_plain_talk_and_a_click_says_it) {
    loaded run(make_pack("talk_mouse", head + hd_display));
    ASSERT_NE(run.game, nullptr);
    session s(run.game->font(), ui::default_bindings());
    std::map<std::string, std::int64_t> vars;
    auto made = std::make_unique<screens::conversation_screen>(talk_conversation(), talk_bin(), vars,
                                                               "TESTER", nullptr);
    const auto m = metrics_for(run);
    made->set_page_metrics(m);
    auto* talk = made.get();
    s.screens().push(std::move(made));
    s.tick();
    ASSERT_EQ(talk->runner().node(), 0);
    const auto g = screens::default_talk_geometry_for(m, 5);
    ASSERT_GE(g.choice_rows, 5);
    render::indexed_renderer measuring;
    const auto replies = talk->placed_replies(measuring, run.game->font());
    ASSERT_EQ(replies.bands.size(), 5u);
    const auto line = [&](int k) {
        const auto band = replies.band(k);
        return std::pair{band.x + band.w / 2, band.y + band.h / 2};
    };
    // The pointer over the fourth line highlights it (the page draws the highlight there).
    point_at(s, line(3).first, line(3).second);
    std::vector<call> all;
    run.draw(*talk, &all);
    const auto band = replies.band(3);
    EXPECT_EQ(talk->chosen_reply(), 3);
    const auto fill_of = [&](const render::rect& at) {
        const auto drawn = std::ranges::find_if(all, [&](const call& c) {
            return c.kind == call::what::rect && c.x == at.x && c.y == at.y && c.x1 == at.w &&
                   c.y1 == at.h;
        });
        return drawn == all.end() ? -1 : static_cast<int>(drawn->colour);
    };
    EXPECT_NE(fill_of(band), -1);
    EXPECT_NE(fill_of(band), fill_of(replies.band(2))) << "the highlight is under the pointer";
    EXPECT_LT(replies.area.w, m.space.width / 2) << "a menu of short replies is not a page wide";
    // A click on empty space (between the frames, and in the heading) does nothing.
    point_at(s, line(0).first, g.top + g.words_h + m.margin / 2);
    click(s);
    point_at(s, 3, 2);
    click(s);
    EXPECT_EQ(talk->runner().node(), 0);
    // A click on a line says it: the first reply goes to the reply node.
    point_at(s, line(0).first, line(0).second);
    click(s);
    EXPECT_EQ(talk->runner().node(), 1);
}

TEST(default_pages_mouse, a_long_speech_of_the_plain_talk_is_read_to_its_end) {
    loaded run(make_pack("talk_long", head + hd_display));
    ASSERT_NE(run.game, nullptr);
    session s(run.game->font(), ui::default_bindings());
    std::map<std::string, std::int64_t> vars;
    std::string many;
    for (int i = 0; i < 1500; ++i)
        many += "WORDS ";
    auto made = std::make_unique<screens::conversation_screen>(
        talk_conversation(), talk_bin(many, many), vars, "TESTER", nullptr);
    made->set_page_metrics(metrics_for(run));
    auto* talk = made.get();
    s.screens().push(std::move(made));
    s.tick();
    for (const auto& [on, back] :
         {std::pair{"key:right", "key:left"}, std::pair{"key:pagedown", "key:pageup"},
          std::pair{"mouse:wheel_down", "mouse:wheel_up"}}) {
        s.tap(on);
        EXPECT_EQ(talk->words_page(), 1) << on;
        s.tap(back);
        EXPECT_EQ(talk->words_page(), 0) << back;
    }
    const auto g = screens::default_talk_geometry_for(metrics_for(run), 5);
    point_at(s, g.words.x + g.words.w / 2, g.words.y + g.words.h / 2);
    click(s);
    EXPECT_EQ(talk->words_page(), 1) << "a click on the words";
    EXPECT_EQ(talk->runner().node(), 0);
    // A reply among several is taken from any page; the only one goes through the pages first.
    s.tap("key:return");
    ASSERT_EQ(talk->runner().node(), 1);
    int presses = 0;
    for (; talk->runner().node() == 1 && presses < 100; ++presses)
        s.tap("key:return");
    EXPECT_GT(presses, 1);
    EXPECT_LT(presses, 100);
}

TEST(default_pages_mouse, the_pointer_and_a_click_work_the_lists_and_buttons_of_the_trade_page) {
    loaded run(make_pack("trade_mouse", head + hd_display));
    ASSERT_NE(run.game, nullptr);
    session s(run.game->font(), ui::default_bindings());
    run.go_to("Brine");
    s.screens().push(run.game->make_page_here());
    s.tap("key:return"); // (the first line is trading)
    s.tick();
    auto* table = dynamic_cast<screens::trade_screen*>(s.screens().top());
    ASSERT_NE(table, nullptr);
    const auto at = [&](std::string_view id) { return middle_of(area_of(table->controls(), id)); };
    const auto category = trade::category::resources;
    // The pointer over the heading of the salt's family has nothing, and a click on it asks for
    // nothing.
    const auto was = table->controls()->focus();
    auto [x, y] = at("theirs/theirs:1");
    point_at(s, x, y - table->controls()->find("theirs/theirs:1")->area.h);
    click(s);
    EXPECT_EQ(table->controls()->focus(), was);
    EXPECT_TRUE(table->session().requested(category).empty());
    // Over the line of the salt it takes the focus there, and a click asks for it.
    point_at(s, x, y);
    EXPECT_EQ(table->controls()->focus(), "theirs/theirs:1");
    EXPECT_TRUE(table->session().requested(category).empty()) << "pointing alone asked for it";
    click(s);
    click(s);
    EXPECT_EQ(table->session().requested(category).size(), 2u);
    // It is on the table, where a click takes one back.
    const auto [tx, ty] = at("take:1");
    point_at(s, tx, ty);
    EXPECT_EQ(table->controls()->focus(), "take:1");
    click(s);
    EXPECT_EQ(table->session().requested(category).size(), 1u);
    // A click on empty space does nothing.
    point_at(s, 2, 2);
    click(s);
    EXPECT_EQ(table->session().requested(category).size(), 1u);
    // A click on Clear presses it; the keys go on from there.
    const auto [cx, cy] = at("clear");
    point_at(s, cx, cy);
    click(s);
    EXPECT_TRUE(table->session().requested(category).empty());
    EXPECT_EQ(s.screens().top(), table);
    s.tap("key:left");
    EXPECT_EQ(table->controls()->focus(), "deal");
    // And a click on Leave leaves.
    const auto [lx, ly] = at("leave");
    point_at(s, lx, ly);
    click(s);
    EXPECT_EQ(std::string(s.screens().top()->name()), "system_view");
}

TEST(default_pages_mouse, the_pointer_chooses_a_line_of_the_system_page_and_a_click_takes_it) {
    const std::string toml =
        head + "subsystems = [\"chart\", \"travel\", \"trade\", \"talks\"]\n" + hd_display;
    loaded run(make_pack("system_mouse", toml));
    ASSERT_NE(run.game, nullptr);
    run.go_to("Brine");
    session s(run.game->font(), ui::default_bindings());
    auto made = run.game->make_page_here();
    auto* view = dynamic_cast<screens::system_screen*>(made.get());
    ASSERT_NE(view, nullptr);
    s.screens().push(std::move(made));
    s.tick();
    EXPECT_EQ(view->chosen_action(), 1);
    // The lines are Trade and Leave: the pointer over the last chooses it.
    const auto last = middle_of(area_of(view->controls(), "menu/menu:1"));
    point_at(s, last.first, last.second);
    EXPECT_EQ(view->chosen_action(), 5);
    // A click on empty space (the title) does nothing.
    point_at(s, last.first, 2);
    click(s);
    EXPECT_EQ(s.screens().top(), view);
    // A click on the trade line opens the trade page.
    const auto first = middle_of(area_of(view->controls(), "menu/menu:0"));
    point_at(s, first.first, first.second);
    click(s);
    EXPECT_EQ(std::string(s.screens().top()->name()), "trade");
}

namespace {

/// A copy of the pack with `toml` whose system page is a layout of the pack's own (lines from y 200,
/// 20 apart, the pointer on their bars), with `extra` (a key and value, or nothing) added to it.
fs::path pack_with_own_system_page(const std::string& name, const std::string& toml,
                                   const std::string& extra = {}) {
    const auto dir = make_pack(name, toml);
    fs::create_directories(dir / "layouts");
    std::ofstream(dir / "layouts/system_view.json") << R"({
      "space": [640, 360], "shape": "square",
      "title": {"x": 0, "width": 640, "y": 8},
      "frame": {"x": 16, "y": 34, "width": 608, "height": 120},
      "menu": {"x": 30, "y": 200, "width": 240, "step": 20},
      "pointer": true)" << (extra.empty() ? "" : ", " + extra) << "}";
    return dir;
}

/// The lines of the page, as which they are (0 talk to 5 leave), in order: those whose words are drawn.
std::vector<int> lines_drawn(const std::vector<call>& words) {
    std::vector<int> found;
    for (int what = 0; what < 6; ++what)
        if (drawn(words, menu_words[what]))
            found.push_back(what);
    return found;
}

} // namespace

TEST(default_pages_mouse, a_pack_with_its_own_system_page_has_the_lines_its_game_cannot_do_closed_up) {
    // A game of a chart, travel and trade (no talks, mining, cockpit or ship): at Brine, whose
    // people trade, the lines are Trade and Leave, and the first is the one highlighted.
    loaded run(pack_with_own_system_page(
        "own_page_closed", head + "subsystems = [\"chart\", \"travel\", \"trade\"]\n"));
    ASSERT_NE(run.game, nullptr);
    run.go_to("Brine");
    session s(run.game->font(), ui::default_bindings());
    auto made = run.game->make_page_here();
    auto* view = dynamic_cast<screens::system_screen*>(made.get());
    ASSERT_NE(view, nullptr);
    const auto words = run.draw(*view);
    EXPECT_EQ(lines_drawn(words), (std::vector<int>{1, 5}));
    EXPECT_FALSE(drawn(words, "MINE A DEPOSIT"));
    EXPECT_FALSE(drawn(words, "FLY"));
    EXPECT_FALSE(drawn(words, "VIEW SHIP"));
    EXPECT_EQ(view->chosen_action(), 1);
    // The lines are closed up: the trade line is the first of the menu, the leaving line the second.
    const auto trade = std::ranges::find_if(
        words, [](const call& c) { return c.text.starts_with("TRADE WITH "); });
    const auto leave = std::ranges::find_if(words, [](const call& c) { return c.text == "LEAVE"; });
    ASSERT_NE(trade, words.end());
    ASSERT_NE(leave, words.end());
    EXPECT_EQ(trade->y, 200);
    EXPECT_EQ(leave->y, 220);
    // The keys go over the lines that are shown.
    s.screens().push(std::move(made));
    s.tick();
    s.tap("key:down");
    EXPECT_EQ(view->chosen_action(), 5);
    s.tap("key:up");
    EXPECT_EQ(view->chosen_action(), 1);
    // The pointer's places follow them: the second line is Leave, the third has nothing, and a click
    // on the first opens the trade page.
    const auto l = view->layout_record();
    ASSERT_TRUE(l.pointer.has_value());
    point_at(s, l.pointer->at.x + 2, l.pointer->at.y + l.pointer->step + l.pointer->step / 2);
    EXPECT_EQ(view->chosen_action(), 5);
    point_at(s, l.pointer->at.x + 2, l.pointer->at.y + 2 * l.pointer->step + 2);
    click(s);
    EXPECT_EQ(s.screens().top(), view);
    point_at(s, l.pointer->at.x + 2, l.pointer->at.y + 2);
    click(s);
    EXPECT_EQ(std::string(s.screens().top()->name()), "trade");
}

TEST(default_pages_mouse, a_pack_game_of_a_chart_and_travel_alone_has_only_the_leaving_line_on_its_own_page) {
    loaded run(pack_with_own_system_page("own_page_bare",
                                         head + "subsystems = [\"chart\", \"travel\"]\n"));
    ASSERT_NE(run.game, nullptr);
    run.go_to("Brine");
    const auto made = run.game->make_page_here();
    auto* view = dynamic_cast<screens::system_screen*>(made.get());
    ASSERT_NE(view, nullptr);
    EXPECT_EQ(lines_drawn(run.draw(*view)), (std::vector<int>{5}));
    EXPECT_EQ(view->chosen_action(), 5);
}

TEST(default_pages_mouse, a_pack_page_shows_mining_where_the_game_has_it_and_menu_without_still_applies) {
    const std::string toml = head + "subsystems = [\"chart\", \"travel\", \"trade\", \"mining\"]\n";
    {
        loaded run(pack_with_own_system_page("own_page_mine", toml));
        ASSERT_NE(run.game, nullptr);
        run.go_to("Alpha");
        const auto made = run.game->make_page_here();
        auto* view = dynamic_cast<screens::system_screen*>(made.get());
        ASSERT_NE(view, nullptr);
        EXPECT_EQ(lines_drawn(run.draw(*view)), (std::vector<int>{1, 2, 5})); // (no talks, fly, ship)
    }
    // What the layout leaves out itself is left out besides: the union of the two.
    {
        loaded run(pack_with_own_system_page("own_page_union", toml, R"("menu_without": ["mine"])"));
        ASSERT_NE(run.game, nullptr);
        run.go_to("Alpha");
        const auto made = run.game->make_page_here();
        auto* view = dynamic_cast<screens::system_screen*>(made.get());
        ASSERT_NE(view, nullptr);
        EXPECT_EQ(lines_drawn(run.draw(*view)), (std::vector<int>{1, 5}));
        EXPECT_EQ(view->chosen_action(), 5) << "trade is dimmed at the player's own home";
    }
}

TEST(default_pages_mouse, a_pack_page_that_says_show_closed_lines_keeps_every_line) {
    loaded run(pack_with_own_system_page("own_page_show_all",
                                         head + "subsystems = [\"chart\", \"travel\"]\n",
                                         R"("show_closed_lines": true)"));
    ASSERT_NE(run.game, nullptr);
    run.go_to("Brine");
    const auto made = run.game->make_page_here();
    auto* view = dynamic_cast<screens::system_screen*>(made.get());
    ASSERT_NE(view, nullptr);
    EXPECT_EQ(lines_drawn(run.draw(*view)), (std::vector<int>{0, 1, 2, 3, 4, 5}));
    EXPECT_EQ(view->chosen_action(), 2) << "the first line that works: mining, where the ship is";
}

namespace {

/// A copy of the pack whose chart is the plain list of a layout of the pack's own.
fs::path pack_with_own_chart(const std::string& name) {
    const auto dir = make_pack(name, head, cluster_of(6));
    fs::create_directories(dir / "layouts");
    std::ofstream(dir / "layouts/chart.json") << R"({
      "space": [640, 360], "shape": "square",
      "plain": {"title": {"x": 40, "y": 24, "words": "STAR CHART"},
                "list": {"x": 56, "y": 76, "bottom": 300, "step": 22},
                "help": {"x": 40, "y": 328, "words": "UP DOWN CHOOSE"},
                "chosen_mark": "> ", "other_mark": "   "}})";
    return dir;
}

} // namespace

TEST(default_pages_mouse, a_plain_chart_list_of_the_packs_own_layout_takes_the_arrows_and_the_mouse) {
    loaded run(pack_with_own_chart("own_chart"));
    ASSERT_NE(run.game, nullptr);
    session s(run.game->font(), ui::default_bindings());
    auto made = run.game->make_chart();
    auto* chart = dynamic_cast<screens::starmap_screen*>(made.get());
    ASSERT_NE(chart, nullptr);
    s.screens().push(std::move(made));
    s.tick();
    const auto start = chart->selected();
    // Down and Up choose the next and previous system, and the old keys still do.
    s.tap("key:down");
    const auto next = chart->selected();
    EXPECT_NE(next, start);
    s.tap("key:up");
    EXPECT_EQ(chart->selected(), start);
    s.tap("key:.");
    EXPECT_EQ(chart->selected(), next);
    s.tap("key:,");
    EXPECT_EQ(chart->selected(), start);
    // The pointer chooses a line (the layout's: from y 76, 22 to a line) and a click travels.
    point_at(s, 60, 76 + 2 * 22 + 5);
    EXPECT_NE(chart->selected(), start);
    click(s);
    EXPECT_NE(s.screens().top(), chart) << "the click did not travel";
}

TEST(default_pages_mouse, a_plain_chart_of_the_packs_own_layout_travels_with_return) {
    loaded run(pack_with_own_chart("own_chart_keys"));
    ASSERT_NE(run.game, nullptr);
    session s(run.game->font(), ui::default_bindings());
    auto made = run.game->make_chart();
    auto* chart = dynamic_cast<screens::starmap_screen*>(made.get());
    ASSERT_NE(chart, nullptr);
    s.screens().push(std::move(made));
    s.tick();
    s.tap("key:down");
    s.tap("key:return");
    EXPECT_NE(s.screens().top(), chart) << "Return did not travel";
}

// ----------------------------------------------------------------- the arrangement of the pages

namespace {

bool inside_rect(const core::layout_space& space, const render::rect& r) {
    return inside(space, r.x, r.y, r.w, r.h);
}

bool apart(const render::rect& a, const render::rect& b) {
    return a.x + a.w <= b.x || b.x + b.w <= a.x || a.y + a.h <= b.y || b.y + b.h <= a.y;
}

constexpr std::pair<int, int> frames[] = {
    {320, 200}, {640, 360}, {1280, 720}, {1920, 1080}, {3840, 2160}};

/// The call that draws the (first) sprite, if one was drawn.
const call* sprite_of(const std::vector<call>& all) {
    for (const auto& c : all)
        if (c.kind == call::what::sprite)
            return &c;
    return nullptr;
}

} // namespace

TEST(default_pages_arrangement, the_talk_page_has_its_scene_words_and_buttons_inside_any_frame) {
    loaded run(make_pack("arrange_talk", head + hd_display));
    ASSERT_NE(run.game, nullptr);
    for (const auto& [w, h] : frames)
        for (const int count : {0, 1, 4, 5, 40}) {
            const auto m = screens::default_metrics_for({w, h, w != 320}, run.game->font());
            const auto g = screens::default_talk_geometry_for(m, count);
            SCOPED_TRACE(std::to_string(w) + "x" + std::to_string(h) + " " + std::to_string(count));
            EXPECT_EQ(g.wide, m.wide());
            EXPECT_TRUE(inside_rect(m.space, g.words));
            // The scene is on the left of the words in a wide space, and not there in a narrow one.
            if (g.wide) {
                EXPECT_TRUE(inside_rect(m.space, g.scene));
                EXPECT_TRUE(apart(g.scene, g.words));
                EXPECT_LT(g.scene.x, g.words.x);
                EXPECT_EQ(g.scene.h, g.words.h);
            } else {
                EXPECT_EQ(g.scene.w, 0);
            }
            EXPECT_GE(g.words.h, 2 * m.pad + m.row);
            ASSERT_GE(g.choice_rows, 1);
            render::rect last{};
            ui::answer_list list;
            std::vector<ui::menu::item> items;
            for (int k = 0; k < count; ++k)
                items.push_back({k % 2 == 0 ? "A SHORT ONE"
                                            : "A REPLY OF A GOOD MANY WORDS WHICH GOES ON AND ON "
                                              "UNTIL IT IS PAST THE EDGE OF THE PAGE IT IS ON"});
            list.set_items(std::move(items));
            render::indexed_renderer measuring;
            const auto [places, replies] =
                screens::default_talk_page_for(m, measuring, run.game->font(), list);
            EXPECT_TRUE(apart(replies.area, places.words));
            EXPECT_GE(places.words.h, 2 * m.pad + m.row);
            EXPECT_EQ(replies.bands.empty(), count == 0);
            for (std::size_t k = 0; k < replies.bands.size(); ++k) {
                const auto band = replies.bands[k];
                EXPECT_TRUE(inside_rect(m.space, band)) << "button " << k;
                EXPECT_TRUE(apart(band, places.words));
                EXPECT_GE(band.h, m.text);
                if (k > 0) {
                    EXPECT_TRUE(apart(band, last)) << "buttons " << k - 1 << " and " << k;
                }
                last = band;
            }
            // The scroll bar, where there is one, is beside the buttons.
            if (replies.bar.needed()) {
                EXPECT_TRUE(inside_rect(m.space, replies.bar.area));
                EXPECT_TRUE(apart(replies.bar.area, replies.band(0)));
            }
            EXPECT_LE(replies.area.y + replies.area.h, g.hint_y);
            // Replies that fit are all shown.
            if (count > 0 && count <= g.choice_rows) {
                EXPECT_EQ(g.choice_rows, count);
            }
        }
}

namespace {

/// A copy of the pack with a picture of 320 by 180 pixels (the example pack's of Quay) at
/// `pictures/<folder>/<file>`.
fs::path pack_with_picture(const std::string& name, const std::string& folder, const std::string& file) {
    const auto dir = make_pack(name, head + hd_display);
    fs::create_directories(dir / "pictures" / folder);
    fs::copy_file(
        fs::path(STARSPEED_SOURCE_DIR) / "packs/examples/small-trade/pictures/systems/quay.png",
        dir / "pictures" / folder / file);
    return dir;
}

/// A copy of small-flight with its talks and words, as a game of files alone.
fs::path flight_of_files(const std::string& name) {
    const auto dir = test_files::temp_root() / ("default_pages_" + name);
    fs::remove_all(dir);
    fs::copy(fs::path(STARSPEED_SOURCE_DIR) / "packs/examples/small-flight", dir,
             fs::copy_options::recursive);
    // (Its talks and words, as a game of files alone: no script, so no fights.)
    std::ofstream(dir / "game.toml")
        << "id = \"small-flight\"\nname = \"Small Flight\"\napi = 1\nformat = 3\n"
           "subsystems = [\"chart\", \"travel\", \"trade\", \"talks\"]\n"
           "[program]\nconversations = \"conversations\"\n" +
               hd_display;
    {
        // (and no species that names a maker of fights, which only the script registers)
        const auto species = dir / "species.json";
        std::ifstream in(species);
        std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
        in.close();
        const std::string fight = "\"fight\": \"raider_wing\", ";
        const auto at = text.find(fight);
        EXPECT_NE(at, std::string::npos);
        text.erase(at, fight.size());
        std::ofstream(species) << text;
    }
    return dir;
}

} // namespace

TEST(default_pages_arrangement, the_system_page_shows_the_packs_picture_of_the_system_or_a_planet) {
    // A system the pack has no picture of shows one of the planets that come with the program.
    const auto drawn_in = [](loaded& run) {
        const auto page = run.game->make_page_here();
        auto* view = dynamic_cast<screens::system_screen*>(page.get());
        EXPECT_NE(view, nullptr);
        std::vector<call> all;
        run.draw(*view, &all);
        // (The largest picture drawn: the others are the frame's and the marks of the menu.)
        call largest{};
        for (const auto& c : all)
            if (c.kind == call::what::sprite && c.x1 * c.y1 > largest.x1 * largest.y1)
                largest = c;
        return std::pair{view->picture() != nullptr, largest};
    };
    loaded run(pack_with_picture("with_picture", "systems", "brine.png"));
    ASSERT_NE(run.game, nullptr);
    run.go_to("Brine");
    const auto [own, picture] = drawn_in(run);
    EXPECT_TRUE(own);
    EXPECT_GT(picture.x1, 0);
    EXPECT_NEAR(static_cast<double>(picture.x1) / picture.y1, 320.0 / 180.0, 0.05);
    run.go_to("Cairn");
    const auto [other, planet] = drawn_in(run);
    EXPECT_FALSE(other);
    EXPECT_GT(planet.y1, 50);
}

TEST(default_pages_arrangement,
     a_system_named_with_spaces_or_an_apostrophe_has_its_picture_at_its_plain_file_name) {
    // The names looked for, in order: the name in lower case, then (where another) its plain name.
    using screens::system_picture_names;
    EXPECT_EQ(system_picture_names("Brine"), (std::vector<std::string>{"brine"}));
    EXPECT_EQ(system_picture_names("Hale's Reach"),
              (std::vector<std::string>{"hale's reach", "hales-reach"}));
    EXPECT_EQ(system_picture_names("Salt Quay"),
              (std::vector<std::string>{"salt quay", "salt-quay"}));
    EXPECT_EQ(system_picture_names(".Rest_2 (old)"),
              (std::vector<std::string>{".rest_2 (old)", "rest_2-old"}));
    EXPECT_EQ(system_picture_names("Caf\xC3\xA9 \xE2\x80\x99Ore"),
              (std::vector<std::string>{"caf\xC3\xA9 \xE2\x80\x99ore", "caf-ore"}));
    EXPECT_EQ(system_picture_names("Brine/Deep"),
              (std::vector<std::string>{"brine/deep", "brinedeep"}));
    // (Only a plain name is read, and the lower-case name of one is its plain name already.)
    for (const auto* name : {"Brine", "Hale's Reach", "Salt Quay", ".Rest_2 (old)"})
        EXPECT_TRUE(pack::plain_pack_name(system_picture_names(name).back())) << name;
    EXPECT_FALSE(pack::plain_pack_name("hale's reach"));
    // The page of "Hale's Reach" shows pictures/systems/hales-reach.png.
    const auto dir = pack_with_picture("apostrophe", "systems", "hales-reach.png");
    {
        std::ifstream in(dir / "clusters/1.json");
        std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
        in.close();
        const auto at = text.find("\"Brine\"");
        ASSERT_NE(at, std::string::npos);
        text.replace(at, 7, "\"Hale's Reach\"");
        std::ofstream(dir / "clusters/1.json") << text;
    }
    loaded run(dir);
    ASSERT_NE(run.game, nullptr);
    run.go_to("Hale's Reach");
    const auto page = run.game->make_page_here();
    auto* view = dynamic_cast<screens::system_screen*>(page.get());
    ASSERT_NE(view, nullptr);
    EXPECT_NE(view->picture(), nullptr);
}

TEST(default_pages_arrangement,
     a_speaker_named_with_spaces_or_an_apostrophe_has_its_talk_picture_at_its_plain_file_name) {
    // small-flight's Wardens renamed "Old Ward's Folk": the plain talk page looks for
    // pictures/talk/old ward's folk.png (not a plain path: never read), then old-wards-folk.png.
    const auto dir = flight_of_files("talk_plain");
    {
        const auto words = dir / "content/screen_words.json";
        std::ifstream in(words);
        std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
        in.close();
        const auto at = text.find("\"Wardens\"");
        ASSERT_NE(at, std::string::npos);
        text.replace(at, 9, "\"Old Ward's Folk\"");
        std::ofstream(words) << text;
    }
    const auto talk_picture = [&] {
        loaded run(dir);
        EXPECT_NE(run.game, nullptr);
        if (!run.game)
            return false;
        const auto page = run.game->meet(3, 2);
        const auto* talk = dynamic_cast<const screens::conversation_screen*>(page.get());
        EXPECT_NE(talk, nullptr);
        return talk && talk->scene_picture() != nullptr;
    };
    // (Without the pictures of its systems, which a talk at one would fall back on.)
    fs::remove_all(dir / "pictures/systems");
    ASSERT_FALSE(fs::exists(dir / "pictures/talk"));
    EXPECT_FALSE(talk_picture());
    fs::create_directories(dir / "pictures/talk");
    const auto picture = dir / "pictures/title.png";
    fs::copy_file(picture, dir / "pictures/talk/old ward's folk.png");
    EXPECT_FALSE(talk_picture()); // (a name that is not a plain file name is never read)
    fs::copy_file(picture, dir / "pictures/talk/old-wards-folk.png");
    EXPECT_TRUE(talk_picture());
    // A plain name is its own plain form: "Wardens" has its picture at wardens.png, as before.
    using screens::picture_file_names;
    EXPECT_EQ(picture_file_names("Wardens"), std::vector<std::string>{"wardens"});
    EXPECT_EQ(picture_file_names("Old Ward's Folk"),
              (std::vector<std::string>{"old ward's folk", "old-wards-folk"}));
    // (A name with no letter or digit of ASCII has no plain form.)
    EXPECT_EQ(picture_file_names("\xC3\x89\xC3\x89"), std::vector<std::string>{"\xC3\x89\xC3\x89"});
}

namespace {

/// A conversation screen of the plain page, in a pack of 1920 by 1080, opened at its first node.
struct talk_page {
    loaded run;
    session s;
    screens::conversation_screen* talk = nullptr;
    screens::default_metrics m;
    std::map<std::string, std::int64_t> vars;
    explicit talk_page(const std::string& name, std::shared_ptr<const content::image> picture = nullptr,
                       std::pair<int, int> frame = {1920, 1080})
        : run(make_pack(name, head + hd_display)), s(run.game->font(), ui::default_bindings()) {
        auto made = std::make_unique<screens::conversation_screen>(talk_conversation(), talk_bin(),
                                                                   vars, "TESTER", nullptr);
        m = screens::default_metrics_for({frame.first, frame.second, true}, run.game->font());
        made->set_page_metrics(m);
        made->set_scene_picture(std::move(picture));
        talk = made.get();
        s.screens().push(std::move(made));
        s.tick();
    }
};

bool rect_drawn(const std::vector<call>& all, const render::rect& r) {
    return std::ranges::any_of(all, [&](const call& c) {
        return c.kind == call::what::rect && c.x == r.x && c.y == r.y && c.x1 == r.w && c.y1 == r.h;
    });
}

} // namespace

TEST(default_pages_arrangement,
     the_talk_page_is_in_the_toolkits_colours_whatever_was_shown_before) {
    // (A narrow page has no scene, and one with no picture has none to bring colours.)
    for (const auto& frame : {std::pair{1920, 1080}, std::pair{320, 200}}) {
        talk_page t("talk_colours", nullptr, frame);
        ASSERT_NE(t.talk, nullptr);
        render::indexed_renderer r;
        ui::install_ui_palette(r);
        const auto meant = r.palette().colors;
        r.set_palette(0, std::vector<content::rgb>(256, {200, 10, 10})); // (a cockpit's, say)
        input::bindings keys = ui::default_bindings();
        input::input_state in(keys);
        ui::theme theme;
        ui::screen_context ctx{r, in, t.run.game->font(), theme, 9};
        ctx.layout = t.m.space;
        r.begin_frame(t.m.space);
        t.talk->draw(ctx);
        for (std::size_t entry = 240; entry < 256; ++entry)
            EXPECT_EQ(r.palette().colors[entry], meant[entry]) << entry;
    }
}

TEST(default_pages_arrangement, the_talk_page_shows_the_speakers_name_in_its_scene_where_there_is_no_picture) {
    talk_page t("talk_name");
    ASSERT_NE(t.talk, nullptr);
    const auto g = screens::default_talk_geometry_for(t.m, 5);
    std::vector<call> all;
    const auto words = t.run.draw(*t.talk, &all);
    // The name is in the scene's frame, and over the words as their heading.
    int in_scene = 0, in_words = 0;
    for (const auto& w : words)
        if (w.text == "TESTER") {
            in_scene += screens::in_rect(g.scene, w.x, w.y);
            in_words += screens::in_rect(g.words, w.x, w.y);
        }
    EXPECT_EQ(in_scene, 1);
    EXPECT_EQ(in_words, 1);
    EXPECT_EQ(sprite_of(all), nullptr);
    // The words are in their frame, and each of the five replies is a button where the geometry says.
    const auto hello = std::ranges::find_if(words, [](const call& c) { return c.text == "HELLO"; });
    ASSERT_NE(hello, words.end());
    EXPECT_TRUE(screens::in_rect(g.words, hello->x, hello->y));
    render::indexed_renderer measuring;
    const auto replies = t.talk->placed_replies(measuring, t.run.game->font());
    ASSERT_EQ(replies.bands.size(), 5u);
    EXPECT_TRUE(rect_drawn(all, replies.area)) << "the panel under them";
    for (int k = 0; k < 5; ++k)
        EXPECT_TRUE(rect_drawn(all, replies.band(k))) << "button " << k;
}

TEST(default_pages_arrangement, the_talk_page_shows_the_packs_picture_in_its_scene_in_proportion) {
    auto picture = std::make_shared<content::image>();
    picture->width = 32, picture->height = 16, picture->format = content::pixel_format::indexed8;
    picture->pixels.assign(32 * 16, 7);
    talk_page t("talk_picture", picture);
    ASSERT_NE(t.talk, nullptr);
    const auto g = screens::default_talk_geometry_for(t.m, 5);
    std::vector<call> all;
    const auto words = t.run.draw(*t.talk, &all);
    const call* sprite = sprite_of(all);
    ASSERT_NE(sprite, nullptr) << "the picture is not drawn";
    EXPECT_GE(sprite->x, g.scene.x);
    EXPECT_GE(sprite->y, g.scene.y);
    EXPECT_LE(sprite->x + sprite->x1, g.scene.x + g.scene.w);
    EXPECT_LE(sprite->y + sprite->y1, g.scene.y + g.scene.h);
    EXPECT_EQ(sprite->x1, 2 * sprite->y1);
    // The name is then only the words' heading.
    EXPECT_EQ(std::ranges::count_if(words, [](const call& c) { return c.text == "TESTER"; }), 1);
}

TEST(default_pages_arrangement, a_talk_shows_a_picture_in_full_colour_as_one_with_a_palette) {
    auto full = std::make_shared<content::image>();
    full->width = 2, full->height = 1, full->format = content::pixel_format::rgba8;
    const auto wanted = ui::toolkit_colours()[4];
    for (int i = 0; i < 2; ++i)
        full->pixels.insert(full->pixels.end(), {wanted.r, wanted.g, wanted.b, 255});
    talk_page page("talk_full_colour", full);
    const auto g = screens::default_talk_geometry_for(page.m, 5).scene;
    const auto& frame = page.s.draw();
    const auto i = static_cast<std::size_t>((g.y + g.h / 2) * frame.width + g.x + g.w / 2);
    ASSERT_TRUE(frame.pal);
    EXPECT_EQ(frame.pal->colors[frame.pixels[i]], wanted);
}

TEST(default_pages_arrangement, a_talk_at_a_renamed_system_shows_the_picture_files_have_for_it) {
    const auto dir = flight_of_files("talk_renamed");
    const auto picture_at = [&](const std::string& name) {
        loaded run(dir);
        EXPECT_NE(run.game, nullptr);
        if (!run.game)
            return false;
        run.go_to(name);
        const auto page = run.game->meet(3, 2);
        const auto* talk = dynamic_cast<const screens::conversation_screen*>(page.get());
        EXPECT_NE(talk, nullptr);
        return talk && talk->scene_picture() != nullptr;
    };
    EXPECT_TRUE(picture_at("Haven"));
    const auto rename = [&](const std::string& now) {
        const auto file = dir / "clusters/1.json";
        std::ifstream in(file);
        std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
        in.close();
        const auto at = text.find("\"Haven\"");
        ASSERT_NE(at, std::string::npos);
        text.replace(at, 7, now);
        std::ofstream(file) << text;
    };
    rename("\"Far Reach\", \"id\": \"Haven\"");
    EXPECT_TRUE(picture_at("Far Reach"));
}

TEST(default_pages_arrangement, a_game_saved_before_a_system_had_an_id_finds_it_by_a_former_name) {
    const auto dir = pack_with_picture("former_name", "systems", "home.png");
    const auto file = dir / "clusters/1.json";
    std::ifstream in(file);
    const std::string first((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    in.close();
    const auto save = dir.string() + "_old.json";
    {
        loaded run(dir);
        ASSERT_NE(run.game, nullptr);
        run.go_to("Brine");
        ASSERT_TRUE(run.game->save_to(save));
    }
    // The file then got an id of a person's choosing, and later another name.
    const auto key_with = [&](const std::string& now) {
        auto text = first;
        const auto at = text.find("\"Brine\"");
        EXPECT_NE(at, std::string::npos);
        text.replace(at, 7, now);
        std::ofstream(file) << text;
        loaded run(dir);
        EXPECT_NE(run.game, nullptr);
        if (!run.game)
            return std::string();
        const auto read = run.game->load_from(save);
        EXPECT_TRUE(read) << (read ? "" : read.error().message);
        // (A game begun keeps the name.)
        for (const auto [system, info] : run.game->world().view<star_system_info>().each())
            if (info.name == "Brine")
                return info.key();
        return std::string("no Brine");
    };
    EXPECT_EQ(key_with("\"Brine\", \"id\": \"home\""), "home");
    EXPECT_EQ(key_with("\"Far Reach\", \"id\": \"home\", \"formerly\": [\"Brine\"]"), "home");
    EXPECT_EQ(key_with("\"home\", \"formerly\": [\"Old\", \"Brine\"]"), "home");
    // (A name the file never had is one the game gave it, and stays what it is found by.)
    EXPECT_EQ(key_with("\"Far Reach\", \"id\": \"home\", \"formerly\": [\"Old\"]"), "Brine");
    std::filesystem::remove(save);
}

TEST(default_pages_arrangement, the_talk_page_has_a_scroll_bar_only_for_replies_that_do_not_fit) {
    render::indexed_renderer measuring;
    {
        talk_page t("talk_arrows");
        ASSERT_NE(t.talk, nullptr);
        EXPECT_FALSE(t.talk->placed_replies(measuring, t.run.game->font()).bar.needed());
    }
    // In a small frame they do not fit: the bar is drawn, and a click on its lower arrow moves the
    // chosen reply on three, as the wheel does, and says none.
    talk_page t("talk_arrows_small", nullptr, {320, 180});
    ASSERT_NE(t.talk, nullptr);
    const auto replies = t.talk->placed_replies(measuring, t.run.game->font());
    ASSERT_TRUE(replies.bar.needed());
    std::vector<call> all;
    t.run.draw(*t.talk, &all);
    EXPECT_TRUE(rect_drawn(all, replies.bar.thumb()));
    const auto down = replies.bar.down();
    point_at(t.s, down.x + down.w / 2, down.y + down.h / 2);
    click(t.s);
    EXPECT_EQ(t.talk->runner().node(), 0);
    EXPECT_EQ(t.talk->chosen_reply(), 3);
}

TEST(default_pages_arrangement, the_system_page_tells_only_what_the_game_has) {
    // At the player's own people's place, in a game that does not mine and gives no name for them:
    // no line of whose it is, and none of deposits.
    loaded run(make_pack("system_tells",
                         head + "subsystems = [\"chart\", \"travel\", \"trade\"]\n" + hd_display));
    ASSERT_NE(run.game, nullptr);
    run.go_to("Alpha");
    const auto home = run.game->make_page_here();
    const auto here = run.draw(*home);
    EXPECT_FALSE(drawn(here, "Held by"));
    EXPECT_FALSE(drawn(here, "HUMAN"));
    EXPECT_FALSE(drawn(here, "Deposits"));
    EXPECT_TRUE(drawn(here, "Place:"));
    EXPECT_TRUE(drawn(here, "Home"));
    run.go_to("Brine");
    const auto theirs = run.game->make_page_here();
    EXPECT_TRUE(drawn(run.draw(*theirs), "Held by"));
    // With mining, the deposits are told; with a word for the player's people, whose it is.
    const auto dir = make_pack(
        "system_tells_all",
        head + "subsystems = [\"chart\", \"travel\", \"trade\", \"mining\"]\n" + hd_display);
    std::ofstream(dir / "content/screen_words.json")
        << R"({"system_page": {"player": "the Alphans"}})";
    loaded all(dir);
    ASSERT_NE(all.game, nullptr);
    all.go_to("Alpha");
    const auto page = all.game->make_page_here();
    const auto words = all.draw(*page);
    EXPECT_TRUE(drawn(words, "the Alphans"));
    EXPECT_TRUE(drawn(words, "Deposits"));
}

TEST(default_pages_arrangement, a_long_description_scrolls_and_the_keys_walk_it) {
    std::string cluster = cluster_of(2), many;
    for (int i = 0; i < 160; ++i)
        many += "salt" + std::to_string(i) + " ";
    const auto dir = make_pack("system_long", head + hd_display, cluster);
    std::ofstream(dir / "content/screen_words.json")
        << R"({"system_page": {"descriptions": ["", ")" + many + R"("]}})";
    loaded run(dir);
    ASSERT_NE(run.game, nullptr);
    run.go_to("System1");
    session s(run.game->font(), ui::default_bindings());
    s.screens().push(run.game->make_page_here());
    auto* view = dynamic_cast<screens::system_screen*>(s.screens().top());
    ASSERT_NE(view, nullptr);
    s.tick();
    EXPECT_TRUE(drawn(run.draw(*view), "salt0 "));
    EXPECT_FALSE(drawn(run.draw(*view), "salt159"));
    expect_laid_well(view->controls(), view->layout());
    const int action = view->chosen_action();
    s.tap("key:up");
    EXPECT_TRUE(view->controls()->focus().starts_with("facts/"));
    for (int i = 0; i < 200 && view->controls()->focus().starts_with("facts/"); ++i) {
        if (view->controls()->scrolled("facts") > 0 && drawn(run.draw(*view), "salt159"))
            break;
        s.tap("key:down");
    }
    const auto words = run.draw(*view);
    EXPECT_TRUE(std::ranges::any_of(
        words, [](const call& c) { return c.text.find("salt159") != std::string::npos; }));
    for (int i = 0; i < 200 && view->controls()->focus().starts_with("facts/"); ++i)
        s.tap("key:down");
    EXPECT_EQ(view->controls()->focus(), "menu/menu:0");
    EXPECT_EQ(view->chosen_action(), action);
}

namespace {

/// A talk whose first node says words that run to several pages and offers eight replies (six on
/// the left, two on the right), one of them greyed by nothing (all can be taken), and a reply.
std::shared_ptr<const formats::dialog_bin> long_talk_bin() {
    std::string prose;
    for (int i = 0; i < 40; ++i)
        prose += "THE SALT ROAD RUNS LONG AND THE TIDES ARE HIGH " + std::to_string(i) + ". ";
    const std::vector<std::string> texts{prose,  "ONE", "TWO",   "THREE", "FOUR",
                                         "FIVE", "SIX", "SEVEN", "EIGHT", "BACK AGAIN"};
    std::string pool;
    std::vector<int> at;
    for (const auto& t : texts) {
        at.push_back(static_cast<int>(pool.size()));
        pool += t;
        pool.push_back('\0');
    }
    std::vector<std::uint8_t> f;
    const auto put = [&](int v) {
        f.push_back(static_cast<std::uint8_t>(v)), f.push_back(static_cast<std::uint8_t>(v >> 8));
    };
    put(2);
    const auto node = [&](std::vector<int> left, std::vector<int> right, int words) {
        const int lc = static_cast<int>(left.size()), rc = static_cast<int>(right.size());
        left.resize(6, 0xFFFF), right.resize(2, 0xFFFF);
        for (const int w : left)
            put(w);
        for (const int w : right)
            put(w);
        put(words), put(lc), put(rc);
    };
    node({at[1], at[2], at[3], at[4], at[5], at[6]}, {at[7], at[8]}, at[0]);
    node({}, {at[7]}, at[9]);
    put(static_cast<int>(pool.size() - 1));
    f.insert(f.end(), pool.begin(), pool.end());
    auto bin = formats::parse_dialog_bin(f);
    EXPECT_TRUE(bin);
    return std::make_shared<const formats::dialog_bin>(*bin);
}

std::shared_ptr<const dialog::conversation> long_talk_conversation() {
    auto c = dialog::parse_conversation(nlohmann::json::parse(R"({
      "bin": "x.bin", "start": [ { "state": "menu" } ],
      "states": {
        "menu": { "node": 0, "remember": true, "choices": [ { "target": "reply" }, { "target": "reply" },
                  { "target": "reply" }, { "target": "reply" }, { "target": "reply" }, { "target": "reply" },
                  { "target": "reply" }, { "target": "$end" } ] },
        "reply": { "node": 1, "choices": [ { "target": "$previous" } ] } } })"));
    EXPECT_TRUE(c);
    return std::make_shared<const dialog::conversation>(*c);
}

/// FNV-1a over what `page` draws on a page of its own space: the size, the pixels, the colours.
std::uint64_t picture_hash(loaded& run, ui::screen& page) {
    recording_renderer r;
    input::bindings b = ui::default_bindings();
    input::input_state in(b);
    ui::theme theme;
    ui::screen_context ctx{r, in, run.game->font(), theme, 9};
    ctx.layout = page.layout();
    ui::install_ui_palette(r); // (as a session does as it begins)
    r.begin_frame(ctx.layout);
    page.draw(ctx);
    const auto f = r.snapshot();
    std::uint64_t h = 1469598103934665603ull;
    const auto add = [&](std::uint64_t v) { h = (h ^ v) * 1099511628211ull; };
    add(static_cast<std::uint64_t>(f.width)), add(static_cast<std::uint64_t>(f.height));
    for (const auto p : f.pixels)
        add(p);
    if (f.pal)
        for (const auto& c : f.pal->colors)
            add(c.r), add(c.g), add(c.b);
    return h;
}

} // namespace

// The plain talk page is pinned by the hashes of its pictures at every step of a scripted talk, in
// a wide frame and two small ones: the first node, the keys moving down the replies past the last
// row shown (the list scrolls), the pages of words turned, the pointer over the third reply shown,
// the wheel, a click on the scroll bar's arrow, a reply said and the talk back. (Pinned as the
// replies became a menu as wide as its words in the look of the interface's controls.)
TEST(default_pages_arrangement, the_talk_page_draws_the_pinned_pictures_at_every_step_of_a_talk) {
    std::vector<std::uint64_t> hashes;
    for (const auto& frame : {std::pair{1920, 1080}, std::pair{320, 180}, std::pair{800, 600}}) {
        loaded run(make_pack("talk_pinned_" + std::to_string(frame.first), head + hd_display));
        ASSERT_NE(run.game, nullptr);
        session s(run.game->font(), ui::default_bindings());
        std::map<std::string, std::int64_t> vars;
        auto made = std::make_unique<screens::conversation_screen>(
            long_talk_conversation(), long_talk_bin(), vars, "TESTER", nullptr);
        const auto m =
            screens::default_metrics_for({frame.first, frame.second, true}, run.game->font());
        made->set_page_metrics(m);
        auto* talk = made.get();
        s.screens().push(std::move(made));
        s.tick();
        const auto keep = [&] { hashes.push_back(picture_hash(run, *talk)); };
        const auto key = [&](const char* code) {
            s.tap(code);
            s.tick();
            keep();
        };
        keep();
        for (int i = 0; i < 7; ++i)
            key("key:down");
        key("key:right");
        key("key:right");
        key("key:left");
        render::indexed_renderer measuring;
        const auto replies = talk->placed_replies(measuring, run.game->font());
        const auto band = replies.band(std::min(2, static_cast<int>(replies.bands.size()) - 1));
        point_at(s, band.x + band.w / 2, band.y + band.h / 2);
        keep();
        notch(s, "mouse:wheel_up");
        keep();
        notch(s, "mouse:wheel_down");
        keep();
        const auto up = replies.bar.up(); // (nowhere where they all fit)
        point_at(s, up.x + up.w / 2, up.y + up.h / 2);
        click(s);
        keep();
        key("key:up");
        talk->pick(0); // (the first reply, wherever the cursor is)
        s.tick();
        keep();
        ASSERT_EQ(talk->runner().node(), 1);
        key("key:return");
        EXPECT_EQ(talk->runner().node(), 0);
    }
    std::uint64_t all = 1469598103934665603ull;
    std::string said;
    for (const auto h : hashes) {
        all = (all ^ h) * 1099511628211ull;
        said += std::to_string(h) + " ";
    }
    EXPECT_EQ(hashes.size(), 3u * 18u);
    EXPECT_EQ(all, 16667179084984939331ull) << said;
}

// ------------------------------------------------------------------ the journey on the default chart

namespace {

/// The number after `words` in the text drawn by a page (-1: the words are not on it).
int number_after(const std::vector<call>& words, std::string_view start) {
    for (const auto& c : words)
        if (c.text.starts_with(start))
            return std::stoi(c.text.substr(start.size()));
    return -1;
}

const call* line_starting(const std::vector<call>& words, std::string_view start) {
    for (const auto& c : words)
        if (c.text.starts_with(start))
            return &c;
    return nullptr;
}

void put_fuel(loaded& run, int fuel) {
    for (const auto e : run.game->world().view<trade::ship_cargo>())
        run.game->world().get<trade::ship_cargo>(e).fuel = fuel;
}

} // namespace

TEST(default_pages, the_default_chart_tells_the_fuel_the_journey_needs_and_the_fuel_aboard) {
    loaded run(make_pack("fuel_chart", head + hd_display, cluster_of(6)));
    ASSERT_NE(run.game, nullptr);
    run.go_to("System0");
    session s(run.game->font(), ui::default_bindings());
    auto made = run.game->make_chart();
    auto* chart = dynamic_cast<screens::starmap_screen*>(made.get());
    ASSERT_NE(chart, nullptr);
    s.screens().push(std::move(made));
    // A new game's ship starts a little way off its home system (which the cursor is on), so
    // even that is a journey with a cost.
    auto words = run.draw(*chart);
    EXPECT_GT(number_after(words, "FUEL TO CROSS: "), 0);
    EXPECT_GT(number_after(words, "DISTANCE: "), 0);
    s.tap("key:down");
    words = run.draw(*chart);
    const int tank = run.game->data().numbers.tank;
    EXPECT_EQ(number_after(words, "FUEL ABOARD: "), tank);
    const int needed = number_after(words, "FUEL TO CROSS: ");
    EXPECT_GT(needed, 0);
    EXPECT_GT(number_after(words, "DISTANCE: "), 0);
    // They stand in the page, beside the list and one under another.
    const auto* required = line_starting(words, "FUEL TO CROSS: ");
    const auto* aboard = line_starting(words, "FUEL ABOARD: ");
    const auto* distance = line_starting(words, "DISTANCE: ");
    ASSERT_TRUE(required && aboard && distance);
    EXPECT_EQ(required->x, aboard->x);
    EXPECT_EQ(required->x, distance->x);
    EXPECT_LT(required->y, aboard->y);
    EXPECT_LT(aboard->y, distance->y);
    for (const auto* line : {required, aboard, distance})
        EXPECT_TRUE(inside(chart->layout(), line->x, line->y, 1, run.game->font().rows_in_units()));
    // The numbers follow the system chosen.
    s.tap("key:down");
    const int next = number_after(run.draw(*chart), "FUEL TO CROSS: ");
    EXPECT_GT(next, 0);
}

TEST(default_pages, a_journey_the_ship_cannot_pay_for_is_warned_of_where_the_travel_refuses_it) {
    loaded run(make_pack("fuel_warning", head + hd_display, cluster_of(6)));
    ASSERT_NE(run.game, nullptr);
    run.go_to("System0");
    session s(run.game->font(), ui::default_bindings());
    auto made = run.game->make_chart();
    auto* chart = dynamic_cast<screens::starmap_screen*>(made.get());
    ASSERT_NE(chart, nullptr);
    s.screens().push(std::move(made));
    s.tap("key:down");
    const ui::theme toolkit;
    const int needed = number_after(run.draw(*chart), "FUEL TO CROSS: ");
    ASSERT_GT(needed, 1);
    // One short: the line is in the warning colour (the fuel aboard is not), and travelling is
    // refused (the help line says so in place of the keys).
    put_fuel(run, needed - 1);
    auto words = run.draw(*chart);
    EXPECT_EQ(line_starting(words, "FUEL TO CROSS: ")->colour, toolkit.warning);
    EXPECT_EQ(line_starting(words, "FUEL ABOARD: ")->colour, toolkit.text);
    EXPECT_EQ(number_after(words, "FUEL ABOARD: "), needed - 1);
    EXPECT_EQ(number_after(words, "FUEL TO CROSS: "), needed);
    // Enough: the line is as the others.
    put_fuel(run, needed);
    words = run.draw(*chart);
    EXPECT_EQ(line_starting(words, "FUEL TO CROSS: ")->colour, toolkit.text);
}

TEST(default_pages, the_games_own_chart_words_stand_before_the_numbers_of_the_default_chart) {
    const auto dir = make_pack("fuel_words", head + hd_display, cluster_of(6));
    fs::create_directories(dir / "content");
    std::ofstream(dir / "content/screen_words.json")
        << R"({"chart": {"labels": ["Burn: ", "Tank: ", "?", "...", "Reach: "]}})";
    loaded run(dir);
    ASSERT_NE(run.game, nullptr);
    run.go_to("System0");
    session s(run.game->font(), ui::default_bindings());
    auto made = run.game->make_chart();
    auto* chart = dynamic_cast<screens::starmap_screen*>(made.get());
    ASSERT_NE(chart, nullptr);
    s.screens().push(std::move(made));
    s.tap("key:down");
    const auto words = run.draw(*chart);
    EXPECT_GT(number_after(words, "Burn: "), 0);
    EXPECT_GT(number_after(words, "Tank: "), 0);
    EXPECT_GT(number_after(words, "Reach: "), 0);
    EXPECT_EQ(line_starting(words, "FUEL TO CROSS: "), nullptr);
}

TEST(default_pages, the_default_system_page_tells_the_fuel_aboard_and_a_game_that_cannot_travel_does_not) {
    const auto told = [](const std::vector<call>& words, int fuel) {
        return std::ranges::any_of(words,
                                   [&](const call& c) { return c.text == std::to_string(fuel); });
    };
    {
        loaded run(make_pack("fuel_page", head + hd_display));
        ASSERT_NE(run.game, nullptr);
        run.go_to("Brine");
        auto page = run.game->make_page_here();
        auto* view = dynamic_cast<screens::system_screen*>(page.get());
        ASSERT_NE(view, nullptr);
        EXPECT_TRUE(drawn(run.draw(*view), "Fuel aboard:"));
        EXPECT_TRUE(told(run.draw(*view), run.game->data().numbers.tank));
        put_fuel(run, 17);
        EXPECT_TRUE(told(run.draw(*view), 17));
    }
    {
        // (A game with no travel burns no fuel and says nothing of it.)
        loaded run(make_pack("fuel_none", head + "subsystems = [\"chart\"]\n" + hd_display));
        ASSERT_NE(run.game, nullptr);
        run.go_to("Brine");
        auto page = run.game->make_page_here();
        auto* view = dynamic_cast<screens::system_screen*>(page.get());
        ASSERT_NE(view, nullptr);
        EXPECT_EQ(line_starting(run.draw(*view), "Fuel aboard:"), nullptr);
    }
}

TEST(default_pages, a_layout_the_pack_gives_for_the_system_page_places_the_fuel_only_if_it_says) {
    const auto place = [](const std::string& json) {
        return supply::read_system_view_layout(json, "layouts/system_view.json");
    };
    const auto without = place("{}");
    ASSERT_TRUE(without) << without.error().message;
    EXPECT_FALSE(without->fuel);
    const auto with = place(R"({"fuel": {"x": 20, "y": 90}})");
    ASSERT_TRUE(with) << with.error().message;
    ASSERT_TRUE(with->fuel);
    EXPECT_EQ(with->fuel->x, 20);
    EXPECT_EQ(with->fuel->y, 90);
    for (const auto& [text, why] : std::vector<std::pair<std::string, std::string>>{
             {R"({"fuel": {"x": 20, "z": 1}})", "'fuel'"},
             {R"({"fuel": {"x": 4000, "y": 1}})", "'fuel'"}}) {
        const auto bad = place(text);
        ASSERT_FALSE(bad) << text;
        EXPECT_NE(bad.error().message.find(why), std::string::npos) << bad.error().message;
    }
}

TEST(example_pack_chart, the_small_trade_plain_chart_tells_the_journey_with_the_packs_own_words) {
    // (The example's chart is a map now; its plain list is the layout's `plain` section, which a
    // layout with no `map` is drawn from.)
    const auto dir = test_files::temp_root() / "default_pages_small_trade";
    fs::remove_all(dir);
    fs::copy(fs::path(STARSPEED_SOURCE_DIR) / "packs/examples/small-trade", dir,
             fs::copy_options::recursive);
    {
        const auto path = dir / "layouts/chart.json";
        std::ifstream in(path);
        auto layout = nlohmann::json::parse(in);
        in.close();
        layout.erase("map");
        std::ofstream(path) << layout.dump(2);
    }
    loaded run(dir);
    ASSERT_NE(run.game, nullptr);
    run.go_to("Lantern");
    session s(run.game->font(), ui::default_bindings());
    auto made = run.game->make_chart();
    auto* chart = dynamic_cast<screens::starmap_screen*>(made.get());
    ASSERT_NE(chart, nullptr);
    s.screens().push(std::move(made));
    s.tap("key:down");
    const auto words = run.draw(*chart);
    const auto* required = line_starting(words, "Fuel to cross: ");
    ASSERT_NE(required, nullptr);
    EXPECT_GT(number_after(words, "Fuel to cross: "), 0);
    EXPECT_GT(number_after(words, "Fuel aboard: "), 0);
    EXPECT_GT(number_after(words, "Distance: "), 0);
    // The line is warned of exactly where the journey is refused: one unit short, the colour is
    // the warning's and the help line says the pack's refusal; with enough, neither.
    const int needed = number_after(words, "Fuel to cross: ");
    const ui::theme toolkit;
    put_fuel(run, needed - 1);
    EXPECT_EQ(line_starting(run.draw(*chart), "Fuel to cross: ")->colour, toolkit.warning);
    s.tap("key:return");
    ASSERT_EQ(s.screens().top(), chart);
    EXPECT_TRUE(drawn(run.draw(*chart), "Not enough fuel to cross."));
    put_fuel(run, needed);
    EXPECT_EQ(line_starting(run.draw(*chart), "Fuel to cross: ")->colour, toolkit.text);
}

// ---- One page: every kind of item under its heading ----------------------------------------------

namespace {

/// What a pack of several kinds of items is made of: the list of items (families ship, parts, cargo
/// and stores, in that order), the sedge's prices, what the ship starts with, and any more files.
struct kinds_spec {
    std::string items = R"({"items": [
        {"id": "fuel", "family": "ship", "kind": "tank", "name": "Fuel"},
        {"id": "plate", "family": "parts", "kind": "fitted", "name": "Hull plate"},
        {"id": "coin", "family": "parts", "kind": "fitted", "name": "Coin", "currency": true},
        {"id": "salt", "family": "cargo", "kind": "carried", "name": "Salt"},
        {"id": "kelp", "family": "cargo", "kind": "carried", "name": "Kelp"},
        {"id": "ink", "family": "stores", "kind": "carried", "name": "Ink"}]})";
    std::string prices = R"({"species": {
        "sedge": {"sells": {"fuel": 2, "plate": 5, "salt": 4, "ink": 3},
                  "buys": {"kelp": 7, "plate": 2, "coin": 1, "salt": 3, "ink": 1}},
        "thorn": {"sells": {"kelp": 3}, "buys": {"salt": 9}}}})";
    std::string goods = R"({"plate": 2, "coin": 4, "salt": 3, "ink": 1})";
    std::string toml = head + hd_display;
    std::map<std::string, std::string> files; ///< more files of the pack, by path
};

fs::path kinds_pack(const std::string& name, const kinds_spec& spec = {}) {
    const auto dir = make_pack(name, spec.toml);
    std::ofstream(dir / "rules/items.json") << spec.items;
    std::ofstream(dir / "prices.json") << spec.prices;
    std::ofstream(dir / "content/starting_goods.json") << spec.goods;
    for (const auto& [path, text] : spec.files) {
        fs::create_directories((dir / path).parent_path());
        std::ofstream(dir / path) << text;
    }
    return dir;
}

/// The trade page of "Brine" (the sedge) in a pack of several kinds of items, 1920 by 1080.
struct kinds_run {
    loaded run;
    session s;
    screens::trade_screen* table = nullptr;
    explicit kinds_run(const fs::path& dir)
        : run(dir), s(run.game->font(), ui::default_bindings()) {
        run.go_to("Brine");
        s.screens().push(run.game->make_page_here());
        s.tap("key:return"); // (the first line is trading)
        table = dynamic_cast<screens::trade_screen*>(s.screens().top());
        s.tick();
    }
    std::string focus() const { return table->controls()->focus(); }
    /// The line of `id` in the list of the ship's goods, or (`theirs`) of what they sell.
    std::string line(bool theirs, const std::string& id) const {
        const std::string list = theirs ? "theirs" : "yours";
        return list + "/" + list + ":" + std::to_string(item(id));
    }
    void press(std::string_view id) {
        const auto [x, y] = middle_of(area_of(table->controls(), id));
        point_at(s, x, y);
        EXPECT_EQ(focus(), id);
        click(s);
    }
    int count_of(const std::string& id) const {
        const auto& items = table->session().committed().items();
        return table->session().committed().count(items.find(id));
    }
    int item(const std::string& id) const {
        return table->session().committed().items().find(id);
    }
    /// The words and items of a list's lines, as `HEADING` or `id`.
    std::vector<std::string> shown(bool right) const {
        std::vector<std::string> out;
        const auto& items = table->session().committed().items();
        for (const auto& l : table->lines(right))
            out.push_back(l.item < 0 ? l.words : items.at(l.item).id);
        return out;
    }
};

using strings = std::vector<std::string>;

int times_drawn(const std::vector<call>& words, std::string_view text) {
    return static_cast<int>(std::ranges::count_if(words, [&](const call& c) { return c.text == text; }));
}

} // namespace

TEST(default_trade_page, is_one_page_with_every_kind_of_item_under_its_heading) {
    kinds_run t(kinds_pack("kinds_one_page"));
    ASSERT_NE(t.table, nullptr);
    // What the ship holds and they buy, then what they sell, by family in the order of the list of
    // items (ship, parts, cargo, stores); a family with nothing in a list has no heading there.
    EXPECT_EQ(t.shown(false),
              (strings{"Parts", "plate", "coin", "Cargo", "salt", "Stores", "ink"}));
    EXPECT_EQ(t.shown(true),
              (strings{"Ship", "fuel", "Parts", "plate", "Cargo", "salt", "Stores", "ink"}));
    const auto words = t.run.draw(*t.table);
    EXPECT_EQ(times_drawn(words, "Ship"), 1);
    EXPECT_EQ(times_drawn(words, "Parts"), 2);
    EXPECT_EQ(times_drawn(words, "Cargo"), 2);
    EXPECT_EQ(times_drawn(words, "Stores"), 2);
    for (const char* name : {"Hull plate", "Coin", "Salt", "Ink", "Fuel"})
        EXPECT_TRUE(std::ranges::any_of(words, [&](const call& c) { return c.text == name; })) << name;
    // The headings are drawn in their own colour, apart from the rows' text.
    const auto heading =
        std::ranges::find_if(words, [](const call& c) { return c.text == "Parts"; });
    const auto name = std::ranges::find_if(words, [](const call& c) { return c.text == "Salt"; });
    EXPECT_NE(heading->colour, name->colour);
    // The page opens on the first heading's rows: the player's list, its heading in the first row and
    // the cursor on the first item under it.
    EXPECT_EQ(t.table->controls()->scrolled("yours"), 0);
    EXPECT_EQ(t.focus(), t.line(false, "plate"));
    // There is no button to another page of goods: the deal, the clear and the way out.
    EXPECT_EQ(t.table->button_words(), (strings{"Deal", "Clear", "Leave"}));
    for (const char* other : {"RESOURCES", "COMPONENTS", "OTHER", "OTHER GOODS"})
        EXPECT_FALSE(drawn(words, other)) << other;
    expect_laid_well(t.table->controls(), t.table->layout());
}

TEST(default_trade_page, opens_on_the_list_that_has_rows_when_the_ship_holds_nothing_they_buy) {
    kinds_spec spec;
    spec.goods = "{}";
    kinds_run t(kinds_pack("kinds_empty_left", spec));
    ASSERT_NE(t.table, nullptr);
    EXPECT_TRUE(t.shown(false).empty());
    // (It opens on what they sell, at its first heading's rows: never on an empty table.)
    EXPECT_EQ(t.focus(), t.line(true, "fuel"));
    const auto words = t.run.draw(*t.table);
    EXPECT_TRUE(drawn(words, "Nothing"));
    t.s.tap("key:return");
    EXPECT_EQ(t.table->session().requested(trade::category::components).size() +
                  t.table->session().requested(trade::category::resources).size(),
              0u) << "the fuel is not on offer while the tank is full";
    t.s.tap("key:down");
    t.s.tap("key:return");
    EXPECT_EQ(t.table->session().requested(trade::category::components).size(), 1u) << "the plate";
}

TEST(default_trade_page, headings_are_not_selectable_and_the_keys_skip_them) {
    kinds_run t(kinds_pack("kinds_skip"));
    ASSERT_NE(t.table, nullptr);
    // The player's list: Parts, plate, coin, Cargo, salt, Stores, ink.
    EXPECT_EQ(t.focus(), t.line(false, "plate"));
    for (const char* next : {"coin", "salt", "ink"}) {
        t.s.tap("key:down");
        EXPECT_EQ(t.focus(), t.line(false, next));
    }
    for (const char* next : {"salt", "coin", "plate"}) {
        t.s.tap("key:up");
        EXPECT_EQ(t.focus(), t.line(false, next));
    }
    // The pointer: over a heading nothing is marked and a click does nothing (it does not offer
    // what has the focus); over an item it has the focus, and a click offers it.
    const auto salt = area_of(t.table->controls(), t.line(false, "salt"));
    point_at(t.s, salt.x + salt.w / 2, salt.y - salt.h / 2);
    EXPECT_EQ(t.focus(), t.line(false, "plate"));
    click(t.s);
    EXPECT_TRUE(t.table->session().offered(trade::category::components).empty());
    EXPECT_TRUE(t.table->session().offered(trade::category::resources).empty());
    t.press(t.line(false, "salt"));
    EXPECT_EQ(t.table->session().offered(trade::category::resources).size(), 1u);
}

TEST(default_trade_page, the_keys_go_from_a_list_over_the_table_to_the_other_and_back) {
    kinds_run t(kinds_pack("kinds_across"));
    ASSERT_NE(t.table, nullptr);
    // With nothing on the table, Right and Left go straight from one list to the other.
    t.s.tap("key:right");
    EXPECT_EQ(t.focus(), t.line(true, "fuel"));
    t.s.tap("key:down");
    t.s.tap("key:left");
    EXPECT_EQ(t.focus(), t.line(false, "plate"));
    t.s.tap("key:right");
    EXPECT_EQ(t.focus(), t.line(true, "plate")) << "each list keeps its place";
    t.s.tap("key:left");
    // With goods on it, they stop at each of them on the way.
    t.s.tap("key:return");
    t.s.tap("key:down");
    t.s.tap("key:return");
    t.s.tap("key:right");
    EXPECT_EQ(t.focus(), "give:1");
    t.s.tap("key:right");
    EXPECT_EQ(t.focus(), "give:2");
    t.s.tap("key:right");
    EXPECT_EQ(t.focus(), t.line(true, "plate"));
    t.s.tap("key:return");
    t.s.tap("key:left");
    EXPECT_EQ(t.focus(), "take:1");
    t.s.tap("key:up");
    EXPECT_EQ(t.focus(), "give:1");
    // Return on one takes it back, and the focus goes to the next on that side.
    t.s.tap("key:return");
    EXPECT_EQ(t.focus(), "give:2");
    EXPECT_EQ(t.table->session().offered(trade::category::components), std::vector<int>{2});
}

TEST(default_trade_page, a_deal_of_an_item_of_a_later_kind_works_from_the_one_page) {
    kinds_run t(kinds_pack("kinds_deal"));
    ASSERT_NE(t.table, nullptr);
    const int salt = t.item("salt"), ink = t.item("ink");
    ASSERT_GE(salt, 0);
    ASSERT_GE(ink, 0);
    // Offer the salt (cargo, the third kind), ask for the ink (stores, the fourth): worth 3 each.
    t.s.tap("key:down");
    t.s.tap("key:down");
    t.s.tap("key:return");
    EXPECT_EQ(t.table->session().offered(trade::category::resources), std::vector<int>{salt});
    t.s.tap("key:right"); // (to it, on the table)
    t.s.tap("key:right");
    t.s.tap("key:down");
    t.s.tap("key:down");
    t.s.tap("key:down");
    t.s.tap("key:return");
    EXPECT_EQ(t.table->session().requested(trade::category::resources), std::vector<int>{ink});
    EXPECT_TRUE(t.table->session().acceptable(trade::category::components));
    // Down to the buttons; the first is the deal.
    t.s.tap("key:down");
    ASSERT_EQ(t.focus(), "deal");
    t.s.tap("key:return");
    EXPECT_EQ(t.table->said(), "The deal is done.");
    EXPECT_EQ(t.count_of("salt"), 2);
    EXPECT_EQ(t.count_of("ink"), 2);
    EXPECT_TRUE(t.table->session().offered(trade::category::resources).empty());
    EXPECT_TRUE(t.table->session().requested(trade::category::resources).empty());
}

TEST(default_trade_page, the_table_holds_items_of_any_kind_and_one_deal_settles_them_all) {
    kinds_run t(kinds_pack("kinds_mixed"));
    ASSERT_NE(t.table, nullptr);
    // Two hull plates (a part, the second kind) are offered for the ink (stores, the fourth): 2 x 2 is
    // worth more than 3.
    t.s.tap("key:return");
    t.s.tap("key:return");
    EXPECT_EQ(t.table->session().offered(trade::category::components).size(), 2u);
    t.s.tap("key:right"); // (to them, on the table)
    t.s.tap("key:right");
    for (int i = 0; i < 3; ++i)
        t.s.tap("key:down"); // (fuel to plate, salt and ink)
    t.s.tap("key:return");
    EXPECT_EQ(t.table->session().requested(trade::category::resources).size(), 1u);
    t.s.tap("key:down"); // (to the buttons)
    t.s.tap("key:return");
    EXPECT_EQ(t.count_of("plate"), 0);
    EXPECT_EQ(t.count_of("ink"), 2);
    // The plates are gone from the player's list, and so is the heading of a family with nothing left
    // to offer: parts still has the coin.
    EXPECT_EQ(t.shown(false), (strings{"Parts", "coin", "Cargo", "salt", "Stores", "ink"}));
}

TEST(default_trade_page, scrolling_a_long_list_shows_the_later_headings_and_back_the_first) {
    kinds_spec spec;
    // Four families of fifteen items each, all on sale.
    std::string sells;
    std::vector<std::string> listed;
    for (const char* family : {"alpha", "beta", "gamma", "delta"})
        for (int i = 1; i <= 15; ++i) {
            std::string id = std::string(1, family[0]) + (i < 10 ? "0" : "") + std::to_string(i);
            if (family[0] == 'a' && i <= 2)
                id = i == 1 ? "salt" : "kelp"; // (the pack's talk prices name these)
            listed.push_back(std::string(R"({"id": ")") + id + R"(", "family": ")" + family +
                             R"(", "kind": "carried", "name": "Item )" + id + R"("})");
            sells += (sells.empty() ? "" : ", ") + std::string("\"") + id + "\": 1";
        }
    std::string items = R"({"items": [)";
    for (std::size_t i = 0; i < listed.size(); ++i)
        items += (i ? ", " : "") + listed[i];
    spec.items = items + "]}";
    spec.prices = R"({"species": {"sedge": {"sells": {)" + sells + R"(}, "buys": {}}, "thorn": {"sells": {}, "buys": {"salt": 9}}}})";
    spec.goods = "{}";
    kinds_run t(kinds_pack("kinds_scroll", spec));
    ASSERT_NE(t.table, nullptr);
    const auto lines = t.table->lines(true);
    ASSERT_EQ(lines.size(), 64u);
    // First shown: the first heading and the items under it; the last heading is not on the page.
    auto words = t.run.draw(*t.table);
    EXPECT_EQ(times_drawn(words, "Alpha"), 1);
    EXPECT_EQ(times_drawn(words, "Delta"), 0);
    const auto* list = t.table->controls();
    const auto steps = [&](const char* key, int n) {
        for (int i = 0; i < n; ++i) {
            t.s.tap(key);
            const auto* at = list->find(list->focus());
            ASSERT_NE(at, nullptr);
            ASSERT_TRUE(at->shown) << at->id;
        }
    };
    // Down to the first item of the third family: the heading above it is in view with it, and the
    // first heading has left.
    steps("key:down", 30);
    EXPECT_EQ(t.focus(), t.line(true, "g01"));
    words = t.run.draw(*t.table);
    EXPECT_EQ(times_drawn(words, "Gamma"), 1);
    EXPECT_EQ(times_drawn(words, "Alpha"), 0);
    // Down through every entry to the last, then on to the buttons, and back to where it was.
    steps("key:down", 29);
    EXPECT_EQ(t.focus(), t.line(true, "d15"));
    EXPECT_EQ(times_drawn(t.run.draw(*t.table), "Item d15"), 1);
    t.s.tap("key:down");
    EXPECT_EQ(t.focus(), "deal");
    t.s.tap("key:up");
    EXPECT_EQ(t.focus(), t.line(true, "d15"));
    // On the way back the first heading is shown again above the first item.
    steps("key:up", 59);
    EXPECT_EQ(t.focus(), t.line(true, "salt"));
    EXPECT_EQ(list->scrolled("theirs"), 0);
    EXPECT_EQ(times_drawn(t.run.draw(*t.table), "Alpha"), 1);
    // The wheel scrolls it under the pointer, and asks for nothing.
    const auto [x, y] = middle_of(area_of(list, t.line(true, "salt")));
    point_at(t.s, x, y);
    notch(t.s, "mouse:wheel_down");
    EXPECT_GT(list->scrolled("theirs"), 0);
    EXPECT_TRUE(t.table->session().requested(trade::category::components).empty());
}

TEST(default_trade_page, the_originals_style_pages_of_a_pack_with_its_own_layout_keep_their_other_button) {
    // The page a pack lays out itself (here the example's) is not the default page: it has its two pages
    // and the button to the other, and none of the new keys.
    EXPECT_EQ(screens::trade_page::button_actions(false, true, true),
              (std::vector<screens::trade_page::button_action>{
                  screens::trade_page::button_action::deal, screens::trade_page::button_action::clear,
                  screens::trade_page::button_action::other_table,
                  screens::trade_page::button_action::engine_room, screens::trade_page::button_action::values,
                  screens::trade_page::button_action::leave}));
    EXPECT_TRUE(supply::original_trade_layout().extra_buttons.empty());
}

// ---- Buttons a pack adds to the trade page ---------------------------------------------------

namespace {

kinds_spec with_buttons(const std::string& buttons, const std::string& subsystems = {}) {
    kinds_spec spec;
    spec.files["layouts/trade_buttons.json"] = buttons;
    if (!subsystems.empty())
        spec.toml = head + subsystems + hd_display;
    return spec;
}

const std::string two_buttons =
    R"({"extra_buttons": [{"label": "CHART", "target": "chart"},
                          {"label": "RAISE", "target": {"action": "raise_prices"}}]})";

} // namespace

TEST(default_trade_page, a_packs_extra_buttons_follow_the_deal_and_the_clear_and_the_keys_reach_them) {
    kinds_run t(kinds_pack("extras_keys", with_buttons(two_buttons)));
    ASSERT_NE(t.table, nullptr);
    EXPECT_EQ(t.table->button_words(), (strings{"Deal", "Clear", "CHART", "RAISE", "Leave"}));
    const auto words = t.run.draw(*t.table);
    EXPECT_TRUE(drawn(words, "CHART"));
    EXPECT_TRUE(drawn(words, "RAISE"));
    // They are in the row of buttons, inside the page, clear of each other and of the lists.
    expect_laid_well(t.table->controls(), t.table->layout());
    // Down from the last entry of the list reaches the buttons; Right goes along them, one at a
    // time.
    for (int i = 0; i < 4; ++i)
        t.s.tap("key:down");
    EXPECT_EQ(t.focus(), "deal");
    for (const char* want : {"clear", "extra:0", "extra:1", "leave"}) {
        t.s.tap("key:right");
        EXPECT_EQ(t.focus(), want);
    }
    t.s.tap("key:left");
    EXPECT_EQ(t.focus(), "extra:1");
}

TEST(default_trade_page, a_button_that_names_a_page_opens_it_over_the_trade_page_and_back_comes_here) {
    kinds_run t(kinds_pack("extras_page", with_buttons(two_buttons)));
    ASSERT_NE(t.table, nullptr);
    for (int i = 0; i < 4; ++i)
        t.s.tap("key:down");
    t.s.tap("key:right");
    t.s.tap("key:right");
    EXPECT_EQ(t.focus(), "extra:0");
    t.s.tap("key:return");
    EXPECT_EQ(std::string(t.s.screens().top()->name()), "chart");
    t.s.tap("key:escape");
    EXPECT_EQ(t.s.screens().top(), t.table) << "leaving the chart comes back to the trade page";
}

TEST(default_trade_page, a_button_that_names_an_action_tells_the_scripts_and_the_pointer_reaches_it) {
    kinds_run t(kinds_pack("extras_action", with_buttons(two_buttons)));
    ASSERT_NE(t.table, nullptr);
    std::vector<std::pair<int, std::string>> heard;
    t.run.host->events().subscribe<hooks::trade_button>(
        [&](hooks::trade_button& e) { heard.emplace_back(e.species, e.action); });
    // By the pointer: point at the fourth button (lit), click it.
    const auto [x, y] = middle_of(area_of(t.table->controls(), "extra:1"));
    point_at(t.s, x, y);
    EXPECT_EQ(t.focus(), "extra:1");
    EXPECT_TRUE(heard.empty()) << "pointing alone presses nothing";
    click(t.s);
    ASSERT_EQ(heard.size(), 1u);
    EXPECT_EQ(heard[0].first, 2) << "the sedge, the species the page trades with";
    EXPECT_EQ(heard[0].second, "raise_prices");
    EXPECT_EQ(t.s.screens().top(), t.table);
    // By the keys: Return on the marked button.
    t.s.tap("key:return");
    EXPECT_EQ(heard.size(), 2u);
    // The deal and the clear do not tell anyone.
    t.press("deal");
    t.press("clear");
    EXPECT_EQ(heard.size(), 2u);
}

namespace {

/// Sets the tank of the ship's cargo (whatever a page or a script does to it).
void set_tank(kinds_run& t, int fuel) {
    for (const auto e : t.run.game->world().view<trade::ship_cargo>())
        t.run.game->world().get<trade::ship_cargo>(e).fuel = fuel;
}
int tank_of(kinds_run& t) {
    int fuel = -1;
    for (const auto e : t.run.game->world().view<trade::ship_cargo>())
        fuel = t.run.game->world().get<trade::ship_cargo>(e).fuel;
    return fuel;
}

/// Offers the four coins for the salt (by the pointer) and presses the deal: the next deal after a page or
/// an action. The coins are gone from the ship when it is done.
bool deal_coins_for_salt(kinds_run& t) {
    for (int i = 0; i < 4; ++i)
        t.press(t.line(false, "coin"));
    t.press(t.line(true, "salt"));
    t.press("deal");
    return t.count_of("coin") == 0 && t.count_of("salt") == 4;
}

} // namespace

TEST(default_trade_page, an_action_a_button_tells_that_changes_the_tank_is_not_undone_by_the_next_deal) {
    kinds_run t(kinds_pack("extras_fuel_action", with_buttons(two_buttons)));
    ASSERT_NE(t.table, nullptr);
    ASSERT_EQ(t.table->session().fuel_level(), tank_of(t));
    const int was = t.table->session().fuel_level();
    t.run.host->events().subscribe<hooks::trade_button>([&](hooks::trade_button&) { set_tank(t, 7); });
    t.press("extra:1");
    ASSERT_NE(was, 7);
    EXPECT_EQ(t.table->session().fuel_level(), 7);
    EXPECT_TRUE(deal_coins_for_salt(t)) << "the deal was not done";
    EXPECT_EQ(tank_of(t), 7);
}

TEST(default_trade_page, a_page_a_button_opens_that_changes_the_tank_is_not_undone_by_the_next_deal) {
    kinds_run t(kinds_pack("extras_fuel_page", with_buttons(two_buttons)));
    ASSERT_NE(t.table, nullptr);
    for (int i = 0; i < 4; ++i)
        t.s.tap("key:down");
    t.s.tap("key:right");
    t.s.tap("key:right");
    t.s.tap("key:return");
    ASSERT_EQ(std::string(t.s.screens().top()->name()), "chart");
    set_tank(t, 7); // (what the page does while it is up)
    t.s.tap("key:escape");
    ASSERT_EQ(t.s.screens().top(), t.table);
    t.s.tap("key:up"); // (up from the buttons to the lists: the page takes the ship's tank as it runs)
    EXPECT_EQ(t.table->session().fuel_level(), 7);
    EXPECT_TRUE(deal_coins_for_salt(t)) << "the deal was not done";
    EXPECT_EQ(tank_of(t), 7);
}

TEST(default_trade_page, a_page_the_game_cannot_open_here_says_so_and_stays) {
    // (This game has no cockpit or ship: no engine room to open.)
    kinds_run t(kinds_pack(
        "extras_cannot",
        with_buttons(R"({"extra_buttons": [{"label": "ROOM", "target": "engine_room"}]})")));
    ASSERT_NE(t.table, nullptr);
    for (int i = 0; i < 4; ++i)
        t.s.tap("key:down");
    t.s.tap("key:right");
    t.s.tap("key:right");
    t.s.tap("key:return");
    EXPECT_EQ(t.s.screens().top(), t.table);
    EXPECT_TRUE(drawn(t.run.draw(*t.table), "That page cannot be opened here."));
}

TEST(default_trade_page, extra_buttons_are_read_with_every_fault_told_by_file_and_place) {
    const auto read = [](const std::string& text) {
        return screens::read_trade_buttons_record(text, "layouts/trade_buttons.json");
    };
    const auto good = read(two_buttons);
    ASSERT_TRUE(good) << good.error().message;
    ASSERT_EQ(good->size(), 2u);
    EXPECT_EQ((*good)[0].label, "CHART");
    EXPECT_EQ((*good)[0].page, "chart");
    EXPECT_EQ((*good)[1].action, "raise_prices");
    EXPECT_TRUE((*good)[1].page.empty());
    // The pages' own names and the shorter ones both work.
    const auto names = read(R"({"extra_buttons": [{"label": "A", "target": "system"},
                                                   {"label": "B", "target": "system_view"},
                                                   {"label": "C", "target": "status"},
                                                   {"label": "D", "target": "status_page"}]})");
    ASSERT_TRUE(names) << names.error().message;
    EXPECT_EQ((*names)[0].page, "system_view");
    EXPECT_EQ((*names)[1].page, "system_view");
    EXPECT_EQ((*names)[2].page, "status_page");
    EXPECT_EQ((*names)[3].page, "status_page");
    const auto refused = [&](const std::string& text) {
        const auto r = read(text);
        return r ? std::string("(read)") : r.error().message;
    };
    EXPECT_NE(refused(R"({"extra_buttons": [{"label": "X", "target": "market"}]})")
                  .find("layouts/trade_buttons.json: extra_buttons[0].target: 'market' is not a page a "
                        "button can open (one of chart, engine_room, system, talk, status, ship_view)"),
              std::string::npos);
    EXPECT_EQ(refused(R"({"extra_buttons": [{"label": "", "target": "chart"}]})"),
              "layouts/trade_buttons.json: extra_buttons[0].label: must not be empty: it is the words on "
              "the button");
    EXPECT_EQ(refused(R"({"extra_buttons": [{"target": "chart"}]})"),
              "layouts/trade_buttons.json: extra_buttons[0]: 'label' is missing");
    EXPECT_EQ(refused(R"({"extra_buttons": [{"label": "X"}]})"),
              "layouts/trade_buttons.json: extra_buttons[0]: 'target' is missing");
    EXPECT_NE(refused(R"({"extra_buttons": [{"label": "X", "target": {"action": "has space"}}]})")
                  .find("extra_buttons[0].target.action: must be a plain name"),
              std::string::npos);
    EXPECT_NE(refused(R"({"extra_buttons": [{"label": "X", "target": 4}]})")
                  .find("extra_buttons[0].target: must be the name of a page, or {\"action\""),
              std::string::npos);
    EXPECT_NE(refused(R"({"extra_buttons": [{"label": "X", "target": "chart", "place": [1, 2]}]})")
                  .find("the default page puts these buttons in a row itself"),
              std::string::npos);
    EXPECT_NE(refused(R"({"buttons": []})").find("there is nothing called 'buttons'"), std::string::npos);
    EXPECT_NE(refused(R"({"extra_buttons": [{"label": "1", "target": "chart"}, {"label": "2", "target": "chart"},
                          {"label": "3", "target": "chart"}, {"label": "4", "target": "chart"},
                          {"label": "5", "target": "chart"}]})")
                  .find("must be a list of 0 to 4; it has 5"),
              std::string::npos);
    EXPECT_NE(refused("{").find("is not JSON"), std::string::npos);
}

TEST(default_trade_page, a_pack_with_a_bad_buttons_file_does_not_start) {
    auto spec = with_buttons(R"({"extra_buttons": [{"label": "X", "target": "market"}]})");
    spec.goods = "{}"; // (read here with the original games' list of items, which has no coin)
    const auto dir = kinds_pack("extras_bad", spec);
    vfs::vfs files;
    auto source = vfs::directory_source::open(dir.string());
    ASSERT_TRUE(source);
    files.mount("pack", std::move(*source));
    const auto content = pack::read_pack_content(files);
    ASSERT_FALSE(content);
    EXPECT_NE(content.error().message.find("layouts/trade_buttons.json: extra_buttons[0].target"),
              std::string::npos)
        << content.error().message;
}

TEST(default_pages, the_trade_page_refuses_what_the_packs_rows_refuse) {
    const auto dir = make_pack("trade_refusals", head + hd_display);
    std::ofstream(dir / "rules/trade_refusals.json")
        << R"({"refusals": [{"offered": ["kelp"], "refused": ["salt"], "message": "NOT FOR KELP"}]})";
    loaded run(dir);
    ASSERT_NE(run.game, nullptr);
    run.go_to("Brine");
    for (const auto e : run.game->world().view<trade::ship_cargo>())
        run.game->world().get<trade::ship_cargo>(e).goods.add(2, 5);
    session s(run.game->font(), ui::default_bindings());
    s.screens().push(run.game->make_page_here());
    s.tap("key:return"); // (the first line is trading)
    auto* table = dynamic_cast<screens::trade_screen*>(s.screens().top());
    ASSERT_NE(table, nullptr);
    const auto category = trade::category::resources;
    // The keys are on the player's kelp; the salt is asked for first, then the kelp offered.
    s.tap("key:right");
    s.tap("key:down"); // (past the fuel, which a full tank does not take)
    s.tap("key:return");
    ASSERT_EQ(table->session().requested(category), std::vector<int>{1});
    EXPECT_EQ(table->said(), "Offer 4 more.");
    s.tap("key:left"); // (to the salt, on the table)
    s.tap("key:left");
    s.tap("key:return");
    ASSERT_EQ(table->session().offered(category), std::vector<int>{2});
    EXPECT_EQ(table->said(), "NOT FOR KELP");
    EXPECT_FALSE(table->session().acceptable(category));
    // The page shows the words, and the deal is not made.
    const auto shows = [&] {
        return std::ranges::any_of(run.draw(*table), [](const auto& w) {
            return w.text.find("NOT FOR KELP") != std::string::npos;
        });
    };
    EXPECT_TRUE(shows());
    // A second of the salt is refused, and the deal is greyed, with their words for why.
    const auto press = [&](std::string_view id) {
        const auto [x, y] = middle_of(area_of(table->controls(), id));
        point_at(s, x, y);
        click(s);
    };
    press("theirs/theirs:1");
    EXPECT_EQ(table->session().requested(category).size(), 1u);
    EXPECT_EQ(table->said(), "NOT FOR KELP");
    ASSERT_NE(table->controls()->find("deal"), nullptr);
    EXPECT_FALSE(table->controls()->find("deal")->enabled);
    EXPECT_EQ(table->controls()->find("deal")->why, "NOT FOR KELP");
    press("deal");
    EXPECT_EQ(table->session().requested(category).size(), 1u);
    // Clear lifts it.
    press("clear");
    EXPECT_EQ(table->session().refusal_on_table(), nullptr);
    EXPECT_EQ(table->said(), "Choose what to give and what to take.");
    EXPECT_TRUE(table->controls()->find("deal")->enabled);
}

// ---- Over a room: one list in a panel at the side
// ------------------------------------------------

namespace {

/// The trade page of "Brine" opened over a screen of `space` that fills itself with one colour.
struct over_run {
    loaded run;
    session s;
    screens::trade_screen* table = nullptr;
    explicit over_run(const fs::path& dir,
                      const core::layout_space& space = {640, 360,
                                                         core::layout_space::pixel_shape::square})
        : run(dir), s(run.game->font(), ui::default_bindings()) {
        hooks::screen_args args;
        args.numbers["species"] = 2;
        auto made = run.game->make_named("trade", args);
        table = dynamic_cast<screens::trade_screen*>(made.get());
        if (!table)
            return;
        table->opens_over(
            {space, [](ui::screen_context& ctx) { ctx.renderer.clear(0, 7); },
             [](const ui::screen_context& ctx) -> const content::font& { return ctx.font; }});
        s.screens().push(std::move(made));
        s.tick();
    }
    std::string focus() const { return table->controls()->focus(); }
    std::string line(const std::string& id) const {
        return "goods/item:" + std::to_string(item(id));
    }
    int item(const std::string& id) const { return table->session().committed().items().find(id); }
    /// How many of `id` are given (less than none: taken).
    int on_table(const std::string& id) const {
        const auto& t = table->session();
        const int one = item(id);
        const auto kind = t.committed().items().category_of(one);
        return static_cast<int>(std::ranges::count(t.offered(kind), one) -
                                std::ranges::count(t.requested(kind), one));
    }
};

} // namespace

TEST(trade_over_a_room, is_one_panel_at_the_side_and_the_room_stays_in_view) {
    over_run t(kinds_pack("over_panel"));
    ASSERT_NE(t.table, nullptr);
    EXPECT_TRUE(t.table->over_a_screen());
    EXPECT_TRUE(t.table->one_list());
    EXPECT_EQ(t.table->layout().width, 640);
    const auto words = t.run.draw(*t.table);
    for (const char* text : {"Goods", "Aboard", "Pays", "Asks", "Trade", "Hull plate", "Coin",
                             "Salt", "Ink", "Fuel", "Deal", "Clear", "Leave"})
        EXPECT_TRUE(drawn(words, text)) << text;
    expect_laid_well(t.table->controls(), t.table->layout());
    for (const auto& c : t.table->controls()->placed())
        EXPECT_LT(c.area.x + c.area.w, 640 * 3 / 4) << c.id << " is over the room";
    // Every good is once in the one list, whichever side would trade it.
    EXPECT_EQ(times_drawn(words, "Salt"), 1);
    // (What they buy and the ship has none of is not on it.)
    EXPECT_FALSE(drawn(words, "Kelp"));
}

TEST(trade_over_a_room, left_gives_right_takes_and_each_puts_back_what_the_other_did) {
    over_run t(kinds_pack("over_keys"));
    ASSERT_NE(t.table, nullptr);
    while (t.focus() != t.line("salt"))
        t.s.tap("key:down");
    t.s.tap("key:left");
    EXPECT_EQ(t.on_table("salt"), 1);
    t.s.tap("key:return"); // (one more the same way)
    EXPECT_EQ(t.on_table("salt"), 2);
    EXPECT_TRUE(drawn(t.run.draw(*t.table), "Give 2"));
    t.s.tap("key:right");
    t.s.tap("key:right");
    EXPECT_EQ(t.on_table("salt"), 0);
    t.s.tap("key:right");
    EXPECT_EQ(t.on_table("salt"), -1);
    EXPECT_TRUE(drawn(t.run.draw(*t.table), "Take 1"));
    t.s.tap("key:left");
    EXPECT_EQ(t.on_table("salt"), 0);
    // A good they do not sell is not taken, and the page says so.
    while (t.focus() != t.line("coin"))
        t.s.tap("key:up");
    t.s.tap("key:right");
    EXPECT_EQ(t.on_table("coin"), 0);
    EXPECT_EQ(t.table->said(), "They do not sell that.");
    // Moving on leaves the message behind.
    t.s.tap("key:down");
    EXPECT_EQ(t.table->said(), "Choose what to give and what to take.");
}

TEST(trade_over_a_room, the_mouse_gives_and_takes_by_the_arrows_of_a_line) {
    over_run t(kinds_pack("over_mouse"));
    ASSERT_NE(t.table, nullptr);
    const auto a = area_of(t.table->controls(), t.line("salt"));
    ASSERT_GT(a.w, 0);
    const auto click_at = [&](int x) {
        point_at(t.s, x, a.y + a.h / 2);
        click(t.s);
    };
    click_at(a.x + a.w - 3); // (the arrow at the right end takes)
    EXPECT_EQ(t.on_table("salt"), -1);
    const int steps = t.table->controls()->find(t.line("salt"))->node->options.steps;
    click_at(a.x + a.w - steps + 3); // (the other gives it back, and then gives)
    click_at(a.x + a.w - steps + 3);
    EXPECT_EQ(t.on_table("salt"), 1);
    click_at(a.x + 20);
    EXPECT_EQ(t.on_table("salt"), 2);
}

TEST(trade_over_a_room, fits_small_spaces_long_names_and_many_goods_and_the_keys_reach_everything) {
    kinds_spec spec;
    std::string items =
        R"({"items": [{"id": "fuel", "family": "ship", "kind": "tank", "name": "Fuel"},
        {"id": "salt", "family": "cargo", "kind": "carried", "name": "Salt from the far pans of the northern shore"},
        {"id": "kelp", "family": "cargo", "kind": "carried", "name": "Kelp"})";
    std::string sells = R"("fuel": 2, "salt": 4)";
    for (int i = 0; i < 40; ++i) {
        items += R"(, {"id": "g)" + std::to_string(i) +
                 R"(", "family": "sundries", "kind": "carried", "name": "Sundry )" +
                 std::to_string(i) + R"("})";
        sells += ", \"g" + std::to_string(i) + "\": 1";
    }
    spec.items = items + "]}";
    spec.prices =
        R"({"species": {"sedge": {"sells": {)" + sells +
        R"(}, "buys": {"kelp": 7}}, "thorn": {"sells": {"kelp": 3}, "buys": {"salt": 9}}}})";
    spec.goods = R"({"kelp": 2})";
    int n = 0;
    for (const auto& space :
         {core::layout_space{320, 200, core::layout_space::pixel_shape::tall},
          core::layout_space{320, 180, core::layout_space::pixel_shape::square},
          core::layout_space{640, 360, core::layout_space::pixel_shape::square},
          core::layout_space{1280, 720, core::layout_space::pixel_shape::square}}) {
        SCOPED_TRACE(std::to_string(space.width) + "x" + std::to_string(space.height));
        over_run t(kinds_pack("over_fits" + std::to_string(n++), spec), space);
        ASSERT_NE(t.table, nullptr);
        render::indexed_renderer measuring;
        std::set<std::string> met;
        for (int i = 0; i < 50 && t.focus() != "deal"; ++i) {
            met.insert(t.focus());
            const auto* at = t.table->controls()->find(t.focus());
            ASSERT_NE(at, nullptr);
            EXPECT_TRUE(at->shown);
            if (i % 9 == 0) {
                expect_laid_well(t.table->controls(), space);
                for (const auto& w : t.run.draw(*t.table))
                    EXPECT_TRUE(inside(space, w.x, w.y,
                                       measuring.text_width(t.run.game->font(), w.text),
                                       t.run.game->font().rows_in_units()))
                        << w.text << " at " << w.x << "," << w.y;
            }
            t.s.tap("key:down");
        }
        EXPECT_EQ(met.size(), 43u);
        EXPECT_EQ(t.focus(), "deal");
    }
}

TEST(trade_over_a_room, the_buttons_stay_where_they_are_whatever_the_page_says) {
    // A refusal of about 80 characters, which takes more lines than what the page says otherwise.
    kinds_spec spec;
    const std::string why =
        "We will not hand over any salt while there is any kelp of yours on the table.";
    spec.goods = R"({"plate": 2, "coin": 4, "kelp": 2, "ink": 1})";
    spec.files["rules/trade_refusals.json"] =
        R"({"refusals": [{"offered": ["kelp"], "refused": ["salt"], "message": ")" + why +
        R"("}]})";
    int n = 0;
    for (const auto& space :
         {core::layout_space{640, 360, core::layout_space::pixel_shape::square},
          core::layout_space{480, 270, core::layout_space::pixel_shape::square},
          core::layout_space{1280, 720, core::layout_space::pixel_shape::square},
          core::layout_space{320, 180, core::layout_space::pixel_shape::square}}) {
        SCOPED_TRACE(std::to_string(space.width) + "x" + std::to_string(space.height));
        over_run t(kinds_pack("over_still" + std::to_string(n++), spec), space);
        ASSERT_NE(t.table, nullptr);
        const auto places = [&] {
            std::vector<int> out;
            for (const char* id : {"deal", "clear", "leave"}) {
                const auto a = area_of(t.table->controls(), id);
                out.insert(out.end(), {a.x, a.y, a.w, a.h});
            }
            return out;
        };
        const auto still = places();
        while (t.focus() != t.line("kelp"))
            t.s.tap("key:down");
        EXPECT_EQ(places(), still);
        t.s.tap("key:left");
        ASSERT_EQ(t.on_table("kelp"), 1);
        EXPECT_EQ(places(), still);
        while (t.focus() != t.line("salt"))
            t.s.tap("key:up");
        EXPECT_EQ(t.table->said(), why);
        EXPECT_EQ(places(), still) << "the refusal moved the buttons";
        // From the refused good straight to the deal, and a click there: it is pressed.
        const auto [x, y] = middle_of(area_of(t.table->controls(), "deal"));
        t.s.feed({input::input_event::kind::pointer, {}, false, x, y});
        t.s.tick();
        EXPECT_EQ(places(), still);
        click(t.s);
        EXPECT_EQ(t.focus(), "deal");
        EXPECT_EQ(t.table->said(), "Take something for it.");
        EXPECT_EQ(places(), still);
        // The pointer over every good leaves them there too.
        for (const auto& c : std::vector(t.table->controls()->placed())) {
            if (!c.shown || c.area.w == 0)
                continue;
            point_at(t.s, c.area.x + 10, c.area.y + c.area.h / 2);
            EXPECT_EQ(places(), still) << c.id;
        }
    }
}

TEST(trade_over_a_room, the_money_and_the_fuel_are_cut_short_where_the_words_are_very_large) {
    kinds_spec spec;
    spec.items.replace(spec.items.find("\"name\": \"Coin\""), 14,
                       "\"name\": \"Sterling marks of the northern shore\"");
    over_run t(kinds_pack("over_money", spec), {200, 320, core::layout_space::pixel_shape::square});
    ASSERT_NE(t.table, nullptr);
    render::indexed_renderer measuring;
    const auto& font = t.run.game->font();
    bool found = false;
    for (const auto& w : t.run.draw(*t.table)) {
        if (!w.text.starts_with("Ster") || w.y > 40)
            continue;
        found = true;
        EXPECT_TRUE(w.text.ends_with("...")) << w.text;
        EXPECT_GE(w.x, 0);
        EXPECT_LE(w.x + measuring.text_width(font, w.text), 200);
    }
    EXPECT_TRUE(found);
}

TEST(default_trade_page, what_a_listener_adds_to_the_hold_at_a_deal_is_kept_at_the_next) {
    kinds_run t(kinds_pack("deal_listener"));
    ASSERT_NE(t.table, nullptr);
    const int ink = t.item("ink"), was = t.count_of("ink");
    int heard = 0;
    t.run.host->events().subscribe<hooks::trade_completed>([&](hooks::trade_completed&) {
        if (heard++ == 0)
            for (const auto e : t.run.game->world().view<trade::ship_cargo>())
                t.run.game->world().get<trade::ship_cargo>(e).goods.add(ink, 3);
    });
    t.press(t.line(false, "salt"));
    t.press(t.line(false, "salt"));
    t.press(t.line(true, "salt"));
    t.press("deal");
    ASSERT_EQ(heard, 1) << t.table->said();
    EXPECT_EQ(t.count_of("ink"), was + 3) << "the page does not show what was added";
    t.press(t.line(false, "salt"));
    t.press(t.line(false, "salt"));
    t.press(t.line(true, "salt"));
    t.press("deal");
    ASSERT_EQ(heard, 2) << t.table->said();
    for (const auto e : t.run.game->world().view<trade::ship_cargo>())
        EXPECT_EQ(t.run.game->world().get<trade::ship_cargo>(e).goods.count(ink), was + 3)
            << "the next deal lost it";
}

TEST(default_trade_page, is_the_one_list_in_a_frame_where_there_is_no_room_for_two) {
    auto spec = kinds_spec{};
    spec.toml = head + "\n[display]\nwidth = 480\nheight = 640\ntruecolour = true\n";
    kinds_run t(kinds_pack("kinds_small", spec));
    ASSERT_NE(t.table, nullptr);
    EXPECT_TRUE(t.table->one_list());
    EXPECT_FALSE(t.table->over_a_screen());
    expect_laid_well(t.table->controls(), t.table->layout());
    EXPECT_TRUE(drawn(t.run.draw(*t.table), "Hul"));
    t.s.tap("key:down"); // (from the fuel to the plate)
    EXPECT_TRUE(t.table->said().starts_with("Hull plate. ")) << "a name cut short is told whole";
    t.s.tap("key:left");
    EXPECT_EQ(t.table->session().offered(trade::category::components).size(), 1u);
}
