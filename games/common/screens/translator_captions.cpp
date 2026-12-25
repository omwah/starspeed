// The talk shown as a call with captions (a layout's `captions`): the scene in a thin bezel with
// the speaker's name and a signal light, the words in two lines at a time over a soft shade, the
// choices under them once the last of the words is up, and a list of what has been said over it
// all. The keys that turn the pages are the menus'; the list's are the layout's.
#include "games/common/screens/screens.h"
#include "games/common/ui/scroll_bar.h"
#include "games/common/ui/talk_boxes.h"
#include "games/common/ui/ui.h"

#include <algorithm>
#include <cstddef>
#include <cstdlib>
#include <string>
#include <utility>

namespace starspeed::games::screens {

namespace {

render::pen pen(int colour) {
    return {static_cast<render::color_index>(colour), render::color_op::replace};
}

render::text_style in_colour(int colour) {
    render::text_style st;
    st.fg = static_cast<render::color_index>(colour);
    return st;
}

/// A frame one unit wide round `a`.
void outline(render::renderer& r, const render::rect& a, int colour) {
    r.fill_rect({}, pen(colour), {a.x, a.y, a.w, 1});
    r.fill_rect({}, pen(colour), {a.x, a.y + a.h - 1, a.w, 1});
    r.fill_rect({}, pen(colour), {a.x, a.y, 1, a.h});
    r.fill_rect({}, pen(colour), {a.x + a.w - 1, a.y, 1, a.h});
}

/// The mark before the chosen line: a triangle pointing at it, `h` high, its left edge at `x`.
void mark(render::renderer& r, int x, int middle, int h, int colour) {
    const int half = std::max(2, h / 2);
    for (int dy = -half; dy <= half; ++dy)
        r.fill_rect({}, pen(colour), {x, middle + dy, (half - std::abs(dy)) + 1, 1});
}

constexpr int choice_mark_room = 32; ///< between the mark's left edge and the choice's words
constexpr int review_pad = 24;

} // namespace

/// A shade `w` by `h` that is clear at its top and reaches `alpha` two fifths of the way down.
content::image soft_shade(int w, int h, int alpha) {
    content::image out;
    out.width = w, out.height = h;
    out.format = content::pixel_format::rgba8;
    out.pixels.assign(static_cast<std::size_t>(w) * static_cast<std::size_t>(h) * 4, 0);
    const int ramp = std::max(1, h * 2 / 5);
    for (int y = 0; y < h; ++y) {
        const auto a = static_cast<std::uint8_t>(alpha * std::min(y + 1, ramp) / ramp);
        for (int x = 0; x < w; ++x)
            out.pixels[(static_cast<std::size_t>(y) * static_cast<std::size_t>(w) +
                        static_cast<std::size_t>(x)) *
                           4 +
                       3] = a;
    }
    return out;
}

render::rect conversation_screen::choice_box(int k) const {
    return {choices_.x, choices_.y + k * choices_.h, choices_.w, choices_.h};
}

void conversation_screen::make_captions(const render::renderer& r) {
    const auto* const look = captions();
    if (!look || captions_of_ == menu_serial_ || runner_.finished())
        return;
    captions_of_ = menu_serial_;
    caption_page_ = 0;
    caption_lines_.clear();
    if (const int node = runner_.node();
        runner_.current() && node >= 0 && static_cast<std::size_t>(node) < bin_->nodes.size()) {
        const auto words = formats::unwrap_text(said(static_cast<std::size_t>(node)));
        caption_lines_ = ui::wrap_text(r, tr_->text_font, words, look->width);
        if (transcript_.empty() || transcript_.back() != heard{false, words})
            transcript_.push_back({false, words});
    }
    // (The choices stand in the middle, as wide as the widest of them, and the chosen one is the
    // one the state starts at.)
    int widest = 0;
    for (const auto& item : answers_.items())
        widest = std::max(widest, r.text_width(tr_->label_font, item.label));
    const int w = widest + 2 * choice_mark_room;
    choices_ = {(tr_->layout.space.width - w) / 2, look->choices_top, w, look->choice_step};
    if (const int start = choice_of(start_place()); start >= 0)
        answers_.select(start);
}

void conversation_screen::hear_words() {
    const int node = runner_.node();
    if (!runner_.current() || node < 0 || static_cast<std::size_t>(node) >= bin_->nodes.size())
        return;
    const auto words = formats::unwrap_text(said(static_cast<std::size_t>(node)));
    if (transcript_.empty() || transcript_.back() != heard{false, words})
        transcript_.push_back({false, words});
}

void conversation_screen::open_at(const render::renderer& r, int letters) {
    make_captions(r);
    int before = 0;
    for (caption_page_ = 0; caption_page_ + 1 < caption_pages(); ++caption_page_) {
        int page = 0;
        for (int i = caption_page_ * lines_of_a_caption;
             i < std::min((caption_page_ + 1) * lines_of_a_caption,
                          static_cast<int>(caption_lines_.size()));
             ++i)
            page += spoken_letters(caption_lines_[static_cast<std::size_t>(i)]);
        if (before + page > letters)
            break;
        before += page;
    }
}

void conversation_screen::draw_call_scene(render::renderer& r, const render::rect& area) const {
    if (!tr_ || !scene_)
        return;
    const auto& scene = scene_->image();
    // (As large as covers the area, in proportion: what is over is cut off, more at the foot than
    // at the head, where the speaker's face is.)
    const bool by_width = static_cast<long long>(area.w) * scene.height >=
                          static_cast<long long>(area.h) * scene.width;
    const sprite_scale scale =
        by_width ? sprite_scale{area.w, scene.width} : sprite_scale{area.h, scene.height};
    const int w = scale.of(scene.width), h = scale.of(scene.height);
    render::view inside;
    inside.origin_x = area.x, inside.origin_y = area.y;
    inside.max_x = area.w - 1, inside.max_y = area.h - 1;
    const int x = (area.w - w) / 2, y = (area.h - h) / 4;
    r.draw_sprite_scaled(inside, x, y, w, h, scene);
    if (speaker_view_)
        speaker_view_->draw(r, inside, x, y, scale);
}

void conversation_screen::open_review(const render::renderer& r) {
    const auto& look = *tr_->layout.captions;
    const int width = std::max(1, look.review_area.w - 3 * review_pad - choice_mark_room);
    review_lines_.clear();
    for (const auto& h : transcript_) {
        if (!review_lines_.empty())
            review_lines_.push_back({});
        if (!h.reply)
            review_lines_.push_back({speaker_, look.name_colour});
        bool first = true;
        for (auto& line : ui::wrap_text(r, tr_->label_font, h.text, width))
            review_lines_.push_back({std::move(line), h.reply ? look.chosen_colour : look.colour,
                                     h.reply, h.reply && std::exchange(first, false)});
    }
    const int step = tr_->label_font.rows_in_units() + 6;
    review_rows_ = std::max(1, (look.review_area.h - 2 * review_pad) / step);
    review_ = true;
    review_first_ = 0;
    scroll_review(static_cast<int>(review_lines_.size())); // (it opens at what was said last)
}

void conversation_screen::scroll_review(int by) {
    const int most = std::max(0, static_cast<int>(review_lines_.size()) - review_rows_);
    review_first_ = std::clamp(review_first_ + by, 0, most);
}

void conversation_screen::captions_input(screen_context& ctx, int& chosen) {
    const auto& look = *tr_->layout.captions;
    const auto& in = ctx.input;
    const bool click = in.code_pressed("mouse:left");
    const bool on_button = click && ui::inside(look.review_button, in.pointer_x(), in.pointer_y());
    const bool toggled =
        on_button || std::ranges::any_of(look.review_keys, [&](const std::string& code) {
            return in.code_pressed(code);
        });
    if (review_) {
        if (toggled || in.pressed("ui.back"))
            review_ = false;
        else if (in.pressed("ui.up"))
            scroll_review(-1);
        else if (in.pressed("ui.down"))
            scroll_review(1);
        else if (in.code_pressed("key:pageup"))
            scroll_review(-review_rows_);
        else if (in.code_pressed("key:pagedown"))
            scroll_review(review_rows_);
        else
            scroll_review(3 * ui::wheel_way(in));
        return;
    }
    if (toggled) {
        open_review(ctx.renderer);
        return;
    }
    const int wheel = ui::wheel_way(in);
    if (caption_page_ > 0 &&
        (in.pressed("ui.left") || in.code_pressed("key:pageup") || wheel < 0)) {
        --caption_page_;
        return;
    }
    if (caption_page_ + 1 < caption_pages()) {
        if (in.pressed("ui.select") || in.pressed("ui.right") || in.code_pressed("key:pagedown") ||
            wheel > 0)
            ++caption_page_;
        return;
    }
    const int count = static_cast<int>(answers_.items().size());
    const auto under = [&] {
        for (int k = 0; k < count; ++k)
            if (ui::inside(choice_box(k), in.pointer_x(), in.pointer_y()))
                return k;
        return -1;
    };
    if (in.pointer_dx() != 0 || in.pointer_dy() != 0)
        if (const int k = under(); k >= 0)
            answers_.select(k);
    if (click) {
        if (const int k = under(); k >= 0) {
            answers_.select(k);
            chosen = k;
        }
    } else if (answers_.handle(in) == ui::menu::result::chosen) {
        chosen = answers_.selected();
    }
}

void conversation_screen::draw_captions(screen_context& ctx) {
    auto& r = ctx.renderer;
    const auto& l = tr_->layout;
    const auto& look = *l.captions;
    const int W = l.space.width, H = l.space.height;
    make_captions(r);
    const auto& scene = scene_->image();
    ui::install_image_palette(r, scene);
    if (scene.pal) {
        auto colours = scene.pal->colors;
        for (const auto& run : tr_->recolour)
            for (std::size_t i = 0; i < run.count; ++i)
                colours[(run.to + i) % colours.size()] =
                    scene.pal->colors[(run.from + i) % colours.size()];
        r.set_palette(0, cycled_colours(colours));
    }
    ui::install_ui_palette(r); // (the captions' colours are the toolkit's, over the scene's)
    r.clear(0, static_cast<render::color_index>(l.clear_colour));
    r.draw_sprite({}, look.scene.x, look.scene.y, scene);
    if (speaker_view_) {
        render::view inside;
        inside.origin_x = look.scene.x, inside.origin_y = look.scene.y;
        inside.max_x = scene.width - 1, inside.max_y = scene.height - 1;
        speaker_view_->draw(r, inside, 0, 0);
    }

    // The bezel: the name, the light and the button that opens the list.
    const int top = look.bezel_top, edge = look.bezel_edge;
    r.fill_rect({}, pen(look.bezel_colour), {0, 0, W, top});
    r.fill_rect({}, pen(look.bezel_colour), {0, H - edge, W, edge});
    r.fill_rect({}, pen(look.bezel_colour), {0, top, edge, H - top - edge});
    r.fill_rect({}, pen(look.bezel_colour), {W - edge, top, edge, H - top - edge});
    outline(r, {edge, top, W - 2 * edge, H - top - edge}, look.bezel_line);
    const int high = tr_->label_font.rows_in_units();
    const int name_x = edge + 16, name_y = (top - high) / 2;
    const auto write = [&](int x, int y, int colour, const content::font& font,
                           const std::string& text) {
        auto st = in_colour(colour);
        r.draw_text({}, font, st, x, y, text);
    };
    write(name_x, name_y, look.name_colour, tr_->label_font, speaker_);
    const int light = std::max(4, high / 2);
    r.fill_rect(
        {}, pen(look.light_colour),
        {name_x + r.text_width(tr_->label_font, speaker_) + 16, (top - light) / 2, light, light});
    const auto& button = look.review_button;
    if (review_)
        r.fill_rect({}, pen(look.bezel_line), button);
    outline(r, button, look.bezel_line);
    write(button.x + (button.w - r.text_width(tr_->label_font, look.review_label)) / 2,
          button.y + (button.h - high) / 2, look.name_colour, tr_->label_font, look.review_label);

    const int elapsed = static_cast<int>(static_cast<long long>(updates_) * 182065 / 700000);
    if (elapsed < 1)
        return; // (the scene is up a tick before the words are, as with the panel)

    // The caption: the page's lines, in the speaker's own lettering, their foot where it stays.
    if (!caption_lines_.empty()) {
        const int deep = look.shade_bottom - look.shade_top, wide = W - 2 * edge;
        if (shade_.height != deep || shade_.width != wide)
            shade_ = soft_shade(wide, std::max(0, deep), look.shade_alpha);
        r.draw_sprite({}, edge, look.shade_top, shade_);
        const int from = caption_page_ * lines_of_a_caption;
        const int shown =
            std::min(lines_of_a_caption, static_cast<int>(caption_lines_.size()) - from);
        for (int i = 0; i < shown; ++i) {
            const auto& line = caption_lines_[static_cast<std::size_t>(from + i)];
            write((W - r.text_width(tr_->text_font, line)) / 2,
                  look.bottom - (shown - i) * look.line, look.colour, tr_->text_font, line);
        }
        if (caption_pages() > 1) {
            const auto figure =
                std::to_string(caption_page_ + 1) + "/" + std::to_string(caption_pages());
            const int x = (W + look.width) / 2 + 24;
            write(x, look.bottom - look.line + (look.line - high) / 2, look.marks_colour,
                  tr_->label_font, figure);
            if (caption_page_ + 1 < caption_pages())
                ui::draw_arrow(r,
                               {x + r.text_width(tr_->label_font, figure) + 12,
                                look.bottom - look.line + (look.line - high) / 2, high, high},
                               false, static_cast<render::color_index>(look.marks_colour));
        }
    }

    // The choices, once the last of the words is up.
    if (caption_page_ + 1 >= caption_pages()) {
        for (int k = 0; k < static_cast<int>(answers_.items().size()); ++k) {
            const auto box = choice_box(k);
            const bool here = k == answers_.selected();
            if (here)
                mark(r, box.x + 4, box.y + box.h / 2, high, look.chosen_colour);
            write(box.x + choice_mark_room, box.y + (box.h - high) / 2,
                  here ? look.chosen_colour : look.choice_colour, tr_->label_font,
                  answers_.items()[static_cast<std::size_t>(k)].label);
        }
    }
    if (review_)
        draw_review(ctx);
}

void conversation_screen::draw_review(screen_context& ctx) {
    auto& r = ctx.renderer;
    const auto& look = *tr_->layout.captions;
    const auto& area = look.review_area;
    r.fill_rect({}, pen(look.review_panel), area);
    outline(r, area, look.review_line);
    const int high = tr_->label_font.rows_in_units(), step = high + 6;
    const int count = static_cast<int>(review_lines_.size());
    for (int i = 0; i < review_rows_ && review_first_ + i < count; ++i) {
        const auto& line = review_lines_[static_cast<std::size_t>(review_first_ + i)];
        const int y = area.y + review_pad + i * step;
        if (line.marked)
            mark(r, area.x + review_pad, y + high / 2, high, look.chosen_colour);
        auto st = in_colour(line.colour);
        r.draw_text({}, tr_->label_font, st,
                    area.x + review_pad + (line.reply ? choice_mark_room : 0), y, line.text);
    }
    const ui::scroll_bar bar{
        {area.x + area.w - review_pad, area.y + review_pad, 15, review_rows_ * step},
        review_first_,
        review_rows_,
        count};
    bar.draw(r, {look.name_colour, look.marks_colour});
}

} // namespace starspeed::games::screens
