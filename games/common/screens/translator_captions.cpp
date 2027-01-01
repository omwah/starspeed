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
    return {render::ink(colour), render::color_op::replace};
}

render::text_style in_colour(int colour) {
    render::text_style st;
    st.fg = render::ink(colour);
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
constexpr int least_choice = 176;    ///< the narrowest room for a choice's words
constexpr int choices_inset = 8;     ///< between the edge of the choices' panel and the choices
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

void veil(render::renderer& r, const render::rect& area, content::rgb colour, int alpha) {
    if (alpha <= 0 || area.w <= 0 || area.h <= 0)
        return;
    content::image one;
    one.width = 1, one.height = 1;
    one.format = content::pixel_format::rgba8;
    one.pixels = {colour.r, colour.g, colour.b, static_cast<std::uint8_t>(std::min(alpha, 255))};
    // (A picture of one pixel stretched is sampled to half way only: it is drawn twice as large
    // and cut to the area.)
    render::view inside;
    inside.origin_x = area.x, inside.origin_y = area.y;
    inside.max_x = area.w - 1, inside.max_y = area.h - 1;
    r.draw_sprite_scaled(inside, 0, 0, 2 * area.w, 2 * area.h, one);
}

render::rect conversation_screen::choice_box(int k) const {
    return {choices_.x + k / choice_rows_ * choices_.w, choices_.y + k % choice_rows_ * choices_.h,
            choices_.w, choices_.h};
}

render::rect conversation_screen::replies_area() const {
    const int count = std::max(1, static_cast<int>(answers_.items().size()));
    const int rows = std::max(1, choice_rows_), columns = (count + rows - 1) / rows;
    return {choices_.x - choices_inset, choices_.y - choices_inset,
            columns * choices_.w + 2 * choices_inset,
            std::min(count, rows) * choices_.h + 2 * choices_inset};
}

void conversation_screen::make_captions(const render::renderer& r) {
    // (Made too while the talk is shown elsewhere: a call has them on the view screen.)
    const auto* const look =
        tr_ && scene_ && tr_->layout.captions ? &*tr_->layout.captions : nullptr;
    if (!look || captions_of_ == menu_serial_ || runner_.finished())
        return;
    captions_of_ = menu_serial_;
    caption_page_ = 0, page_heard_ = 0;
    caption_lines_.clear();
    if (const int node = runner_.node();
        runner_.current() && node >= 0 && static_cast<std::size_t>(node) < bin_->nodes.size()) {
        const auto words = formats::unwrap_text(said(static_cast<std::size_t>(node)));
        caption_lines_ = ui::wrap_text(r, tr_->text_font, words, look->width);
        if (const heard now{false, words, other_speaker()};
            transcript_.empty() || transcript_.back() != now)
            transcript_.push_back(now);
    }
    place_choices(r);
    if (const int start = choice_of(start_place()); start >= 0)
        answers_.select(start); // (the chosen one is the one the state starts at)
}

void conversation_screen::place_choices(const render::renderer& r) {
    // (The layout's own: a call has captions while the talk is not on its page.)
    const auto& look = *tr_->layout.captions;
    // (The choices stand as one block in the middle of their area, down the first column and
    // then down the next.)
    int widest = 0;
    for (const auto& item : answers_.items())
        widest = std::max(widest, r.text_width(tr_->label_font, item.label));
    // (Never so narrow that a short reply is a small thing to point at.)
    const int w = std::max(widest, least_choice) + 2 * choice_mark_room;
    const int count = std::max(1, static_cast<int>(answers_.items().size()));
    const int deep = tr_->layout.space.height - look.bezel_edge - look.choices_top;
    choice_rows_ = look.choice_rows > 0 ? look.choice_rows : count;
    // (More than the layout has places for, a script's, take more columns.)
    if (look.choice_rows <= 0 && count > tr_->layout.choice_count + tr_->layout.button_count)
        choice_rows_ = std::clamp(deep / std::max(1, look.choice_step), 1, count);
    const int columns = (count + choice_rows_ - 1) / choice_rows_;
    const int high = std::min(count, choice_rows_) * look.choice_step;
    choices_ = {(tr_->layout.space.width - columns * w) / 2,
                look.choices_top + std::max(0, (deep - high) / 2), w, look.choice_step};
}

void conversation_screen::refresh_captions(const render::renderer& r) {
    const auto* const look = captions();
    const int node = runner_.node();
    if (!look || captions_of_ != menu_serial_ || !runner_.current() || runner_.finished() ||
        node < 0 || static_cast<std::size_t>(node) >= bin_->nodes.size())
        return;
    const auto words = formats::unwrap_text(said(static_cast<std::size_t>(node)));
    caption_lines_ = ui::wrap_text(r, tr_->text_font, words, look->width);
    caption_page_ = std::clamp(caption_page_, 0, std::max(0, caption_pages() - 1));
    if (!transcript_.empty() && !transcript_.back().reply)
        transcript_.back().text = words;
    const auto now = offers();
    if (option_count_ > 0 && now.size() == option_count_) {
        const int chosen = answers_.selected();
        std::vector<ui::menu::item> items;
        for (const auto& text : now)
            items.push_back({text, true});
        answers_.set_items(std::move(items));
        answers_.select(chosen);
    }
    place_choices(r);
}

void conversation_screen::hear_words() {
    const int node = runner_.node();
    if (!runner_.current() || node < 0 || static_cast<std::size_t>(node) >= bin_->nodes.size())
        return;
    const auto words = formats::unwrap_text(said(static_cast<std::size_t>(node)));
    if (const heard now{false, words, other_speaker()};
        transcript_.empty() || transcript_.back() != now)
        transcript_.push_back(now);
}

content::rgb conversation_screen::page_ground() const {
    // (As the layout gives it: the page may have been drawn in another palette.)
    const int colour = given_.any_own() ? given_.all().front() : tr_ ? tr_->layout.clear_colour : 0;
    if (ui::is_own_colour(colour))
        return ui::rgb_of_own(colour);
    if (colour >= 240) // (the toolkit's own)
        return ui::toolkit_colours()[static_cast<std::size_t>(colour - 240)];
    if (scene_)
        if (const auto& scene = scene_->image(); scene.pal)
            return scene.pal->colors[static_cast<std::size_t>(colour)];
    return {0, 0, 0};
}

void conversation_screen::draw_call_frame(render::renderer& r, const render::rect& window,
                                          const render::rect& screen, int grown, int foot) {
    if (!tr_ || !scene_ || !tr_->layout.captions)
        return;
    const auto* const look = &*tr_->layout.captions;
    make_captions(r);
    // (The page's colours are the toolkit's: a cockpit's palette may have others there.)
    ui::install_ui_palette(r);
    place_colours(r, true);
    const auto& l = tr_->layout;
    // (The page's space is finer than the cockpit's: `k` of its units to one of the cockpit's.)
    const int k = std::max(1, l.space.width / std::max(1, screen.w));
    const auto between = [grown](int from, int to) { return from + (to - from) * grown / 256; };
    const auto moved = [&](const render::rect& a, const render::rect& b) {
        return render::rect{between(a.x, b.x), between(a.y, b.y), between(a.w, b.w),
                            between(a.h, b.h)};
    };
    const auto ground = moved(window, screen);
    veil(r, ground, page_ground(), 255);

    // The scene: as large on the view screen as covers it, more cut off at the foot than at the
    // head, where the speaker's face is; on the page, where the page has it.
    const auto& scene = scene_->image();
    const bool by_width = static_cast<long long>(window.w) * scene.height >=
                          static_cast<long long>(window.h) * scene.width;
    const sprite_scale cover =
        by_width ? sprite_scale{window.w, scene.width} : sprite_scale{window.h, scene.height};
    const int cw = cover.of(scene.width), ch = cover.of(scene.height);
    const auto s = moved({window.x + (window.w - cw) / 2, window.y + (window.h - ch) / 4, cw, ch},
                         {screen.x + look->scene.x / k, screen.y + look->scene.y / k,
                          scene.width / k, scene.height / k});
    render::view inside;
    inside.origin_x = ground.x, inside.origin_y = ground.y;
    inside.max_x = ground.w - 1, inside.max_y = ground.h - 1;
    draw_scene(r, inside, s.x - ground.x, s.y - ground.y, s.w, s.h, true);
    if (speaker_view_) {
        const auto stage = scene_stage({s.x - ground.x, s.y - ground.y, s.w, s.h});
        speaker_view_->draw(r, inside, s.x - ground.x, s.y - ground.y,
                            sprite_scale{s.w, scene.width}, &stage);
    }

    // The bezel comes in from the edges.
    const int top = between(0, look->bezel_top / k), edge = between(0, look->bezel_edge / k);
    if (top > 0)
        r.fill_rect({}, pen(look->bezel_colour), {ground.x, ground.y, ground.w, top});
    if (edge > 0) {
        r.fill_rect({}, pen(look->bezel_colour),
                    {ground.x, ground.y + ground.h - edge, ground.w, edge});
        r.fill_rect({}, pen(look->bezel_colour),
                    {ground.x, ground.y + top, edge, ground.h - top - edge});
        r.fill_rect({}, pen(look->bezel_colour),
                    {ground.x + ground.w - edge, ground.y + top, edge, ground.h - top - edge});
        outline(r, {ground.x + edge, ground.y + top, ground.w - 2 * edge, ground.h - top - edge},
                look->bezel_line);
    }

    // The words and their shade.
    content::font words = tr_->text_font, labels = tr_->label_font;
    // (A finer finish of a face is for the page's size: here it would be drawn in its place.)
    words.fine.reset(), labels.fine.reset();
    words.detail = std::max(1, words.detail) * k;
    labels.detail = std::max(1, labels.detail) * k;
    const int line = look->line / k, high = labels.rows_in_units();
    const auto write = [&](int x, int y, int colour, const content::font& font,
                           const std::string& text) {
        auto st = in_colour(colour);
        r.draw_text({}, font, st, x, y, text);
    };
    const int from = caption_page_ * lines_of_a_caption;
    const int shown = std::min(lines_of_a_caption, static_cast<int>(caption_lines_.size()) - from);
    if (shown > 0) {
        const int shade_top = foot - 2 * line - 14;
        const auto shade = moved({window.x, shade_top, window.w, window.y + window.h - shade_top},
                                 {screen.x + look->bezel_edge / k, screen.y + look->shade_top / k,
                                  screen.w - 2 * (look->bezel_edge / k),
                                  (look->shade_bottom - look->shade_top) / k});
        if (shade_.width != shade.w || shade_.height != shade.h)
            shade_ = soft_shade(shade.w, std::max(0, shade.h), look->shade_alpha);
        r.draw_sprite({}, shade.x, shade.y, shade_);
        const int bottom = between(foot, screen.y + look->bottom / k);
        const int middle = screen.x + screen.w / 2;
        for (int i = 0; i < shown; ++i) {
            const auto& text = caption_lines_[static_cast<std::size_t>(from + i)];
            write(middle - r.text_width(words, text) / 2, bottom - (shown - i) * line, look->colour,
                  words, text);
        }
        if (caption_pages() > 1) {
            const auto figure =
                std::to_string(caption_page_ + 1) + "/" + std::to_string(caption_pages());
            const int x = middle + (look->width / 2 + 24) / k,
                      y = bottom - line + (line - high) / 2;
            write(x, y, look->marks_colour, labels, figure);
            if (caption_page_ + 1 < caption_pages())
                ui::draw_arrow(r, {x + r.text_width(labels, figure) + 12 / k, y, high, high}, false,
                               render::ink(look->marks_colour));
        }
    }

    // The speaker's name and the signal light, from the corner of the view screen to the bezel.
    const int high_on_page = tr_->label_font.rows_in_units();
    const int light_on_page = std::max(4, high_on_page / 2);
    const int name_x = between(window.x + 12, screen.x + (look->bezel_edge + 16) / k);
    const int name_y = between(window.y + 10, screen.y + (look->bezel_top - high_on_page) / 2 / k);
    const auto speaker = speaker_now();
    const int name_width = r.text_width(labels, speaker);
    const int light = light_on_page / k;
    veil(r, {name_x - 6, name_y - 4, name_width + 16 / k + light + 12, high + 8}, {0, 0, 0},
         200 * (256 - grown) / 256);
    write(name_x, name_y, look->name_colour, labels, speaker);
    r.fill_rect({}, pen(look->light_colour),
                {name_x + name_width + 16 / k, name_y + (high - light) / 2, light, light});
}

void conversation_screen::open_review(const render::renderer& r) {
    const auto& look = *tr_->layout.captions;
    const int width = std::max(1, look.review_area.w - 3 * review_pad - choice_mark_room);
    review_lines_.clear();
    for (const auto& h : transcript_) {
        if (!review_lines_.empty())
            review_lines_.push_back({});
        if (!h.reply)
            review_lines_.push_back({h.who.empty() ? talker() : h.who, true});
        bool first = true;
        for (auto& line : ui::wrap_text(r, tr_->label_font, h.text, width))
            review_lines_.push_back(
                {std::move(line), false, h.reply, h.reply && std::exchange(first, false)});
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
        (in.pressed("ui.left") || in.code_pressed("key:pageup") || wheel < 0 ||
         // (Up and Down are the choices' once these are up, under the last page.)
         (in.pressed("ui.up") && caption_page_ + 1 < caption_pages()))) {
        --caption_page_;
        return;
    }
    if (caption_page_ + 1 < caption_pages()) {
        if (in.pressed("ui.select") || in.pressed("ui.right") || in.pressed("ui.down") ||
            in.code_pressed("key:pagedown") || wheel > 0)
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
    place_colours(r, false);
    r.clear(0, render::ink(l.clear_colour));
    draw_scene(r, {}, look.scene.x, look.scene.y, scene.width, scene.height, false);
    if (speaker_view_) {
        render::view inside;
        inside.origin_x = look.scene.x, inside.origin_y = look.scene.y;
        inside.max_x = scene.width - 1, inside.max_y = scene.height - 1;
        const auto stage = scene_stage({0, 0, scene.width, scene.height});
        speaker_view_->draw(r, inside, 0, 0, {}, &stage);
    }

    // The bezel: the name, the light and the button that opens the list. (In person there is no
    // call, and only the button.)
    // (No wider than leaves something inside it.)
    const int top = std::clamp(look.bezel_top, 0, H - 1);
    const int edge = std::clamp(look.bezel_edge, 0, std::min((W - 1) / 2, H - 1 - top));
    const int high = tr_->label_font.rows_in_units();
    const auto write = [&](int x, int y, int colour, const content::font& font,
                           const std::string& text) {
        auto st = in_colour(colour);
        r.draw_text({}, font, st, x, y, text);
    };
    if (!in_person_) {
        r.fill_rect({}, pen(look.bezel_colour), {0, 0, W, top});
        r.fill_rect({}, pen(look.bezel_colour), {0, H - edge, W, edge});
        r.fill_rect({}, pen(look.bezel_colour), {0, top, edge, H - top - edge});
        r.fill_rect({}, pen(look.bezel_colour), {W - edge, top, edge, H - top - edge});
        outline(r, {edge, top, W - 2 * edge, H - top - edge}, look.bezel_line);
        const int name_x = edge + 16, name_y = (top - high) / 2;
        const auto speaker = speaker_now();
        write(name_x, name_y, look.name_colour, tr_->label_font, speaker);
        const int light = std::max(4, high / 2);
        r.fill_rect({}, pen(look.light_colour),
                    {name_x + r.text_width(tr_->label_font, speaker) + 16, (top - light) / 2, light,
                     light});
    }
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
        // (Between the bezel's sides; with no bezel, right across.)
        const int side = in_person_ ? 0 : edge;
        const int deep = look.shade_bottom - look.shade_top, wide = W - 2 * side;
        if (shade_.height != deep || shade_.width != wide)
            shade_ = soft_shade(wide, std::max(0, deep), look.shade_alpha);
        r.draw_sprite({}, side, look.shade_top, shade_);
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
                               false, render::ink(look.marks_colour));
        }
    }

    // The choices, once the last of the words is up: a panel as large as they need, the chosen one
    // framed and marked as a control with the focus is.
    if (caption_page_ + 1 >= caption_pages() && !answers_.items().empty()) {
        const auto area = replies_area();
        r.fill_rect({}, pen(look.bezel_colour), area);
        outline(r, area, look.bezel_line);
        for (int k = 0; k < static_cast<int>(answers_.items().size()); ++k) {
            const auto box = choice_box(k);
            const bool here = k == answers_.selected();
            if (here) {
                r.fill_rect({}, pen(look.bezel_line), box);
                outline(r, box, look.chosen_colour);
                mark(r, box.x + 8, box.y + box.h / 2, high * 2 / 3, look.chosen_colour);
            }
            const auto why = offer_closed(static_cast<std::size_t>(k));
            const auto& label = answers_.items()[static_cast<std::size_t>(k)].label;
            write(box.x + choice_mark_room, box.y + (box.h - high) / 2,
                  !why.empty() ? look.marks_colour
                  : here       ? look.chosen_colour
                               : look.choice_colour,
                  tr_->label_font, why.empty() ? label : label + " (" + why + ")");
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
        auto st = in_colour(line.name    ? look.name_colour
                            : line.reply ? look.chosen_colour
                                         : look.colour);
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
