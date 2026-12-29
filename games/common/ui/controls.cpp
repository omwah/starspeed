#include "games/common/ui/controls.h"

#include "core/words.h"
#include "games/common/ui/control_skin.h"
#include "games/common/ui/scroll_bar.h"
#include "games/common/ui/talk_boxes.h"
#include "games/common/ui/ui.h"

#include <algorithm>
#include <climits>
#include <set>
#include <utility>

namespace starspeed::games::ui {

// ------------------------------------------------------------------------------- the description

control_page::control_page() {
    root_.kind = control_kind::column;
}

control_node& control_page::add(control_kind kind, std::string name, control_options options) {
    control_node* in = &root_;
    for (const auto at : open_)
        in = &in->children[at];
    control_node node;
    node.kind = kind;
    node.name = std::move(name);
    node.options = std::move(options);
    in->children.push_back(std::move(node));
    return in->children.back();
}

void control_page::open(control_kind kind, std::string name, control_options options) {
    control_node* in = &root_;
    for (const auto at : open_)
        in = &in->children[at];
    const std::size_t at = in->children.size();
    add(kind, std::move(name), std::move(options));
    open_.push_back(at);
}

void control_page::end() {
    if (!open_.empty())
        open_.pop_back();
}

void control_page::words(std::string text, control_options options) {
    add(control_kind::words, std::move(text), std::move(options));
}

void control_page::button(std::string name, control_options options) {
    add(control_kind::button, std::move(name), std::move(options));
}

void control_page::toggle(std::string name, bool on, control_options options) {
    add(control_kind::toggle, std::move(name), std::move(options)).value = on ? 1 : 0;
}

void control_page::slider(std::string name, int value, int low, int high, int step,
                          control_options options) {
    auto& n = add(control_kind::slider, std::move(name), std::move(options));
    n.low = low, n.high = high, n.step = step;
    n.value = std::clamp(value, low, std::max(low, high));
}

void control_page::choice(std::string name, std::vector<std::string> values, int current,
                          control_options options) {
    auto& n = add(control_kind::choice, std::move(name), std::move(options));
    n.value = std::clamp(current, 0, std::max(0, static_cast<int>(values.size()) - 1));
    n.parts = std::move(values);
}

void control_page::text_field(std::string name, std::string value, int most,
                              control_options options) {
    auto& n = add(control_kind::text_field, std::move(name), std::move(options));
    n.text = std::move(value);
    n.count = most;
}

void control_page::picture(std::shared_ptr<const content::image> image, int w, int h,
                           control_options options) {
    auto& n = add(control_kind::picture, {}, std::move(options));
    n.image = std::move(image);
    n.image_w = w, n.image_h = h;
}

void control_page::tabs(std::string name, std::vector<std::string> titles, int current,
                        control_options options) {
    auto& n = add(control_kind::tabs, std::move(name), std::move(options));
    n.value = std::clamp(current, 0, std::max(0, static_cast<int>(titles.size()) - 1));
    n.parts = std::move(titles);
}

void control_page::line(std::string name, std::vector<std::string> cells, std::vector<int> shares,
                        control_options options) {
    auto& n = add(control_kind::line, std::move(name), std::move(options));
    n.parts = std::move(cells);
    n.shares = std::move(shares);
}

void control_page::heads(std::vector<std::string> cells, std::vector<int> shares) {
    auto& n = add(control_kind::heads, {}, {});
    n.parts = std::move(cells);
    n.shares = std::move(shares);
}

void control_page::column(control_options options) {
    open(control_kind::column, {}, std::move(options));
}
void control_page::row(control_options options) {
    open(control_kind::row, {}, std::move(options));
}
void control_page::grid(int columns, control_options options) {
    open(control_kind::grid, {}, std::move(options));
    control_node* in = &root_;
    for (const auto at : open_)
        in = &in->children[at];
    in->count = std::max(1, columns);
}
void control_page::scroll(std::string name, int lines, control_options options) {
    open(control_kind::scroll, std::move(name), std::move(options));
    control_node* in = &root_;
    for (const auto at : open_)
        in = &in->children[at];
    in->count = std::max(1, lines);
}
void control_page::panel(std::string title, control_options options) {
    open(control_kind::panel, std::move(title), std::move(options));
}

// -------------------------------------------------------------------------------------- layout

namespace {

bool takes_focus(control_kind kind) {
    switch (kind) {
    case control_kind::button:
    case control_kind::toggle:
    case control_kind::slider:
    case control_kind::choice:
    case control_kind::line:
    case control_kind::text_field:
    case control_kind::tabs:
        return true;
    default:
        return false;
    }
}

/// Whether Left and Right change the control's value.
bool has_value(control_kind kind) {
    return kind == control_kind::slider || kind == control_kind::choice ||
           kind == control_kind::tabs;
}

std::string own_name(const control_node& n) {
    return n.options.id.empty() ? n.name : n.options.id;
}

std::string mistake_in(const control_node& node, const std::string& path,
                       std::set<std::string>& seen) {
    for (const auto& n : node.children) {
        const auto name = own_name(n);
        const auto id = path.empty() ? name : path + "/" + name;
        if (takes_focus(n.kind) || n.kind == control_kind::scroll) {
            if (name.empty())
                return core::tr("controls.control_has_no_name");
            if (!seen.insert(id).second)
                return core::tr("controls.two_controls_called", {id});
        }
        if (n.kind == control_kind::slider && (n.high <= n.low || n.step <= 0))
            return core::tr("controls.slider_has_no_range", {id});
        if ((n.kind == control_kind::choice || n.kind == control_kind::tabs) && n.parts.empty())
            return core::tr("controls.has_nothing_choose_from", {id});
        const bool named = n.kind == control_kind::panel || n.kind == control_kind::scroll;
        if (auto found = mistake_in(n, named && !name.empty() ? id : path, seen); !found.empty())
            return found;
    }
    return {};
}

/// Whether what has been held for `ticks` acts again in this one.
bool repeats(int ticks) {
    return ticks >= repeat_after && (ticks - repeat_after) % repeat_every == 0;
}

} // namespace

bool control_set::set(control_page page, const render::renderer& r, const content::font& font,
                      const control_skin& skin, const render::rect& area) {
    placed_.clear();
    scrollers_.clear();
    std::set<std::string> seen;
    error_ = mistake_in(page.root(), {}, seen);
    page_ = std::make_unique<control_page>(std::move(page));
    if (!error_.empty())
        return false;
    lay_out(r, font, skin, area);
    // (The focus stays on its name; one that has gone leaves it to what is where it was.)
    const int at = index_of(focus_);
    if (at < 0 || !placed_[static_cast<std::size_t>(at)].focusable) {
        int best = -1, far = INT_MAX;
        for (int i = 0; i < static_cast<int>(placed_.size()); ++i)
            if (placed_[static_cast<std::size_t>(i)].focusable) {
                const int away = focus_.empty() ? i : std::abs(i - focus_index_);
                if (away < far)
                    best = i, far = away;
            }
        focus_ = best < 0 ? std::string() : placed_[static_cast<std::size_t>(best)].id;
    }
    if (const int now = index_of(focus_); now >= 0)
        focus_index_ = now;
    if (follow_focus())
        lay_out(r, font, skin, area);
    // (Nor is a field typed in that has gone, or is greyed.)
    if (const int typed = index_of(typing_);
        typed < 0 || !placed_[static_cast<std::size_t>(typed)].focusable)
        typing_.clear();
    return true;
}

void control_set::lay_out(const render::renderer& r, const content::font& font,
                          const control_skin& skin, const render::rect& area) {
    measuring_ = &r;
    font_ = &font;
    row_ = skin.row, pad_ = skin.pad, gap_ = skin.gap, line_gap_ = skin.line_gap;
    gutter_ = skin.gutter;
    text_ = font.rows_in_units();
    whole_ = area;
    placed_.clear();
    scrollers_.clear();
    placed_control in;
    in.room = area;
    skin_ = &skin;
    place(page_->root(), area, {}, in);
}

void control_set::place_mark(placed_control& c, const control_skin& skin) const {
    const auto& a = c.area;
    c.style = c.node->options.style.value_or(skin.toggles);
    const int word =
        std::max(measuring_->text_width(*font_, "Off"), measuring_->text_width(*font_, "On"));
    int wide = 0, high = 0, needed = 0;
    switch (c.style) {
    case toggle_style::check:
        high = wide = needed = std::max(6, std::min(a.h - 6, text_));
        break;
    case toggle_style::toggle_switch:
        high = std::max(8, std::min(a.h - 8, text_ - 2));
        wide = 2 * high;
        needed = wide + pad_ + word;
        break;
    case toggle_style::pair: {
        high = std::max(8, std::min(a.h - 4, text_ + 2));
        int cell = word + std::max(6, 2 * pad_);
        // (A narrow control has narrower sides, down to the words themselves.)
        if (const int room = a.w - 3 * pad_; 2 * cell > room)
            cell = std::max(word + 4, room / 2);
        wide = needed = 2 * cell;
        break;
    }
    }
    // (In the right half, or further left where it would not fit there: in a very narrow control as
    // far as its edge, so that it does not reach into what is beside it.)
    const int x = std::max(a.x, std::min(a.x + std::max(value_column(a.w, gutter_), 2 * pad_),
                                         a.x + a.w - pad_ - needed));
    c.mark = {x, a.y + (a.h - high) / 2, wide, high};
}

cell_place line_cell(const control_node& line, std::size_t i, const render::rect& area, int pad,
                     int gutter) {
    int total = 0, before = 0;
    for (std::size_t k = 0; k < line.shares.size(); ++k) {
        total += line.shares[k];
        if (k < i)
            before += line.shares[k];
    }
    if (total <= 0 || i >= line.shares.size())
        return {area.x + 2 * pad, 0};
    const int room = area.w - 3 * pad, words_x = area.x + 2 * pad;
    const int x = words_x + room * before / total + (i ? gutter : 0);
    const int end = words_x + room * (before + line.shares[i]) / total;
    return {x, end - x - 2};
}

bool control_set::tip_repeats(const placed_control& c) const {
    const auto& n = *c.node;
    const auto& tip = c.enabled ? n.options.tip : c.why;
    if (tip.empty())
        return false;
    const auto& a = c.area;
    const auto wide = [&](const std::string& words) {
        return measuring_->text_width(*font_, words);
    };
    if (n.kind == control_kind::line) {
        std::string spaced, coloned;
        for (std::size_t i = 0; i < n.parts.size(); ++i) {
            if (wide(n.parts[i]) > line_cell(n, i, a, pad_, gutter_).room)
                return false; // (cut short: the tip has the whole)
            spaced += (i ? " " : "") + n.parts[i];
            coloned += (i ? ": " : "") + n.parts[i];
        }
        return tip == spaced || tip == coloned;
    }
    if (tip != n.name)
        return false;
    // (The room the words have, as they are drawn: control_draw.cpp.)
    int room = 0;
    switch (n.kind) {
    case control_kind::button:
        room = a.w - 4 * pad_;
        break;
    case control_kind::toggle:
        room = c.mark.x - (a.x + 2 * pad_) - pad_;
        break;
    case control_kind::slider:
        room = slider_start(a.w, n.options.label_room, gutter_) - 3 * pad_ - gutter_;
        break;
    case control_kind::choice:
    case control_kind::text_field:
        room = a.w / 2 - 3 * pad_; // (the gutter is kept clear beside them)
        break;
    default: // (words are wrapped, not cut)
        return n.kind == control_kind::words;
    }
    return wide(n.name) <= room;
}

int control_set::width_of(const control_node& node) const {
    const int words = measuring_->text_width(*font_, node.name);
    switch (node.kind) {
    case control_kind::picture:
        return node.image_w;
    case control_kind::words:
        return words;
    default:
        return words + 2 * pad_ + 2 * pad_; // (the mark's room too)
    }
}

std::vector<int> control_set::widths_in_row(const control_node& row, int width) const {
    std::vector<int> out;
    int left = width, count = 0, fills = 0;
    for (const auto& child : row.children) {
        const int own = child.options.at                    ? 0
                        : child.options.width == fill_width ? 0
                        : child.options.width > 0           ? child.options.width
                                                            : width_of(child);
        out.push_back(own);
        if (child.options.at)
            continue;
        left -= own + (count++ > 0 ? gap_ : 0);
        fills += child.options.width == fill_width;
    }
    for (std::size_t i = 0; i < out.size(); ++i)
        if (const auto& o = row.children[i].options; !o.at && o.width == fill_width)
            out[i] = std::max(0, left) / fills;
    return out;
}

int control_set::height_of(const control_node& node, int width) const {
    if (node.options.at)
        return 0;
    switch (node.kind) {
    case control_kind::words:
        return static_cast<int>(wrap_text(*measuring_, *font_, node.name, width).size()) * text_;
    case control_kind::picture:
        return node.image_h;
    case control_kind::heads:
        return text_ + 2;
    case control_kind::column:
    case control_kind::panel: {
        const bool panel = node.kind == control_kind::panel;
        const int inner = panel ? width - 2 * pad_ : width;
        int high = 0, count = 0;
        if (panel && !node.name.empty())
            high = text_, count = 1;
        for (const auto& child : node.children)
            if (!child.options.at)
                high += height_of(child, inner), ++count;
        return high + std::max(0, count - 1) * gap_ + (panel ? 2 * pad_ : 0);
    }
    case control_kind::row: {
        int high = 0;
        const auto widths = widths_in_row(node, width);
        for (std::size_t i = 0; i < widths.size(); ++i)
            high = std::max(high, height_of(node.children[i], widths[i]));
        return high;
    }
    case control_kind::grid: {
        const int n = static_cast<int>(std::ranges::count_if(
            node.children, [](const control_node& child) { return !child.options.at; }));
        const int rows = (n + node.count - 1) / node.count;
        return rows * row_ + std::max(0, rows - 1) * gap_;
    }
    case control_kind::scroll:
        if (node.options.line_height > 0)
            return node.count * node.options.line_height;
        return node.count * row_ + (node.count - 1) * line_gap_;
    default:
        return row_;
    }
}

void control_set::place(const control_node& node, const render::rect& area, const std::string& path,
                        placed_control in) {
    const auto child_path = [&](const control_node& n) {
        const auto name = own_name(n);
        const bool named =
            n.kind == control_kind::panel || n.kind == control_kind::scroll || takes_focus(n.kind);
        return !named || name.empty() ? path : path.empty() ? name : path + "/" + name;
    };
    const auto put = [&](const control_node& n, render::rect where, placed_control from) {
        if (n.options.at)
            where = from.room = *n.options.at;
        // (Greyed by itself or by what it is in; the nearest reason given is the one told.)
        if (!n.options.enabled) {
            from.enabled = false;
            if (!n.options.why.empty())
                from.why = n.options.why;
        }
        const bool container = n.kind == control_kind::column || n.kind == control_kind::row ||
                               n.kind == control_kind::grid || n.kind == control_kind::scroll ||
                               n.kind == control_kind::panel;
        if (container) {
            if (n.kind == control_kind::panel || n.kind == control_kind::scroll) {
                placed_control c = from;
                c.node = &n, c.id = child_path(n), c.area = where;
                placed_.push_back(std::move(c));
            }
            place(n, where, child_path(n), from);
            return;
        }
        placed_control c = std::move(from);
        c.node = &n;
        c.id = child_path(n);
        c.area = c.shown ? where : render::rect{};
        c.focusable = c.enabled && takes_focus(n.kind);
        if (n.kind == control_kind::toggle)
            place_mark(c, *skin_);
        if (c.shown)
            c.tip_repeats = tip_repeats(c);
        placed_.push_back(std::move(c));
    };

    if (node.kind == control_kind::row) {
        const auto widths = widths_in_row(node, area.w);
        placed_control from = in;
        from.row_group = static_cast<int>(placed_.size());
        int x = area.x;
        for (std::size_t i = 0; i < widths.size(); ++i) {
            const auto& child = node.children[i];
            const int w = widths[i];
            if (child.options.at) {
                put(child, {}, in);
                continue;
            }
            put(child, {x, area.y, w, std::max(1, height_of(child, w))}, from);
            x += w + gap_;
        }
    } else if (node.kind == control_kind::grid) {
        const int w = (area.w - (node.count - 1) * gap_) / node.count;
        placed_control from = in;
        from.in_grid = true;
        int cell = 0;
        for (const auto& child : node.children) {
            if (child.options.at) {
                put(child, {}, in);
                continue;
            }
            const int column = cell % node.count, line = cell / node.count;
            ++cell;
            put(child, {area.x + column * (w + gap_), area.y + line * (row_ + gap_), w, row_},
                from);
        }
    } else if (node.kind == control_kind::scroll) {
        scroller s;
        s.id = path;
        s.shown = node.count;
        s.count = static_cast<int>(node.children.size());
        s.bar_w = s.count > s.shown ? scroll_bar_width(row_, area.w / 8) : 0;
        s.headings = node.options.headings;
        s.area = area;
        s.stops = node.options.stops;
        int& first = scroll_[path].first;
        first = std::clamp(first, 0, std::max(0, s.count - s.shown));
        const int group = static_cast<int>(scrollers_.size());
        scrollers_.push_back(s);
        const int w = area.w - (s.bar_w ? s.bar_w + gap_ : 0);
        const int own = node.options.line_height;
        const int high = own > 0 ? own : row_, step = own > 0 ? own : row_ + line_gap_;
        for (int i = 0; i < s.count; ++i) {
            placed_control from = in;
            from.scroll_group = group;
            from.line = i;
            from.shown = i >= first && i < first + s.shown;
            put(node.children[static_cast<std::size_t>(i)],
                {area.x, area.y + (i - first) * step, w, high}, from);
        }
        scrollers_[static_cast<std::size_t>(group)].end = placed_.size();
    } else {
        const bool panel = node.kind == control_kind::panel;
        const int x = area.x + (panel ? pad_ : 0), w = area.w - (panel ? 2 * pad_ : 0);
        int y = area.y + (panel ? pad_ : 0);
        if (panel && !node.name.empty())
            y += text_ + gap_;
        for (const auto& child : node.children) {
            const int high = height_of(child, w);
            const int wide = child.kind == control_kind::picture ? std::min(w, child.image_w) : w;
            put(child, {x, y, wide, high}, in);
            if (!child.options.at)
                y += high + gap_;
        }
    }
}

// --------------------------------------------------------------------------------- finding things

int control_set::index_of(std::string_view id) const {
    if (!id.empty())
        for (std::size_t i = 0; i < placed_.size(); ++i)
            if (placed_[i].id == id && takes_focus(placed_[i].node->kind))
                return static_cast<int>(i);
    return -1;
}

const placed_control* control_set::find(std::string_view id) const {
    if (const int at = index_of(id); at >= 0)
        return &placed_[static_cast<std::size_t>(at)];
    for (const auto& c : placed_)
        if (c.id == id)
            return &c;
    return nullptr;
}

int control_set::under(int x, int y) const {
    // (The last placed is drawn over the others; a panel hides what is under it.)
    for (std::size_t i = placed_.size(); i-- > 0;)
        if (const auto& c = placed_[i]; c.shown && inside(c.area, x, y)) {
            if (takes_focus(c.node->kind))
                return static_cast<int>(i);
            if (c.node->kind == control_kind::panel)
                return -1;
        }
    return -1;
}

bool control_set::covered(std::size_t after, int x, int y) const {
    for (std::size_t i = after; i < placed_.size(); ++i)
        if (const auto& c = placed_[i];
            c.shown && (takes_focus(c.node->kind) || c.node->kind == control_kind::panel) &&
            inside(c.area, x, y))
            return true;
    return false;
}

void control_set::focus_on(std::string_view id) {
    const int at = index_of(id);
    if (at >= 0 && placed_[static_cast<std::size_t>(at)].focusable && focus_ != id) {
        focus_ = id;
        focus_by_pointer_ = false;
        focus_index_ = at;
        focus_ticks_ = 0;
    }
}

void control_set::point_focus(std::string_view id) {
    if (focus_ == id)
        return;
    focus_on(id);
    focus_by_pointer_ = focus_ == id;
}

bool control_set::follow_focus() {
    // (Only a focus that has changed pulls an area along: one the wheel has left stays behind.)
    if (focus_ == followed_)
        return false;
    followed_ = focus_;
    const int at = index_of(focus_);
    if (at < 0 || placed_[static_cast<std::size_t>(at)].scroll_group < 0)
        return false;
    const auto& c = placed_[static_cast<std::size_t>(at)];
    const auto& s = scrollers_[static_cast<std::size_t>(c.scroll_group)];
    int& first = scroll_[s.id].first;
    const int was = first;
    first = std::clamp(first, c.line + 1 - s.shown, c.line);
    // (The words over the line, where the area has room for both; not for a line the pointer is on,
    // which would move from under it.)
    if (s.headings && !focus_by_pointer_ && s.shown >= 2 && first == c.line)
        for (const auto& d : placed_)
            if (d.scroll_group == c.scroll_group && d.line == c.line - 1 &&
                d.node->kind == control_kind::words)
                first = c.line - 1;
    return first != was;
}

int control_set::scrolled(std::string_view id) const {
    const auto at = scroll_.find(id);
    return at == scroll_.end() ? 0 : at->second.first;
}

std::string control_set::tip_of() const {
    const auto says = [this](const std::string& id) {
        const auto* c = find(id);
        return c && c->shown && !c->tip_repeats &&
               !(c->enabled ? c->node->options.tip : c->why).empty();
    };
    if (pointer_hover_ && says(hover_))
        return hover_;
    if (!pointer_hover_ && focus_ticks_ >= tip_after && says(focus_))
        return focus_;
    return {};
}

// -------------------------------------------------------------------------------------- movement

int control_set::neighbour(int from, way direction, bool fresh) const {
    const auto& c = placed_[static_cast<std::size_t>(from)];
    const auto& o = c.node->options;
    const std::string& named = direction == way::up     ? o.up
                               : direction == way::down ? o.down
                               : direction == way::left ? o.left
                                                        : o.right;
    if (!named.empty())
        for (std::size_t i = 0; i < placed_.size(); ++i)
            if (placed_[i].focusable && own_name(*placed_[i].node) == named)
                return static_cast<int>(i);
    const bool vertical = direction == way::up || direction == way::down;
    const int sign = direction == way::up || direction == way::left ? -1 : 1;
    // (Within a scrolling area Up and Down go line by line, shown or not.)
    if (vertical && c.scroll_group >= 0) {
        int best = -1;
        for (std::size_t i = 0; i < placed_.size(); ++i) {
            const auto& d = placed_[i];
            if (!d.focusable || d.scroll_group != c.scroll_group || (d.line - c.line) * sign <= 0)
                continue;
            if (best < 0 || (d.line - placed_[static_cast<std::size_t>(best)].line) * sign < 0)
                best = static_cast<int>(i);
        }
        if (best >= 0)
            return best;
    }
    // Where it is left from: the whole of a scrolling area, for one of its lines.
    render::rect f = c.area;
    if (c.scroll_group >= 0 && vertical) {
        const auto& s = scrollers_[static_cast<std::size_t>(c.scroll_group)].area;
        f.y = s.y, f.h = s.h;
    }
    struct span {
        int low, high;
    };
    const auto along = [vertical](const render::rect& a) {
        return vertical ? span{a.y, a.y + a.h} : span{a.x, a.x + a.w};
    };
    const auto across = [vertical](const render::rect& a) {
        return vertical ? span{a.x, a.x + a.w} : span{a.y, a.y + a.h};
    };
    const auto centre = [](span s) { return (s.low + s.high) / 2; };
    const auto apart = [](span a, span b) {
        return std::max(0, std::max(a.low - b.high, b.low - a.high) + 1);
    };
    const auto usable = [&](const placed_control& d, std::size_t i) {
        return d.focusable && d.shown && static_cast<int>(i) != from &&
               !(vertical && c.scroll_group >= 0 && d.scroll_group == c.scroll_group);
    };
    // Ahead: those in line first, then the nearest of the others.
    int best = -1;
    long long best_score = 0;
    for (std::size_t i = 0; i < placed_.size(); ++i) {
        const auto& d = placed_[i];
        if (!usable(d, i))
            continue;
        const auto a = along(d.area), b = along(f);
        const bool ahead = sign > 0 ? a.low >= b.high : a.high <= b.low;
        if (!ahead)
            continue;
        const int gap = sign > 0 ? a.low - b.high : b.low - a.high;
        const int aside = apart(across(f), across(d.area));
        const long long score = (aside > 0 ? 1'000'000LL + aside * 4LL : 0LL) + gap * 1000LL +
                                std::abs(centre(across(d.area)) - centre(across(c.area)));
        if (best < 0 || score < best_score)
            best = static_cast<int>(i), best_score = score;
    }
    if (best >= 0 || !fresh || c.in_grid ||
        (vertical && c.scroll_group >= 0 &&
         scrollers_[static_cast<std::size_t>(c.scroll_group)].stops))
        return best;
    // Round to the other end: the page going up and down, a row going left and right. A held key
    // stops at the end.
    for (std::size_t i = 0; i < placed_.size(); ++i) {
        const auto& d = placed_[i];
        if (!usable(d, i) || (!vertical && (c.row_group < 0 || d.row_group != c.row_group)))
            continue;
        const auto a = along(d.area);
        const int aside = apart(across(f), across(d.area));
        const long long score = (aside > 0 ? 1'000'000'000LL : 0LL) +
                                (sign > 0 ? a.low : -a.high) * 1000LL +
                                std::abs(centre(across(d.area)) - centre(across(c.area)));
        if (best < 0 || score < best_score)
            best = static_cast<int>(i), best_score = score;
    }
    if (best >= 0)
        return best;
    // (A list with nothing above or below it goes round in itself.)
    if (vertical && c.scroll_group >= 0)
        for (std::size_t i = 0; i < placed_.size(); ++i) {
            const auto& d = placed_[i];
            if (d.focusable && d.scroll_group == c.scroll_group && static_cast<int>(i) != from &&
                (best < 0 || (d.line - placed_[static_cast<std::size_t>(best)].line) * sign < 0))
                best = static_cast<int>(i);
        }
    return best;
}

void control_set::move(way direction, bool fresh) {
    const int from = index_of(focus_);
    if (from < 0)
        return;
    if (const int to = neighbour(from, direction, fresh); to >= 0)
        focus_on(placed_[static_cast<std::size_t>(to)].id);
}

// ---------------------------------------------------------------------------------------- input

void control_set::change(const placed_control& c, int value, std::vector<control_event>& out) {
    const auto& n = *c.node;
    if (value != n.value)
        out.push_back({control_event::kind::changed, c.id, value,
                       n.kind == control_kind::choice || n.kind == control_kind::tabs
                           ? n.parts[static_cast<std::size_t>(value)]
                           : std::string()});
}

void control_set::slide(const placed_control& c, int x, std::vector<control_event>& out) {
    // (The track is in the right half of the control: see control_draw.cpp.)
    const auto& n = *c.node;
    const int start = slider_start(c.area.w, n.options.label_room, gutter_);
    const int left = c.area.x + start,
              width = std::max(1, c.area.w - start - std::max(6 * pad_, n.options.value_room) - 1);
    const int part = std::clamp(x - left, 0, width);
    const int steps = (n.high - n.low + n.step - 1) / n.step;
    const int step =
        static_cast<int>((static_cast<long long>(part) * steps * 2 + width) / (2LL * width));
    change(c, std::min(n.high, n.low + step * n.step), out);
}

void control_set::activate(int at, std::vector<control_event>& out) {
    const auto& c = placed_[static_cast<std::size_t>(at)];
    const auto& n = *c.node;
    switch (n.kind) {
    case control_kind::button:
    case control_kind::line:
        out.push_back({control_event::kind::chosen, c.id, 0, {}});
        break;
    case control_kind::toggle:
        change(c, 1 - n.value, out);
        break;
    case control_kind::choice:
    case control_kind::tabs:
        change(c, (n.value + 1) % static_cast<int>(n.parts.size()), out);
        break;
    case control_kind::text_field:
        typing_ = c.id;
        erase_ticks_ = -1;
        break;
    default:
        break;
    }
}

void control_set::click(int at, int x, std::vector<control_event>& out) {
    const auto& c = placed_[static_cast<std::size_t>(at)];
    const auto& n = *c.node;
    const int count = static_cast<int>(n.parts.size());
    if (n.kind == control_kind::slider) {
        if (x >= c.area.x + slider_start(c.area.w, n.options.label_room, gutter_) - pad_) {
            dragging_ = c.id;
            slide(c, x, out);
        }
    } else if (n.kind == control_kind::button) {
        // (It acts as the pointer is let go over it: sliding off first takes the press back.)
        pressing_ = c.id;
    } else if (n.kind == control_kind::line && n.options.steps > 0 &&
               x >= c.area.x + c.area.w - n.options.steps) {
        out.push_back({control_event::kind::changed,
                       c.id,
                       x < c.area.x + c.area.w - n.options.steps / 2 ? -1 : 1,
                       {}});
    } else if (n.kind == control_kind::choice) {
        // (The arrow before the value goes back; anywhere else goes on.)
        const int middle = c.area.x + value_column(c.area.w, gutter_);
        const bool back = x >= middle && x < middle + 3 * pad_;
        change(c, (n.value + (back ? count - 1 : 1)) % count, out);
    } else if (n.kind == control_kind::toggle && c.style == toggle_style::pair && x >= c.mark.x &&
               x < c.mark.x + c.mark.w) {
        // (A side of the pair chooses itself; anywhere else turns it over, as of the other
        // styles.)
        change(c, x >= c.mark.x + c.mark.w / 2 ? 1 : 0, out);
    } else if (n.kind == control_kind::tabs) {
        change(c, std::clamp((x - c.area.x) * count / std::max(1, c.area.w), 0, count - 1), out);
    } else {
        activate(at, out);
    }
}

void control_set::type(const input::input_state& in, std::vector<control_event>& out) {
    const int at = index_of(typing_);
    if (at < 0) {
        typing_.clear();
        return;
    }
    const auto& c = placed_[static_cast<std::size_t>(at)];
    std::string text = c.node->text;
    const bool shift = in.code_down("key:left_shift") || in.code_down("key:right_shift");
    for (const auto& code : in.codes_in_order()) {
        if (code == "key:backspace") {
            erase_ticks_ = 0;
            if (!text.empty())
                text.pop_back();
            continue;
        }
        char letter = 0;
        if (code == "key:space")
            letter = ' ';
        else if (code.size() == 5 && code.starts_with("key:")) {
            const char k = code[4];
            if (k >= 'a' && k <= 'z')
                letter = shift ? static_cast<char>(k - 'a' + 'A') : k;
            else if (k == '_') // (the minus key's code: a code has no '-' of its own)
                letter = shift ? '_' : '-';
            else if ((k >= '0' && k <= '9') || k == '.' || k == '\'')
                letter = k;
        }
        if (letter && static_cast<int>(text.size()) < c.node->count)
            text.push_back(letter);
    }
    // (Held, it goes on erasing, as a held direction goes on moving.)
    if (!in.code_down("key:backspace"))
        erase_ticks_ = -1;
    else if (erase_ticks_ >= 0 && !in.code_pressed("key:backspace") && repeats(++erase_ticks_) &&
             !text.empty())
        text.pop_back();
    if (text != c.node->text)
        out.push_back({control_event::kind::changed, c.id, 0, text});
    for (const char* const code :
         {"key:return", "key:keypad_enter", "key:escape", "pad:south", "pad:east", "mouse:right"})
        if (in.code_pressed(code))
            typing_.clear();
}

void control_set::scroll_by(std::size_t area, int lines) {
    const auto& s = scrollers_[area];
    int& first = scroll_[s.id].first;
    first = std::clamp(first + lines, 0, std::max(0, s.count - s.shown));
}

bool control_set::scroll_input(const input::input_state& in) {
    const int x = in.pointer_x(), y = in.pointer_y();
    // (The one on top alone, and only where nothing lies over it.)
    for (std::size_t i = scrollers_.size(); i-- > 0;) {
        const auto& s = scrollers_[i];
        if (!inside(s.area, x, y) || covered(s.end, x, y))
            continue;
        if (const int notches = list_notches(in); notches != 0)
            scroll_by(i, 3 * notches);
        if (in.code_pressed("mouse:left") && s.bar_w) {
            const auto bar = bar_of(s);
            if (bar.on(x, y)) {
                const int press = bar.press(x, y);
                if (const auto thumb = bar.thumb();
                    press == 0 && y >= thumb.y && y < thumb.y + thumb.h) {
                    bar_dragged_ = s.id;
                    bar_grab_ = y - thumb.y;
                }
                scroll_by(i, press == 2 || press == -2 ? press / 2 * s.shown : press);
                return true;
            }
        }
        return false;
    }
    return false;
}

scroll_bar control_set::bar_of(const scroller& s) const {
    return {{s.area.x + s.area.w - s.bar_w, s.area.y, s.bar_w, s.area.h},
            scrolled(s.id),
            s.shown,
            s.count};
}

void control_set::drag_bar(int y) {
    for (const auto& s : scrollers_) {
        if (s.id != bar_dragged_ || !s.bar_w)
            continue;
        const auto bar = bar_of(s);
        const auto track = bar.track();
        const int room = track.h - bar.thumb().h, most = s.count - s.shown;
        if (room < 1)
            return;
        // (The nearest line to where the thumb is held; its ends are the list's.)
        const int down = std::clamp(y - bar_grab_ - track.y, 0, room);
        scroll_[s.id].first = static_cast<int>((2LL * down * most + room) / (2LL * room));
        return;
    }
    bar_dragged_.clear(); // (it has gone, or shows all its lines)
}

void control_set::release_button(const input::input_state& in, int pointed,
                                 std::vector<control_event>& out) {
    const bool over = pointed >= 0 && placed_[static_cast<std::size_t>(pointed)].focusable &&
                      placed_[static_cast<std::size_t>(pointed)].id == pressing_;
    held_ = over ? pressing_ : std::string();
    if (in.code_down("mouse:left"))
        return;
    // (Let go here, that is, by the pointer's own button, whatever else is held: one the game took
    // from under the player's finger does nothing.)
    if (over && in.code_released("mouse:left"))
        activate(pointed, out);
    pressing_.clear();
}

std::vector<control_event> control_set::handle(const input::input_state& in) {
    std::vector<control_event> out;
    if (placed_.empty())
        return out;
    const bool clicked = in.code_pressed("mouse:left") && in.pressed("ui.select");
    const int x = in.pointer_x(), y = in.pointer_y();
    const bool moved = in.pointer_dx() != 0 || in.pointer_dy() != 0;
    const std::string was_focus = focus_;

    if (!dragging_.empty()) {
        const int at = index_of(dragging_);
        if (at >= 0 && in.code_down("mouse:left") && !clicked) {
            if (moved)
                slide(placed_[static_cast<std::size_t>(at)], x, out);
        } else if (!clicked) {
            dragging_.clear();
        }
    }
    if (!bar_dragged_.empty()) {
        if (!in.code_down("mouse:left") || clicked)
            bar_dragged_.clear();
        else if (moved)
            drag_bar(y);
    }
    const int pointed = under(x, y);
    // (A button let go and the pointer pressed again within one tick: the first press acts before
    // the next is taken.)
    if (clicked && !pressing_.empty()) {
        if (pointed >= 0 && placed_[static_cast<std::size_t>(pointed)].focusable &&
            placed_[static_cast<std::size_t>(pointed)].id == pressing_ &&
            in.code_released("mouse:left"))
            activate(pointed, out);
        pressing_.clear();
    }
    const bool busy = !dragging_.empty() || !bar_dragged_.empty() || !pressing_.empty();
    if (moved) {
        pointer_hover_ = true;
        hover_ = pointed < 0 ? std::string() : placed_[static_cast<std::size_t>(pointed)].id;
        // (The pointer takes the focus only when it moves.)
        if (pointed >= 0 && !busy && typing_.empty())
            point_focus(placed_[static_cast<std::size_t>(pointed)].id);
    }

    if (!typing_.empty()) {
        if (clicked && (pointed < 0 || placed_[static_cast<std::size_t>(pointed)].id != typing_))
            typing_.clear();
        else {
            type(in, out);
            std::ranges::fill(held_ticks_, -1);
            return out;
        }
    }

    const bool taken_by_bar = scroll_input(in);
    if (clicked) {
        pointer_hover_ = true;
        if (!taken_by_bar && pointed >= 0 && placed_[static_cast<std::size_t>(pointed)].focusable) {
            point_focus(placed_[static_cast<std::size_t>(pointed)].id);
            held_ = focus_;
            click(pointed, x, out);
        }
    } else {
        static constexpr const char* actions[4] = {"ui.up", "ui.down", "ui.left", "ui.right"};
        for (int d = 0; d < 4; ++d) {
            bool fresh = in.pressed(actions[d]), repeat = false;
            // (One held since before the page was there does not count.)
            if (fresh || !in.down(actions[d]))
                held_ticks_[d] = fresh ? 0 : -1;
            else if (held_ticks_[d] >= 0)
                repeat = repeats(++held_ticks_[d]);
            if (!fresh && !repeat)
                continue;
            pointer_hover_ = false;
            const int at = index_of(focus_);
            const auto direction = static_cast<way>(d);
            if (at >= 0 && (direction == way::left || direction == way::right) &&
                has_value(placed_[static_cast<std::size_t>(at)].node->kind)) {
                const auto& c = placed_[static_cast<std::size_t>(at)];
                const auto& n = *c.node;
                const int by = direction == way::left ? -1 : 1;
                if (n.kind == control_kind::slider) {
                    change(c, std::clamp(n.value + by * n.step, n.low, n.high), out);
                } else {
                    const int count = static_cast<int>(n.parts.size());
                    // (A choice goes round; a held key stops at the end.)
                    change(c,
                           fresh ? (n.value + by + count) % count
                                 : std::clamp(n.value + by, 0, count - 1),
                           out);
                }
            } else if (at >= 0 && (direction == way::left || direction == way::right) &&
                       placed_[static_cast<std::size_t>(at)].node->options.steps > 0) {
                out.push_back(
                    {control_event::kind::changed, focus_, direction == way::left ? -1 : 1, {}});
            } else {
                move(direction, fresh);
            }
        }
        if (const int page = static_cast<int>(in.code_pressed("key:pagedown")) -
                             static_cast<int>(in.code_pressed("key:pageup"));
            page != 0) {
            const int at = index_of(focus_);
            if (at >= 0 && placed_[static_cast<std::size_t>(at)].scroll_group >= 0) {
                const int group = placed_[static_cast<std::size_t>(at)].scroll_group;
                const int lines = scrollers_[static_cast<std::size_t>(group)].shown;
                for (int i = 0; i < lines; ++i) {
                    const int from = index_of(focus_);
                    const int to = neighbour(from, page < 0 ? way::up : way::down, false);
                    if (to < 0 || placed_[static_cast<std::size_t>(to)].scroll_group != group)
                        break;
                    focus_on(placed_[static_cast<std::size_t>(to)].id);
                }
            }
        }
        if (in.pressed("ui.back")) {
            out.push_back({control_event::kind::back, {}, 0, {}});
        } else if (in.pressed("ui.select")) {
            if (const int at = index_of(focus_); at >= 0) {
                pointer_hover_ = false;
                held_ = focus_;
                activate(at, out);
            }
        }
    }
    // (A control shows as held while what took it is down.)
    if (!in.down("ui.select") && !in.pressed("ui.select"))
        held_.clear();
    if (!pressing_.empty())
        release_button(in, pointed, out);
    focus_ticks_ = focus_ == was_focus ? std::min(focus_ticks_ + 1, tip_after) : 0;
    return out;
}

} // namespace starspeed::games::ui
