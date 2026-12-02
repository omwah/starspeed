// TEMPORARY: the trading page drawn from its layout record against the page as drawn before it,
// frame by frame, over a sweep of its states and a scripted run of keys and pointer.
#include "game_data.h"
#include "games/common/campaign/campaign.h"
#include "games/common/screens/trade_page.h"
#include "games/common/session.h"
#include "games/common/trade/trade.h"
#include "render/indexed_renderer.h"
#include "vfs/vfs.h"

#include <array>
#include <filesystem>
#include <gtest/gtest.h>
#include <map>
#include <memory>
#include <string>
#include <vector>

using namespace starspeed;
namespace fs = std::filesystem;
using games::screens::original_trade_screen;
using games::screens::trade_page;

namespace {

/// Each predicate's outcomes over a sweep: both must be seen.
struct coverage {
    std::map<std::string, std::array<bool, 2>> seen;
    void note(const std::string& name, bool value) { seen[name][value ? 1 : 0] = true; }
    void check() const {
        for (const auto& [name, both] : seen) {
            EXPECT_TRUE(both[0]) << name << " never false";
            EXPECT_TRUE(both[1]) << name << " never true";
        }
    }
};

std::unique_ptr<games::common::campaign> load(const char* marker) {
    const auto dir = test::find_game_dir(marker);
    if (dir.empty())
        return nullptr;
    static std::vector<std::unique_ptr<vfs::vfs>> kept;
    auto files = std::make_unique<vfs::vfs>();
    auto src = vfs::directory_source::open(dir);
    if (!src)
        return nullptr;
    files->mount("game", std::move(*src));
    auto game = games::common::campaign::load(*files, fs::temp_directory_path() /
                                                          "starspeed_trade_compare");
    kept.push_back(std::move(files));
    if (!game)
        return nullptr;
    return std::move(*game);
}

/// Price rows to draw with: the game's own, and some made up to reach every case of the page.
std::vector<games::trade::price_row> rows_of(const games::common::campaign& game) {
    auto rows = game.content_of_game().trading().prices;
    games::trade::price_row all;
    for (int i = 0; i < games::trade::item_count; ++i) {
        all.sells[static_cast<std::size_t>(i)] = static_cast<std::uint8_t>(1 + i % 7);
        all.buys[static_cast<std::size_t>(i)] = static_cast<std::uint8_t>(i % 5);
    }
    rows.push_back(all);
    auto dear = all;
    for (auto& p : dear.sells)
        p = 0x90; // (a price the original shows as a negative byte)
    dear.buys[games::trade::first_resource] = 0xf0;
    rows.push_back(dear);
    games::trade::price_row none;
    rows.push_back(none);
    auto resources_only = none;
    resources_only.sells[games::trade::first_resource + 1] = 3;
    resources_only.buys[games::trade::first_resource + 2] = 2;
    rows.push_back(resources_only);
    return rows;
}

games::trade::holdings plenty() {
    games::trade::holdings h;
    for (std::size_t i = 0; i < h.components.size(); ++i)
        h.components[i] = static_cast<std::int32_t>(i % 4 == 3 ? 0 : 1 + i % 9);
    h.resources = {5, 0, 7, 2};
    return h;
}

void compare_frames(games::common::campaign& game) {
    ASSERT_NE(game.trade_page_assets(), nullptr);
    const auto page = std::make_shared<const trade_page>(*game.trade_page_assets());
    render::indexed_renderer old_r, new_r;
    old_r.set_palette(0, page->palette().colors);
    new_r.set_palette(0, page->palette().colors);
    coverage seen;
    int frames = 0, differing = 0;
    const auto rows = rows_of(game);
    for (std::size_t row = 0; row < rows.size(); ++row) {
        const auto& prices = rows[row];
        for (int fill = 0; fill < 9; ++fill) {
            games::trade::session session(prices, fill == 8 ? games::trade::holdings{} : plenty(),
                                          fill == 7 ? 100 : 500);
            // Put some on each side of each table: the value bar takes each of its places.
            const auto left = trade_page::left_items(session),
                       right = trade_page::right_items(session);
            for (int k = 0; k < fill % 4 && !left.empty(); ++k)
                session.offer(left[static_cast<std::size_t>(k) % left.size()]);
            for (int k = 0; k < fill / 2 && !right.empty(); ++k)
                session.request(right[static_cast<std::size_t>(k) % right.size()]);
            for (int item = games::trade::first_resource; item < games::trade::item_count; ++item) {
                if (fill % 3 == 1)
                    session.offer(item);
                if (fill % 3 == 2)
                    session.request(item);
            }
            const std::array<games::trade::category, 2> kinds{games::trade::category::components,
                                                              games::trade::category::resources};
            for (const auto c : kinds) {
                const int o = session.offered_value(c), q = session.requested_value(c);
                seen.note("both sides empty", o == 0 && q == 0);
                seen.note("worth the same", o == q && o != 0);
                seen.note("offered less (unsigned)",
                          static_cast<std::uint16_t>(o) < static_cast<std::uint16_t>(q));
                seen.note("offered more (unsigned)",
                          static_cast<std::uint16_t>(q) < static_cast<std::uint16_t>(o));
            }
            seen.note("left list empty", left.empty());
            seen.note("left list longer than its rows", left.size() > 6);
            seen.note("species sells resources",
                      !trade_page::resource_items(session, true).empty());
            seen.note("player has resources", !trade_page::resource_items(session, false).empty());
            for (int variant = 0; variant < 64; ++variant) {
                trade_page::state st;
                st.session = &session;
                st.species_name = "SPECIES";
                st.deals_in_resources = variant % 2 == 1 || trade_page::trades_resources(prices);
                st.resources = variant % 3 == 1;
                st.selected_button = variant % 8 - 1;
                st.box_alternate = variant % 5 >= 2;
                st.left_offset = variant % 4 == 3 ? 1 : 0;
                st.right_offset = variant % 7 == 6 ? 2 : 0;
                st.hovered_left = variant % 9 - 1; // (-1 to 7: past the rows too)
                st.hovered_right = (variant / 3) % 9 - 1;
                if (variant % 6 == 0)
                    st.hovered_left = -1;
                // (words of an odd width, if the font has any: the centring then rounds)
                std::string odd;
                for (char c = ' '; c < '~' && odd.empty(); ++c)
                    if (new_r.text_width(page->data().label_font, std::string(1, c)) % 2 != 0)
                        odd = std::string(1, c);
                const std::array<std::string, 6> captions{
                    "",     "A RATHER LONG NAME OF AN ITEM ON THE PAGE",
                    "FUEL", "A" + odd,
                    "AB",   "ABC" + odd + odd + odd};
                st.caption = captions[static_cast<std::size_t>(variant) % captions.size()];
                const std::string name =
                    std::string("SPECIES").substr(0, 3 + static_cast<std::size_t>(variant) % 5) +
                    (variant % 3 == 0 ? odd : "");
                if (variant % 5 == 3 || variant % 11 == 4)
                    st.values = trade_page::values_view{name, &prices, variant % 2 == 0};
                const int width = new_r.text_width(page->data().label_font, st.caption);
                if (!odd.empty())
                    seen.note("caption centred off by a half", (0x13a - width) % 2 != 0);
                if (st.values && !odd.empty())
                    seen.note(
                        "heading centred off by a half",
                        (0xb2 - new_r.text_width(page->data().label_font,
                                                 name + (st.values->of_resources
                                                             ? page->data().value_resource_words
                                                             : page->data().value_trade_words))) %
                                2 !=
                            0);
                seen.note("values view", st.values.has_value());
                seen.note("values of resources", st.values && st.values->of_resources);
                seen.note("resources page", st.resources && !st.values);
                seen.note("a button marked", st.selected_button >= 0);
                seen.note("blinked", st.box_alternate);
                seen.note("left row marked", st.hovered_left >= 0 && st.hovered_left < 6);
                seen.note("right row marked", st.hovered_right >= 0 && st.hovered_right < 6);
                seen.note("caption", !st.caption.empty());
                seen.note("six buttons", st.deals_in_resources);
                page->old_draw(old_r, st);
                page->draw(new_r, st);
                ++frames;
                const auto a = old_r.pixels(0), b = new_r.pixels(0);
                ASSERT_EQ(a.size(), b.size());
                if (!std::equal(a.begin(), a.end(), b.begin()))
                    ++differing;
            }
        }
    }
    EXPECT_EQ(differing, 0) << "of " << frames << " frames";
    EXPECT_GT(frames, 1000);
    seen.check();
}

/// The page as a screen, driven by keys and the pointer: each frame drawn both ways.
void compare_screen(games::common::campaign& game) {
    const auto page = std::make_shared<const trade_page>(*game.trade_page_assets());
    const auto rows = rows_of(game);
    coverage seen;
    int frames = 0, differing = 0, hits = 0;
    for (std::size_t row = 0; row < rows.size(); ++row) {
        games::trade::ship_cargo cargo;
        cargo.goods = plenty();
        cargo.fuel = 300;
        auto known = [&]() {
            std::vector<original_trade_screen::known_species> out;
            for (std::size_t i = 0; i < rows.size(); i += 3)
                out.push_back({static_cast<int>(i), "KNOWN " + std::to_string(i), rows[i]});
            return out;
        };
        auto made = std::make_unique<original_trade_screen>(page, "SPECIES", rows[row], cargo,
                                                            nullptr, known, static_cast<int>(row));
        auto* screen = made.get();
        // The hit tests, at every point of the space and a little past it.
        const auto& l = page->data().layout;
        for (int y = -2; y < l.space.height + 2; ++y)
            for (int x = -2; x < l.space.width + 2; ++x) {
                const int a = screen->old_row_at(l.left_slots, x, y),
                          b = screen->row_at_for_test(l.left_slots, x, y);
                const int c = screen->old_row_at(l.right_slots, x, y),
                          d = screen->row_at_for_test(l.right_slots, x, y);
                const int e = screen->old_resource_row_at(l.resources.left_slots, x, y),
                          f = screen->resource_row_at_for_test(l.resources.left_slots, x, y);
                const int g = screen->old_resource_row_at(l.resources.right_slots, x, y),
                          h = screen->resource_row_at_for_test(l.resources.right_slots, x, y);
                hits += (a != b) + (c != d) + (e != f) + (g != h);
                seen.note("on a left row", b >= 0);
                seen.note("on a right row", d >= 0);
                seen.note("on a left resource row", f >= 0);
                seen.note("on a right resource row", h >= 0);
            }
        games::session session(game.font(), games::ui::default_bindings());
        session.screens().push(std::move(made));
        const auto compare = [&] {
            original_trade_screen::old_drawing = true;
            const auto before = session.draw();
            original_trade_screen::old_drawing = false;
            const auto& after = session.draw();
            ++frames;
            if (before.pixels != after.pixels)
                ++differing;
        };
        const auto tick = [&] {
            session.tick();
            compare();
        };
        const auto key = [&](const char* code) {
            session.tap(code);
            compare();
        };
        const auto point = [&](int x, int y) {
            session.feed({input::input_event::kind::pointer, {}, false, x, y});
            tick();
        };
        tick();
        // The blink, a full turn.
        for (int i = 0; i < 28; ++i)
            tick();
        // The keys over the lists: walk both, put entries on the table.
        for (const char* k :
             {"key:down", "key:down", "key:return", "key:down", "key:down", "key:down", "key:down",
              "key:down", "key:down", "key:return", "key:up", "key:right", "key:return", "key:down",
              "key:return", "key:left", "key:return"})
            key(k);
        // To the buttons, round them, and press each in turn (values, resources, cancel, accept).
        key("key:space");
        for (const char* k :
             {"key:right", "key:down", "key:left", "key:up", "key:right", "key:right", "key:down"})
            key(k);
        for (int b = 0; b < 6; ++b) {
            key("key:space");
            key("key:space");
            for (int i = 0; i < b; ++i)
                key("key:right");
            key("key:return");
            for (const char* k :
                 {"key:right", "key:return", "key:down", "key:return", "key:left", "key:up"})
                key(k);
            seen.note("in the values view", session.screens().top() == screen && b >= 3);
            key("key:escape");
            if (session.screens().top() != screen)
                break;
        }
        if (session.screens().top() != screen)
            continue;
        // The pointer over the whole page, then clicks on rows, arrows and buttons.
        for (int y = 0; y < 200; y += 7)
            for (int x = 0; x < 320; x += 23)
                point(x, y);
        const auto click = [&](int x, int y) {
            point(x, y);
            key("mouse:left");
        };
        for (const auto& b : page->data().layout.buttons)
            if (session.screens().top() == screen)
                click((b.area.x0 + b.area.x1) / 2, (b.area.y0 + b.area.y1) / 2);
        for (const auto& s : page->data().layout.left_slots)
            if (session.screens().top() == screen)
                click(s.x0 + 3, s.y0 + 3);
        for (const auto& s : page->data().layout.right_slots)
            if (session.screens().top() == screen)
                click(s.x0 + 3, s.y0 + 3);
        for (const auto& s : page->data().layout.resources.hits)
            if (session.screens().top() == screen)
                click((s.area.x0 + s.area.x1) / 2, (s.area.y0 + s.area.y1) / 2);
    }
    EXPECT_EQ(hits, 0);
    EXPECT_EQ(differing, 0) << "of " << frames << " frames";
    EXPECT_GT(frames, 500);
    seen.check();
}

} // namespace

TEST(trade_layout_compare, lightspeed_frames_match_the_page_before_its_layout) {
    auto game = load("lightspd.exe");
    if (!game)
        GTEST_SKIP() << "no Lightspeed";
    compare_frames(*game);
    compare_screen(*game);
}

TEST(trade_layout_compare, hyperspeed_frames_match_the_page_before_its_layout) {
    auto game = load("hyper.exe");
    if (!game)
        GTEST_SKIP() << "no Hyperspeed";
    compare_frames(*game);
    compare_screen(*game);
}
