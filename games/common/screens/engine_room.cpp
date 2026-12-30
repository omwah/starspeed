#include "games/common/screens/engine_room.h"

#include "games/common/screens/picture_slice.h"
#include "games/common/screens/scroll_arrow.h"
#include "games/common/ui/colour_places.h"
#include "games/common/ui/scroll_bar.h"

#include <algorithm>
#include <cstddef>
#include <string>

namespace starspeed::games::screens {

namespace {

/// Whether the point is inside the box (both corners are).
bool inside(const engine_room_layout::box& b, int x, int y) {
    return x >= b.x0 && y >= b.y0 && x <= b.x1 && y <= b.y1;
}

/// The original games' ship, as the room has always read it.
struct original_view final : engine_room::ship_view {
    explicit original_view(const combat::ship_systems& s) : ship(s) {}
    int kind(int g, int s) const override { return ship.fitted_at(g, s); }
    bool working(int g, int s) const override { return ship.working_at(g, s) != 0; }
    bool hit(int g, int s) const override { return ship.stamp_at(g, s) != 0; }
    int spare(int column, int row) const override {
        return ship
            .spares[static_cast<std::size_t>(row * engine_room_layout::spare_columns + column)];
    }
    // (The last column is the armour reserve, which is not turned.)
    int turning() const override { return engine_room_layout::spare_columns - 1; }
    const combat::ship_systems& ship;
};

/// A ship of the game's own shape: a group for each bay, a column of spares for each of its parts
/// (one row each).
struct declared_view final : engine_room::ship_view {
    explicit declared_view(const combat::declared_ship& s, int columns)
        : ship(s), column_count(columns) {}
    bool in_range(int g, int s) const {
        return g >= 0 && g < ship.bay_count() && s >= 0 &&
               s < static_cast<int>(ship.bays[static_cast<std::size_t>(g)].size());
    }
    int kind(int g, int s) const override {
        if (!in_range(g, s))
            return 0;
        const int part = ship.bays[static_cast<std::size_t>(g)][static_cast<std::size_t>(s)].part;
        if (part < 0)
            return 0;
        const auto& takes = ship.layout->bays[static_cast<std::size_t>(g)]
                                .sockets[static_cast<std::size_t>(s)]
                                .takes;
        const auto at = std::ranges::find(takes, part);
        return at == takes.end() ? 1 : 1 + static_cast<int>(at - takes.begin());
    }
    bool working(int g, int s) const override {
        return in_range(g, s) &&
               ship.bays[static_cast<std::size_t>(g)][static_cast<std::size_t>(s)].working;
    }
    bool hit(int g, int s) const override {
        return in_range(g, s) &&
               ship.bays[static_cast<std::size_t>(g)][static_cast<std::size_t>(s)].hit;
    }
    int spare(int column, int row) const override {
        if (row != 0 || column < 0 || column >= static_cast<int>(ship.layout->parts.size()))
            return 0;
        return ship
            .spares[static_cast<std::size_t>(ship.layout->parts[static_cast<std::size_t>(column)])];
    }
    int turning() const override { return column_count; }
    int lost_kind(int g, int s) const override {
        if (!in_range(g, s))
            return 0;
        const auto& socket = ship.bays[static_cast<std::size_t>(g)][static_cast<std::size_t>(s)];
        const auto& takes = ship.layout->bays[static_cast<std::size_t>(g)]
                                .sockets[static_cast<std::size_t>(s)]
                                .takes;
        const auto at = std::ranges::find(takes, socket.lost);
        if (!socket.hit || socket.part >= 0 || socket.lost < 0 || at == takes.end())
            return 0;
        return 1 + static_cast<int>(at - takes.begin());
    }
    int column_of(int part) const {
        const auto& parts = ship.layout->parts;
        const auto at = std::ranges::find(parts, part);
        return at == parts.end() ? -1 : static_cast<int>(at - parts.begin());
    }
    int part_column(int g, int s) const override {
        if (!in_range(g, s))
            return -1;
        const int part = ship.bays[static_cast<std::size_t>(g)][static_cast<std::size_t>(s)].part;
        return part < 0 ? -1 : column_of(part);
    }
    std::vector<int> taken_columns(int g, int s) const override {
        std::vector<int> out;
        if (in_range(g, s))
            for (const int part : ship.layout->bays[static_cast<std::size_t>(g)]
                                      .sockets[static_cast<std::size_t>(s)]
                                      .takes)
                out.push_back(column_of(part));
        return out;
    }
    const combat::declared_ship& ship;
    int column_count;
};

} // namespace

engine_room::engine_room(assets a) : assets_(std::move(a)) {
    // (Its colours that are no entries go in entries its pictures leave free.)
    if (const auto colours = engine_room_colours(assets_); std::ranges::any_of(
            colours, [](const int* colour) { return ui::is_own_colour(*colour); })) {
        ui::colour_places places(assets_.palette);
        for (const auto* const picture : {assets_.backdrop.get(), assets_.sheet_a.get(),
                                          assets_.sheet_b.get(), assets_.fan_sheet.get()})
            if (picture)
                places.keep(ui::entries_used(*picture));
        places.place(colours);
        assets_.palette = places.palette();
    }
    for (const auto& c : assets_.cuts_a)
        a_.push_back(assets_.sheet_a ? slice_of(*assets_.sheet_a, c.x, c.y, c.w, c.h)
                                     : content::image{});
    for (const auto& c : assets_.cuts_b)
        b_.push_back(assets_.sheet_b ? slice_of(*assets_.sheet_b, c.x, c.y, c.w, c.h)
                                     : content::image{});
    for (const auto& fan : assets_.fans) {
        auto& frames = fans_.emplace_back();
        for (const auto& c : fan.frames)
            frames.push_back(assets_.fan_sheet ? slice_of(*assets_.fan_sheet, c.x, c.y, c.w, c.h)
                                               : content::image{});
    }
}

engine_room::part_pictures engine_room::pictures_of(const engine_room_layout::place& at,
                                                    int column) const {
    part_pictures out;
    if (column < 0)
        return out;
    const auto look = [&](const engine_room_layout::place& s) {
        const auto found = std::ranges::find(s.part_columns, column);
        if (found == s.part_columns.end())
            return;
        const auto i = static_cast<std::size_t>(found - s.part_columns.begin());
        if (out.list < 0)
            out.list = s.lists[i];
        if (out.broken < 0)
            out.broken = s.broken[i];
        if (i == 0 && out.empty < 0)
            out.empty = s.empty;
        if (i == 0 && out.empty_about.empty())
            out.empty_about = s.empty_about;
    };
    look(at);
    for (const auto& s : assets_.board)
        look(s);
    return out;
}

void engine_room::draw_hull(render::renderer& r, const animation& an, bool pointed) const {
    const auto& h = assets_.hull;
    const auto v = whole_screen();
    const auto pen = [](int colour) {
        return render::pen{static_cast<render::color_index>(colour), render::color_op::replace};
    };
    const int value = std::clamp(an.hull, 0, 100);
    const bool low = value <= h.low;
    // The frame: what is pointed at, what a click would mend, a hull that is low, or plain.
    const auto frame = pen(pointed ? h.point : an.hull_armed ? h.armed : low ? h.warn : h.frame);
    const auto& a = h.area;
    const int w = a.x1 - a.x0 + 1, tall = a.y1 - a.y0 + 1, edge = 2;
    r.fill_rect(v, frame, {a.x0, a.y0, w, edge});
    r.fill_rect(v, frame, {a.x0, a.y1 - edge + 1, w, edge});
    r.fill_rect(v, frame, {a.x0, a.y0, edge, tall});
    r.fill_rect(v, frame, {a.x1 - edge + 1, a.y0, edge, tall});
    // The lamps: as many lit as the hundredths come to, rounded up.
    const int n = std::max(1, h.segments);
    const int lit = (value * n + 99) / 100;
    const int each = std::max(1, (h.bar.x1 - h.bar.x0 + 1 - h.gap * (n - 1)) / n);
    for (int i = 0; i < n; ++i)
        r.fill_rect(v, pen(i < lit ? (low ? h.warn : h.fill) : h.dim),
                    {h.bar.x0 + i * (each + h.gap), h.bar.y0, each, h.bar.y1 - h.bar.y0 + 1});
    // The number.
    const std::string words = std::to_string(value) + "%";
    render::text_style style;
    style.fg = static_cast<render::color_index>(low ? h.warn : h.number.colour);
    r.draw_text(v, assets_.font, style,
                h.number.x + (h.number.width - r.text_width(assets_.font, words)) / 2, h.number.y,
                words);
}

void engine_room::draw_fans(render::renderer& r, const animation& an) const {
    for (std::size_t i = 0; i < fans_.size(); ++i) {
        const auto& fan = assets_.fans[i];
        const auto count = static_cast<long long>(fans_[i].size());
        if (count == 0)
            continue;
        const long long step = an.fan_ticks / std::max(1, fan.hold) + fan.start;
        const auto& frame = fans_[i][static_cast<std::size_t>(((step % count) + count) % count)];
        r.draw_sprite(whole_screen(), fan.at.x, fan.at.y, frame);
    }
}

render::view engine_room::whole_screen() const {
    render::view v;
    v.origin_x = 0, v.origin_y = 0, v.max_x = assets_.space.width - 1,
    v.max_y = assets_.space.height - 1;
    return v;
}

engine_room::animation engine_room::start() const {
    animation a;
    for (const auto& l : assets_.lists)
        a.position.push_back(l.start);
    a.row.assign(assets_.columns.size(), 0);
    return a;
}

void engine_room::animation::advance(const assets& as) {
    position.resize(as.lists.size());
    for (std::size_t i = 0; i < as.lists.size(); ++i)
        if (++position[i] >= static_cast<int>(as.lists[i].frames.size()))
            position[i] = 0;
}

void engine_room::sprite_a(render::renderer& r, int index, int x, int y) const {
    if (index >= 0 && static_cast<std::size_t>(index) < a_.size())
        r.draw_sprite(whole_screen(), x + assets_.offset_a.x, y + assets_.offset_a.y,
                      a_[static_cast<std::size_t>(index)]);
}

void engine_room::sprite_b(render::renderer& r, int index, int x, int y) const {
    if (index >= 0 && static_cast<std::size_t>(index) < b_.size())
        r.draw_sprite(whole_screen(), x + assets_.offset_b.x, y + assets_.offset_b.y,
                      b_[static_cast<std::size_t>(index)]);
}

void engine_room::turn_spares(const combat::ship_systems& ship, animation& an) const {
    turn_view(original_view(ship), an);
}

void engine_room::turn_spares(const combat::declared_ship& ship, animation& an) const {
    turn_view(declared_view(ship, static_cast<int>(assets_.columns.size())), an);
}

void engine_room::turn_view(const ship_view& ship, animation& an) const {
    an.row.resize(assets_.columns.size());
    const int rows = assets_.rows;
    for (int c = 0; c < ship.turning() && c < static_cast<int>(an.row.size()); ++c) {
        auto& row = an.row[static_cast<std::size_t>(c)];
        if (ship.spare(c, row) == 0)
            for (int t = 0; t < rows; ++t) {
                row = (row + 1) % rows;
                if (ship.spare(c, row) != 0)
                    break;
            }
    }
    fill_rack(ship, an);
}

void engine_room::fill_rack(const ship_view& ship, animation& an) const {
    an.racked.clear();
    if (assets_.rack.cells.empty()) {
        an.scroll = 0;
        return;
    }
    for (int c = 0; c < static_cast<int>(assets_.columns.size()); ++c) {
        const auto& cells = assets_.columns[static_cast<std::size_t>(c)].cells;
        if (!cells.empty() && cells.front() && ship.spare(c, 0) > 0)
            an.racked.push_back({target::kind::spares, 0, 0, c});
    }
    for (int k = 0; k < static_cast<int>(assets_.keepsakes.slots.size()); ++k)
        if (static_cast<std::size_t>(k) < an.kept.size() && an.kept[static_cast<std::size_t>(k)])
            an.racked.push_back({target::kind::keepsake, 0, 0, k});
    an.scroll = std::clamp(an.scroll, 0, rack_most(an));
}

int engine_room::rack_most(const animation& an) const {
    return std::max(0, static_cast<int>(an.racked.size()) -
                           static_cast<int>(assets_.rack.cells.size()));
}

int engine_room::rack_cell(int x, int y) const {
    for (int i = 0; i < static_cast<int>(assets_.rack.cells.size()); ++i)
        if (inside(assets_.rack.cells[static_cast<std::size_t>(i)], x, y))
            return i;
    return -1;
}

bool engine_room::over_rack(int x, int y) const {
    const auto& rack = assets_.rack;
    if (rack.cells.empty())
        return false;
    engine_room_layout::box all = rack.up;
    const auto take = [&](const engine_room_layout::box& b) {
        all = {std::min(all.x0, b.x0), std::min(all.y0, b.y0), std::max(all.x1, b.x1),
               std::max(all.y1, b.y1)};
    };
    take(rack.down);
    for (const auto& cell : rack.cells)
        take(cell);
    return inside(all, x, y);
}

bool engine_room::scroll_rack(animation& an, int by) const {
    const int to = std::clamp(an.scroll + by, 0, rack_most(an));
    if (to == an.scroll)
        return false;
    an.scroll = to;
    return true;
}

bool engine_room::step_rack(animation& an, int x, int& y, int by) const {
    const int cell = rack_cell(x, y);
    if (cell < 0)
        return false;
    const int next = cell + by;
    if (next < 0 || next >= static_cast<int>(assets_.rack.cells.size()))
        return scroll_rack(an, by);
    const auto& to = assets_.rack.cells[static_cast<std::size_t>(next)];
    y = (to.y0 + to.y1) / 2;
    return true;
}

void engine_room::draw(render::renderer& r, const combat::ship_systems& ship, animation& an, int pointer_x,
                       int pointer_y) const {
    draw_view(r, original_view(ship), an, pointer_x, pointer_y);
}

void engine_room::draw(render::renderer& r, const combat::declared_ship& ship, animation& an,
                       int pointer_x, int pointer_y) const {
    draw_view(r, declared_view(ship, static_cast<int>(assets_.columns.size())), an, pointer_x,
              pointer_y);
}

void engine_room::draw_view(render::renderer& r, const ship_view& ship, animation& an,
                            int pointer_x, int pointer_y) const {
    const auto v = whole_screen();
    r.clear(0, static_cast<render::color_index>(assets_.clear));
    if (assets_.backdrop) {
        r.draw_sprite(v, assets_.backdrop_at.x, assets_.backdrop_at.y, *assets_.backdrop);
        draw_view_over(r, kept_, assets_.view.get(),
                       {assets_.backdrop_at.x, assets_.backdrop_at.y, assets_.backdrop->width,
                        assets_.backdrop->height},
                       v);
    }
    draw_fans(r, an);
    // The sockets' outlines, under whatever stands in them.
    for (const auto& s : assets_.board)
        if (s.outline >= 0)
            sprite_b(r, s.outline, s.outline_at.x, s.outline_at.y);
    an.position.resize(assets_.lists.size());
    // The frame a list is showing (its still picture, if the piece is standing still).
    const auto frame = [&](int list, bool still) {
        if (list < 0 || static_cast<std::size_t>(list) >= assets_.lists.size())
            return -1;
        const auto& l = assets_.lists[static_cast<std::size_t>(list)];
        if (still)
            return l.still;
        const auto at = static_cast<std::size_t>(an.position[static_cast<std::size_t>(list)]);
        return at < l.frames.size() ? l.frames[at] : -1;
    };
    // The picture of a part without its own: that of the outline its item names, or the usual one.
    const auto plain = [&](int column, int engine_room_layout::unpictured_parts::outline::* which,
                           int usual) {
        const auto& u = assets_.unpictured;
        const int outline = column >= 0 && static_cast<std::size_t>(column) < u.outline_of.size()
                                ? u.outline_of[static_cast<std::size_t>(column)]
                                : -1;
        return outline < 0 ? usual : u.outlines[static_cast<std::size_t>(outline)].*which;
    };
    using outline = engine_room_layout::unpictured_parts::outline;
    for (const auto& s : assets_.board) {
        const int kind = ship.kind(s.group, s.slot);
        const bool working = ship.working(s.group, s.slot);
        const bool hit = ship.hit(s.group, s.slot);
        const bool present = s.only_one ? kind == 1 : kind != 0;
        if (!present) {
            const bool by_part = !s.part_columns.empty();
            if (s.flash >= 0 && static_cast<std::size_t>(s.flash) < an.flash.size()) {
                if (an.flash[static_cast<std::size_t>(s.flash)] != 0)
                    sprite_b(r, assets_.flash_lit, s.at.x, s.at.y);
                else if (hit)
                    sprite_b(r, assets_.flash_hit, s.at.x, s.at.y);
            } else if (hit && by_part) {
                // (The part broken that was lost, or the first the socket takes when that is not
                // known; a ship does not keep that it was the first.)
                const auto takes = ship.taken_columns(s.group, s.slot);
                const auto lost =
                    static_cast<std::size_t>(std::max(ship.lost_kind(s.group, s.slot), 1) - 1);
                const int column = lost < takes.size() ? takes[lost] : -1;
                int wreck = pictures_of(s, column).broken;
                if (wreck < 0 && assets_.unpictured.present)
                    wreck = plain(column, &outline::broken, assets_.unpictured.broken);
                if (wreck >= 0)
                    sprite_a(r, wreck, s.at.x, s.at.y);
                else
                    sprite_b(r, s.ghost, s.at.x, s.at.y);
            } else if (hit && (s.how != engine_room_layout::style::kinds || kind == 0)) {
                // (The fitting broken, where the record has a picture of it: of the kind that
                // was lost, or of the first when that is not known or has none of its own.)
                const int lost = ship.lost_kind(s.group, s.slot);
                int wreck =
                    s.broken[static_cast<std::size_t>(lost >= 1 && lost <= 3 ? lost - 1 : 0)];
                // (A part known to be lost that has no picture is not shown as another part.)
                if (assets_.unpictured.present && s.how == engine_room_layout::style::kinds &&
                    (lost > 3 || (wreck < 0 && (lost >= 1 || s.lists[0] < 0)))) {
                    const auto takes = ship.taken_columns(s.group, s.slot);
                    const auto at = static_cast<std::size_t>(std::max(lost, 1) - 1);
                    wreck = plain(at < takes.size() ? takes[at] : -1, &outline::broken,
                                  assets_.unpictured.broken);
                }
                if (wreck < 0)
                    wreck = s.broken[0];
                if (wreck >= 0)
                    sprite_a(r, wreck, s.at.x, s.at.y);
                else
                    sprite_b(r, s.ghost, s.at.x, s.at.y);
            } else if (!hit && by_part) {
                for (const int column : ship.taken_columns(s.group, s.slot))
                    if (const int empty = pictures_of(s, column).empty; empty >= 0) {
                        sprite_b(r, empty, s.at.x, s.at.y); // (the first that has a faint shape)
                        break;
                    }
            } else if (!hit && kind == 0 && s.empty >= 0) {
                sprite_b(r, s.empty, s.at.x, s.at.y); // (the faint shape of what goes here)
            }
        } else if (!s.part_columns.empty()) {
            const int column = ship.part_column(s.group, s.slot);
            if (const int list = pictures_of(s, column).list; list >= 0)
                sprite_a(r, frame(list, s.checked && !working), s.at.x, s.at.y);
            else if (assets_.unpictured.present)
                sprite_a(r, plain(column, &outline::fitted, assets_.unpictured.fitted), s.at.x,
                         s.at.y);
        } else if (kind > 1 && assets_.unpictured.present &&
                   s.how != engine_room_layout::style::kinds) {
            // (The one picture of the place is that of the first part its socket takes.)
            sprite_a(r,
                     plain(ship.part_column(s.group, s.slot), &outline::fitted,
                           assets_.unpictured.fitted),
                     s.at.x, s.at.y);
        } else if (s.how == engine_room_layout::style::fixed) {
            sprite_a(r, s.fixed, s.at.x, s.at.y);
        } else if (s.how == engine_room_layout::style::animated) {
            sprite_a(r, frame(s.lists[0], s.checked && !working), s.at.x, s.at.y);
        } else if (kind >= 1 && kind <= 3 && s.lists[static_cast<std::size_t>(kind - 1)] >= 0) {
            sprite_a(r, frame(s.lists[static_cast<std::size_t>(kind - 1)], s.checked && !working),
                     s.at.x, s.at.y);
        } else if (assets_.unpictured.present) {
            sprite_a(r,
                     plain(ship.part_column(s.group, s.slot), &outline::fitted,
                           assets_.unpictured.fitted),
                     s.at.x, s.at.y);
        }
        if (s.rule)
            r.line(v,
                   render::pen{static_cast<render::color_index>(s.rule->colour),
                               render::color_op::replace},
                   s.rule->x0, s.rule->y, s.rule->x1, s.rule->y);
    }
    // The lights.
    const auto& lights = assets_.lights;
    for (const auto& p : lights.places)
        sprite_a(r, lights.off, p.x, p.y);
    if (an.lights >= 0 && static_cast<std::size_t>(an.lights) < lights.lit.size())
        sprite_a(r, lights.on, lights.lit[static_cast<std::size_t>(an.lights)].x,
                 lights.lit[static_cast<std::size_t>(an.lights)].y);
    if (++an.lights >= lights.cycle)
        an.lights = 0;
    an.advance(assets_);
    // The spares (a record with a rack shows them in it, below).
    an.row.resize(assets_.columns.size());
    fill_rack(ship, an);
    const bool racked = !assets_.rack.cells.empty();
    for (int c = 0; !racked && c < static_cast<int>(assets_.columns.size()); ++c) {
        const int row = an.row[static_cast<std::size_t>(c)];
        if (ship.spare(c, row) == 0)
            continue;
        const auto& shown =
            assets_.columns[static_cast<std::size_t>(c)].cells[static_cast<std::size_t>(row)];
        if (shown) {
            sprite_a(r, shown->picture, shown->at.x, shown->at.y);
            const auto& area = assets_.columns[static_cast<std::size_t>(c)].area;
            if (assets_.spare_count.present && area)
                draw_count(r, *area, ship.spare(c, row), assets_.spare_count.colour,
                           assets_.spare_count.fill);
        }
    }
    // What the pointer is on: a column of spares is listed, any other part of the board is named.
    render::text_style style;
    style.fg = 2;
    const auto say = [&](int x, int y, const std::string& text, int colour) {
        style.fg = static_cast<render::color_index>(colour);
        r.draw_text(v, assets_.font, style, x, y, text);
    };
    if (racked)
        draw_rack(r, ship, an, pointer_x, pointer_y);
    else
        draw_keepsakes(r, an);
    auto here = at(pointer_x, pointer_y, an);
    if (an.refit)
        draw_refit(r, here.what == target::kind::refit);
    if (assets_.hull.present)
        draw_hull(r, an, here.what == target::kind::hull);
    const auto is_kept = [&](int slot) {
        return slot >= 0 && static_cast<std::size_t>(slot) < an.kept.size() &&
               an.kept[static_cast<std::size_t>(slot)];
    };
    if (here.what == target::kind::keepsake && !is_kept(here.column))
        here = {};
    // (The tip's words keep to the left of the keepsakes that are shown beside them.)
    int tip_width = assets_.tip.width;
    for (std::size_t i = 0; !racked && i < assets_.keepsakes.slots.size(); ++i)
        if (is_kept(static_cast<int>(i)) && assets_.keepsakes.slots[i].area.y1 >= assets_.tip.y)
            tip_width = std::min(tip_width, assets_.keepsakes.slots[i].area.x0 - assets_.tip.x -
                                                assets_.font.units(8));
    if (assets_.tip.present)
        draw_tip(r, ship, an, here, pointer_x, pointer_y, tip_width);
    if (here.what == target::kind::spares) {
        const auto& column = assets_.columns[static_cast<std::size_t>(here.column)];
        const auto& listing = assets_.listing;
        const int tier_count = static_cast<int>(column.tiers.size());
        for (int t = 0; t < tier_count; ++t) {
            // (A column that follows its row lists the count of the row it is turned to.)
            const int row = column.follows_row ? an.row[static_cast<std::size_t>(here.column)] : t;
            const int count = ship.spare(here.column, row);
            const auto& tier = column.tiers[static_cast<std::size_t>(t)];
            const bool shown =
                tier_count == 1 ||
                an.row[static_cast<std::size_t>(std::min(here.column, ship.turning() - 1))] == t;
            say(listing.at.x, listing.at.y + listing.step * t,
                std::to_string(count) + listing.separator + (count == 1 ? tier.one : tier.many),
                shown ? listing.shown_colour : listing.colour);
        }
    } else if (here.what != target::kind::keepsake && here.what != target::kind::hull &&
               !(assets_.tip.present && here.what == target::kind::slot)) {
        for (const auto& z : assets_.zones) {
            if (inside(z.area, pointer_x, pointer_y)) {
                const auto& place = assets_.zone_name;
                const int width = r.text_width(assets_.font, z.name);
                say(place.x + (place.width - width) / 2, place.y, z.name, place.colour);
                break;
            }
        }
    }
}

namespace {

/// The words with leading and trailing spaces taken off (a record pads names to line them up).
std::string trimmed(const std::string& words) {
    const auto first = words.find_first_not_of(' ');
    if (first == std::string::npos)
        return {};
    return words.substr(first, words.find_last_not_of(' ') - first + 1);
}

} // namespace

std::vector<std::string> engine_room::wrap(render::renderer& r, const std::string& words,
                                           int width) const {
    std::vector<std::string> lines;
    std::string line;
    std::size_t at = 0;
    while (at < words.size()) {
        const auto end = std::min(words.find(' ', at), words.size());
        const std::string word = words.substr(at, end - at);
        at = end + 1;
        if (word.empty())
            continue;
        const std::string longer = line.empty() ? word : line + " " + word;
        if (!line.empty() && r.text_width(assets_.font, longer) > width) {
            lines.push_back(line);
            line = word;
        } else {
            line = longer;
        }
    }
    if (!line.empty())
        lines.push_back(line);
    return lines;
}

void engine_room::draw_refit(render::renderer& r, bool lit) const {
    const auto& button = assets_.refit;
    const auto v = whole_screen();
    const auto pen = [](int colour) {
        return render::pen{static_cast<render::color_index>(colour), render::color_op::replace};
    };
    const auto& a = button.area;
    const int w = a.x1 - a.x0 + 1, h = a.y1 - a.y0 + 1, edge = 2;
    r.fill_rect(v, pen(lit ? button.colour : button.frame), {a.x0, a.y0, w, h});
    r.fill_rect(v, pen(button.fill), {a.x0 + edge, a.y0 + edge, w - 2 * edge, h - 2 * edge});
    render::text_style style;
    style.fg = static_cast<render::color_index>(button.colour);
    const int width = r.text_width(assets_.font, button.label);
    const int height = assets_.font.units(assets_.font.rows());
    r.draw_text(v, assets_.font, style, a.x0 + (w - width) / 2, a.y0 + (h - height) / 2,
                button.label);
}

void engine_room::draw_keepsakes(render::renderer& r, const animation& an) const {
    const auto& k = assets_.keepsakes;
    const auto v = whole_screen();
    const auto pen_of = [](int colour) {
        return render::pen{static_cast<render::color_index>(colour), render::color_op::replace};
    };
    for (std::size_t i = 0; i < k.slots.size() && i < an.kept.size(); ++i) {
        if (!an.kept[i])
            continue;
        const auto& s = k.slots[i];
        const int w = s.area.x1 - s.area.x0 + 1, h = s.area.y1 - s.area.y0 + 1;
        r.fill_rect(v, pen_of(k.frame), {s.area.x0, s.area.y0, w, h});
        r.fill_rect(v, pen_of(k.fill), {s.area.x0 + 2, s.area.y0 + 2, w - 4, h - 4});
        // The picture: the record's own, or the room's drawing of the glyph, in the left square.
        const int side = h - 8, gx = s.area.x0 + 4, gy = s.area.y0 + 4;
        if (s.picture >= 0)
            sprite_a(r, s.picture, gx, gy);
        else
            draw_glyph(r, s.glyph, gx, gy, side, k.glyph);
        render::text_style style;
        style.fg = static_cast<render::color_index>(k.text);
        const int text_h = assets_.font.units(assets_.font.rows());
        std::string words = s.name;
        if (s.count && i < an.counts.size())
            words += " x" + std::to_string(an.counts[i]);
        r.draw_text(v, assets_.font, style, gx + side + 10, s.area.y0 + (h - text_h) / 2, words);
    }
}

void engine_room::draw_kept_picture(render::renderer& r, const engine_room_layout::keepsake& s,
                                    const engine_room_layout::box& at) const {
    const int w = at.x1 - at.x0 + 1, h = at.y1 - at.y0 + 1;
    if (s.picture >= 0 && static_cast<std::size_t>(s.picture) < a_.size()) {
        const auto& image = a_[static_cast<std::size_t>(s.picture)];
        sprite_a(r, s.picture, at.x0 + (w - image.width) / 2, at.y0 + (h - image.height) / 2);
    } else {
        const int side = std::max(1, std::min(w, h) - 8);
        draw_glyph(r, s.glyph, at.x0 + (w - side) / 2, at.y0 + (h - side) / 2, side,
                   assets_.keepsakes.glyph);
    }
}

void engine_room::draw_rack(render::renderer& r, const ship_view& ship, const animation& an,
                            int pointer_x, int pointer_y) const {
    const auto& rack = assets_.rack;
    const auto v = whole_screen();
    const auto pen_of = [](int colour) {
        return render::pen{static_cast<render::color_index>(colour), render::color_op::replace};
    };
    for (std::size_t i = 0; i < rack.cells.size(); ++i) {
        const auto at = static_cast<std::size_t>(an.scroll) + i;
        if (at >= an.racked.size())
            break;
        const auto& cell = rack.cells[i];
        const auto& entry = an.racked[at];
        const auto index = static_cast<std::size_t>(entry.column);
        if (entry.what == target::kind::spares) {
            const int picture = assets_.columns[index].cells.front()->picture;
            if (picture >= 0 && static_cast<std::size_t>(picture) < a_.size()) {
                const auto& image = a_[static_cast<std::size_t>(picture)];
                sprite_a(r, picture, cell.x0 + (cell.x1 - cell.x0 + 1 - image.width) / 2,
                         cell.y0 + (cell.y1 - cell.y0 + 1 - image.height) / 2);
            }
            if (assets_.spare_count.present)
                draw_count(r, cell, ship.spare(entry.column, 0), assets_.spare_count.colour,
                           assets_.spare_count.fill);
        } else {
            const auto& s = assets_.keepsakes.slots[index];
            draw_kept_picture(r, s, cell);
            if (s.count && index < an.counts.size())
                draw_count(r, cell, an.counts[index], assets_.keepsakes.text,
                           assets_.keepsakes.fill);
        }
    }
    const auto outline = [&](const engine_room_layout::box& c, int colour, int thick) {
        const int w = c.x1 - c.x0 + 1, h = c.y1 - c.y0 + 1;
        const auto pen = pen_of(colour);
        r.fill_rect(v, pen, {c.x0, c.y0, w, thick});
        r.fill_rect(v, pen, {c.x0, c.y1 - thick + 1, w, thick});
        r.fill_rect(v, pen, {c.x0, c.y0, thick, h});
        r.fill_rect(v, pen, {c.x1 - thick + 1, c.y0, thick, h});
    };
    // The part chosen, if it stands in view: what mends the hull in the colour of a gauge that a
    // click would mend.
    const int chosen_colour =
        an.mend_column >= 0 && an.chosen == an.mend_column ? assets_.hull.armed : rack.choose;
    for (std::size_t i = 0; chosen_colour >= 0 && i < rack.cells.size(); ++i) {
        const auto at = static_cast<std::size_t>(an.scroll) + i;
        if (at < an.racked.size() && an.racked[at].what == target::kind::spares &&
            an.racked[at].column == an.chosen)
            outline(rack.cells[i], chosen_colour, 3);
    }
    // The place the pointer is on, so that the keys can be seen where they are.
    if (const int on = rack_cell(pointer_x, pointer_y); on >= 0)
        outline(rack.cells[static_cast<std::size_t>(on)], rack.arrow, 2);
    if (rack_most(an) == 0)
        return;
    const auto arrow = [&](const engine_room_layout::box& b, bool up, bool live) {
        draw_scroll_arrow(r, v, pen_of(live ? rack.arrow : rack.dim), b.x0, b.y0, b.x1, b.y1, up);
    };
    arrow(rack.up, true, an.scroll > 0);
    arrow(rack.down, false, an.scroll < rack_most(an));
}

void engine_room::draw_count(render::renderer& r, const engine_room_layout::box& at, int count,
                             int colour, int fill) const {
    const auto v = whole_screen();
    const auto words = std::to_string(count);
    const int pad = 2;
    const int width = r.text_width(assets_.font, words);
    const int height = assets_.font.units(assets_.font.rows());
    const int x = at.x1 - width - pad - 1, y = at.y1 - height - 1;
    r.fill_rect(v, {static_cast<render::color_index>(fill), render::color_op::replace},
                {x - pad, y, width + 2 * pad, height});
    render::text_style style;
    style.fg = static_cast<render::color_index>(colour);
    r.draw_text(v, assets_.font, style, x, y, words);
}

void engine_room::draw_glyph(render::renderer& r, const std::string& glyph, int x, int y, int side,
                             int colour) const {
    const auto v = whole_screen();
    const render::pen pen{static_cast<render::color_index>(colour), render::color_op::replace};
    const auto box = [&](int bx, int by, int bw, int bh) {
        r.fill_rect(v, pen,
                    {x + bx * side / 32, y + by * side / 32, std::max(1, bw * side / 32),
                     std::max(1, bh * side / 32)});
    };
    if (glyph == "chart") {
        // A sheet with a grid of lines and a course across it.
        for (int i = 0; i <= 4; ++i) {
            box(2 + i * 7, 2, 1, 28);
            box(2, 2 + i * 7, 28, 1);
        }
        for (int i = 0; i < 4; ++i)
            box(4 + i * 6, 24 - i * 5, 5, 3);
    } else if (glyph == "weld") {
        // A bar with the beads of a seam down its middle.
        box(2, 10, 28, 12);
        for (int i = 0; i < 5; ++i)
            r.fill_rect(v, {0, render::color_op::replace},
                        {x + (4 + i * 5) * side / 32, y + 14 * side / 32,
                         std::max(1, 3 * side / 32), std::max(1, 4 * side / 32)});
    } else if (glyph == "ice") {
        // A cut crystal: a diamond of rows, its top facet left clear.
        for (int i = 0; i < 12; ++i) {
            const int half = 2 + (i < 6 ? i : 11 - i) * 2;
            box(16 - half, 3 + i * 2, half * 2, 2);
        }
        r.fill_rect(v, {0, render::color_op::replace},
                    {x + 13 * side / 32, y + 7 * side / 32, std::max(1, 4 * side / 32),
                     std::max(1, 8 * side / 32)});
    } else if (glyph == "line") {
        // A line that runs out in steps, like a wake.
        for (int i = 0; i < 7; ++i)
            box(2 + i * 4, 4 + (i % 2 == 0 ? 0 : 3) + i * 3, 6, 3);
    } else {
        box(4, 4, 24, 24);
    }
}

void engine_room::draw_tip(render::renderer& r, const ship_view& ship, const animation& an,
                           const target& here, int pointer_x, int pointer_y, int width) const {
    const auto& tip = assets_.tip;
    const auto write = [&](int line, const std::string& text, int colour) {
        render::text_style style;
        style.fg = static_cast<render::color_index>(colour);
        r.draw_text(whole_screen(), assets_.font, style, tip.x, tip.y + tip.step * line, text);
    };
    std::string about;
    if (here.what == target::kind::spares) {
        // (The name line is the column's listing, with the count.)
        if (here.column >= 0 && static_cast<std::size_t>(here.column) < assets_.columns.size())
            about = assets_.columns[static_cast<std::size_t>(here.column)].about;
    } else if (here.what == target::kind::slot) {
        std::string bay;
        for (const auto& z : assets_.zones)
            if (inside(z.area, pointer_x, pointer_y)) {
                bay = z.name;
                break;
            }
        const int column = ship.part_column(here.group, here.slot);
        std::string what;
        if (column >= 0 && static_cast<std::size_t>(column) < assets_.columns.size()) {
            const auto& c = assets_.columns[static_cast<std::size_t>(column)];
            what = c.tiers.empty() ? std::string{} : trimmed(c.tiers.front().one);
            about = c.about;
        } else {
            what = tip.empty;
            about = tip.empty_about;
            // (The words are of the part at `told` among those the socket takes.)
            std::size_t told = 0;
            const auto takes = ship.taken_columns(here.group, here.slot);
            for (const auto& s : assets_.board) {
                if (s.group != here.group || s.slot != here.slot)
                    continue;
                if (s.part_columns.empty()) {
                    if (!s.empty_about.empty())
                        about = s.empty_about;
                    continue;
                }
                for (told = 0; told < takes.size(); ++told)
                    if (const auto& words = pictures_of(s, takes[told]).empty_about;
                        !words.empty()) {
                        about = words;
                        break;
                    }
            }
            // (What else it takes: a part added to the game goes where others already do.)
            std::string others;
            for (std::size_t i = 0; i < takes.size(); ++i) {
                if (i == told || takes[i] < 0 ||
                    static_cast<std::size_t>(takes[i]) >= assets_.columns.size())
                    continue;
                const auto& c = assets_.columns[static_cast<std::size_t>(takes[i])];
                if (!c.tiers.empty())
                    others += (others.empty() ? "" : ", ") + trimmed(c.tiers.front().one);
            }
            const bool none_told = told > 0 && told >= takes.size();
            const auto& words = none_told ? tip.takes : tip.also_takes;
            if (const auto gap = words.find("{}"); gap != std::string::npos && !others.empty()) {
                if (none_told)
                    about.clear();
                about += (about.empty() ? "" : " ") + std::string(words).replace(gap, 2, others);
            }
        }
        write(0, bay.empty() ? what : (what.empty() ? bay : bay + tip.joiner + what),
              tip.name_colour);
    } else if (here.what == target::kind::keepsake) {
        const auto& s = assets_.keepsakes.slots[static_cast<std::size_t>(here.column)];
        const auto slot = static_cast<std::size_t>(here.column);
        write(0,
              !assets_.rack.cells.empty() && s.count && slot < an.counts.size()
                  ? s.name + " x" + std::to_string(an.counts[slot])
                  : s.name,
              tip.name_colour);
        about = s.about;
    } else if (here.what == target::kind::refit) {
        write(0, assets_.refit.label, tip.name_colour);
        about = assets_.refit.about;
    } else if (here.what == target::kind::hull) {
        write(0,
              assets_.hull.label + tip.joiner + std::to_string(std::clamp(an.hull, 0, 100)) + "%",
              tip.name_colour);
        about = assets_.hull.about;
    } else {
        return;
    }
    const auto lines = wrap(r, about, width);
    for (int i = 0; i < tip.lines && i < static_cast<int>(lines.size()); ++i)
        write(i + 1, lines[static_cast<std::size_t>(i)], tip.colour);
}

std::pair<int, int> engine_room::flash_slot(int flash) const {
    for (const auto& s : assets_.board)
        if (s.flash == flash)
            return {s.group, s.slot};
    return {-1, -1};
}

engine_room::target engine_room::at(int x, int y) const {
    // The groups are tried in the record's order.
    for (const int g : assets_.pick_order) {
        if (g < 0 || g >= static_cast<int>(assets_.picks.size()))
            continue;
        for (const auto& p : assets_.picks[static_cast<std::size_t>(g)])
            if (inside(p.area, x, y))
                return {target::kind::slot, g, p.slot, p.column};
    }
    for (int c = 0; c < static_cast<int>(assets_.columns.size()); ++c) {
        const auto& area = assets_.columns[static_cast<std::size_t>(c)].area;
        if (area && inside(*area, x, y))
            return {target::kind::spares, 0, 0, c};
    }
    // (In a record with a rack the keepsakes have no boxes of their own.)
    for (int k = 0;
         assets_.rack.cells.empty() && k < static_cast<int>(assets_.keepsakes.slots.size()); ++k)
        if (inside(assets_.keepsakes.slots[static_cast<std::size_t>(k)].area, x, y))
            return {target::kind::keepsake, 0, 0, k};
    return {};
}

engine_room::target engine_room::at(int x, int y, const animation& an) const {
    if (an.refit && inside(assets_.refit.area, x, y))
        return {target::kind::refit, 0, 0, 0};
    if (assets_.hull.present && inside(assets_.hull.area, x, y))
        return {target::kind::hull, 0, 0, 0};
    const auto found = at(x, y);
    if (found.what != target::kind::none || assets_.rack.cells.empty())
        return found;
    if (const int cell = rack_cell(x, y); cell >= 0) {
        const auto index = static_cast<std::size_t>(an.scroll + cell);
        return index < an.racked.size() ? an.racked[index] : target{};
    }
    if (rack_most(an) > 0 && inside(assets_.rack.up, x, y))
        return {target::kind::rack_up, 0, 0, 0};
    if (rack_most(an) > 0 && inside(assets_.rack.down, x, y))
        return {target::kind::rack_down, 0, 0, 0};
    return {};
}

cues::name engine_room::click(combat::ship_systems& ship, animation& an, sources& from, int x,
                              int y) const {
    const auto hit = at(x, y);
    if (hit.what == target::kind::slot) {
        if (hit.column < 0 ||
            hit.column >= spare_columns) // (a column of a record for another ship)
            return {};
        auto& fitted = ship.fitted_at(hit.group, hit.slot);
        auto& source = from[static_cast<std::size_t>(hit.group)][static_cast<std::size_t>(hit.slot)];
        const auto column = static_cast<std::size_t>(hit.column);
        if (fitted != 0) {
            --ship.kind_counts[column];
            ++ship.spares[static_cast<std::size_t>(source) * spare_columns + column];
            fitted = 0;
            ship.stamp_at(hit.group, hit.slot) = 0;
            ship.refresh();
            return cues::confirm;
        }
        // A place that is lit up cannot be filled.
        for (std::size_t f = 0; f < an.flash.size(); ++f)
            if (an.flash[f] != 0 && flash_slot(static_cast<int>(f)) == std::pair{hit.group, hit.slot}) {
                ship.refresh();
                return {};
            }
        const int row = an.row[std::min<std::size_t>(column, spare_columns - 2)];
        auto& spare = ship.spares[static_cast<std::size_t>(row) * spare_columns + column];
        if (spare == 0) {
            if (ship.stamp_at(hit.group, hit.slot) == 1)
                ship.stamp_at(hit.group, hit.slot) = 0;
            ship.refresh();
            return cues::refused;
        }
        --spare;
        ++ship.kind_counts[column];
        fitted = static_cast<std::uint8_t>(row + 1);
        source = row;
        if (ship.stamp_at(hit.group, hit.slot) == 1)
            ship.stamp_at(hit.group, hit.slot) = 0;
        ship.refresh();
        return cues::confirm;
    }
    if (hit.what == target::kind::spares && hit.column < spare_columns - 1) {
        // The column's next row that has something in it.
        auto& row = an.row[static_cast<std::size_t>(hit.column)];
        int next = row;
        for (int t = 0; t < assets_.rows; ++t) {
            next = (next + 1) % assets_.rows;
            if (ship.spares[static_cast<std::size_t>(next) * spare_columns + static_cast<std::size_t>(hit.column)] != 0) {
                row = next;
                break;
            }
        }
    }
    return {};
}

cues::name engine_room::click(combat::declared_ship& ship, animation& an, int x, int y) const {
    const auto hit = at(x, y, an);
    if (hit.what == target::kind::rack_up || hit.what == target::kind::rack_down) {
        scroll_rack(an, hit.what == target::kind::rack_up ? -1 : 1);
        return {};
    }
    if (hit.what == target::kind::slot) {
        if (hit.group >= ship.bay_count() ||
            hit.slot >= static_cast<int>(ship.bays[static_cast<std::size_t>(hit.group)].size()))
            return {};
        auto& socket =
            ship.bays[static_cast<std::size_t>(hit.group)][static_cast<std::size_t>(hit.slot)];
        if (socket.part >= 0) {
            // The part goes back to the spares (unless there are as many as a count holds, when it
            // would be lost).
            auto& count = ship.spares[static_cast<std::size_t>(socket.part)];
            if (count >= combat::ship_shape::most_count)
                return cues::refused;
            count = std::min(count + 1, combat::ship_shape::most_count);
            an.emptied_group = hit.group;
            an.emptied_slot = hit.slot;
            an.gave_back = socket.part;
            socket.part = -1;
            socket.hit = false;
            ship.refresh();
            return cues::confirm;
        }
        const auto& takes = ship.layout->bays[static_cast<std::size_t>(hit.group)]
                                .sockets[static_cast<std::size_t>(hit.slot)]
                                .takes;
        int part = -1;
        const int chosen = an.chosen >= 0 && an.chosen < static_cast<int>(ship.layout->parts.size())
                               ? ship.layout->parts[static_cast<std::size_t>(an.chosen)]
                               : -1;
        // The parts it may be given, in the order they are tried.
        std::vector<int> tried(takes.begin(), takes.end());
        if (hit.column >= 0) {
            const int first = hit.column < static_cast<int>(ship.layout->parts.size())
                                  ? ship.layout->parts[static_cast<std::size_t>(hit.column)]
                                  : -1;
            const auto at = std::ranges::find(tried, first);
            if (at == tried.end()) {
                ship.refresh();
                return cues::refused; // (the socket does not take that part)
            }
            std::rotate(tried.begin(), at, at + 1);
            // (What another place to click of the socket is for is left to that one.)
            for (const auto& other : assets_.picks[static_cast<std::size_t>(hit.group)])
                if (other.slot == hit.slot && other.column != hit.column)
                    std::erase_if(tried, [&](int one) {
                        return one != first &&
                               (other.column < 0 ||
                                (other.column < static_cast<int>(ship.layout->parts.size()) &&
                                 one ==
                                     ship.layout->parts[static_cast<std::size_t>(other.column)]));
                    });
        }
        if (an.emptied_group == hit.group && an.emptied_slot == hit.slot)
            if (const auto at = std::ranges::find(tried, an.gave_back); at != tried.end())
                std::rotate(tried.begin(), at + 1, tried.end());
        if (hit.column < 0 && chosen >= 0 && std::ranges::find(takes, chosen) != takes.end() &&
            ship.spares[static_cast<std::size_t>(chosen)] > 0) {
            part = chosen;
        } else {
            for (const int candidate : tried)
                if (ship.spares[static_cast<std::size_t>(candidate)] > 0) {
                    part = candidate;
                    break;
                }
        }
        if (part < 0 || ship.spares[static_cast<std::size_t>(part)] <= 0) {
            socket.hit = false;
            ship.refresh();
            return cues::refused;
        }
        --ship.spares[static_cast<std::size_t>(part)];
        socket.part = part;
        socket.hit = false;
        ship.refresh();
        if (part == chosen && ship.spares[static_cast<std::size_t>(part)] <= 0)
            an.chosen = -1;
        return cues::confirm;
    }
    if (hit.what == target::kind::spares && an.mend_column >= 0 && hit.column == an.mend_column) {
        an.chosen = an.chosen == hit.column ? -1 : hit.column;
        return cues::confirm;
    }
    if (hit.what == target::kind::spares && assets_.rack.choose >= 0 && hit.column >= 0 &&
        hit.column < static_cast<int>(ship.layout->parts.size())) {
        // (Only a part some socket takes is there to be chosen: the plating is not.)
        const int part = ship.layout->parts[static_cast<std::size_t>(hit.column)];
        for (const auto& bay : ship.layout->bays)
            for (const auto& socket : bay.sockets)
                if (std::ranges::find(socket.takes, part) != socket.takes.end()) {
                    an.chosen = an.chosen == hit.column ? -1 : hit.column;
                    return cues::confirm;
                }
    }
    // (A ship's parts have one row of spares: a column has nothing to turn to.)
    return {};
}

engine_room_screen::engine_room_screen(std::shared_ptr<const engine_room> room,
                                       combat::ship_systems& ship, std::function<void()> on_leave)
    : room_(std::move(room)), ship_(&ship), on_leave_(std::move(on_leave)),
      animation_(room_->start()), pointer_x_(room_->data().pointer_start.x),
      pointer_y_(room_->data().pointer_start.y) {
    for (std::size_t i = 0; i < animation_.flash.size(); ++i)
        animation_.flash[i] = ship.flash[i];
    room_->turn_spares(ship, animation_);
}

engine_room_screen::engine_room_screen(std::shared_ptr<const engine_room> room,
                                       combat::ship_model& ship, std::function<void()> on_leave)
    : room_(std::move(room)), ship_(ship.systems()), declared_(ship.declared()),
      on_leave_(std::move(on_leave)), animation_(room_->start()),
      pointer_x_(room_->data().pointer_start.x), pointer_y_(room_->data().pointer_start.y) {
    if (ship_) {
        for (std::size_t i = 0; i < animation_.flash.size(); ++i)
            animation_.flash[i] = ship_->flash[i];
        room_->turn_spares(*ship_, animation_);
    } else if (declared_) {
        room_->turn_spares(*declared_, animation_);
    }
}

void engine_room_screen::set_hull(std::function<int()> value, std::function<cues::name()> mend,
                                  std::function<bool()> armed, int with_item) {
    hull_ = std::move(value), mend_hull_ = std::move(mend), hull_armed_ = std::move(armed);
    mend_item_ = with_item;
    animation_.mend_column = -1;
    if (with_item < 0 || !declared_ || !declared_->layout)
        return;
    const auto& parts = declared_->layout->parts;
    if (const auto at = std::ranges::find(parts, with_item); at != parts.end())
        animation_.mend_column = static_cast<int>(at - parts.begin());
}

ui::screen_action engine_room_screen::leave() {
    if (on_leave_)
        on_leave_();
    return ui::screen_action::pop();
}

ui::screen_action engine_room_screen::update(ui::screen_context& ctx) {
    if (auto filed = file_keys_.poll(ctx.input, name(), entt::null))
        return std::move(*filed);
    // (The fans turn with the game's clock, so that they turn as fast however often the room is
    // drawn; the count starts again long before it could run out.)
    animation_.fan_ticks = (animation_.fan_ticks + 1) % (1 << 30);
    if (ctx.input.pressed("ui.back"))
        return leave();
    // (A record may name more actions that leave it, as the key that opened the room; the window
    // system's Alt with a key is not for the room.)
    if (!ctx.input.code_down("key:left_alt") && !ctx.input.code_down("key:right_alt"))
        for (const auto& action : room_->data().leave_actions)
            if (ctx.input.pressed(action))
                return leave();
    const bool moved = ctx.input.pointer_dx() != 0 || ctx.input.pointer_dy() != 0;
    if (moved || pointer_x_ < 0)
        pointer_x_ = ctx.input.pointer_x(), pointer_y_ = ctx.input.pointer_y();
    // (The rack is looked at before the keys and the wheel move in it.)
    read_held();
    turn();
    if (room_->over_rack(pointer_x_, pointer_y_)) {
        if (const int notches = ui::list_notches(ctx.input); notches != 0)
            room_->scroll_rack(animation_, notches);
    }
    // The keys move the pointer about the board (in the rack, a place at a time).
    const auto& space = room_->data().space;
    const int step = room_->data().key_step;
    if (ctx.input.pressed("ui.left"))
        pointer_x_ = std::max(pointer_x_ - step, 0);
    if (ctx.input.pressed("ui.right"))
        pointer_x_ = std::min(pointer_x_ + step, space.width - 1);
    if (ctx.input.pressed("ui.up") && !room_->step_rack(animation_, pointer_x_, pointer_y_, -1))
        pointer_y_ = std::max(pointer_y_ - step, 0);
    if (ctx.input.pressed("ui.down") && !room_->step_rack(animation_, pointer_x_, pointer_y_, 1))
        pointer_y_ = std::min(pointer_y_ + step, space.height - 1);
    turn();
    if (ctx.input.pressed("ui.select")) {
        cues::name sound;
        if (animation_.refit && room_->at(pointer_x_, pointer_y_, animation_).what ==
                                    engine_room::target::kind::refit) {
            refit_();
            animation_.chosen = -1;
            sound = cues::confirm;
        } else if (room_->at(pointer_x_, pointer_y_, animation_).what ==
                   engine_room::target::kind::hull) {
            // (The gauge's click is the game's: the room knows no hull.)
            if (mend_hull_ && mending_chosen())
                sound = mend_hull_();
        } else {
            sound = ship_ ? room_->click(*ship_, animation_, source_row_, pointer_x_, pointer_y_)
                    : declared_ ? room_->click(*declared_, animation_, pointer_x_, pointer_y_)
                                : cues::name{};
        }
        if (!sound.empty())
            ctx.play(sound);
    }
    read_held();
    turn();
    return ui::screen_action::none();
}

void engine_room_screen::turn() {
    if (ship_)
        room_->turn_spares(*ship_, animation_);
    else if (declared_)
        room_->turn_spares(*declared_, animation_);
}

void engine_room_screen::read_held() {
    const auto& slots = room_->data().keepsakes.slots;
    animation_.hull = hull_ ? std::clamp(hull_(), 0, 100) : 100;
    // (The choice of what mends goes with the last of it.)
    if (mend_item_ >= 0 && declared_ &&
        static_cast<std::size_t>(mend_item_) < declared_->spares.size() &&
        declared_->spares[static_cast<std::size_t>(mend_item_)] <= 0 && animation_.chosen >= 0 &&
        animation_.chosen == animation_.mend_column)
        animation_.chosen = -1;
    animation_.hull_armed = mending_chosen() && hull_armed_ && hull_armed_();
    animation_.kept.assign(slots.size(), false);
    animation_.counts.assign(slots.size(), 0);
    if (held_)
        for (std::size_t i = 0; i < slots.size(); ++i) {
            animation_.counts[i] = held_(slots[i].item);
            animation_.kept[i] = animation_.counts[i] >= 1;
        }
}

void engine_room_screen::draw(ui::screen_context& ctx) {
    read_held();
    ctx.renderer.set_palette(0, room_->palette().colors);
    if (ship_)
        room_->draw(ctx.renderer, *ship_, animation_, pointer_x_, pointer_y_);
    else if (declared_)
        room_->draw(ctx.renderer, *declared_, animation_, pointer_x_, pointer_y_);
}

} // namespace starspeed::games::screens
