#include "games/common/screens/engine_room.h"

#include <algorithm>
#include <cstddef>
#include <string>

namespace starspeed::games::screens {

namespace {

content::image slice(const content::image& from, int x, int y, int w, int h) {
    content::image out;
    out.width = std::max(w, 0), out.height = std::max(h, 0);
    out.pixels.assign(static_cast<std::size_t>(out.width) * static_cast<std::size_t>(out.height), 0);
    for (int j = 0; j < out.height; ++j)
        for (int i = 0; i < out.width; ++i) {
            const int sx = x + i, sy = y + j;
            if (sx >= 0 && sx < from.width && sy >= 0 && sy < from.height)
                out.pixels[static_cast<std::size_t>(j * out.width + i)] =
                    from.pixels[static_cast<std::size_t>(sy * from.width + sx)];
        }
    return out;
}

/// Whether the point is inside the box (both corners are).
bool inside(const engine_room_layout::box& b, int x, int y) {
    return x >= b.x0 && y >= b.y0 && x <= b.x1 && y <= b.y1;
}

} // namespace

engine_room::engine_room(assets a) : assets_(std::move(a)) {
    for (const auto& c : assets_.cuts_a)
        a_.push_back(assets_.sheet_a ? slice(*assets_.sheet_a, c.x, c.y, c.w, c.h)
                                     : content::image{});
    for (const auto& c : assets_.cuts_b)
        b_.push_back(assets_.sheet_b ? slice(*assets_.sheet_b, c.x, c.y, c.w, c.h)
                                     : content::image{});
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
    for (int c = 0; c < spare_columns - 1; ++c) {
        auto& row = an.row[static_cast<std::size_t>(c)];
        if (ship.spares[static_cast<std::size_t>(row * spare_columns + c)] == 0)
            for (int t = 0; t < 3; ++t) {
                row = (row + 1) % spare_rows;
                if (ship.spares[static_cast<std::size_t>(row * spare_columns + c)] != 0)
                    break;
            }
    }
}

void engine_room::draw(render::renderer& r, const combat::ship_systems& ship, animation& an, int pointer_x,
                       int pointer_y) const {
    const auto v = whole_screen();
    r.clear(0, static_cast<render::color_index>(assets_.clear));
    if (assets_.backdrop)
        r.draw_sprite(v, assets_.backdrop_at.x, assets_.backdrop_at.y, *assets_.backdrop);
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
    for (const auto& s : assets_.board) {
        const int kind = ship.fitted_at(s.group, s.slot);
        const bool working = ship.working_at(s.group, s.slot) != 0;
        const bool hit = ship.stamp_at(s.group, s.slot) != 0;
        const bool present = s.only_one ? kind == 1 : kind != 0;
        if (!present) {
            if (s.flash >= 0 && static_cast<std::size_t>(s.flash) < an.flash.size()) {
                if (an.flash[static_cast<std::size_t>(s.flash)] != 0)
                    sprite_b(r, assets_.flash_lit, s.at.x, s.at.y);
                else if (hit)
                    sprite_b(r, assets_.flash_hit, s.at.x, s.at.y);
            } else if (hit && (s.how != engine_room_layout::style::kinds || kind == 0))
                sprite_b(r, s.ghost, s.at.x, s.at.y);
        } else if (s.how == engine_room_layout::style::fixed) {
            sprite_a(r, s.fixed, s.at.x, s.at.y);
        } else if (s.how == engine_room_layout::style::animated) {
            sprite_a(r, frame(s.lists[0], s.checked && !working), s.at.x, s.at.y);
        } else if (kind >= 1 && kind <= 3 && s.lists[static_cast<std::size_t>(kind - 1)] >= 0) {
            sprite_a(r, frame(s.lists[static_cast<std::size_t>(kind - 1)], s.checked && !working),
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
    // The spares.
    for (int c = 0; c < spare_columns; ++c) {
        const int row = an.row[static_cast<std::size_t>(c)];
        const int cell = c + row * spare_columns;
        if (ship.spares[static_cast<std::size_t>(cell)] == 0)
            continue;
        const auto& shown =
            assets_.columns[static_cast<std::size_t>(c)].cells[static_cast<std::size_t>(row)];
        if (shown)
            sprite_a(r, shown->picture, shown->at.x, shown->at.y);
    }
    // What the pointer is on: a column of spares is listed, any other part of the board is named.
    render::text_style style;
    style.fg = 2;
    const auto say = [&](int x, int y, const std::string& text, int colour) {
        style.fg = static_cast<render::color_index>(colour);
        r.draw_text(v, assets_.font, style, x, y, text);
    };
    const auto here = at(pointer_x, pointer_y);
    if (here.what == target::kind::spares) {
        const auto& column = assets_.columns[static_cast<std::size_t>(here.column)];
        const auto& listing = assets_.listing;
        const int tier_count = static_cast<int>(column.tiers.size());
        for (int t = 0; t < tier_count; ++t) {
            // (A column that follows its row lists the count of the row it is turned to.)
            const int row = column.follows_row ? an.row[static_cast<std::size_t>(here.column)] : t;
            const int count = ship.spares[static_cast<std::size_t>(row * spare_columns + here.column)];
            const auto& tier = column.tiers[static_cast<std::size_t>(t)];
            const bool shown = tier_count == 1 || an.row[static_cast<std::size_t>(std::min(here.column, spare_columns - 2))] == t;
            say(listing.at.x, listing.at.y + listing.step * t,
                std::to_string(count) + listing.separator + (count == 1 ? tier.one : tier.many),
                shown ? listing.shown_colour : listing.colour);
        }
    } else {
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

std::pair<int, int> engine_room::flash_slot(int flash) const {
    for (const auto& s : assets_.board)
        if (s.flash == flash)
            return {s.group, s.slot};
    return {-1, -1};
}

engine_room::target engine_room::at(int x, int y) const {
    // The groups are tried in the record's order.
    for (const int g : assets_.pick_order) {
        if (g < 0 || g >= engine_room_layout::groups)
            continue;
        for (const auto& p : assets_.picks[static_cast<std::size_t>(g)])
            if (inside(p.area, x, y))
                return {target::kind::slot, g, p.slot, p.column};
    }
    for (int c = 0; c < spare_columns; ++c) {
        const auto& area = assets_.columns[static_cast<std::size_t>(c)].area;
        if (area && inside(*area, x, y))
            return {target::kind::spares, 0, 0, c};
    }
    return {};
}

cues::name engine_room::click(combat::ship_systems& ship, animation& an, sources& from, int x,
                              int y) const {
    const auto hit = at(x, y);
    if (hit.what == target::kind::slot) {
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
        for (int t = 0; t < 3; ++t) {
            next = (next + 1) % spare_rows;
            if (ship.spares[static_cast<std::size_t>(next) * spare_columns + static_cast<std::size_t>(hit.column)] != 0) {
                row = next;
                break;
            }
        }
    }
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

ui::screen_action engine_room_screen::leave() {
    if (on_leave_)
        on_leave_();
    return ui::screen_action::pop();
}

ui::screen_action engine_room_screen::update(ui::screen_context& ctx) {
    if (ctx.input.pressed("ui.back"))
        return leave();
    const bool moved = ctx.input.pointer_dx() != 0 || ctx.input.pointer_dy() != 0;
    if (moved || pointer_x_ < 0)
        pointer_x_ = ctx.input.pointer_x(), pointer_y_ = ctx.input.pointer_y();
    // The keys move the pointer about the board.
    const auto& space = room_->data().space;
    const int step = room_->data().key_step;
    if (ctx.input.pressed("ui.left"))
        pointer_x_ = std::max(pointer_x_ - step, 0);
    if (ctx.input.pressed("ui.right"))
        pointer_x_ = std::min(pointer_x_ + step, space.width - 1);
    if (ctx.input.pressed("ui.up"))
        pointer_y_ = std::max(pointer_y_ - step, 0);
    if (ctx.input.pressed("ui.down"))
        pointer_y_ = std::min(pointer_y_ + step, space.height - 1);
    room_->turn_spares(*ship_, animation_);
    if (ctx.input.pressed("ui.select"))
        if (const auto sound =
                room_->click(*ship_, animation_, source_row_, pointer_x_, pointer_y_);
            !sound.empty())
            ctx.play(sound);
    room_->turn_spares(*ship_, animation_);
    return ui::screen_action::none();
}

void engine_room_screen::draw(ui::screen_context& ctx) {
    ctx.renderer.set_palette(0, room_->palette().colors);
    room_->draw(ctx.renderer, *ship_, animation_, pointer_x_, pointer_y_);
}

} // namespace starspeed::games::screens
