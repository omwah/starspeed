// The parts of photo mode (see the header).
#include "games/wide/screens/photo.h"

#include "core/words.h"
#include "core/work_pool.h"
#include "render/two_plane_renderer.h"

#include <algorithm>
#include <cstdio>

namespace starspeed::games::screens {

void show_name(view_banner& banner, const cinematic_banner& look, const cinematic_choice* chosen,
               std::string_view name) {
    if (!look.show)
        return;
    const int rate = chosen ? std::max(1, chosen->ticks_per_second) : 70;
    banner.set_duration(look.seconds * rate);
    banner.show(name);
}

void draw_name(ui::screen_context& ctx, const view_banner& banner, const cinematic_banner& look,
               int colour) {
    if (!banner.visible())
        return;
    banner_look drawn;
    drawn.colour = look.colour >= 0 ? look.colour : colour;
    drawn.outline = look.outline;
    drawn.shadow = look.outline >= 0 ? -1 : look.shadow >= 0 ? look.shadow : 0;
    drawn.margin = look.margin;
    const auto& font = look.font == cinematic_banner_font::small && ctx.cockpit_font
                           ? *ctx.cockpit_font
                           : ctx.font;
    banner.draw(ctx.renderer, font, ctx.layout.width, drawn);
}

content::image picture_at(ui::screen_context& ctx, const core::layout_space& space, int per_unit,
                          const std::function<void(ui::screen_context&)>& draw) {
    render::two_plane_renderer big(per_unit, space);
    // (A game of 256 colours has its colours in the picture where the screen has them.)
    big.set_draws_own_colours(ctx.renderer.draws_own_colours());
    big.begin_frame(space);
    big.set_palette(0, std::span<const content::rgb>(ctx.renderer.palette().colors.data(), 256));
    ui::screen_context to_file{big,     ctx.input,        ctx.font,   ctx.colors, ctx.line_height,
                               nullptr, ctx.cockpit_font, ctx.layout, ctx.tick};
    draw(to_file);
    return big.screen_image();
}

content::image resampled(const content::image& of, const render::rect& part, int per_unit,
                         int width, int height) {
    content::image out;
    out.width = width;
    out.height = height;
    out.format = content::pixel_format::rgba8;
    out.pixels.resize(static_cast<std::size_t>(width) * static_cast<std::size_t>(height) * 4);
    if (of.width <= 0 || of.height <= 0 || of.format != content::pixel_format::rgba8)
        return out;
    // Where each pixel of the new picture falls in the old, in 256ths of a pixel, at its middle.
    const auto along = [per_unit](int at, int from, int length, int made, int most) {
        const std::int64_t place = std::int64_t{from} * per_unit * 256 +
                                   (std::int64_t{at} * 2 + 1) * length * per_unit * 128 / made -
                                   128;
        return std::clamp<std::int64_t>(place, 0, std::int64_t{most - 1} * 256);
    };
    // (Bands of rows, shared over the threads: each writes its own rows.)
    constexpr int band = 32;
    const auto row = [&](int y) {
        const auto v = along(y, part.y, part.h, height, of.height);
        const int y0 = static_cast<int>(v >> 8), y1 = std::min(y0 + 1, of.height - 1);
        const int fy = static_cast<int>(v & 255);
        for (int x = 0; x < width; ++x) {
            const auto u = along(x, part.x, part.w, width, of.width);
            const int x0 = static_cast<int>(u >> 8), x1 = std::min(x0 + 1, of.width - 1);
            const int fx = static_cast<int>(u & 255);
            const auto at = [&](int ax, int ay, int c) {
                return static_cast<int>(
                    of.pixels[(static_cast<std::size_t>(ay) * static_cast<std::size_t>(of.width) +
                               static_cast<std::size_t>(ax)) *
                                  4 +
                              static_cast<std::size_t>(c)]);
            };
            auto* const to =
                &out.pixels[(static_cast<std::size_t>(y) * static_cast<std::size_t>(width) +
                             static_cast<std::size_t>(x)) *
                            4];
            for (int c = 0; c < 4; ++c) {
                const int top = at(x0, y0, c) * (256 - fx) + at(x1, y0, c) * fx;
                const int bottom = at(x0, y1, c) * (256 - fx) + at(x1, y1, c) * fx;
                to[c] = static_cast<std::uint8_t>((top * (256 - fy) + bottom * fy + 32768) >> 16);
            }
        }
    };
    core::share_work((height + band - 1) / band, [&](int b) {
        for (int y = b * band; y < std::min(height, (b + 1) * band); ++y)
            row(y);
    });
    return out;
}

void keep_photo(const cinematic_choice& chosen, const content::image& picture, view_banner& banner,
                const cinematic_banner& look) {
    if (!chosen.keep_picture)
        return;
    const auto kept = chosen.keep_picture(picture);
    if (!kept)
        std::fputs(core::tr("photo.photo_mode", {kept.error().message}).c_str(), stderr);
    show_name(banner, look, &chosen, core::tr(kept ? picture_saved_words : picture_failed_words));
}

} // namespace starspeed::games::screens
