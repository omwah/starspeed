#include "games/common/screens/form_view.h"

#include "core/words.h"
#include "games/common/audio/cue_names.h"
#include "games/common/ui/talk_boxes.h"
#include "games/common/ui/ui.h"

#include <algorithm>
#include <charconv>
#include <initializer_list>
#include <nlohmann/json.hpp>
#include <utility>

namespace starspeed::games::screens {

namespace {

/// A strip of tabs' options, with the colours of its titles.
ui::control_options strip_options(const form_item& c) {
    auto options = c.options;
    options.part_colours = c.part_colours;
    return options;
}

void describe_list(const form_item& c, ui::control_page& page) {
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
        o.chosen = ++number == c.value;
        // (A cell's own colour, or its row's, or its column's, or the list's.)
        o.colour = row.colour >= 0 ? row.colour : c.options.colour;
        for (std::size_t i = 0; i < row.cells.size(); ++i) {
            const int cell = i < row.cell_colours.size() ? row.cell_colours[i] : -1;
            const int column = i < c.part_colours.size() ? c.part_colours[i] : -1;
            o.part_colours.push_back(cell >= 0 ? cell : row.colour >= 0 ? row.colour : column);
        }
        page.line(std::to_string(number), row.cells, c.shares, std::move(o));
    }
    page.end();
    if (headed)
        page.end();
}

/// (`kept` draws the pictures in full colour: null where the page is only measured.)
void describe_control(const form_item& c, ui::control_page& page, kept_pictures* kept) {
    const auto children = [&] {
        for (const auto& child : c.children)
            describe_control(child, page, kept);
        page.end();
    };
    switch (c.part) {
    case form_part::words:
        page.words(c.text, c.options);
        break;
    case form_part::button:
        page.button(c.text, c.options);
        break;
    case form_part::toggle:
        page.toggle(c.text, c.value != 0, c.options);
        break;
    case form_part::slider:
        page.slider(c.text, c.value, c.low, c.high, c.step, c.options);
        break;
    case form_part::choice:
        page.choice(c.text, c.names, c.value, c.options);
        break;
    case form_part::text_field:
        page.text_field(c.text, c.typed, c.count, c.options);
        break;
    case form_part::picture: {
        auto options = c.options;
        if (options.width == ui::fill_width)
            options.width = ui::fit_width; // (a picture is as wide as it is)
        if (kept && c.image->format == content::pixel_format::rgba8)
            options.paint = [kept, image = c.image, part = c.cut](const ui::control_paint& p) {
                kept->draw(p.r, *image, p.area, {.how = picture_look::fit::stretch, .part = part});
            };
        page.picture(c.image, c.cut.w, c.cut.h, std::move(options));
        break;
    }
    case form_part::tabs: {
        // (With nothing under any of them, tabs with a place of their own fill it: what the player
        // sees of them there is what the pointer takes.)
        if (c.options.at && std::ranges::all_of(c.children, [](const form_item& tab) {
                return tab.children.empty();
            })) {
            page.tabs(c.options.id, c.names, c.value, strip_options(c));
            break;
        }
        page.column({.width = c.options.width, .at = c.options.at});
        auto options = strip_options(c);
        options.width = ui::fill_width;
        options.at.reset();
        page.tabs(c.options.id, c.names, c.value, std::move(options));
        describe_control(c.children[static_cast<std::size_t>(c.value)], page, kept);
        page.end();
        break;
    }
    case form_part::list:
        describe_list(c, page);
        break;
    case form_part::column:
        page.column(c.options);
        children();
        break;
    case form_part::row:
        page.row(c.options);
        children();
        break;
    case form_part::grid:
        page.grid(c.count, c.options);
        children();
        break;
    case form_part::panel:
        page.panel(c.text, c.options);
        children();
        break;
    }
}

ui::control_page describe(const form_item& root, kept_pictures* kept = nullptr) {
    ui::control_page page;
    for (const auto& c : root.children)
        describe_control(c, page, kept);
    return page;
}

/// Runs `each` for every item in `in`.
template <class Item, class Each> void for_items(Item& in, const Each& each) {
    for (auto& child : in.children) {
        each(child);
        for_items(child, each);
    }
}

/// The entries of the page's palette that an item's words are coloured in.
void note_colours(const form_item& c, std::bitset<256>& entries) {
    const auto note = [&entries](int colour) {
        if (colour >= 0 && colour < 256)
            entries.set(static_cast<std::size_t>(colour));
    };
    note(c.options.colour), note(c.options.value_colour);
    std::ranges::for_each(c.part_colours, note);
    for (const auto& row : c.rows) {
        note(row.colour);
        std::ranges::for_each(row.cell_colours, note);
    }
}

/// The pictures in full colour among a page's items.
std::vector<const content::image*> full_colour_of(const form_item& root) {
    std::vector<const content::image*> out;
    for_items(root, [&out](const form_item& c) {
        if (c.image && c.image->format == content::pixel_format::rgba8)
            out.push_back(c.image.get());
    });
    return out;
}

/// Whether the player has the item `id` before them, to work it: in the tab on show, as is all it
/// is inside, and not greyed.
bool offered(const form_item& in, std::string_view id) {
    // (A container that is greyed greys all in it. Tabs and lists are greyed by themselves: what a
    // greyed strip of tabs has on show is worked still.)
    for (std::size_t i = 0; i < in.children.size(); ++i) {
        const auto& c = in.children[i];
        if (in.part == form_part::tabs && static_cast<int>(i) != in.value)
            continue;
        if (c.options.id == id)
            return c.options.enabled;
        if ((c.options.enabled || c.part == form_part::tabs) && offered(c, id))
            return true;
    }
    return false;
}

form_value value_of(const form_item& c, const ui::control_event& event, int row) {
    switch (c.part) {
    case form_part::toggle:
        return event.value != 0;
    case form_part::slider:
        return std::clamp(event.value, c.low, c.high);
    case form_part::choice:
    case form_part::tabs:
        return std::clamp(event.value, 0, static_cast<int>(c.names.size()) - 1) + 1;
    case form_part::text_field:
        return event.text;
    case form_part::list:
        return row;
    default:
        return {};
    }
}

} // namespace

core::result<void> form_view::show(const nlohmann::json& form) {
    const auto asked = form_look_of(form, from_);
    if (!asked)
        return std::unexpected(asked.error());
    // (A look is read once for as long as the page asks for the same.)
    auto written = asked->keys.dump(-1, ' ', false, nlohmann::json::error_handler_t::replace);
    std::optional<form_look> look;
    if (written != look_of_) {
        auto read = read_form_look(*asked, from_, item_entries_);
        if (!read)
            return std::unexpected(read.error());
        look = std::move(*read);
    }
    auto items =
        read_form_items(form, (look ? *look : look_).space, from_.pictures, from_.names.get());
    if (!items)
        return std::unexpected(items.error());
    // (The entries of the items' pictures and words stay theirs: where the look has put a colour of
    // its own in one, it is read again.)
    auto entries = item_entries_;
    for_items(*items, [&entries](const form_item& c) {
        if (c.image)
            entries |= ui::entries_used(*c.image);
        note_colours(c, entries);
    });
    if (((look ? *look : look_).placed & entries & ~item_entries_).any()) {
        auto read = read_form_look(*asked, from_, entries);
        if (!read)
            return std::unexpected(read.error());
        look = std::move(*read);
    }
    // (What is kept is known by its picture: none is kept of a picture that is let go. The others'
    // stay, as making them anew takes a while.)
    auto shown = full_colour_of(*items);
    if (const auto& view = (look ? *look : look_).look.view)
        shown.push_back(view.get());
    pictures_.keep_only(shown);
    if (look) {
        look_ = std::move(*look);
        look_of_ = std::move(written);
    }
    items_ = std::move(*items);
    item_entries_ = entries;
    for_items(items_, [this](form_item& c) {
        if (c.value_given || c.options.id.empty())
            return;
        const auto at = kept_.find(c.options.id);
        if (at == kept_.end())
            return;
        const auto& was = at->second;
        if (c.part == form_part::text_field)
            c.typed = was.typed.substr(0, static_cast<std::size_t>(c.count));
        else if (c.part == form_part::toggle)
            c.value = was.value != 0;
        else if (c.part == form_part::slider)
            c.value = std::clamp(was.value, c.low, c.high);
        else if (c.part == form_part::choice || c.part == form_part::tabs)
            c.value = std::clamp(was.value, 0, static_cast<int>(c.names.size()) - 1);
        else if (c.part == form_part::list)
            c.value = was.value <= static_cast<int>(c.rows.size()) ? was.value : 0;
    });
    changed_ = true;
    return {};
}

const form_item* form_view::find(std::string_view id) const {
    const form_item* found = nullptr;
    for_items(items_, [&](const form_item& c) {
        if (!found && c.options.id == id)
            found = &c;
    });
    return found;
}

std::vector<std::string> form_view::beyond(const render::renderer& r,
                                           const content::font& font) const {
    auto root = items_;
    std::vector<form_item*> tabs;
    const auto note = [&tabs](const auto& self, form_item& in) -> void {
        if (in.part == form_part::tabs)
            tabs.push_back(&in);
        for (auto& child : in.children)
            self(self, child);
    };
    note(note, root);
    std::vector<std::string> out;
    // (Of one control and one way out of the page, only the first is told.)
    const auto look = [&] {
        ui::control_set set;
        if (!set.set(describe(root), r, font, look_.look.looks, look_.area))
            return;
        for (const auto& c : set.placed()) {
            if (!c.shown)
                continue;
            const auto& n = *c.node;
            const auto& name = !n.name.empty() ? n.name : n.options.id;
            const std::string who =
                n.kind == ui::control_kind::heads  ? core::tr("form_view.tables_headings")
                : name.empty()                     ? std::string("a control")
                : n.kind == ui::control_kind::line ? core::tr("form_view.row", {c.id})
                                                   : "'" + name.substr(0, 40) + "'";
            int high = c.area.h;
            if (n.kind == ui::control_kind::words)
                high = static_cast<int>(ui::wrap_text(r, font, n.name, c.area.w).size()) *
                       font.rows_in_units();
            const int right = c.room.x + c.room.w, bottom = c.room.y + c.room.h;
            std::string wrong;
            if (c.area.w < 1)
                wrong = core::tr("form_view.has_no_width_left_others", {who});
            else if (c.area.x + c.area.w > right)
                wrong = core::tr("form_view.ends_right_part_page_laid",
                                 {who, std::to_string(c.area.x + c.area.w - right)});
            else if (c.area.y + high > bottom)
                wrong = core::tr("form_view.ends_below_part_page_laid",
                                 {who, std::to_string(c.area.y + high - bottom)});
            else
                continue;
            if (std::ranges::find(out, wrong) == out.end())
                out.push_back(std::move(wrong));
            return;
        }
    };
    look();
    for (auto* const strip : tabs) {
        const int was = strip->value;
        for (int i = 0; i < static_cast<int>(strip->names.size()); ++i)
            if (i != was) {
                strip->value = i;
                look();
            }
        strip->value = was;
    }
    return out;
}

void form_view::lay_out(ui::screen_context& ctx) {
    set_.set(describe(items_, &pictures_), ctx.renderer, ctx.font, look_.look.looks, look_.area);
    changed_ = false;
}

form_view::asked form_view::handle(ui::screen_context& ctx) {
    // (A page asked anew since it was last laid out is judged by what it now says.)
    if (changed_ || !set_.laid_out())
        lay_out(ctx);
    const auto& in = ctx.input;
    stir_ = in.any_pressed() || !in.codes_pressed().empty() || in.pointer_dx() != 0 ||
            in.pointer_dy() != 0 || in.code_down("mouse:left") ||
            std::ranges::any_of(std::initializer_list<const char*>{"ui.up", "ui.down", "ui.left",
                                                                   "ui.right", "ui.select"},
                                [&in](const char* action) { return in.down(action); });
    asked out;
    // (A page with nothing on it can still be left.)
    if (!set_.laid_out() && in.pressed("ui.back"))
        out.back = true;
    for (const auto& event : set_.handle(in)) {
        if (event.what == ui::control_event::kind::back) {
            out.back = true;
            break;
        }
        // (An item's id is the last of its groups' names; a row's, its number, after its list's.)
        std::string_view id = event.id;
        const auto last = [&id] {
            const auto slash = id.rfind('/');
            const auto name = slash == std::string_view::npos ? id : id.substr(slash + 1);
            id = slash == std::string_view::npos ? std::string_view() : id.substr(0, slash);
            return name;
        };
        asked::work work;
        work.id = last();
        if (!work.id.empty() && work.id.front() >= '0' && work.id.front() <= '9') {
            std::from_chars(work.id.data(), work.id.data() + work.id.size(), work.row);
            work.id = last();
        }
        const auto* const item = find(work.id);
        if (!item)
            continue;
        work.value = value_of(*item, event, work.row);
        work.chosen = event.what == ui::control_event::kind::chosen;
        out.worked.push_back(std::move(work));
    }
    return out;
}

void form_view::settle(ui::screen_context& ctx) {
    // (A page nothing has touched stands as it was laid out: a long list is not laid out afresh
    // every tick.)
    if (changed_ || stir_ || stirred_)
        lay_out(ctx);
    stirred_ = stir_;
}

std::optional<int> form_view::take(const asked::work& work) {
    // (What an event before it in the tick has taken away is not worked.)
    if (!offered(items_, work.id))
        return std::nullopt;
    form_item* item = nullptr;
    for_items(items_, [&](form_item& c) {
        if (c.options.id == work.id)
            item = &c;
    });
    if (work.row > 0 && (work.row > static_cast<int>(item->rows.size()) ||
                         !item->rows[static_cast<std::size_t>(work.row - 1)].enabled))
        return std::nullopt;
    if (const auto* const on = std::get_if<bool>(&work.value))
        item->value = *on ? 1 : 0;
    else if (const auto* const number = std::get_if<int>(&work.value))
        item->value = item->part == form_part::choice || item->part == form_part::tabs
                          ? *number - 1
                          : *number; // (a row taken stays marked)
    else if (const auto* const text = std::get_if<std::string>(&work.value))
        item->typed = *text;
    if (!item->value_given && item->part != form_part::button)
        kept_[work.id] = {item->value, item->typed};
    changed_ = true;
    return item->function;
}

void form_view::draw(ui::screen_context& ctx) {
    // (As last laid out, by a tick: drawing changes nothing, so that a page plays the same whether
    // or not it is drawn.)
    auto& r = ctx.renderer;
    ui::install_image_palette(r, *look_.palette);
    r.clear(0, render::ink(look_.look.clear));
    if (look_.look.backdrop)
        r.draw_sprite({}, 0, 0, *look_.look.backdrop);
    // (With nothing under it, a display of 256 colours shows it too, in the nearest.)
    if (look_.look.view && !look_.look.backdrop)
        pictures_.draw(r, *look_.look.view, {0, 0, look_.space.width, look_.space.height},
                       {.how = picture_look::fit::stretch});
    else
        draw_view_over(r, pictures_, look_.look.view.get(),
                       {0, 0, look_.space.width, look_.space.height});
    set_.draw(r, ctx.font, look_.look.looks);
}

} // namespace starspeed::games::screens
