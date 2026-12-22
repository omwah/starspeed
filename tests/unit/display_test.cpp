// How a game is shown: the framed truecolour presentation (screens in different spaces all fill one
// frame), the renderer that follows each screen's space, and the pointer in a space.
#include "games/common/preferences.h"
#include "games/common/present/mesh_painter.h"
#include "games/common/present/original_presentation.h"
#include "games/common/present/presentation.h"
#include "games/common/session.h"
#include "games/common/ui/screen.h"
#include "games/common/ui/ui.h"
#include "render/two_plane_renderer.h"

#include <cstddef>
#include <cstdint>
#include <gtest/gtest.h>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

using namespace starspeed;
using namespace starspeed::games;

namespace {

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

/// A screen of a space of its own that fills its last unit with a colour of its own and notes where
/// it sees the pointer.
class space_screen final : public ui::screen {
public:
    space_screen(int width, int height, render::color_index colour, std::pair<int, int>& seen)
        : space_{width, height, core::layout_space::pixel_shape::square}, colour_(colour),
          seen_(seen) {}
    std::string_view name() const override { return "space"; }
    core::layout_space layout() const override { return space_; }
    ui::screen_action update(ui::screen_context& ctx) override {
        seen_ = {ctx.input.pointer_x(), ctx.input.pointer_y()};
        return ui::screen_action::none();
    }
    void draw(ui::screen_context& ctx) override {
        ctx.renderer.clear(0, 241);
        ctx.renderer.fill_rect({}, {colour_}, {space_.width - 1, space_.height - 1, 1, 1});
    }

private:
    core::layout_space space_;
    render::color_index colour_;
    std::pair<int, int>& seen_;
};

/// The colour of pixel (x, y) of a shown RGBA frame, as a number (r, g, b in the three low bytes).
std::uint32_t pixel(const content::image& frame, int x, int y) {
    const auto at = (static_cast<std::size_t>(y) * static_cast<std::size_t>(frame.width) +
                     static_cast<std::size_t>(x)) *
                    4;
    return (static_cast<std::uint32_t>(frame.pixels[at]) << 16) |
           (static_cast<std::uint32_t>(frame.pixels[at + 1]) << 8) | frame.pixels[at + 2];
}

} // namespace

TEST(framed_presentation,
     a_space_of_960_by_540_and_one_of_1920_by_1080_both_fill_a_frame_of_1920_by_1080) {
    EXPECT_EQ(present::pixels_per_unit_filling(1920, 1080, {960, 540}), 2);
    EXPECT_EQ(present::pixels_per_unit_filling(1920, 1080, {1920, 1080}), 1);
    EXPECT_EQ(present::pixels_per_unit_filling(1920, 1080, {320, 200}),
              5); // (the smaller fit: 6 across, 5 down)
    EXPECT_EQ(present::pixels_per_unit_filling(1920, 1080, {1280, 720}),
              1); // (one whole pixel; the rest bare)
    EXPECT_EQ(present::pixels_per_unit_filling(1920, 1080, {4000, 4000}), 1); // (never below one)

    auto drawing = present::make_framed_presentation(1920, 1080, {});
    EXPECT_TRUE(drawing->wants_gpu());
    EXPECT_EQ(drawing->pixels_per_unit({960, 540}), 2);
    EXPECT_EQ(drawing->pixels_per_unit({1920, 1080}), 1);

    session s{small_font(), ui::default_bindings(), {}, drawing.get()};
    std::pair<int, int> seen_first{}, seen_second{};
    s.screens().push(std::make_unique<space_screen>(960, 540, 250, seen_first));
    {
        const auto& frame = s.draw();
        EXPECT_EQ(frame.width, 1920);
        EXPECT_EQ(frame.height, 1080);
        // (The last unit is two pixels each way, in the corner of the frame.)
        const auto drawn = pixel(frame, 1919, 1079);
        EXPECT_EQ(pixel(frame, 1918, 1078), drawn);
        EXPECT_NE(pixel(frame, 1917, 1077), drawn);
        EXPECT_NE(pixel(frame, 0, 0), drawn);
    }
    s.screens().push(std::make_unique<space_screen>(1920, 1080, 250, seen_second));
    {
        const auto& frame = s.draw();
        EXPECT_EQ(frame.width, 1920);
        EXPECT_EQ(frame.height, 1080);
        const auto drawn = pixel(frame, 1919, 1079);
        EXPECT_NE(pixel(frame, 1918, 1078), drawn) << "a unit is one pixel here";
        EXPECT_NE(pixel(frame, 1919, 1078), drawn);
    }
    // The pointer is told in the units of the screen on display, from the pixels of the frame.
    s.feed({input::input_event::kind::pointer, {}, false, 1919, 1079});
    s.tick();
    EXPECT_EQ(seen_second, (std::pair{1919, 1079}));
    // Back to the first screen: the frame is as before, and so are the pointer's units.
    s.screens().pop();
    s.tick();
    EXPECT_EQ(seen_first, (std::pair{959, 539}));
    EXPECT_EQ(s.draw().width, 1920);
    EXPECT_EQ(s.draw().height, 1080);
    EXPECT_EQ(pixel(s.draw(), 1919, 1079), pixel(s.draw(), 1918, 1078));
}

TEST(framed_presentation, a_space_that_does_not_divide_the_frame_is_shown_at_the_pixels_that_fit) {
    auto drawing = present::make_framed_presentation(1920, 1080, {});
    session s{small_font(), ui::default_bindings(), {}, drawing.get()};
    std::pair<int, int> seen{};
    s.screens().push(std::make_unique<space_screen>(1280, 720, 250, seen));
    EXPECT_EQ(s.draw().width, 1280);
    EXPECT_EQ(s.draw().height, 720);
}

TEST(framed_presentation, the_original_games_presentation_is_a_pixel_to_a_unit_in_every_space) {
    auto drawing = present::make_original_presentation();
    for (const core::layout_space space :
         {core::layout_space{}, core::layout_space{960, 540}, core::layout_space{1920, 1080}})
        EXPECT_EQ(drawing->pixels_per_unit(space), 1);
    EXPECT_FALSE(drawing->wants_gpu());
    session s{small_font(), ui::default_bindings(), {}, drawing.get()};
    EXPECT_EQ(s.draw().width, 320);
    EXPECT_EQ(s.draw().height, 200);
}

TEST(framed_presentation, the_originals_picture_does_not_follow_the_window_size_in_the_settings) {
    // (The window's size is the platform's: what the screens draw is the same whatever the settings
    // say.)
    std::vector<content::image> frames;
    for (const int scale : {1, 3, 7}) {
        settings::settings values;
        values.video.scale = scale;
        values.video.window_percent = scale == 3 ? 0 : 150;
        auto drawing = present::make_original_presentation();
        session s{small_font(), ui::default_bindings(), {}, drawing.get()};
        s.set_preferences(std::make_shared<preferences>(values));
        std::pair<int, int> seen{};
        s.screens().push(std::make_unique<space_screen>(320, 200, 250, seen));
        frames.push_back(s.draw());
    }
    EXPECT_EQ(frames[0].width, 320);
    EXPECT_EQ(frames[0].height, 200);
    EXPECT_TRUE(frames[0].pixels == frames[1].pixels);
    EXPECT_TRUE(frames[0].pixels == frames[2].pixels);
}
