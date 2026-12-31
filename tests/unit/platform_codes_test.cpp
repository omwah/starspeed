#include "content/convert.h"
#include "games/common/ui/ui.h"
#include "platform/codes.h"
#include "platform/window_size.h"

#include <gtest/gtest.h>
#include <set>
#include <string>

using namespace starspeed;

TEST(make_code, lowercases_and_replaces_separators) {
    EXPECT_EQ(platform::make_code("key", "Left Shift"), "key:left_shift");
    EXPECT_EQ(platform::make_code("key", "Space"), "key:space");
    EXPECT_EQ(platform::make_code("pad", "dpad_up"), "pad:dpad_up");
    EXPECT_EQ(platform::make_code("key", "Keypad-5"), "key:keypad_5");
}

TEST(make_code, a_code_is_told_from_what_no_device_gives) {
    for (const auto whole = games::ui::default_bindings();
         const auto& [action, codes] : whole.all())
        for (const auto& code : codes)
            EXPECT_TRUE(platform::is_code(code)) << action << ' ' << code;
    for (const char* code : {"key:keypad_8", "pad:left_trigger", "mouse:wheel_up"})
        EXPECT_TRUE(platform::is_code(code)) << code;
    for (const char* code : {"key:W", "key:left shift", "key:page-up", "key:", "key", "", "w",
                             "pad:a", "mouse:1", "pen:tip"})
        EXPECT_FALSE(platform::is_code(code)) << code;
}

TEST(pad_button_name, every_gamepad_button_bound_by_default_is_one_the_platform_produces) {
    std::set<std::string> produced;
    for (int n = 0; n < 32; ++n)
        if (const auto name = platform::pad_button_name(n); !name.empty())
            produced.insert(platform::make_code("pad", name));
    // (And the pushes of the right stick and the triggers.)
    platform::axis_pushes held;
    std::vector<input::input_event> pushes;
    for (const int axis : {2, 3, 4, 5})
        for (const int value : {-32768, 32767})
            platform::axis_events(held, axis, value, pushes);
    for (const auto& e : pushes)
        produced.insert(e.code);
    EXPECT_EQ(platform::make_code("pad", platform::pad_button_name(0)), "pad:south");
    const auto defaults = games::ui::default_bindings();
    int bound = 0;
    for (const auto& [action, codes] : defaults.all())
        for (const auto& code : codes)
            if (code.starts_with("pad:")) {
                EXPECT_TRUE(produced.contains(code)) << action << " is bound to " << code;
                ++bound;
            }
    EXPECT_GT(bound, 8);
}

TEST(wheel_events, makes_a_press_and_a_release_for_each_whole_notch_and_keeps_the_rest) {
    using input::input_event;
    std::vector<input_event> out;
    float rest = 0;
    platform::wheel_events(rest, 2.5f, out);
    ASSERT_EQ(out.size(), 4u);
    for (std::size_t i = 0; i < out.size(); ++i) {
        EXPECT_EQ(out[i].type, input_event::kind::button);
        EXPECT_EQ(out[i].code, "mouse:wheel_up");
        EXPECT_EQ(out[i].pressed, i % 2 == 0);
    }
    out.clear();
    platform::wheel_events(rest, 0.25f, out);
    EXPECT_TRUE(out.empty()) << "three quarters of a notch so far";
    platform::wheel_events(rest, 0.25f, out);
    ASSERT_EQ(out.size(), 2u);
    EXPECT_EQ(out[0].code, "mouse:wheel_up");
    out.clear();
    platform::wheel_events(rest, -1.0f, out);
    ASSERT_EQ(out.size(), 2u);
    EXPECT_EQ(out[0].code, "mouse:wheel_down");
    EXPECT_TRUE(out[0].pressed);
    EXPECT_FALSE(out[1].pressed);
    out.clear();
    // A part of a notch one way is forgotten when the wheel turns the other.
    platform::wheel_events(rest, 0.75f, out);
    platform::wheel_events(rest, -0.5f, out);
    EXPECT_TRUE(out.empty());
    platform::wheel_events(rest, -0.5f, out);
    ASSERT_EQ(out.size(), 2u);
    EXPECT_EQ(out[0].code, "mouse:wheel_down");
}

TEST(wheel_events, a_touchpads_small_steps_make_one_notch_for_each_whole_one_and_no_more) {
    std::vector<input::input_event> out;
    float rest = 0;
    // A gentle swipe: forty steps of an eighth of a notch, each its own event.
    for (int i = 0; i < 40; ++i) {
        const auto before = out.size();
        platform::wheel_events(rest, -0.125f, out);
        EXPECT_LE(out.size() - before, 2u) << "never more than one notch for a step";
    }
    EXPECT_EQ(out.size(), 10u) << "five notches in all, down and up for each";
    for (const auto& e : out)
        EXPECT_EQ(e.code, "mouse:wheel_down");
    // A finger that trembles to and fro makes none.
    out.clear();
    rest = 0;
    for (int i = 0; i < 40; ++i)
        platform::wheel_events(rest, i % 2 ? -0.125f : 0.125f, out);
    EXPECT_TRUE(out.empty());
}

TEST(to_rgba, expands_indexed_with_own_palette) {
    content::image i;
    i.width = 2;
    i.height = 1;
    i.pixels = {0, 3};
    content::palette p;
    p.colors[3] = {10, 20, 30};
    i.pal = p;
    auto out = content::to_rgba(i);
    ASSERT_TRUE(out);
    EXPECT_EQ(out->format, content::pixel_format::rgba8);
    EXPECT_EQ(out->pixels, (std::vector<std::uint8_t>{0, 0, 0, 255, 10, 20, 30, 255}));
}

TEST(to_rgba, uses_fallback_palette_and_reports_missing) {
    content::image i;
    i.width = 1;
    i.height = 1;
    i.pixels = {1};
    EXPECT_FALSE(content::to_rgba(i));
    content::palette fb;
    fb.colors[1] = {1, 2, 3};
    auto out = content::to_rgba(i, &fb);
    ASSERT_TRUE(out);
    EXPECT_EQ(out->pixels, (std::vector<std::uint8_t>{1, 2, 3, 255}));
}

TEST(to_rgba, passes_rgba_through_and_rejects_bad_sizes) {
    content::image i;
    i.width = 1;
    i.height = 1;
    i.format = content::pixel_format::rgba8;
    i.pixels = {9, 8, 7, 6};
    EXPECT_EQ(content::to_rgba(i)->pixels, i.pixels);
    i.pixels.pop_back();
    EXPECT_FALSE(content::to_rgba(i));
}

TEST(window_size,
     the_originals_windows_are_whole_multiples_of_320_by_200_whatever_percent_is_unused) {
    for (int scale = 1; scale <= 8; ++scale)
        EXPECT_EQ(platform::window_size(320, 200, scale, 0),
                  (platform::window_extent{320 * scale, 200 * scale}));
}

TEST(window_size, a_scale_is_held_to_what_the_display_holds_in_the_shape_shown) {
    // A 1920 x 1080 display: five times 320 x 200 fits (1600 x 1000), five times 320 x 240
    // (1600 x 1200) does not, four times does.
    EXPECT_EQ(platform::fitting_scale(5, 320, 200, 1920, 1080), 5);
    EXPECT_EQ(platform::fitting_scale(5, 320, 240, 1920, 1080), 4);
    EXPECT_EQ(platform::fitting_scale(3, 320, 240, 1920, 1080), 3);
    EXPECT_EQ(platform::fitting_scale(0, 320, 240, 1920, 1080), 1);
    // A room smaller than the picture still has one; one not known holds nothing back.
    EXPECT_EQ(platform::fitting_scale(4, 320, 240, 300, 200), 1);
    EXPECT_EQ(platform::fitting_scale(7, 320, 240, 0, 0), 7);
    EXPECT_EQ(platform::fitting_scale(40, 320, 200, 100000, 100000), 16);
}

TEST(window_size, a_percent_takes_the_place_of_the_scale_and_rounds_to_a_pixel) {
    EXPECT_EQ(platform::window_size(1920, 1080, 3, 50), (platform::window_extent{960, 540}));
    EXPECT_EQ(platform::window_size(1920, 1080, 1, 100), (platform::window_extent{1920, 1080}));
    EXPECT_EQ(platform::window_size(1920, 1080, 3, 75), (platform::window_extent{1440, 810}));
    EXPECT_EQ(platform::window_size(1000, 563, 1, 25), (platform::window_extent{250, 141}));
    EXPECT_EQ(platform::window_size(1, 1, 1, 25), (platform::window_extent{1, 1}));
}

TEST(window_size, the_largest_percent_is_what_the_room_holds_in_the_shape_of_the_picture) {
    EXPECT_EQ(platform::largest_percent(1920, 1080, 1920, 1080), 100);
    EXPECT_EQ(platform::largest_percent(1920, 1080, 1280, 1000), 66); // (width limits)
    EXPECT_EQ(platform::largest_percent(1920, 1080, 3840, 540), 50);  // (height limits)
    EXPECT_EQ(platform::largest_percent(1920, 1080, 10, 10), 1);
    EXPECT_EQ(platform::largest_percent(320, 200, 9999, 9999), 400);
    EXPECT_EQ(platform::largest_percent(0, 0, 100, 100), 1);
}

TEST(axis_events,
     the_right_stick_and_the_triggers_are_buttons_pushed_half_way_and_let_go_at_a_third) {
    platform::axis_pushes held;
    const auto push = [&](int axis, int value) {
        std::vector<input::input_event> out;
        platform::axis_events(held, axis, value, out);
        std::string said;
        for (const auto& e : out)
            said += (e.pressed ? "+" : "-") + e.code + " ";
        return said;
    };
    EXPECT_EQ(push(2, -9000), "");
    EXPECT_EQ(push(2, -20000), "+pad:right_stick_left ");
    EXPECT_EQ(push(2, -30000), "") << "held once";
    EXPECT_EQ(push(2, -12000), "") << "a stick that trembles about half way is held";
    EXPECT_EQ(push(2, 32767), "-pad:right_stick_left +pad:right_stick_right ");
    EXPECT_EQ(push(2, 0), "-pad:right_stick_right ");
    EXPECT_EQ(push(3, -32768), "+pad:right_stick_up ");
    EXPECT_EQ(push(3, 32767), "-pad:right_stick_up +pad:right_stick_down ");
    EXPECT_EQ(push(4, 32767), "+pad:left_trigger ");
    EXPECT_EQ(push(5, 32767), "+pad:right_trigger ");
    EXPECT_EQ(push(0, 32767), "") << "the left stick is a stick";
}
