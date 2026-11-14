#include "games/common/ui/ui.h"

#include <algorithm>

namespace starspeed::games::ui {

input::bindings default_bindings() {
    input::bindings b;
    b.set("ui.up", {"key:up", "pad:dpad_up"});
    b.set("ui.down", {"key:down", "pad:dpad_down"});
    b.set("ui.left", {"key:left", "pad:dpad_left"});
    b.set("ui.right", {"key:right", "pad:dpad_right"});
    b.set("ui.select", {"key:return", "key:space", "pad:south", "mouse:left"});
    b.set("ui.back", {"key:escape", "pad:east", "mouse:right"});
    b.set("trade.accept", {"key:a", "pad:north"});
    b.set("trade.cancel", {"key:c", "pad:west"});
    b.set("trade.category", {"key:tab", "pad:right_shoulder"});
    b.set("flight.pitch_up", {"key:up", "key:keypad_8"});
    b.set("flight.pitch_down", {"key:down", "key:keypad_2"});
    b.set("flight.left", {"key:left", "key:keypad_4"});
    b.set("flight.right", {"key:right", "key:keypad_6"});
    b.set("flight.fire", {"key:space", "key:left_ctrl", "pad:south", "mouse:left"});
    b.set("flight.shift", {"key:left_shift", "key:right_shift"});
    b.set("flight.cannon", {"key:x"});
    b.set("flight.kamikaze", {"key:k"});       // a kamikaze: a missile you fly yourself
    b.set("flight.guided_missile", {"key:g"}); // a missile that follows the chosen target
    b.set("flight.fighter", {"key:f"});        // a fighter: a small ship you fly, with blasters
    b.set("flight.jettison", {"key:j"});       // give up the components an enemy demands
    b.set("flight.target_next", {"key:t"});    // choose the next enemy ship as the target
    b.set("flight.throttle_full", {"key:+"});
    b.set("flight.throttle_up", {"key:=", "key:keypad_+"});
    b.set("flight.throttle_down", {"key:_", "key:keypad__"});
    b.set("flight.radar_out", {"key:."}); // the radar sees twice as far
    b.set("flight.match_speed", {"key:m"});     // a craft flown: go as fast as what is in its sights
    b.set("flight.view_next", {"key:v"});       // look from the next missile in flight, then the ship
    b.set("flight.missile_return", {"key:r"});  // give up the missile being flown (it goes back in the store)
    b.set("flight.radar_in", {"key:,"});  // and half as far
    b.set("game.save", {"key:f5"});
    b.set("game.load", {"key:f9"});
    return b;
}

void install_image_palette(render::renderer& r, const content::image& img) {
    if (!img.pal)
        return;
    const int first = std::clamp(img.pal_first, 0, 255),
              last = std::clamp(img.pal_last, first, 255);
    r.set_palette(first, std::span<const content::rgb>(img.pal->colors.data() + first,
                                                       static_cast<std::size_t>(last - first + 1)));
}

void install_ui_palette(render::renderer& r) {
    static const content::rgb colors[16] = {
        {0, 0, 0},       {10, 14, 40},    {20, 30, 60},    {40, 60, 100},
        {70, 90, 140},   {100, 120, 170}, {120, 120, 120}, {160, 160, 170},
        {200, 200, 210}, {255, 255, 255}, {240, 200, 60},  {230, 90, 60},
        {90, 200, 110},  {90, 160, 230},  {200, 110, 220}, {250, 250, 160}};
    // 240 black, 241 deep blue (background), 246 frame grey, 247 dim, 250 text, 252 highlight.
    content::rgb pal[16];
    for (int i = 0; i < 16; ++i)
        pal[i] = colors[i];
    pal[0] = {0, 0, 0};
    pal[1] = {8, 12, 36};
    pal[6] = {110, 130, 190};
    pal[7] = {130, 140, 160};
    pal[10] = {235, 235, 245};
    pal[12] = {250, 200, 70};
    r.set_palette(240, pal);
}

std::vector<std::string> wrap_text(const render::renderer& r, const content::font& font,
                                   std::string_view text, int max_width) {
    std::vector<std::string> lines;
    std::string line;
    auto width_of = [&](const std::string& s) { return r.text_width(font, s); };
    auto flush = [&] {
        lines.push_back(line);
        line.clear();
    };
    std::size_t i = 0;
    while (i < text.size()) {
        if (text[i] == '\n') {
            flush();
            ++i;
            continue;
        }
        if (text[i] == ' ') {
            ++i;
            continue; // spaces are re-inserted between words
        }
        std::size_t j = i;
        while (j < text.size() && text[j] != ' ' && text[j] != '\n')
            ++j;
        std::string word(text.substr(i, j - i));
        i = j;
        const std::string candidate = line.empty() ? word : line + " " + word;
        if (width_of(candidate) <= max_width) {
            line = candidate;
            continue;
        }
        if (!line.empty())
            flush();
        // A word wider than the whole line is split by character.
        while (!word.empty() && width_of(word) > max_width) {
            std::size_t cut = 1;
            while (cut < word.size() && width_of(word.substr(0, cut + 1)) <= max_width)
                ++cut;
            lines.push_back(word.substr(0, cut));
            word.erase(0, cut);
        }
        line = word;
    }
    if (!line.empty() || lines.empty())
        flush();
    return lines;
}

void menu::set_items(std::vector<item> items) {
    items_ = std::move(items);
    selected_ = 0;
    if (!items_.empty() && !items_[0].enabled)
        move(+1);
}

void menu::select(int index) {
    if (index >= 0 && index < static_cast<int>(items_.size()) &&
        items_[static_cast<std::size_t>(index)].enabled)
        selected_ = index;
}

void menu::move(int direction) {
    const int n = static_cast<int>(items_.size());
    if (n == 0)
        return;
    int i = selected_;
    for (int step = 0; step < n; ++step) {
        i = (i + direction + n) % n;
        if (items_[static_cast<std::size_t>(i)].enabled) {
            selected_ = i;
            return;
        }
    }
}

menu::result menu::handle(const input::input_state& in) {
    if (in.pressed("ui.up"))
        move(-1);
    if (in.pressed("ui.down"))
        move(+1);
    if (in.pressed("ui.back"))
        return result::back;
    if (in.pressed("ui.select") && !items_.empty() &&
        items_[static_cast<std::size_t>(selected_)].enabled)
        return result::chosen;
    return result::none;
}

void menu::draw(render::renderer& r, const render::view& v, const content::font& font,
                const theme& t, int x, int y, int width, int line_height) const {
    for (std::size_t i = 0; i < items_.size(); ++i) {
        const int row = y + static_cast<int>(i) * line_height;
        const bool is_selected = static_cast<int>(i) == selected_;
        render::text_style style;
        if (is_selected) {
            r.fill_rect(v, {t.highlight, render::color_op::replace},
                        {x - 2, row - 1, width, line_height});
            style.fg = t.highlight_text;
        } else {
            style.fg = items_[i].enabled ? t.text : t.dim;
        }
        r.draw_text(v, font, style, x, row, items_[i].label, render::clip_all);
    }
}

void draw_frame(render::renderer& r, const render::view& v, const render::rect& a,
                render::color_index color) {
    const render::pen p{color, render::color_op::replace};
    r.line(v, p, a.x, a.y, a.x + a.w - 1, a.y);
    r.line(v, p, a.x, a.y + a.h - 1, a.x + a.w - 1, a.y + a.h - 1);
    r.line(v, p, a.x, a.y, a.x, a.y + a.h - 1);
    r.line(v, p, a.x + a.w - 1, a.y, a.x + a.w - 1, a.y + a.h - 1);
}

} // namespace starspeed::games::ui
