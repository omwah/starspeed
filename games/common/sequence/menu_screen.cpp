#include "games/common/sequence/menu_screen.h"

#include "games/common/supply/picture_words.h"
#include "games/common/ui/quit_prompt.h"

#include <algorithm>
#include <cstdio>
#include <set>
#include <string>
#include <utility>

namespace starspeed::games::sequence {

menu_screen::menu_screen(menu_page page, std::function<std::vector<live_line>()> lines,
                         const picture_source& pictures)
    : page_(std::move(page)), make_lines_(std::move(lines)) {
    if (!page_.background.empty() && pictures)
        background_ = pictures(page_.background);
    // (A background that is not a palette picture puts up no palette, so the page's colour numbers
    // are drawn in whatever colours the last screen left; said once for each picture in a run of the program,
    // whichever game is started in it: a page is made with no handle on a game to key the telling by.)
    if (background_ && !background_->pal) {
        static std::set<std::string> told;
        if (told.insert(page_.background).second)
            std::fprintf(stderr,
                         "the menu's background pictures/%s.png is %s: it puts up no palette, so "
                         "the page's colours are drawn in whatever colours the last screen left "
                         "(starspeed-pack picture makes a palette picture)\n",
                         page_.background.c_str(), supply::not_palette_words(*background_).c_str());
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

std::optional<int> menu_screen::line_at(int x, int y) const {
    const auto first = page_.bar_of(0);
    if (x < first.x || x >= first.x + first.w || y < first.y)
        return std::nullopt;
    const int line = (y - first.y) / page_.step;
    if (line >= static_cast<int>(menu_.items().size()))
        return std::nullopt;
    // (A bar lower than the step leaves rows between the bars, and below the last: they are no
    // line's.)
    const auto bar = page_.bar_of(line);
    if (y >= bar.y + bar.h)
        return std::nullopt;
    return line;
}

ui::screen_action menu_screen::choose(std::size_t line) {
    if (line >= does_.size() || !menu_.items()[line].enabled || !does_[line])
        return ui::screen_action::none();
    auto action = does_[line]();
    if (action.what == ui::screen_action::kind::push)
        stale_ = true; // (what comes back here may have changed the lines)
    return action;
}

ui::screen_action menu_screen::update(ui::screen_context& ctx) {
    if (stale_)
        refresh();
    const auto& in = ctx.input;
    const auto under = line_at(in.pointer_x(), in.pointer_y());
    if (under && (in.pointer_dx() != 0 || in.pointer_dy() != 0) &&
        menu_.items()[static_cast<std::size_t>(*under)].enabled)
        menu_.select(*under);
    // (A click chooses only the line it is on.)
    if (in.code_pressed("mouse:left") && in.pressed("ui.select")) {
        if (!under)
            return ui::screen_action::none();
        menu_.select(*under);
        return choose(static_cast<std::size_t>(*under));
    }
    switch (menu_.handle(in)) {
    case ui::menu::result::chosen:
        return choose(static_cast<std::size_t>(menu_.selected()));
    case ui::menu::result::back:
        switch (page_.back) {
        case menu_page::backing::quit:
            stale_ = true;
            return ui::ask_to_quit();
        case menu_page::backing::back:
            return ui::screen_action::pop();
        case menu_page::backing::none:
            break;
        }
        break;
    case ui::menu::result::none:
        break;
    }
    return ui::screen_action::none();
}

void menu_screen::draw(ui::screen_context& ctx) {
    auto& r = ctx.renderer;
    r.clear(0, static_cast<render::color_index>(page_.clear));
    if (background_)
        draw_item(ctx, {background_, true, {}, 0, 0, 0, align::left});
    for (const auto& words : page_.words)
        draw_item(ctx, {nullptr, false, words.words, words.x, words.y, words.colour, words.place});
    menu_.draw(r, {}, ctx.font, page_.colours, page_.x, page_.y, page_.width, page_.step,
               page_.bar_top, page_.bar_height);
    ui::install_ui_palette(r); // (entries 240-255 stay the toolkit's, whatever a picture brings)
}

} // namespace starspeed::games::sequence
