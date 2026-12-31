#include "games/common/sequence/menu_screen.h"

#include "core/words.h"
#include "games/common/screens/window_backdrop.h"
#include "games/common/ui/quit_prompt.h"

#include <algorithm>
#include <charconv>
#include <cstdio>
#include <set>
#include <span>
#include <string>
#include <utility>

namespace starspeed::games::sequence {

menu_screen::menu_screen(menu_page page, std::function<std::vector<live_line>()> lines,
                         const picture_source& pictures, ui::page_scheme scheme,
                         std::optional<content::palette> colours)
    : page_(std::move(page)), make_lines_(std::move(lines)), scheme_(std::move(scheme)),
      colours_(std::move(colours)) {
    if (!page_.background.empty() && pictures)
        background_ = pictures(page_.background);
    if (!page_.full_colour.empty() && pictures)
        view_ = pictures(page_.full_colour);
    // (One in full colour is drawn as large as the page, whose colours are then the game's.)
    if (background_ && background_->format == content::pixel_format::rgba8) {
        auto full = std::exchange(background_, nullptr);
        if (!view_)
            view_ = std::move(full);
    }
    // (A background that is not a palette picture puts up no palette, so the page's colour numbers
    // are drawn in whatever colours the last screen left; said once for each picture in a run of
    // the program, whichever game is started in it: a page is made with no handle on a game to key
    // the telling by.)
    if (background_ && !background_->pal) {
        static std::set<std::string> told;
        if (told.insert(page_.background).second)
            std::fputs(
                core::tr("menu_screen.menus_background_pictures_png_puts", {page_.background})
                    .c_str(),
                stderr);
    }
    refresh(); // (the cursor starts on the first line that can be chosen)
}

void menu_screen::refresh() {
    const int was = menu_.selected();
    std::vector<ui::menu::item> items;
    does_.clear();
    if (make_lines_)
        for (auto& line : make_lines_()) {
            items.push_back(std::move(line.item));
            does_.push_back(std::move(line.choose));
        }
    menu_.set_items(std::move(items));
    // (The cursor stays where it was, or goes to the nearest line that can be chosen.)
    const auto& lines = menu_.items();
    const int count = static_cast<int>(lines.size());
    for (int step = 0; step < count; ++step)
        for (const int at : {was + step, was - step})
            if (at >= 0 && at < count && lines[static_cast<std::size_t>(at)].enabled) {
                menu_.select(at);
                stale_ = false;
                return;
            }
    if (count > 0)
        menu_.select(std::clamp(was, 0, count - 1));
    stale_ = false;
}

namespace {

constexpr std::string_view line_prefix = "line";

/// The line a button stands for, by its id (none: it is no line's).
std::optional<int> line_of(std::string_view id) {
    const auto name = id.substr(id.rfind('/') + 1);
    int line = 0;
    if (!name.starts_with(line_prefix) ||
        std::from_chars(name.data() + line_prefix.size(), name.data() + name.size(), line).ec !=
            std::errc{})
        return std::nullopt;
    return line;
}

} // namespace

std::optional<int> menu_screen::line_at(int x, int y) const {
    if (page_.buttons) {
        for (const auto& c : set_.placed())
            if (const auto line = line_of(c.id); line && c.shown && c.area.w > 0 && x >= c.area.x &&
                                                 y >= c.area.y && x < c.area.x + c.area.w &&
                                                 y < c.area.y + c.area.h)
                return line;
        return std::nullopt;
    }
    return menu_.line_at(page_.lines_look(), x, y);
}

ui::screen_action menu_screen::choose(std::size_t line) {
    if (line >= does_.size() || !menu_.items()[line].enabled || !does_[line])
        return ui::screen_action::none();
    auto action = does_[line]();
    if (action.what == ui::screen_action::kind::push)
        stale_ = true; // (what comes back here may have changed the lines)
    return action;
}

ui::screen_action menu_screen::back() {
    switch (page_.back) {
    case menu_page::backing::quit:
        stale_ = true;
        return ui::ask_to_quit(false, prompt_);
    case menu_page::backing::back:
        return ui::screen_action::pop();
    case menu_page::backing::none:
        break;
    }
    return ui::screen_action::none();
}

void menu_screen::place_colours(const render::renderer& r) {
    if (places_)
        return;
    content::image game; // (only its colours are looked at)
    if (view_ && !background_)
        game.pal = colours_;
    places_.emplace(ui::palette_under(r, background_ ? background_.get() : &game),
                    r.draws_own_colours());
    if (background_)
        places_->keep(ui::entries_used(*background_));
    places_->place(page_.drawn_colours());
}

void menu_screen::dress(const render::renderer& r, const content::font& font) {
    if (std::exchange(dressed_, true))
        return;
    place_colours(r);
    const auto sized = [&] {
        skin_.pad = skin_.gutter = menu_page::button_pad(font.rows_in_units());
        skin_.line_gap = std::max(1, font.rows_in_units() / 8);
        skin_.gap = skin_.line_gap;
        skin_.row = font.rows_in_units() + 2 * skin_.pad;
    };
    if (r.draws_own_colours()) {
        skin_ = ui::themed_skin(ui::theme_as_it_is(scheme_));
        sized();
        return;
    }
    // The scheme's own colours go into entries that neither the picture nor the page's words use,
    // and never into those that are the toolkit's.
    auto palette = background_ && background_->pal     ? *background_->pal
                   : view_ && !background_ && colours_ ? *colours_
                                                       : r.palette();
    bool used[256] = {};
    if (background_ && background_->format == content::pixel_format::indexed8)
        for (const auto pixel : background_->pixels)
            used[pixel] = true;
    used[0] = used[page_.clear] = true;
    for (const auto& words : page_.words)
        used[words.colour] = true;
    for (int entry = 240; entry < 256; ++entry)
        used[entry] = true;
    // (Nor into the entries of the page's own colours, the scheme's single ones among them.)
    for (const auto& colour : page_.buttons ? scheme_.asked : std::vector<content::rgb>())
        places_->entry(ui::own_colour(colour));
    for (const auto& [entry, colour] : places_->placed()) {
        used[entry] = true;
        palette.colors[static_cast<std::size_t>(entry)] = colour;
    }
    for (const int entry : ui::put_scheme_colours(scheme_.name, scheme_.colours, used, palette))
        put_.emplace_back(entry, palette.colors[static_cast<std::size_t>(entry)]);
    skin_ = ui::themed_skin(ui::theme_in(scheme_, palette));
    sized();
}

void menu_screen::lay_out(const render::renderer& r, const content::font& font) {
    dress(r, font);
    const auto& lines = menu_.items();
    const auto& space = page_.space;
    const int pad = skin_.pad, step = skin_.row + skin_.line_gap;
    // What the page leaves out: as wide as the longest line and a quarter of the page at least, in
    // the middle, and halfway between the page's words above and its bottom.
    int widest = 0, under = 0;
    for (const auto& line : lines)
        widest = std::max(widest, r.text_width(font, line.label));
    for (const auto& words : page_.words)
        if (words.y < space.height / 2)
            under = std::max(under, words.y + font.rows_in_units());
    const int most = std::max(1, space.width - 2 * pad);
    const auto& asked = page_.buttons_at;
    const int wide =
        std::min(most, asked.width.value_or(std::max(widest + 6 * pad, space.width / 4)));
    const int from = asked.y.value_or(under + pad), room = space.height - pad - from;
    const int shown = std::clamp((room - 2 * pad + skin_.line_gap) / step, 1,
                                 std::max(1, static_cast<int>(lines.size())));
    const int high = 2 * pad + shown * step - skin_.line_gap;
    const render::rect panel{asked.x.value_or((space.width - wide) / 2),
                             asked.y.value_or(from + std::max(0, room - high) / 2), wide, high};
    const render::rect inside{panel.x + pad, panel.y + pad, std::max(1, wide - 2 * pad),
                              high - 2 * pad};
    ui::control_page page;
    page.panel("", {.id = "page", .at = panel});
    page.column({.at = inside});
    page.scroll("lines", shown);
    for (std::size_t i = 0; i < lines.size(); ++i)
        page.button(lines[i].label, {.id = std::string(line_prefix) + std::to_string(i),
                                     .enabled = lines[i].enabled});
    page.end();
    page.end();
    page.end();
    const bool fresh = !set_.laid_out();
    const auto lay = [&](ui::control_page made) {
        set_.set(std::move(made), r, font, skin_, {0, 0, space.width, space.height});
    };
    lay(page);
    if (!fresh)
        return;
    // (The focus starts on the line the cursor is on.)
    for (const auto& c : set_.placed())
        if (line_of(c.id) == menu_.selected()) {
            set_.focus_on(std::string(c.id));
            break;
        }
    lay(std::move(page));
}

ui::screen_action menu_screen::update_buttons(ui::screen_context& ctx) {
    // (The first tick lays the page out afresh, as do lines that have changed: a click is not to be
    // judged by the lines as they were.)
    const bool changed = std::exchange(stale_, false);
    if (changed)
        refresh();
    if (!std::exchange(ticked_, true) || changed) {
        set_ = {};
        lay_out(ctx.renderer, ctx.font);
    }
    for (const auto& event : set_.handle(ctx.input)) {
        if (event.what == ui::control_event::kind::back)
            return back();
        if (const auto line = line_of(event.id);
            line && event.what == ui::control_event::kind::chosen) {
            menu_.select(*line);
            return choose(static_cast<std::size_t>(*line));
        }
    }
    lay_out(ctx.renderer, ctx.font);
    if (const auto line = line_of(set_.focus()))
        menu_.select(*line);
    return ui::screen_action::none();
}

ui::screen_action menu_screen::update(ui::screen_context& ctx) {
    if (page_.buttons)
        return update_buttons(ctx);
    if (stale_)
        refresh();
    const auto& in = ctx.input;
    // (A click chooses only the line it is on.)
    if (const auto pointed = menu_.point(in, page_.lines_look(), page_.space); pointed.clicked)
        return pointed.line ? choose(static_cast<std::size_t>(*pointed.line))
                            : ui::screen_action::none();
    switch (menu_.handle(in)) {
    case ui::menu::result::chosen:
        return choose(static_cast<std::size_t>(menu_.selected()));
    case ui::menu::result::back:
        return back();
    case ui::menu::result::none:
        break;
    }
    return ui::screen_action::none();
}

void menu_screen::draw(ui::screen_context& ctx) {
    auto& r = ctx.renderer;
    place_colours(r);
    r.clear(0, render::ink(page_.clear));
    if (background_)
        draw_item(ctx, {background_, true, {}, 0, 0, 0, align::left});
    if (view_ && !background_) {
        if (colours_)
            r.set_palette(0, colours_->colors);
        ui::install_ui_palette(r);
        places_->show(r);
        kept_.draw(r, *view_, {0, 0, page_.space.width, page_.space.height},
                   {.how = screens::picture_look::fit::stretch});
    } else {
        screens::draw_full_colour_view(r, page_.space, view_.get());
    }
    places_->show(r);
    for (const auto& words : page_.words)
        draw_item(ctx, {nullptr, false, words.words, words.x, words.y, words.colour, words.place});
    if (page_.buttons) {
        if (!set_.laid_out())
            lay_out(r, ctx.font);
        places_->show(r);
        for (const auto& [entry, colour] : put_)
            r.set_palette(entry, std::span(&colour, 1));
        set_.draw(r, ctx.font, skin_);
    } else {
        menu_.draw(r, ctx.font, page_.lines_look(), page_.space);
    }
    ui::install_ui_palette(r); // (entries 240-255 stay the toolkit's, whatever a picture brings)
}

} // namespace starspeed::games::sequence
