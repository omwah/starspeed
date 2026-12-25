#include "games/wide/screens/control_page_screen.h"

#include "games/common/audio/cue_names.h"
#include "games/common/ui/control_schemes.h"
#include "games/common/ui/ui.h"

#include <algorithm>
#include <charconv>
#include <initializer_list>
#include <utility>

namespace starspeed::games::screens {

using supply::page_control;
using supply::page_part;

control_page_state::control_page_state(supply::control_page_setup setup, look_source looks)
    : setup_(std::move(setup)), looks_(std::move(looks)), scheme_(setup_.scheme) {
    if (scheme_.empty())
        scheme_ = ui::default_scheme;
    const auto note = [this](const auto& self, page_control& control) -> void {
        if (!control.options.id.empty())
            by_id_.emplace(control.options.id, &control);
        for (auto& child : control.children)
            self(self, child);
    };
    note(note, setup_.root);
}

page_control* control_page_state::find(std::string_view id) {
    const auto at = by_id_.find(id);
    return at == by_id_.end() ? nullptr : at->second;
}

core::result<void> control_page_state::use_scheme(const std::string& name) {
    if (name == scheme_)
        return {};
    auto look = looks_(name);
    if (!look)
        return std::unexpected(look.error());
    setup_.look = std::move(*look);
    scheme_ = name;
    changed_ = true;
    return {};
}

bool control_page_state::offered(std::string_view id) const {
    const auto within = [id](const auto& self, const page_control& in) -> bool {
        for (std::size_t i = 0; i < in.children.size(); ++i) {
            const auto& c = in.children[i];
            if (!c.shown || (in.part == page_part::tabs && static_cast<int>(i) != in.value))
                continue;
            if ((c.options.id == id && c.options.enabled) || self(self, c))
                return true;
        }
        return false;
    };
    return within(within, setup_.root);
}

namespace {

void describe_list(const page_control& c, ui::control_page& page) {
    const bool headed = !c.titles.empty();
    auto options = c.options;
    if (headed) {
        page.column({.width = options.width, .at = options.at});
        page.heads(c.titles, c.shares);
        options.width = ui::fill_width;
        options.at.reset();
    }
    page.scroll(c.options.id, c.count, options);
    int number = 0;
    for (const auto& row : c.rows) {
        ui::control_options o;
        o.enabled = c.options.enabled && row.enabled;
        o.why = c.options.enabled ? row.why : c.options.why;
        o.tip = row.tip.empty() ? c.options.tip : row.tip;
        page.line(std::to_string(++number), row.cells, c.shares, std::move(o));
    }
    page.end();
    if (headed)
        page.end();
}

void describe_control(const page_control& c, ui::control_page& page) {
    if (!c.shown)
        return;
    const auto children = [&] {
        for (const auto& child : c.children)
            describe_control(child, page);
        page.end();
    };
    switch (c.part) {
    case page_part::words:
        page.words(c.text, c.options);
        break;
    case page_part::button:
        page.button(c.text, c.options);
        break;
    case page_part::toggle:
        page.toggle(c.text, c.value != 0, c.options);
        break;
    case page_part::slider:
        page.slider(c.text, c.value, c.low, c.high, c.step, c.options);
        break;
    case page_part::choice:
        page.choice(c.text, c.names, c.value, c.options);
        break;
    case page_part::text_field:
        page.text_field(c.text, c.typed, c.count, c.options);
        break;
    case page_part::picture: {
        auto options = c.options;
        if (options.width == ui::fill_width)
            options.width = ui::fit_width; // (a picture is as wide as it is)
        page.picture(c.image, c.image->width, c.image->height, std::move(options));
        break;
    }
    case page_part::tabs: {
        page.column({.width = c.options.width, .at = c.options.at});
        auto options = c.options;
        options.width = ui::fill_width;
        options.at.reset();
        page.tabs(c.options.id, c.names, c.value, std::move(options));
        describe_control(c.children[static_cast<std::size_t>(c.value)], page);
        page.end();
        break;
    }
    case page_part::list:
        describe_list(c, page);
        break;
    case page_part::column:
        page.column(c.options);
        children();
        break;
    case page_part::row:
        page.row(c.options);
        children();
        break;
    case page_part::grid:
        page.grid(c.count, c.options);
        children();
        break;
    case page_part::panel:
        page.panel(c.text, c.options);
        children();
        break;
    }
}

} // namespace

ui::control_page control_page_state::describe() const {
    ui::control_page page;
    for (const auto& c : setup_.root.children)
        describe_control(c, page);
    return page;
}

void control_page_screen::lay_out(ui::screen_context& ctx) {
    set_.set(page_->describe(), ctx.renderer, ctx.font, page_->setup().look.looks,
             page_->setup().area);
}

bool control_page_screen::take(const ui::control_event& event) {
    // (A control's id is the last of its groups' names; a line's, its number, after its list's.)
    std::string_view id = event.id;
    const auto last = [&id] {
        const auto slash = id.rfind('/');
        const auto name = slash == std::string_view::npos ? id : id.substr(slash + 1);
        id = slash == std::string_view::npos ? std::string_view() : id.substr(0, slash);
        return name;
    };
    std::string name(last());
    int row = 0;
    if (!name.empty() && name.front() >= '0' && name.front() <= '9') {
        std::from_chars(name.data(), name.data() + name.size(), row);
        name = last();
    }
    // (What an event before it in the tick has taken away is not worked.)
    auto* const control = page_->find(name);
    if (!control || !page_->offered(name))
        return true;
    if (row > 0 && (row > static_cast<int>(control->rows.size()) ||
                    !control->rows[static_cast<std::size_t>(row - 1)].enabled))
        return true;
    if (event.what == ui::control_event::kind::changed) {
        if (control->part == page_part::text_field)
            control->typed = event.text;
        else if (control->part == page_part::choice || control->part == page_part::tabs)
            control->value =
                std::clamp(event.value, 0, static_cast<int>(control->names.size()) - 1);
        else if (control->part == page_part::slider)
            control->value = std::clamp(event.value, control->low, control->high);
        else
            control->value = event.value;
    }
    page_->touch();
    return script_->worked(*page_, name, row);
}

ui::screen_action control_page_screen::update(ui::screen_context& ctx) {
    if (page_->closing() || !script_->usable())
        return ui::screen_action::pop();
    if (!set_.laid_out())
        lay_out(ctx);
    // (A page with nothing on it, or all of it hidden, can still be left.)
    if (!set_.laid_out() && ctx.input.pressed("ui.back"))
        return ui::screen_action::pop();
    const auto events = set_.handle(ctx.input);
    for (const auto& event : events) {
        if (event.what == ui::control_event::kind::back)
            return ui::screen_action::pop();
        if (event.what == ui::control_event::kind::chosen)
            ctx.play(cues::confirm);
        if (!take(event) || page_->closing())
            return ui::screen_action::pop();
    }
    // (A page nothing has touched stands as it was laid out: a long list is not laid out afresh
    // every tick.)
    const auto& in = ctx.input;
    const bool stir = in.any_pressed() || !in.codes_pressed().empty() || in.pointer_dx() != 0 ||
                      in.pointer_dy() != 0 || in.code_down("mouse:left") ||
                      std::ranges::any_of(
                          std::initializer_list<const char*>{"ui.up", "ui.down", "ui.left",
                                                             "ui.right", "ui.select"},
                          [&in](const char* action) { return in.down(action); });
    if (page_->take_change() || stir || std::exchange(stirred_, stir))
        lay_out(ctx);
    stirred_ = stir;
    return ui::screen_action::none();
}

void control_page_screen::draw(ui::screen_context& ctx) {
    auto& r = ctx.renderer;
    if (!set_.laid_out())
        lay_out(ctx);
    const auto& setup = page_->setup();
    ui::install_image_palette(r, *setup.palette);
    r.clear(0, static_cast<render::color_index>(setup.look.clear));
    if (setup.look.backdrop)
        r.draw_sprite({}, 0, 0, *setup.look.backdrop);
    set_.draw(r, ctx.font, setup.look.looks);
}

} // namespace starspeed::games::screens
