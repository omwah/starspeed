#include "games/common/screens/view_banner.h"

#include <algorithm>
#include <cctype>

namespace starspeed::games::screens {

void view_banner::show(std::string_view label) {
    label_ = std::string(label);
    left_ = label_.empty() ? 0 : duration_;
}

void view_banner::hide() {
    label_.clear();
    left_ = 0;
}

void view_banner::step() {
    if (left_ > 0 && --left_ == 0)
        label_.clear();
}

void view_banner::draw(render::renderer& r, const content::font& font, int across,
                       const banner_look& look) const {
    if (left_ <= 0 || label_.empty())
        return;
    const int room = std::max(0, across - 2 * look.margin);
    // (A letter the font has no glyph for is drawn in capitals, as a font of capitals only has it,
    // and one it has no glyph for in either case is left out: the renderer would draw nothing.)
    std::string text;
    for (const char ch : label_) {
        const auto c = static_cast<unsigned char>(ch);
        const auto upper = static_cast<unsigned char>(std::toupper(c));
        if (font.has(c))
            text += ch;
        else if (font.has(upper))
            text += static_cast<char>(upper);
    }
    // (A name too wide for the corner is cut short and ends in "..." if the font has the dots, and
    // is cut without them if it has not.)
    if (r.text_width(font, text) > room) {
        const std::string dots = font.has('.') ? "..." : "";
        while (!text.empty() && r.text_width(font, text + dots) > room)
            text.pop_back();
        while (!text.empty() && text.back() == ' ')
            text.pop_back(); // (no gap before the dots)
        text += dots;
        if (r.text_width(font, text) > room)
            text.clear();
    }
    if (text.empty())
        return;
    const int width = r.text_width(font, text);
    const int x = across - look.margin - width, y = look.margin;
    // (The letters dim in steps over the last of the time, brightest entry first.)
    int colour = look.colour;
    if (look.dims > 0 && look.fade_ticks > 0 && left_ <= look.fade_ticks) {
        const int step = (look.fade_ticks - left_) * look.dims / look.fade_ticks;
        colour = look.dim[static_cast<std::size_t>(std::min(step, look.dims - 1))];
    }
    const auto put = [&](int dx, int dy, int entry) {
        render::text_style style;
        style.fg = static_cast<render::color_index>(entry);
        r.draw_text({}, font, style, x + dx, y + dy, text);
    };
    if (look.outline >= 0) {
        for (int dy = -1; dy <= 1; ++dy)
            for (int dx = -1; dx <= 1; ++dx)
                if (dx != 0 || dy != 0)
                    put(dx, dy, look.outline);
    } else if (look.shadow >= 0) {
        put(1, 1, look.shadow);
    }
    put(0, 0, colour);
}

} // namespace starspeed::games::screens
