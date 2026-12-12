// The bar behind the chosen line of The Long Ebb's menus covers the whole of the line's letters,
// the tails of g, j, p, q and y included, and does not reach the bar of the line next to it. (The
// body font is 35 rows high, its capitals begin at row 4 and the tails end at row 32, on lines
// 30 apart, so a bar that begins a row above the line and is as high as the step stops 3 rows
// short of the tails.)
#include "games/common/sequence/menu_screen.h"
#include "games/long_ebb/tests/long_ebb_play.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <gtest/gtest.h>
#include <memory>
#include <set>
#include <string>
#include <utility>

namespace {

using namespace starspeed;
using namespace long_ebb_tests;

/// The first and last row (from the top of the cell, in the font's own pixels) that a letter has
/// any ink in, or {-1, -1} for a letter with none.
std::pair<int, int> ink_rows_of(const content::font& font, char letter) {
    if (!font.has(letter))
        return {-1, -1};
    const auto g = static_cast<std::size_t>(letter - font.first_char);
    int first = -1, last = -1;
    for (int row = 0; row < font.rows(); ++row) {
        bool ink = false;
        if (font.soft()) {
            for (int x = 0; x < font.coverage_stride; ++x)
                ink = ink || font.coverage[g][static_cast<std::size_t>(row * font.coverage_stride + x)] > 0;
        } else {
            for (int x = 0; x < font.row_bytes; ++x)
                ink = ink || font.glyphs[g][static_cast<std::size_t>(row * font.row_bytes + x)] != 0;
        }
        if (!ink)
            continue;
        if (first < 0)
            first = row;
        last = row;
    }
    return {first, last};
}

/// The rows (in units) the letters of `text` have ink in.
std::pair<int, int> ink_rows_of(const content::font& font, const std::string& text) {
    int first = 1 << 20, last = -1;
    for (const char letter : text) {
        const auto rows = ink_rows_of(font, letter);
        if (rows.first < 0)
            continue;
        first = std::min(first, rows.first);
        last = std::max(last, rows.second);
    }
    return {first, last};
}

struct pages {
    explicit pages(const char* saves) : run(fresh_dir(saves)) {}

    ::testing::AssertionResult begin() {
        if (auto ok = run.start(); !ok)
            return ok;
        walk = std::make_unique<games::headless_run>(*run.session);
        return through_the_title(*walk) ? ::testing::AssertionSuccess()
                                        : ::testing::AssertionFailure() << "the title does not end";
    }
    games::sequence::menu_screen* top() const {
        return dynamic_cast<games::sequence::menu_screen*>(run.session->screens().top());
    }
    /// Moves the cursor to `line` with the keys and chooses it.
    bool pick(int line) {
        for (int guard = 0; guard < 12; ++guard) {
            const auto* const shown = top();
            if (!shown)
                return false;
            if (shown->selected() == line)
                return press(*walk, "key:return");
            if (!press(*walk, shown->selected() < line ? "key:down" : "key:up"))
                return false;
        }
        return false;
    }
    /// Moves the cursor to `line`.
    bool go_to(int line) {
        for (int guard = 0; guard < 12; ++guard) {
            const auto* const shown = top();
            if (!shown)
                return false;
            if (shown->selected() == line)
                return true;
            if (!press(*walk, shown->selected() < line ? "key:down" : "key:up"))
                return false;
        }
        return false;
    }

    long_ebb_run run;
    std::unique_ptr<games::headless_run> walk;
};

} // namespace

TEST(long_ebb_menu_bars, the_bar_of_every_line_of_every_page_covers_its_letters_and_meets_no_other) {
    pages front("starspeed_long_ebb_menu_bars_data");
    ASSERT_TRUE(front.begin());
    const auto& font = front.run.game->font();
    // What the tails need: the lowest row of any letter of the font, and the highest of a capital.
    const auto [tail_top, tail_bottom] = ink_rows_of(font, "gjpqy");
    const auto [cap_top, cap_bottom] = ink_rows_of(font, "H");
    ASSERT_GT(tail_bottom, cap_bottom) << "the font has no tails below its capitals";
    // The three pages, reached as a player reaches them.
    std::set<std::string> seen;
    const auto check_page = [&] {
        const auto* const screen = front.top();
        ASSERT_NE(screen, nullptr);
        const auto& page = screen->page();
        seen.insert(page.name);
        ASSERT_FALSE(page.choices.empty()) << page.name;
        for (std::size_t i = 0; i < page.choices.size(); ++i) {
            const auto bar = page.bar_of(static_cast<int>(i));
            const int top = page.y + static_cast<int>(i) * page.step;
            const auto [first, last] = ink_rows_of(font, page.choices[i].label);
            ASSERT_GE(last, 0) << page.name << ": '" << page.choices[i].label << "' has no ink";
            const std::string where = page.name + ": '" + page.choices[i].label + "'";
            // The bar covers the rows of the line's letters, and those of a tail and a capital
            // whether or not the line has one (the bar does not change with the line).
            EXPECT_LE(bar.y, top + std::min(first, cap_top)) << where << ": the bar begins below the letters";
            EXPECT_GT(bar.y + bar.h, top + std::max(last, tail_bottom))
                << where << ": the tails of g, j, p, q and y hang out below the bar";
            // Across, from the words to the end of the line.
            EXPECT_LE(bar.x, page.x) << where;
            EXPECT_GE(bar.x + bar.w, page.x + 1) << where;
            // The bars of two lines do not overlap (the bar's height is no more than the step).
            if (i + 1 < page.choices.size()) {
                const auto next = page.bar_of(static_cast<int>(i + 1));
                EXPECT_LE(bar.y + bar.h, next.y) << where << ": its bar is over the next line's";
            }
            // The pointer is over the line where its bar is, and over no other line there.
            for (const int y : {bar.y, bar.y + bar.h - 1}) {
                const auto under = screen->line_at(bar.x, y);
                ASSERT_TRUE(under) << where << " at row " << y;
                EXPECT_EQ(*under, static_cast<int>(i)) << where << " at row " << y;
            }
        }
    };
    check_page(); // main_menu
    ASSERT_TRUE(front.pick(3)); // Extras
    ASSERT_EQ(front.walk->screen_name(), "extras");
    check_page();
    ASSERT_TRUE(front.pick(1)); // Practice combat
    ASSERT_EQ(front.walk->screen_name(), "practice");
    check_page();
    // Every page of the file was visited.
    std::set<std::string> named;
    for (const auto& [name, page] : json_of("menus.json").at("pages").items())
        named.insert(name);
    EXPECT_EQ(seen, named);
}

TEST(long_ebb_menu_bars, the_bar_is_drawn_where_the_page_says_and_lies_under_the_tails) {
    SKIP_WITHOUT_LARGE_FILES();
    pages front("starspeed_long_ebb_menu_bars_drawn");
    ASSERT_TRUE(front.begin());
    ASSERT_TRUE(front.pick(3));
    ASSERT_TRUE(front.pick(1));
    ASSERT_EQ(front.walk->screen_name(), "practice");
    const auto& font = front.run.game->font();
    const auto [tail_top, tail_bottom] = ink_rows_of(font, "gjpqy");
    (void)tail_top;
    // Line 1, "Orrow sparks": the p of "sparks" has a tail.
    ASSERT_TRUE(front.go_to(1));
    const auto page = front.top()->page();
    const auto bar = page.bar_of(1);
    const auto picture = front.walk->picture(); // (a copy: the next picture replaces it)
    ASSERT_EQ(picture.width, 1920);
    ASSERT_EQ(picture.height, 1080);
    const auto pixel_of = [](const content::image& from, int x, int y) {
        const auto i = (static_cast<std::size_t>(y) * 1920 + static_cast<std::size_t>(x)) * 4;
        return std::array<int, 3>{from.pixels[i], from.pixels[i + 1], from.pixels[i + 2]};
    };
    const auto pixel = [&](int x, int y) { return pixel_of(picture, x, y); };
    // A pixel of the bar clear of the words (the page's lines start at its left edge, two units
    // in): its colour, then the rows that have it down a column there, within the bar's own rows
    // and a few above and below them (nothing else of the picture is looked at).
    const int column = (bar.x + bar.w - 6) * 2;
    const auto bar_colour = pixel(column, (bar.y + bar.h / 2) * 2);
    int first_row = -1, last_row = -1;
    for (int y = std::max(0, bar.y * 2 - 4); y < std::min(1080, (bar.y + bar.h) * 2 + 4); ++y)
        if (pixel(column, y) == bar_colour) {
            if (first_row < 0)
                first_row = y;
            last_row = y;
        }
    EXPECT_EQ(first_row, bar.y * 2) << "the bar does not begin where the page says";
    EXPECT_EQ(last_row, (bar.y + bar.h) * 2 - 1) << "the bar does not end where the page says";
    // The colour is the highlight's: with the cursor on the line above, the rows of this line's
    // bar do not have it.
    ASSERT_TRUE(front.go_to(0));
    const auto unlit = front.walk->picture();
    ASSERT_EQ(unlit.width, 1920);
    for (int y = bar.y * 2; y < (bar.y + bar.h) * 2; ++y)
        ASSERT_NE(pixel_of(unlit, column, y), bar_colour)
            << "row " << y << " is bar-coloured unlit";
    // The bar reaches under the lowest row of the tails of the line: the row after the tails
    // (in the picture, the rows of the unit after) is the bar's too, where there is no ink.
    EXPECT_GE(last_row, (page.y + page.step + tail_bottom) * 2 + 1);
    // And the tail of the p is drawn on the bar, in the dark of the chosen line's letters: down
    // its last row there is a pixel that is not the bar's colour, among the words.
    const int tail_row = (page.y + page.step + tail_bottom) * 2;
    bool ink_on_the_last_row = false;
    for (int x = bar.x * 2; x < (bar.x + 200) * 2; ++x)
        ink_on_the_last_row = ink_on_the_last_row || pixel(x, tail_row) != bar_colour;
    EXPECT_TRUE(ink_on_the_last_row) << "no tail reaches the row the test looks at";
}

TEST(long_ebb_menu_bars, the_bar_of_the_system_page_menu_covers_the_letters_too) {
    // The menu of the page of a system is drawn from the layout's own numbers: a bar `step` high
    // from a row above each line.
    const auto layout = json_of("layouts/system_view.json");
    const int step = layout.at("menu").at("step").get<int>();
    long_ebb_run run(fresh_dir("starspeed_long_ebb_menu_bars_system"));
    ASSERT_TRUE(run.start());
    const auto& font = run.game->font();
    ASSERT_EQ(font.detail, 1);
    const auto [top, bottom] = ink_rows_of(font, "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz");
    EXPECT_GE(top, -1);
    EXPECT_LE(bottom, step - 2) << "the tails hang out below the bar";
}
