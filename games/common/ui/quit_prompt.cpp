#include "games/common/ui/quit_prompt.h"

#include <string_view>

namespace starspeed::games::ui {

namespace {

bool yes(const input::input_code& code) { return code == "key:y" || code == "pad:south"; }

// The darkest or brightest colour of whatever palette is up (colour 0 aside, which some pictures leave clear).
render::color_index extreme(const content::palette& p, bool brightest) {
    int best = 1, best_light = brightest ? -1 : 1 << 20;
    for (int i = 1; i < 256; ++i) {
        const auto& c = p.colors[static_cast<std::size_t>(i)];
        const int light = 3 * c.r + 6 * c.g + c.b;
        if (brightest ? light > best_light : light < best_light)
            best = i, best_light = light;
    }
    return static_cast<render::color_index>(best);
}

} // namespace

screen_action quit_prompt::update(screen_context& ctx) {
    if (answer_.empty()) {
        for (const auto& code : ctx.input.codes_pressed())
            if (answer_.empty() || yes(code))
                answer_ = code;
        // (A modifier alone answers nothing: Alt may still be going down or up.)
        if (answer_.ends_with("_alt") || answer_.ends_with("_shift") || answer_.ends_with("_ctrl"))
            answer_.clear();
    }
    if (answer_.empty() || ctx.input.code_down(answer_))
        return screen_action::none();
    return yes(answer_) ? screen_action::quit() : screen_action::pop();
}

void quit_prompt::draw(screen_context& ctx) {
    auto& r = ctx.renderer;
    constexpr std::string_view question = "QUIT THE GAME?  Y/N";
    const auto& font = ctx.cockpit_font ? *ctx.cockpit_font : ctx.font;
    const int width = r.text_width(font, question);
    const render::rect box{(320 - width) / 2 - 8, 88, width + 16, ctx.line_height + 12};
    const auto dark = extreme(r.palette(), false), light = extreme(r.palette(), true);
    r.fill_rect({}, {dark, render::color_op::replace}, box);
    draw_frame(r, {}, box, light);
    render::text_style style;
    style.fg = light;
    r.draw_text({}, font, style, (320 - width) / 2, box.y + 7, question, render::clip_all);
}

screen_action ask_to_quit(bool captures_mouse) {
    return screen_action::push(std::make_unique<quit_prompt>(captures_mouse));
}

} // namespace starspeed::games::ui
