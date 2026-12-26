// The parts of photo mode (see the header).
#include "games/wide/screens/photo.h"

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
    big.begin_frame(space);
    big.set_palette(0, std::span<const content::rgb>(ctx.renderer.palette().colors.data(), 256));
    ui::screen_context to_file{big,     ctx.input,        ctx.font,   ctx.colors, ctx.line_height,
                               nullptr, ctx.cockpit_font, ctx.layout, ctx.tick};
    draw(to_file);
    return big.screen_image();
}

void keep_photo(const cinematic_choice& chosen, const content::image& picture,
                view_banner& banner, const cinematic_banner& look) {
    if (!chosen.keep_picture)
        return;
    const auto kept = chosen.keep_picture(picture);
    if (!kept)
        std::fprintf(stderr, "photo mode: %s\n", kept.error().message.c_str());
    show_name(banner, look, &chosen, kept ? picture_saved_words : picture_failed_words);
}

} // namespace starspeed::games::screens
