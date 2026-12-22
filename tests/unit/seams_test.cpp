// Screens of other sizes, drawn with several pixels to a unit: what a screen sees and does is told
// in its own units, whatever the picture's size.
#include "assets/test_presentations.h"
#include "games/common/present/original_presentation.h"
#include "games/common/screens/dissolve_into.h"
#include "games/common/session.h"

#include <gtest/gtest.h>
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

/// What a screen saw: where the pointer was, how far it had moved, and how wide it measured a line.
struct sight {
    int x = -1, y = -1, dx = 0, width = 0;
    std::vector<int> corners; ///< the corner hit by each click, 0-3 from the top left, row by row
};

/// A screen of `space` with a box in each corner.
class corners_screen final : public ui::screen {
public:
    corners_screen(core::layout_space space, sight& seen) : space_(space), seen_(seen) {}
    std::string_view name() const override { return "corners"; }
    core::layout_space layout() const override { return space_; }
    ui::screen_action update(ui::screen_context& ctx) override {
        seen_.x = ctx.input.pointer_x(), seen_.y = ctx.input.pointer_y();
        seen_.dx = ctx.input.pointer_dx();
        seen_.width = ctx.renderer.text_width(ctx.font, "CORNERS");
        if (ctx.input.code_pressed("mouse:left")) {
            const bool right = seen_.x >= space_.width - box, low = seen_.y >= space_.height - box;
            if ((right || seen_.x < box) && (low || seen_.y < box))
                seen_.corners.push_back((low ? 2 : 0) + (right ? 1 : 0));
        }
        return ui::screen_action::none();
    }
    void draw(ui::screen_context& ctx) override {
        ctx.renderer.clear(0, 1);
        for (const int x : {0, space_.width - box})
            for (const int y : {0, space_.height - box})
                ctx.renderer.fill_rect({}, {2}, {x, y, box, box});
        render::text_style style;
        ctx.renderer.draw_text({}, ctx.font, style, space_.width / 2, space_.height / 2, "CORNERS");
        ctx.renderer.line({}, {3}, 0, 0, space_.width - 1, space_.height - 1);
    }

private:
    static constexpr int box = 8;
    core::layout_space space_;
    sight& seen_;
};

void point(session& s, int x, int y) {
    s.feed({input::input_event::kind::pointer, {}, false, x, y});
}

void click(session& s) {
    s.feed({input::input_event::kind::button, "mouse:left", true, 0, 0});
    s.tick();
    s.feed({input::input_event::kind::button, "mouse:left", false, 0, 0});
}

} // namespace

TEST(seams, a_screen_of_any_size_sees_the_same_however_many_pixels_make_a_unit) {
    for (const core::layout_space space :
         {core::layout_space{640, 360, core::layout_space::pixel_shape::square},
          core::layout_space{1280, 720, core::layout_space::pixel_shape::square}}) {
        std::vector<content::image> pictures;
        std::vector<int> widths;
        for (const int per_unit : {1, 2, 4}) {
            std::vector<std::string> drawn;
            starspeed::test::test_presentation drawing(present::make_original_presentation(),
                                                       per_unit, drawn);
            session s(small_font(), ui::default_bindings(), {}, &drawing);
            sight seen;
            s.screens().push(std::make_unique<corners_screen>(space, seen));
            // The first and the last pixel of each corner, and one that lies just outside the last
            // box.
            const int w = space.width * per_unit, h = space.height * per_unit;
            for (const auto& [x, y] :
                 {std::pair{0, 0}, std::pair{w - 1, 0}, std::pair{0, h - 1},
                  std::pair{w - 1, h - 1}, std::pair{w - 8 * per_unit - 1, h - 1}}) {
                point(s, x, y);
                click(s);
            }
            EXPECT_EQ(seen.corners, (std::vector<int>{0, 1, 2, 3}))
                << space.width << " at " << per_unit;
            EXPECT_EQ(seen.x, space.width - 9);
            // Beyond the picture is its edge.
            point(s, w + 100, -100);
            s.tick();
            EXPECT_EQ(seen.x, space.width - 1);
            EXPECT_EQ(seen.y, 0);
            point(s, w + 100 - 3 * per_unit, -100);
            s.tick();
            EXPECT_EQ(seen.dx, -3);
            widths.push_back(seen.width);
            const auto& shown = s.draw();
            ASSERT_EQ(shown.width, w);
            ASSERT_EQ(shown.height, h);
            content::image units = shown;
            units.width = space.width, units.height = space.height;
            units.pixels.clear();
            for (int y = 0; y < space.height; ++y)
                for (int x = 0; x < space.width; ++x)
                    units.pixels.push_back(
                        shown.pixels[static_cast<std::size_t>(y * per_unit * w + x * per_unit)]);
            pictures.push_back(std::move(units));
        }
        EXPECT_EQ(widths, (std::vector<int>(3, widths.front())));
        EXPECT_EQ(pictures[1].pixels, pictures[0].pixels);
        EXPECT_EQ(pictures[2].pixels, pictures[0].pixels);
    }
}

TEST(seams, a_dissolve_takes_the_next_picture_a_pixel_to_a_unit) {
    content::image from;
    from.width = 320, from.height = 200;
    from.format = content::pixel_format::indexed8;
    from.pixels.assign(64000, 5);
    from.pal = content::palette{};
    std::vector<std::vector<std::uint8_t>> runs;
    for (const int per_unit : {1, 2}) {
        std::vector<std::string> drawn;
        starspeed::test::test_presentation drawing(present::make_original_presentation(), per_unit,
                                                   drawn);
        session s(small_font(), ui::default_bindings(), {}, &drawing);
        sight seen;
        s.screens().push(std::make_unique<screens::dissolve_into>(
            from, std::make_unique<corners_screen>(core::layout_space{}, seen), 0, 100000));
        std::vector<std::uint8_t> frames;
        const int ticks = 64000 / screens::dissolve::per_frame + 5;
        for (int t = 0; t < ticks; ++t) {
            s.tick();
            const auto& shown = s.draw();
            ASSERT_EQ(shown.width, 320 * per_unit);
            for (int y = 0; y < 200; ++y)
                for (int x = 0; x < 320; ++x)
                    frames.push_back(shown.pixels[static_cast<std::size_t>(
                        y * per_unit * shown.width + x * per_unit)]);
        }
        EXPECT_EQ(frames[frames.size() - 64000 + 7], 2) << "the next screen's corner has come in";
        runs.push_back(std::move(frames));
    }
    EXPECT_EQ(runs[0], runs[1]);
}
