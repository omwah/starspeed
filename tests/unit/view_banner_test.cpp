// The name banner (games/common/screens/view_banner.h): a label for a time, counted in the ticks
// it is stepped through, drawn at the top right of a picture. It knows nothing of the views.
#include "cockpit_test_assets.h"
#include "games/common/screens/view_banner.h"
#include "render/indexed_renderer.h"

#include <algorithm>
#include <gtest/gtest.h>
#include <string>
#include <vector>

namespace {

using namespace starspeed;
using namespace starspeed::games::screens;

constexpr int across = 320, down = 200;

core::layout_space space() {
    core::layout_space s;
    s.width = across;
    s.height = down;
    return s;
}

/// The pixels of a picture of the banner drawn on an empty screen.
content::image drawn(const view_banner& banner, const banner_look& look, int width = across,
                     const content::font& font = test::block_font()) {
    render::indexed_renderer r(space());
    r.clear(0, 0);
    banner.draw(r, font, width, look);
    return r.snapshot();
}

int count_of(const content::image& f, int c) {
    return static_cast<int>(
        std::count(f.pixels.begin(), f.pixels.end(), static_cast<std::uint8_t>(c)));
}

int pixel(const content::image& f, int x, int y) {
    return f.pixels[static_cast<std::size_t>(y) * static_cast<std::size_t>(f.width) +
                    static_cast<std::size_t>(x)];
}

banner_look plain() {
    banner_look look;
    look.colour = 77;
    look.shadow = -1;
    look.margin = 4;
    return look;
}

} // namespace

TEST(view_banner, it_is_down_until_shown_stays_for_its_duration_and_goes) {
    view_banner banner;
    banner.set_duration(5);
    EXPECT_FALSE(banner.visible());
    banner.step();
    EXPECT_FALSE(banner.visible());
    banner.show("CHASE");
    EXPECT_TRUE(banner.visible());
    EXPECT_EQ(banner.label(), "CHASE");
    EXPECT_EQ(banner.ticks_left(), 5);
    for (int i = 4; i >= 1; --i) {
        banner.step();
        EXPECT_TRUE(banner.visible()) << i;
        EXPECT_EQ(banner.ticks_left(), i);
    }
    banner.step();
    EXPECT_FALSE(banner.visible());
    EXPECT_EQ(banner.ticks_left(), 0);
    EXPECT_EQ(banner.label(), "");
    banner.step(); // (stepping a banner that is down does nothing)
    EXPECT_EQ(banner.ticks_left(), 0);
}

TEST(view_banner, showing_again_replaces_the_name_and_begins_the_time_again) {
    view_banner banner;
    banner.set_duration(10);
    banner.show("ONE");
    for (int i = 0; i < 6; ++i)
        banner.step();
    EXPECT_EQ(banner.ticks_left(), 4);
    banner.show("TWO");
    EXPECT_EQ(banner.label(), "TWO");
    EXPECT_EQ(banner.ticks_left(), 10);
    // A new duration is for the next showing; one that is up keeps what it has.
    banner.set_duration(3);
    EXPECT_EQ(banner.ticks_left(), 10);
    banner.show("THREE");
    EXPECT_EQ(banner.ticks_left(), 3);
    EXPECT_EQ(banner.duration(), 3);
    banner.set_duration(0); // (at least a tick)
    EXPECT_EQ(banner.duration(), 1);
}

TEST(view_banner, an_empty_name_puts_nothing_up_and_takes_down_what_was) {
    view_banner banner;
    banner.show("A");
    banner.show("");
    EXPECT_FALSE(banner.visible());
    banner.show("B");
    EXPECT_TRUE(banner.visible());
    banner.hide();
    EXPECT_FALSE(banner.visible());
    EXPECT_EQ(banner.label(), "");
}

TEST(view_banner, it_is_drawn_against_the_top_right_corner_and_not_when_it_is_down) {
    view_banner banner;
    const auto look = plain();
    EXPECT_EQ(count_of(drawn(banner, look), 77), 0);
    banner.show("AB");
    const auto picture = drawn(banner, look);
    // Two letters of the test font: 3 pixels wide and a gap, 5 rows. The right edge of the text's
    // box is 4 pixels in from the picture's, the top 4 down.
    render::indexed_renderer r(space());
    const auto font = test::block_font();
    const int width = r.text_width(font, "AB");
    EXPECT_EQ(count_of(picture, 77), 2 * 3 * 5);
    int left = across, right = -1, top = down, bottom = -1;
    for (int y = 0; y < down; ++y)
        for (int x = 0; x < across; ++x)
            if (pixel(picture, x, y) == 77)
                left = std::min(left, x), right = std::max(right, x), top = std::min(top, y),
                bottom = std::max(bottom, y);
    EXPECT_EQ(left, across - 4 - width);
    EXPECT_EQ(top, 4);
    EXPECT_EQ(bottom, 4 + 4);
    EXPECT_LE(right, across - 4 - 1);
    EXPECT_GT(right, across - 4 - 1 - 2 * 4);
    // The margin moves it.
    auto roomy = look;
    roomy.margin = 12;
    const auto moved = drawn(banner, roomy);
    int moved_top = down, moved_left = across;
    for (int y = 0; y < down; ++y)
        for (int x = 0; x < across; ++x)
            if (pixel(moved, x, y) == 77)
                moved_top = std::min(moved_top, y), moved_left = std::min(moved_left, x);
    EXPECT_EQ(moved_top, 12);
    EXPECT_EQ(moved_left, across - 12 - width);
}

TEST(view_banner, a_shadow_is_a_pixel_down_and_right_and_an_outline_is_all_round_and_replaces_it) {
    view_banner banner;
    banner.show("I");
    auto look = plain();
    look.shadow = 33;
    const auto shadowed = drawn(banner, look);
    EXPECT_EQ(count_of(shadowed, 77), 3 * 5);
    // The shadow shows where the letters do not cover it: a row below and a column to the right.
    EXPECT_EQ(count_of(shadowed, 33), 3 + 5 - 1);
    look.shadow = -1;
    look.outline = 44;
    const auto outlined = drawn(banner, look);
    EXPECT_EQ(count_of(outlined, 77), 3 * 5);
    EXPECT_EQ(count_of(outlined, 44), 2 * (3 + 2) + 2 * 5);
    // (An outline given with a shadow is the outline's: the shadow is not drawn.)
    look.shadow = 33;
    EXPECT_EQ(count_of(drawn(banner, look), 33), 0);
}

namespace {
/// The block font with only the capital letters (no lowercase, no full stop).
content::font capitals_font() {
    auto f = test::block_font();
    f.glyphs.erase(f.glyphs.begin(), f.glyphs.begin() + ('A' - f.first_char));
    f.glyphs.resize(26);
    f.first_char = 'A';
    f.glyph_count = 26;
    return f;
}
} // namespace

TEST(view_banner,
     a_name_wider_than_the_room_is_cut_short_at_its_end_with_dots_if_the_font_has_them) {
    view_banner banner;
    banner.show("ABCDEFGHIJ");
    const auto look = plain();
    // 40 pixels across leaves 32 for the letters: eight glyphs of 4 pixels, the last gap and all.
    // A font with the full stop shows five letters and three dots; one without it, eight letters.
    view_banner dotted;
    dotted.show("ABCDE...");
    EXPECT_EQ(drawn(banner, look, 40).pixels, drawn(dotted, look, 40).pixels);
    const auto capitals = capitals_font();
    view_banner plain_cut;
    plain_cut.show("ABCDEFGH");
    EXPECT_EQ(drawn(banner, look, 40, capitals).pixels,
              drawn(plain_cut, look, 40, capitals).pixels);
    EXPECT_EQ(count_of(drawn(banner, look, 40, capitals), 77), 8 * 3 * 5);
    // A picture with no room draws nothing.
    EXPECT_EQ(count_of(drawn(banner, look, 6), 77), 0);
}

TEST(view_banner, a_cut_at_a_space_leaves_no_gap_before_the_dots) {
    view_banner banner, dotted;
    banner.show("ABCD EFGHIJ");
    dotted.show("ABCD...");
    // 40 pixels across leaves room for eight glyphs: "ABCD " and the three dots.
    EXPECT_EQ(drawn(banner, plain(), 40).pixels, drawn(dotted, plain(), 40).pixels);
}

TEST(view_banner,
     a_letter_the_font_lacks_is_drawn_in_capitals_and_a_character_it_lacks_is_left_out) {
    const auto look = plain();
    const auto capitals = capitals_font();
    view_banner lower, upper, dashed, without;
    lower.show("chase");
    upper.show("CHASE");
    EXPECT_EQ(drawn(lower, look, across, capitals).pixels,
              drawn(upper, look, across, capitals).pixels);
    EXPECT_GT(count_of(drawn(lower, look, across, capitals), 77), 0);
    dashed.show("CRAFT-SIDE 2");
    without.show("CRAFTSIDE");
    EXPECT_EQ(drawn(dashed, look, across, capitals).pixels,
              drawn(without, look, across, capitals).pixels);
}

TEST(view_banner, the_letters_dim_in_steps_over_the_last_ticks_and_go_at_the_end) {
    view_banner banner;
    banner.set_duration(20);
    banner.show("A");
    auto look = plain();
    look.dims = 3;
    look.dim = {70, 60, 50};
    look.fade_ticks = 6;
    std::vector<int> shown;
    while (banner.visible()) {
        const auto picture = drawn(banner, look);
        for (const int entry : {77, 70, 60, 50})
            if (count_of(picture, entry) > 0)
                shown.push_back(entry);
        banner.step();
    }
    // Fourteen ticks at the colour, then two each at the three dimmer entries, in order.
    ASSERT_EQ(shown.size(), 20u);
    for (std::size_t i = 0; i < 14; ++i)
        EXPECT_EQ(shown[i], 77) << i;
    const std::vector<int> ramp{70, 70, 60, 60, 50, 50};
    for (std::size_t i = 0; i < 6; ++i)
        EXPECT_EQ(shown[14 + i], ramp[i]) << i;
    // With no dimmer entries the letters stay as they are to the end.
    banner.show("A");
    auto none = plain();
    none.fade_ticks = 6;
    int at_colour = 0;
    while (banner.visible()) {
        at_colour += count_of(drawn(banner, none), 77) > 0;
        banner.step();
    }
    EXPECT_EQ(at_colour, 20);
}
