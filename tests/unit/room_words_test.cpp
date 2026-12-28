// The size of a room's words (games/wide/room/words_font.h): as large as on the game's own pages
// however fine the room's units are, and as the font is cut in a room no finer than the pages. The
// scale and the enlarged fonts alone, then small-rooms' rooms (1280 by 720 units, a pixel to a
// unit) and small-trade's (640 by 360, two) through their real screens.
#include "games/common/campaign/campaign.h"
#include "games/long_ebb/tests/long_ebb_run.h"
#include "games/wide/room/room_director.h"
#include "games/wide/room/room_screen.h"
#include "games/wide/room/words_font.h"
#include "temp_root.h"

#include <algorithm>
#include <filesystem>
#include <gtest/gtest.h>
#include <optional>
#include <string>
#include <utility>

namespace {

using namespace starspeed;
using namespace starspeed::games;
namespace fs = std::filesystem;

/// A font of one letter, `A`, `wide` by `high` pixels, `detail` of them to a unit, its top left and
/// bottom right pixels ink; `soft`: and the pixel after the first half ink.
content::font one_letter(int wide, int high, int detail, bool soft = false) {
    content::font f;
    f.first_char = 'A', f.glyph_count = 1;
    f.height = high, f.detail = detail;
    f.widths = {static_cast<std::uint8_t>(wide)};
    f.row_bytes = (wide + 7) / 8;
    std::vector<std::uint8_t> bits(static_cast<std::size_t>(f.row_bytes * high));
    bits.front() = 0x80;
    bits[static_cast<std::size_t>((high - 1) * f.row_bytes + (wide - 1) / 8)] |=
        static_cast<std::uint8_t>(0x80 >> ((wide - 1) % 8));
    f.glyphs = {bits};
    if (soft) {
        f.coverage_stride = wide;
        std::vector<std::uint8_t> ink(static_cast<std::size_t>(wide * high));
        ink.front() = content::font::full_coverage, ink[1] = 8;
        ink.back() = content::font::full_coverage;
        f.coverage = {ink};
    }
    return f;
}

bool ink(const content::font& f, int x, int y) {
    return (f.glyphs[0][static_cast<std::size_t>(y * f.row_bytes + x / 8)] & (0x80 >> (x % 8))) !=
           0;
}

/// A room of a pack, entered in a new game.
struct room_run {
    long_ebb_tests::long_ebb_run run;
    std::optional<headless_run> walk;
    room::screen* room = nullptr;
    room_run(const std::string& name, const std::string& pack, const std::string& entered)
        : run(test_files::temp_root() / ("room_words_" + name),
              (fs::path(STARSPEED_SOURCE_DIR) / "packs/examples" / pack).string()) {
        EXPECT_TRUE(run.start());
        EXPECT_TRUE(run.game->begin_new_game(1));
        std::string why;
        auto made = run.game->make_room(entered, "{}", why);
        EXPECT_NE(made, nullptr) << why;
        room = dynamic_cast<room::screen*>(made.get());
        run.session->screens().push(std::move(made));
        walk.emplace(*run.session, [this] { return run.game->state_hash(); });
        walk->run_ticks(5);
    }
    void point(int x, int y) {
        walk->feed({input::input_event::kind::pointer, {}, false, x, y});
        walk->run_ticks(1);
    }
};

/// The rows of `area` (of the picture's pixels) in which `a` and `b` differ: the first and past the
/// last.
std::pair<int, int> rows_changed(const content::image& a, const content::image& b, int x0, int y0,
                                 int x1, int y1) {
    int first = y1, past = y0;
    const auto n = static_cast<std::size_t>(a.bytes_per_pixel());
    for (int y = y0; y < y1; ++y)
        for (int x = x0; x < x1; ++x) {
            const auto at = (static_cast<std::size_t>(y) * static_cast<std::size_t>(a.width) +
                             static_cast<std::size_t>(x)) *
                            n;
            if (!std::equal(a.pixels.begin() + static_cast<std::ptrdiff_t>(at),
                            a.pixels.begin() + static_cast<std::ptrdiff_t>(at + n),
                            b.pixels.begin() + static_cast<std::ptrdiff_t>(at)))
                first = std::min(first, y), past = std::max(past, y + 1);
        }
    return {first, past};
}

} // namespace

TEST(room_words, are_scaled_only_where_the_rooms_units_are_finer_than_the_pages) {
    using room::words_scale;
    const auto body = one_letter(12, 26, 2); // (13 units: pages of 640 x 360 in 1280 x 720)
    const screens::default_page_frame small{1280, 720, true};
    EXPECT_EQ(room::words_scale_for(small, body, {1280, 720}), (words_scale{2, 1}));
    EXPECT_TRUE(room::words_scale_for(small, body, {640, 360}).as_cut());
    EXPECT_TRUE(room::words_scale_for(small, body, {320, 180}).as_cut()) << "coarser: as cut";
    const auto plain = one_letter(8, 12, 1); // (pages of 640 x 360 in 1920 x 1080)
    const screens::default_page_frame large{1920, 1080, true};
    EXPECT_EQ(room::words_scale_for(large, plain, {1920, 1080}), (words_scale{3, 1}));
    EXPECT_EQ(room::words_scale_for(large, plain, {960, 540}), (words_scale{3, 2}));
    // (Rooms that do not divide the frame are stretched to it, and their words with them.)
    EXPECT_EQ(room::words_scale_for(large, plain, {1280, 720}), (words_scale{2, 1}));
    EXPECT_EQ(room::words_scale_for({2560, 1440, true}, plain, {1920, 1080}), (words_scale{3, 1}));
    EXPECT_EQ(room::words_scale_for(large, plain, {800, 450}), (words_scale{5, 4}));
    EXPECT_TRUE(room::words_scale_for(large, plain, {660, 371}).as_cut()) << "all but as coarse";
    EXPECT_TRUE(room::words_scale_for(large, plain, {640, 360}).as_cut());
    // (A game that is not drawn in true colour: a pixel to a unit, pages and rooms alike.)
    EXPECT_TRUE(room::words_scale_for({}, plain, {640, 360}).as_cut());
}

TEST(room_words, a_finer_font_is_drawn_at_more_units_to_its_pixels) {
    const auto cut = one_letter(12, 26, 2, true);
    const auto big = room::enlarged(cut, {2, 1});
    EXPECT_EQ(big.detail, 1);
    EXPECT_EQ(big.rows_in_units(), 26);
    EXPECT_EQ(big.glyphs, cut.glyphs) << "its own pixels, none made up";
    EXPECT_EQ(big.coverage, cut.coverage);
    const auto same = room::enlarged(cut, {});
    EXPECT_EQ(same.detail, 2);
    EXPECT_EQ(same.glyphs, cut.glyphs);
}

TEST(room_words, a_font_with_no_pixels_to_spare_has_each_made_a_block) {
    const auto cut = one_letter(10, 12, 1, true);
    const auto big = room::enlarged(cut, {3, 1});
    EXPECT_EQ(big.detail, 1);
    EXPECT_EQ(big.rows_in_units(), 36);
    EXPECT_EQ(big.advance('A'), 30);
    for (int y = 0; y < 36; ++y)
        for (int x = 0; x < 30; ++x) {
            EXPECT_EQ(ink(big, x, y), ink(cut, x / 3, y / 3)) << x << ", " << y;
            EXPECT_EQ(
                big.coverage[0][static_cast<std::size_t>(y * big.coverage_stride + x)],
                cut.coverage[0][static_cast<std::size_t>(y / 3 * cut.coverage_stride + x / 3)])
                << x << ", " << y;
        }
    // One and a half times: blocks of three, two to a unit.
    const auto wide = room::enlarged(one_letter(60, 12, 1), {9, 4});
    EXPECT_EQ(wide.advance('A'), 120) << "blocks of nine would not go into a letter's byte";
    EXPECT_EQ(wide.detail, 1);
    const auto half = room::enlarged(cut, {3, 2});
    EXPECT_EQ(half.detail, 2);
    EXPECT_EQ(half.rows_in_units(), 18);
}

TEST(room_words, a_finer_finish_of_the_font_is_used_where_it_has_the_pixels) {
    auto cut = one_letter(10, 12, 1);
    const auto fine = one_letter(20, 24, 2);
    cut.fine = std::make_shared<const content::font>(fine);
    const auto big = room::enlarged(cut, {2, 1});
    EXPECT_EQ(big.detail, 1);
    EXPECT_EQ(big.rows_in_units(), 24);
    EXPECT_EQ(big.glyphs, fine.glyphs);
}

TEST(room_words, in_a_room_of_a_pixel_to_a_unit_they_are_as_large_as_on_the_games_pages) {
    room_run shop("speech", "small-rooms", "chandlery");
    ASSERT_NE(shop.room, nullptr);
    const int cut =
        shop.run.session->font().rows(); // (in its own pixels, those of the pages' picture)
    // Words said, in a box laid out as the pack lays them out.
    room::line said;
    said.at = {640, 400};
    said.text = "Low water.";
    const auto big = room::enlarged(shop.run.session->font(), {2, 1});
    EXPECT_EQ(shop.room->speech_look(shop.run.session->renderer(), big, {}, said).text, cut);
    // The name over the window, on a bare piece of wall.
    shop.point(300, 650);
    const auto before = shop.run.session->draw(0);
    shop.point(512, 300);
    const auto after = shop.run.session->draw(0);
    ASSERT_EQ(before.width, 1280);
    const auto [top, past] = rows_changed(before, after, 380, 0, 640, 232);
    EXPECT_EQ(past - top, cut + 4) << "its letters, and the panel round them";
}

TEST(room_words, a_caption_is_as_large_too) {
    room_run shop("caption", "small-rooms", "workshop");
    ASSERT_NE(shop.room, nullptr);
    const auto before = shop.run.session->draw(0);
    room::caption said;
    said.text = "Hg";
    said.x = 640, said.y = 40;
    ASSERT_TRUE(shop.room->room().add_caption(std::move(said)));
    const auto after = shop.run.session->draw(0);
    const auto [top, past] = rows_changed(before, after, 640, 0, 740, 120);
    const int cut = shop.run.session->font().rows();
    EXPECT_GT(past - top, cut / 2) << "more than the whole line as the font is cut";
    EXPECT_LE(past - top, cut);
}

TEST(room_words, in_a_room_as_coarse_as_the_pages_they_are_as_the_font_is_cut) {
    room_run store("coarse", "small-trade", "store_room");
    ASSERT_NE(store.room, nullptr);
    store.point(2, 2);
    const auto before = store.run.session->draw(0);
    room::caption said;
    said.text = "Hg";
    said.x = 320, said.y = 20;
    ASSERT_TRUE(store.room->room().add_caption(std::move(said)));
    const auto after = store.run.session->draw(0);
    ASSERT_EQ(after.width, 1280);
    const auto [top, past] = rows_changed(before, after, 640, 0, 740, 120);
    EXPECT_GE(top, 40);
    EXPECT_LE(past, 40 + store.run.session->font().rows());
}
