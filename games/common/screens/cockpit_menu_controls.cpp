// A menu's lines as controls on a panel in the view (cockpit_menu.h, `use_controls`).

#include "core/words.h"
#include "games/common/screens/cockpit_menu.h"
#include "games/common/screens/window_backdrop.h"
#include "games/common/ui/control_schemes.h"
#include "games/common/ui/quit_prompt.h"
#include "games/common/ui/talk_boxes.h"
#include "games/common/ui/ui.h"

#include <algorithm>
#include <charconv>
#include <vector>

namespace starspeed::games::screens {

namespace {
constexpr const char* list_id = "lines";
constexpr const char* line_prefix = "line";

/// The room inside a button or the panel: enough for the focus's mark beside the words.
int pad_of(const content::font& font) {
    return std::max(6, font.rows_in_units() / 4);
}
} // namespace

ui::control_theme cockpit_menu_screen::theme_in_entries() {
    // The scheme's own colours, in entries the picture does not use; the theme then finds the
    // nearest entry to each, which is the colour itself wherever there was room.
    bool used[256] = {};
    const auto picture =
        window_backdrop(assets_.layout, panel_.get(), assets_.instruments, assets_.backdrop);
    if (picture.format == content::pixel_format::indexed8)
        for (const auto pixel : picture.pixels)
            used[pixel] = true;
    // (Nor in the menu's own colours, which the rest of the menu is written in.)
    used[assets_.layout.menu.green] = used[assets_.layout.menu.white] = true;
    for (std::size_t i = 0; i < placed_.entries.size(); ++i)
        used[i] = used[i] || placed_.entries.test(i);
    // (Nor in the entries the cockpit's panel writes over on every frame: its glow and its
    // blinking lamps.)
    content::palette looked = assets_.palette;
    if (panel_) {
        for (const int entry : panel_->written_entries()) {
            used[entry] = true;
            // (The theme is not to find a colour there either.)
            looked.colors[static_cast<std::size_t>(entry)] = looked.colors[0];
        }
    }
    const auto& asked = assets_.layout.menu_controls;
    const auto* const scheme =
        asked.colours ? &*asked.colours : ui::colours_of_scheme(asked.scheme);
    for (const int entry : ui::put_scheme_colours(asked.scheme, asked.colours, used, looked))
        assets_.palette.colors[static_cast<std::size_t>(entry)] =
            looked.colors[static_cast<std::size_t>(entry)];
    return scheme ? ui::scheme_theme(*scheme, looked)
                  : ui::scheme_theme(ui::default_scheme, looked);
}

void cockpit_menu_screen::dress() {
    if (std::exchange(dressed_, true))
        return;
    const auto& asked = assets_.layout.menu_controls;
    auto theme = assets_.layout.in_full_colour ? ui::theme_as_it_is({asked.scheme, asked.colours})
                                               : theme_in_entries();
    for (const auto& [name, own] : asked.theme)
        theme[name] = own;
    skin_ = ui::themed_skin(theme);
    skin_.pad = skin_.gap = pad_of(assets_.font);
    // (A clear strip between a line's words and its value, or the two columns of a keys page.)
    skin_.gutter = 2 * pad_of(assets_.font);
    skin_.toggles = asked.toggles;
    // (The page's title is words in a heading's colour, with a line under them.)
    constexpr auto normal = static_cast<std::size_t>(ui::control_state::normal);
    skin_.looks["words.title"][normal].text = theme.at("heading");
    skin_.looks["panel.rule"][normal].fill = theme.at("heading");
    skin_.looks["panel.rule"][normal].frame = -1;
    // (A line that only says why it cannot be had is written as a greyed one is.)
    auto& faint = skin_.looks["button.faint"];
    const auto greyed = skin_.look("default", {}, ui::control_state::greyed).text;
    faint[normal].text = greyed;
}

namespace {

/// The nearest two lines of controls ever stand, for a layout with its words closer than a control
/// can be.
constexpr int least_step = 15;

} // namespace

cockpit_menu_screen::controls_places cockpit_menu_screen::places(const render::renderer* r) const {
    const auto& view = assets_.layout.window;
    const int text = assets_.font.rows_in_units(), pad = pad_of(assets_.font);
    controls_places out;
    const int left = view.x + 2 * pad, width = std::max(1, view.w - 4 * pad);
    out.title = {left, view.y + pad, width, text};
    out.rule = {left, out.title.y + text + pad / 2, width, 1};
    const int top = out.rule.y + 1 + pad;
    const int note =
        note_.empty() || !r
            ? 0
            : static_cast<int>(ui::wrap_text(*r, assets_.font, note_, width).size()) * text + pad;
    const int high = std::max(1, view.y + view.h - pad - note - top);
    // The lines stand as far apart as those of the menus of words (the layout's `line_step`, where
    // words are known to fit) and a unit more, for the frame round the one with the focus, so that
    // a page of controls is as large as one of those; a page with more than there is room for
    // scrolls.
    const int step =
        std::clamp(assets_.layout.menu.line_step + 1, least_step, std::max(least_step, high + 1));
    const int fit = std::max(1, (high + 1) / step);
    out.shown =
        form_ && form_->full_height ? fit : std::clamp(static_cast<int>(items_.size()), 1, fit);
    out.gap = 1;
    out.row = step - out.gap;
    // (In the middle, where there is room for all the lines: more of them fill the page as ever.
    // The note, which comes and goes, does not move them while it has room under them.)
    int above = 0;
    if (const int count = static_cast<int>(items_.size());
        assets_.layout.menu_controls.lines == lines_place::middle && count <= fit) {
        out.shown = std::max(count, 1);
        const int used = out.shown * step - out.gap;
        above = std::max(0, std::min((high + note - used) / 2, high - used));
    }
    out.lines = {left, top + above, width, high - above};
    out.note_y = view.y + view.h - note;
    return out;
}

std::pair<int, int> cockpit_menu_screen::first_line_place() const {
    const auto at = places(nullptr);
    return {at.lines.x + at.lines.w / 2, at.lines.y + at.row / 2};
}

void cockpit_menu_screen::lay_out(const render::renderer& r) {
    dress();
    const auto at = places(&r);
    skin_.row = at.row, skin_.line_gap = at.gap;
    const auto& view = assets_.layout.window;
    ui::control_page page;
    // The page is the whole of the view, with its title at the top.
    page.panel("", {.id = "page", .at = view});
    page.words(capture_ ? capture_title_ : title_, {.look = "title", .at = at.title});
    page.panel("", {.look = "rule", .at = at.rule});
    page.end();
    page.column({.at = at.lines});
    if (capture_) {
        // (While a key or button is waited for, the page says so.)
        page.words(core::tr("cockpit_menu_controls.press_key_button"));
        page.words(core::tr("cockpit_menu_controls.escape_cancels"));
        page.end();
        page.end();
        waiting_.set(std::move(page), r, assets_.font, skin_, view);
        return;
    }
    page.scroll(list_id, at.shown, {.stops = form_->stops});
    for (std::size_t i = 0; i < items_.size(); ++i) {
        const auto id = line_prefix + std::to_string(i);
        if (!form_->describe || !form_->describe(i, page, id, r, assets_.font))
            page.button(items_[i].label, {.id = id, .look = items_[i].dim ? "faint" : ""});
    }
    page.end();
    page.end();
    if (!note_.empty())
        page.words(note_, {.at = render::rect{at.lines.x, at.note_y, at.lines.w,
                                              view.y + view.h - at.note_y}});
    page.end();
    set_.set(std::move(page), r, assets_.font, skin_, view);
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
    // (The line chosen is the one with the focus, as `selected` tells it.)
    const std::string_view focus = set_.focus();
    if (const auto name = focus.substr(focus.rfind('/') + 1); name.starts_with(line_prefix)) {
        const auto digits = name.substr(std::string_view(line_prefix).size());
        std::from_chars(digits.data(), digits.data() + digits.size(), selected_);
    }
    return screen_action::none();
}

} // namespace starspeed::games::screens
