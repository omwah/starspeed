// The dissolve: the original's order over 320 x 200 kept, and a picture of any other size
// dissolved over every pixel once in the same number of frames, both planes at once.
#include "games/common/screens/dissolve.h"
#include "render/two_plane_renderer.h"

#include <cstddef>
#include <cstdint>
#include <gtest/gtest.h>
#include <vector>

using namespace starspeed;
using games::screens::dissolve;

namespace {

/// The original's order, written out apart: a 16-bit Galois register with taps 0xB400 from 1,
/// values past 64,000 skipped.
std::vector<int> original_order() {
    std::vector<int> order;
    std::uint16_t lfsr = 1;
    for (int n = 0; n < 64000; ++n) {
        do {
            const bool carry = lfsr & 1;
            lfsr = static_cast<std::uint16_t>(lfsr >> 1);
            if (carry)
                lfsr ^= 0xB400;
        } while (lfsr > 64000);
        order.push_back(lfsr - 1);
    }
    return order;
}

/// How many frames `d` takes to put in every pixel, checking each comes once.
int frames_to_finish(dissolve& d) {
    std::vector<std::uint8_t> seen(static_cast<std::size_t>(d.pixels()), 0);
    int frames = 0;
    d.begin();
    while (!d.done()) {
        d.step_with([&](std::size_t at) {
            ASSERT_LT(at, seen.size());
            EXPECT_EQ(seen[at]++, 0) << "pixel " << at << " came twice";
        });
        ++frames;
    }
    for (std::size_t i = 0; i < seen.size(); ++i)
        if (seen[i] != 1)
            ADD_FAILURE() << "pixel " << i << " never came";
    return frames;
}

} // namespace

TEST(dissolve, keeps_the_originals_order_and_count_over_320_by_200) {
    const auto expected = original_order();
    for (auto d : {dissolve(), dissolve(320 * 200)}) {
        EXPECT_EQ(d.pixels_per_frame(), 0x1C9);
        std::vector<int> shown(64000, 0), target(64000);
        for (int i = 0; i < 64000; ++i)
            target[static_cast<std::size_t>(i)] = i + 1;
        d.begin();
        // A frame at a time, as the screens step it: the pixels come in the original's order.
        std::size_t next = 0;
        int frames = 0;
        while (!d.done()) {
            d.step(shown, target);
            ++frames;
            for (; next < expected.size() && shown[static_cast<std::size_t>(expected[next])];
                 ++next) {
            }
        }
        EXPECT_EQ(next, expected.size());
        EXPECT_EQ(frames, dissolve::frames);
        // And told one by one.
        d.begin();
        for (const int at : expected)
            ASSERT_EQ(d.next(), at);
        EXPECT_EQ(d.next(), -1);
    }
    EXPECT_EQ(dissolve::frames, 141);
}

TEST(dissolve, a_1280_by_720_picture_comes_in_over_every_pixel_in_as_many_frames) {
    dissolve d(1280 * 720);
    EXPECT_EQ(frames_to_finish(d), dissolve::frames);
}

TEST(dissolve, other_sizes_visit_every_pixel_once) {
    for (const int pixels : {1, 2, 3, 7, 640 * 400, 640 * 360, 960 * 600, (1 << 20) - 1, 1 << 20}) {
        dissolve d(pixels);
        EXPECT_LE(frames_to_finish(d), dissolve::frames) << pixels;
    }
    // Every width of register up to 22 bits runs through all its values (each width's whole
    // range is a picture of 2^bits - 1 pixels).
    for (int bits = 2; bits <= 22; ++bits) {
        dissolve d((1 << bits) - 1);
        EXPECT_LE(frames_to_finish(d), dissolve::frames) << bits << " bits";
    }
}

TEST(dissolve, moves_both_planes_and_the_marks_of_a_mixed_frame) {
    // The old frame all indexed; the new one RGBA on its left half.
    render::two_plane_renderer from(2, {40, 20, core::layout_space::pixel_shape::square});
    from.clear(0, 3);
    auto shown = from.planes();
    render::two_plane_renderer to(2, {40, 20, core::layout_space::pixel_shape::square});
    to.clear(0, 5);
    content::image half;
    half.width = 20, half.height = 20, half.format = content::pixel_format::rgba8;
    half.pixels.assign(20 * 20 * 4, 200);
    to.draw_sprite({}, 0, 0, half);
    const auto target = to.planes();
    dissolve d(shown.width * shown.height);
    d.begin();
    int frames = 0;
    while (!d.done()) {
        d.step_with([&](std::size_t at) { shown.copy_pixel(target, at); });
        ++frames;
    }
    EXPECT_EQ(frames, dissolve::frames);
    EXPECT_EQ(shown.index, target.index);
    EXPECT_EQ(shown.indexed, target.indexed);
    EXPECT_EQ(shown.rgba, target.rgba);
}

TEST(dissolve, steps_a_frames_share_of_the_picture_by_default) {
    dissolve d(1280 * 720);
    std::vector<std::uint8_t> shown(1280 * 720, 0), target(1280 * 720, 1);
    d.begin();
    int frames = 0;
    while (!d.done()) {
        d.step(shown, target);
        ++frames;
    }
    EXPECT_EQ(frames, dissolve::frames);
    for (const auto pixel : shown)
        ASSERT_EQ(pixel, 1);
}
