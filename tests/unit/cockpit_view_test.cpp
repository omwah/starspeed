// The cockpit's picture in full colour (games/common/screens/cockpit_view.h): seen where the
// cockpit put together still is its palette picture, and under all that is live.
#include "content/content.h"
#include "games/common/screens/cockpit_compositor.h"
#include "games/common/screens/cockpit_view.h"
#include "render/indexed_renderer.h"
#include "render/two_plane_renderer.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <gtest/gtest.h>
#include <memory>
#include <vector>

namespace {

using namespace starspeed;
using namespace starspeed::games::screens;

constexpr core::layout_space space{16, 8};
constexpr cockpit_rect window{4, 1, 8, 4};
constexpr std::uint8_t panel = 7, glow = 30, lamp = 9;
constexpr content::rgb painted{200, 40, 30};

/// The palette picture: all `panel`, but for one unit in the glow's entry.
std::shared_ptr<content::image> palette_picture() {
    auto out = std::make_shared<content::image>();
    out->width = space.width, out->height = space.height;
    out->pixels.assign(static_cast<std::size_t>(space.width) * space.height, panel);
    out->pixels[2] = glow;
    out->pal.emplace();
    return out;
}

/// The same in full colour, of `scale` pixels to a unit, all `painted`.
std::shared_ptr<content::image> full_picture(int scale) {
    auto out = std::make_shared<content::image>();
    out->width = space.width * scale, out->height = space.height * scale;
    out->format = content::pixel_format::rgba8;
    for (int i = 0; i < out->width * out->height; ++i)
        for (const auto byte : {painted.r, painted.g, painted.b, std::uint8_t{255}})
            out->pixels.push_back(byte);
    return out;
}

cockpit_view view_of(int scale) {
    return {std::make_shared<cockpit_picture>(full_picture(scale)), palette_picture(), window,
            std::array<int, 1>{glow}};
}

/// The cockpit as put together: the window dark but for a star, a lamp lit and one gone black.
content::image composed() {
    auto out = *palette_picture();
    const auto at = [&out](int x, int y) -> std::uint8_t& {
        return out.pixels[static_cast<std::size_t>(y * space.width + x)];
    };
    for (int y = window.y; y < window.y + window.h; ++y)
        for (int x = window.x; x < window.x + window.w; ++x)
            at(x, y) = 0;
    at(6, 2) = lamp;
    at(1, 6) = lamp;
    at(3, 6) = at(4, 6) = 0;
    return out;
}

content::palette colours() {
    content::palette out;
    for (std::size_t i = 0; i < 256; ++i)
        out.colors[i] = {static_cast<std::uint8_t>(i), 0, 100};
    out.colors[0] = {0, 0, 0};
    return out;
}

} // namespace

TEST(cockpit_view, what_is_live_is_drawn_over_the_picture_and_the_rest_shows_it) {
    for (const int per_unit : {1, 2})
        for (const int scale : {1, 2}) {
            render::two_plane_renderer r(per_unit, space);
            r.set_palette(0, colours().colors);
            r.clear(0, 0);
            auto view = view_of(scale);
            ASSERT_TRUE(view.seen_on(r));
            auto shown = composed();
            view.lay_under(r, shown);
            r.draw_sprite({}, 0, 0, shown);
            const auto drawn = r.screen_image();
            const auto expect = [&](int x, int y, const content::rgb& want, const char* what) {
                const auto i =
                    static_cast<std::size_t>((y * per_unit * drawn.width + x * per_unit) * 4);
                EXPECT_EQ((std::array{drawn.pixels[i], drawn.pixels[i + 1], drawn.pixels[i + 2]}),
                          (std::array{want.r, want.g, want.b}))
                    << what << ", " << per_unit << " pixels to a unit, picture of " << scale;
            };
            const auto pal = colours();
            expect(0, 0, painted, "above the window");
            expect(2, 3, painted, "beside it");
            expect(14, 3, painted, "at its other side");
            expect(9, 7, painted, "below it");
            expect(1, 6, pal.colors[lamp], "a lamp that is lit");
            expect(3, 6, pal.colors[0], "a lamp in entry 0");
            expect(2, 0, pal.colors[glow], "the glow");
            expect(6, 2, pal.colors[lamp], "a star in the window");
            expect(8, 3, pal.colors[0], "the dark of the window");
        }
}

TEST(cockpit_view, where_the_picture_is_clear_the_palette_one_is_seen) {
    render::two_plane_renderer r(1, space);
    r.set_palette(0, colours().colors);
    r.clear(0, 0);
    auto full = full_picture(1);
    full->pixels[3] = 0; // (its first pixel)
    cockpit_view view(std::make_shared<cockpit_picture>(full), palette_picture(), window,
                      std::array<int, 1>{glow});
    auto shown = composed();
    view.lay_under(r, shown);
    r.draw_sprite({}, 0, 0, shown);
    const auto drawn = r.screen_image();
    EXPECT_EQ(drawn.pixels[0], panel);
    EXPECT_EQ(drawn.pixels[4], painted.r);
}

TEST(cockpit_view, a_display_of_256_colours_shows_the_palette_picture) {
    render::indexed_renderer r(space);
    cockpit_layout layout;
    layout.space = space;
    cockpit_compositor compositor(layout);
    compositor.picture() = composed().pixels;
    auto view = view_of(1);
    EXPECT_FALSE(view.seen_on(r));
    compositor.show(r, &view);
    EXPECT_EQ(r.get_pixel(0, 0, 0), panel);
    EXPECT_EQ(r.get_pixel(0, 1, 6), lamp);
}
