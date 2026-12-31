#include "games/common/ui/quit_prompt.h"

#include "games/common/ui/ui.h"
#include "render/raster.h"

#include <algorithm>
#include <string_view>
#include <utility>
#include <vector>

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
            if (!is_wheel(code) && (answer_.empty() || yes(code)))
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
    auto& r = ctx.renderer;
    const auto& font = ctx.cockpit_font ? *ctx.cockpit_font : ctx.font;
    const auto dark = extreme(r.palette(), false), light = extreme(r.palette(), true);
    const auto ink_of = [](int colour, render::ink otherwise) {
        return colour == prompt_layout::usual ? otherwise : render::ink(colour);
    };
    const render::ink text = ink_of(place_.text, light);
    // As much room on each side of the letters: what they mark, not the spacing after the last or
    // rows left blank.
    const auto inked = [&](const std::string& line) {
        if (font.needs_fine_text())
            return font.units(render::raster::glyph_pixels(font, line) - font.spacing);
        return r.text_width(font, line) - font.spacing;
    };
    // The frame, where the layout says it: in the units of the screen this is over.
    render::rect box{};
    if (place_.has_window()) {
        const auto across = [&](int x) {
            return x * ctx.layout.width / std::max(1, place_.space[0]);
        };
        const auto down = [&](int y) {
            return y * ctx.layout.height / std::max(1, place_.space[1]);
        };
        const auto& w = place_.window;
        box = {across(w[0]), down(w[1]), across(w[0] + w[2]) - across(w[0]),
               down(w[1] + w[3]) - down(w[1])};
    }
    struct line {
        std::string words;
        render::ink colour;
        int y = 0; ///< from the first line's
    };
    std::vector<line> lines;
    const auto add = [&](const std::string& words, render::ink colour) {
        if (words.empty())
            return;
        // (Words too wide for a frame of a size of its own go on in the next line.)
        const int room = box.w - 2 * place_.side;
        if (box.w > 0 && room > 0 && inked(words) > room)
            for (auto& part : wrap_text(r, font, words, room))
                lines.push_back({std::move(part), colour});
        else
            lines.push_back({words, colour});
    };
    add(question_, text);
    add(below_, ink_of(place_.text_below, text));
    if (lines.empty())
        return;
    // Each line is a step below the one before it: the screen's line height, or more where the
    // font's letters are taller than that: what is clear between two lines is then a quarter of
    // the letters' height.
    for (std::size_t i = 1; i < lines.size(); ++i) {
        const auto over = inked_rows(font, lines[i - 1].words);
        const int clear = std::max(1, (over.second - over.first) / 4);
        const int least = over.second - inked_rows(font, lines[i].words).first + clear;
        lines[i].y = lines[i - 1].y +
                     (place_.line_step > 0 ? place_.line_step : std::max(ctx.line_height, least));
    }
    const int top = inked_rows(font, lines.front().words).first;
    const int bottom = lines.back().y + inked_rows(font, lines.back().words).second;
    if (!place_.has_window()) {
        int width = 0;
        for (const auto& l : lines)
            width = std::max(width, inked(l.words));
        const int height = bottom - top + 2 * place_.margin; // (the frame's line and what is clear)
        box = {(ctx.layout.width - width) / 2 - place_.side, ctx.layout.height / 2 - height / 2,
               width + 2 * place_.side, height};
    }
    if (place_.fill != prompt_layout::nothing)
        r.fill_rect({}, {ink_of(place_.fill, dark), render::color_op::replace}, box);
    if (place_.frame != prompt_layout::nothing)
        draw_frame(r, {}, box, ink_of(place_.frame, light));
    const int first =
        (place_.has_window() ? box.y + (box.h - (bottom - top)) / 2 : box.y + place_.margin) - top;
    for (const auto& l : lines) {
        render::text_style style;
        style.fg = l.colour;
        r.draw_text({}, font, style, box.x + (box.w - inked(l.words)) / 2, first + l.y, l.words,
                    render::clip_all);
    }
}

screen_action ask_to_quit(bool captures_mouse, prompt_layout place) {
    return screen_action::push(std::make_unique<quit_prompt>(captures_mouse, place));
}

} // namespace starspeed::games::ui
