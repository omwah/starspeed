#include "games/common/ui/quit_prompt.h"

#include "render/raster.h"

#include <algorithm>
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

// The first row and the row past the last that the letters of `text` mark, from where the text is
// drawn, in units (all of a unit any of the font's own rows of ink reach).
std::pair<int, int> inked_rows(const content::font& font, std::string_view text) {
    int first = font.rows(), past = 0;
    for (const char ch : text) {
        if (!font.has(static_cast<unsigned char>(ch)))
            continue;
        const auto& glyph = font.glyphs[static_cast<std::size_t>(static_cast<unsigned char>(ch) - font.first_char)];
        for (std::size_t i = 0; i < glyph.size(); ++i)
            if (glyph[i] != 0) {
                const int row = static_cast<int>(i) / font.row_bytes;
                first = std::min(first, row);
                past = std::max(past, row + 1);
            }
    }
    const int detail = std::max(1, font.detail);
    return first < past ? std::pair{first / detail, font.units(past)}
                        : std::pair{0, font.rows_in_units()};
}

} // namespace

screen_action confirm_prompt::update(screen_context& ctx) {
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
    return yes(answer_) ? yes_() : screen_action::pop();
}

void confirm_prompt::draw(screen_context& ctx) {
    if (old_path)
        return old_draw(ctx);
    auto& r = ctx.renderer;
    const auto& font = ctx.cockpit_font ? *ctx.cockpit_font : ctx.font;
    // As much room on each side of the letters: what they mark, not the spacing after the last or
    // rows left blank.
    const auto inked = [&](const std::string& line) {
        if (font.detail > 1)
            return font.units(render::raster::glyph_pixels(font, line) - font.spacing);
        return r.text_width(font, line) - font.spacing;
    };
    const int width = std::max(inked(question_), below_.empty() ? 0 : inked(below_));
    const int top = inked_rows(font, question_).first;
    const int bottom = below_.empty() ? inked_rows(font, question_).second
                                      : ctx.line_height + inked_rows(font, below_).second;
    const int margin = place_.margin; // (the frame's line and what is clear inside it)
    const int height = bottom - top + 2 * margin;
    const render::rect box{(ctx.layout.width - width) / 2 - place_.side,
                           ctx.layout.height / 2 - height / 2, width + 2 * place_.side, height};
    const auto dark = extreme(r.palette(), false), light = extreme(r.palette(), true);
    r.fill_rect({}, {dark, render::color_op::replace}, box);
    draw_frame(r, {}, box, light);
    render::text_style style;
    style.fg = light;
    int y = box.y + margin - top;
    for (const auto* line : {&question_, &below_}) {
        if (!line->empty())
            r.draw_text({}, font, style, box.x + (box.w - inked(*line)) / 2, y, *line,
                        render::clip_all);
        y += ctx.line_height;
    }
}

screen_action ask_to_quit(bool captures_mouse, prompt_layout place) {
    return screen_action::push(std::make_unique<quit_prompt>(captures_mouse, place));
}

void confirm_prompt::old_draw(screen_context& ctx) {
    auto& r = ctx.renderer;
    const auto& font = ctx.cockpit_font ? *ctx.cockpit_font : ctx.font;
    // As much room on each side of the letters: what they mark, not the spacing after the last or rows left blank.
    const auto inked = [&](const std::string& line) {
        if (font.detail > 1)
            return font.units(render::raster::glyph_pixels(font, line) - font.spacing);
        return r.text_width(font, line) - font.spacing;
    };
    const int width = std::max(inked(question_), below_.empty() ? 0 : inked(below_));
    const int top = inked_rows(font, question_).first;
    const int bottom = below_.empty() ? inked_rows(font, question_).second
                                      : ctx.line_height + inked_rows(font, below_).second;
    constexpr int margin = 7; // (the frame's line and six clear)
    const int height = bottom - top + 2 * margin;
    const render::rect box{(ctx.layout.width - width) / 2 - 8, ctx.layout.height / 2 - height / 2,
                           width + 16, height};
    const auto dark = extreme(r.palette(), false), light = extreme(r.palette(), true);
    r.fill_rect({}, {dark, render::color_op::replace}, box);
    draw_frame(r, {}, box, light);
    render::text_style style;
    style.fg = light;
    int y = box.y + margin - top;
    for (const auto* line : {&question_, &below_}) {
        if (!line->empty())
            r.draw_text({}, font, style, box.x + (box.w - inked(*line)) / 2, y, *line, render::clip_all);
        y += ctx.line_height;
    }
}

} // namespace starspeed::games::ui
