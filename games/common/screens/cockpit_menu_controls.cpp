// A menu's lines as controls on a panel in the view (cockpit_menu.h, `use_controls`).

#include "games/common/screens/cockpit_menu.h"
#include "games/common/screens/window_backdrop.h"
#include "games/common/ui/control_schemes.h"
#include "games/common/ui/quit_prompt.h"
#include "games/common/ui/talk_boxes.h"
#include "games/common/ui/ui.h"

#include <algorithm>
#include <charconv>

namespace starspeed::games::screens {

namespace {
constexpr const char* list_id = "lines";
constexpr const char* line_prefix = "line";
/// The widest the panel is, in letters' heights, so that a wide view does not stretch it.
constexpr int widest = 28;

/// The room inside a button or the panel: enough for the focus's mark beside the words.
int pad_of(const content::font& font) {
    return std::max(6, font.rows_in_units() / 4);
}
} // namespace

int cockpit_menu_screen::row_height() const {
    return std::max(14, assets_.font.rows_in_units() + 6);
}

void cockpit_menu_screen::dress() {
    if (std::exchange(dressed_, true))
        return;
    // The default scheme's own colours, in entries the picture does not use; the theme then finds
    // the nearest entry to each, which is the colour itself wherever there was room.
    bool used[256] = {};
    const auto picture =
        window_backdrop(assets_.layout, panel_.get(), assets_.instruments, assets_.backdrop);
    if (picture.format == content::pixel_format::indexed8)
        for (const auto pixel : picture.pixels)
            used[pixel] = true;
    // (Nor in the menu's own colours, which the rest of the menu is written in.)
    used[assets_.layout.menu.green] = used[assets_.layout.menu.white] = true;
    const auto colours = ui::default_scheme_colours();
    int entry = 255;
    for (std::size_t i = colours.size(); i-- > 0;) {
        while (entry > 0 && used[entry])
            --entry;
        if (entry <= 0)
            break;
        assets_.palette.colors[static_cast<std::size_t>(entry--)] = colours[i];
    }
    skin_ = ui::themed_skin(ui::scheme_theme(ui::default_scheme, assets_.palette));
    skin_.row = row_height();
    skin_.pad = pad_of(assets_.font);
    skin_.gap = skin_.pad;
    // (A line that only says why it cannot be had is written as a greyed one is.)
    auto& faint = skin_.looks["button.faint"];
    const auto greyed = skin_.look("default", {}, ui::control_state::greyed).text;
    faint[static_cast<std::size_t>(ui::control_state::normal)].text = greyed;
}

std::pair<render::rect, int> cockpit_menu_screen::panel_area(const render::renderer* r) const {
    const auto& view = assets_.layout.window;
    const int text = assets_.font.rows_in_units();
    const int row = row_height(), pad = pad_of(assets_.font);
    const int width = std::min(view.w - 2 * pad, widest * text);
    const int note = note_.empty() || !r ? 0
                                         : static_cast<int>(ui::wrap_text(*r, assets_.font, note_,
                                                                          width - 2 * pad)
                                                                .size()) *
                                                   text +
                                               pad;
    const int around = 2 * pad + text + pad + note;
    const int fit = std::max(1, (view.h - 2 * pad - around + 1) / (row + 1));
    const int shown = std::max(1, std::min(fit, static_cast<int>(items_.size())));
    const int lines = form_ && form_->full_height ? fit : shown;
    const int height = around + lines * (row + 1) - 1;
    return {{view.x + (view.w - width) / 2, view.y + std::max(0, (view.h - height) / 2), width,
             height},
            lines};
}

void cockpit_menu_screen::lay_out(const render::renderer& r) {
    dress();
    const auto [area, lines] = panel_area(&r);
    ui::control_page page;
    if (capture_) {
        // (While a key or button is waited for, the panel says so.)
        page.panel(capture_title_, {.id = "page", .at = area});
        page.words("Press a key or button");
        page.words("Escape cancels");
        page.end();
        waiting_.set(std::move(page), r, assets_.font, skin_, area);
        return;
    }
    page.panel(title_, {.id = "page", .at = area});
    page.scroll(list_id, lines, {.stops = form_->stops});
    for (std::size_t i = 0; i < items_.size(); ++i) {
        const auto id = line_prefix + std::to_string(i);
        if (!form_->describe || !form_->describe(i, page, id, r, assets_.font))
            page.button(items_[i].label,
                        {.id = id, .look = items_[i].dim ? "faint" : ""});
    }
    page.end();
    if (!note_.empty())
        page.words(note_);
    page.end();
    set_.set(std::move(page), r, assets_.font, skin_, area);
}

screen_action cockpit_menu_screen::take(screen_context& ctx, std::size_t line) {
    if (line >= items_.size() || !items_[line].enabled)
        return screen_action::none();
    ctx.play(cues::confirm);
    if (const auto own = items_.size() - added_.size(); line >= own)
        return added_[line - own]();
    return on_choose_ ? on_choose_(line) : screen_action::none();
}

screen_action cockpit_menu_screen::update_controls(screen_context& ctx) {
    // (The first tick lays the page out afresh: one drawn before it was laid out from the lines as
    // they were then, and a click is not to be judged by that.)
    if (!std::exchange(ticked_, true)) {
        set_ = {};
        lay_out(ctx.renderer);
    }
    for (const auto& event : set_.handle(ctx.input)) {
        if (event.what == ui::control_event::kind::back) {
            if (!has_back_)
                continue;
            if (back_.what == screen_action::kind::quit)
                return ui::ask_to_quit(captures_mouse(), assets_.layout.prompt);
            return std::move(back_);
        }
        // (A control's id ends with the name of its line.)
        const std::string_view id = event.id;
        const auto name = id.substr(id.rfind('/') + 1);
        if (!name.starts_with(line_prefix))
            continue;
        std::size_t line = 0;
        const auto digits = name.substr(std::string_view(line_prefix).size());
        std::from_chars(digits.data(), digits.data() + digits.size(), line);
        if (event.what == ui::control_event::kind::chosen) {
            auto action = take(ctx, line);
            if (action.what != screen_action::kind::none)
                return action;
        } else if (form_->changed && line < items_.size()) {
            ctx.play(cues::confirm);
            form_->changed(line, event.value);
        }
        break; // (what was worked may have changed the lines)
    }
    if (live_)
        items_ = live_();
    lay_out(ctx.renderer);
    return screen_action::none();
}

} // namespace starspeed::games::screens
