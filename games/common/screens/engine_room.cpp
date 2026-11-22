#include "games/common/screens/engine_room.h"

#include <algorithm>

namespace starspeed::games::screens {

namespace {

constexpr int screen_w = 320, screen_h = 200;

render::view whole_screen() {
    render::view v;
    v.origin_x = 0, v.origin_y = 0, v.max_x = screen_w - 1, v.max_y = screen_h - 1;
    return v;
}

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

// Where each list of frames starts in the table (a list: how many frames, where it has got to, then the
// frames; the third word is the frame a piece that is not working stands at).
constexpr std::array<int, engine_room::animation_count> list_at{0x00,  0x0C,  0x1E,  0x30,  0x42,  0x52,
                                                                0x62,  0x94,  0xC6,  0xD4,  0xE0,  0xF2,
                                                                0xFE,  0x108, 0x15A, 0x1AC, 0x1C4, 0x1DC};

// The lists the pieces use.
enum list : int {
    plain = 0, hull_a = 1, hull_b = 2, hull_c = 3, gun_a = 4, gun_b = 5, core_a = 6, core_b = 7, round = 8,
    tall_a = 9, tall_b = 10, tall_c = 11, small = 12, wide = 13, bar = 14, pair_a = 15, pair_b = 16, none = -1
};

enum class style { animated, kinds, fixed };

/// One place on the board: which slot of which group is drawn there, and how.
struct slot_art {
    int group, slot, x, y;
    int ghost;        ///< the faint picture shown where a fitting was knocked out
    style how;
    bool checked;     ///< stands still when it is not working
    bool only_one;    ///< shown only for the fitting numbered one
    int flash;        ///< the place that can be lit up (-1: none)
    std::array<int, 3> lists;
    int fixed;
};

constexpr std::array<slot_art, 55> board{{
    // Group 1
    {1, 0, 0x54, 9, 3, style::animated, true, false, 0, {plain, none, none}, 0},
    {1, 1, 0x34, 0x52, 3, style::animated, true, false, 1, {plain, none, none}, 0},
    {1, 2, 0x14, 9, 3, style::animated, true, true, 2, {plain, none, none}, 0},
    {1, 3, 0x59, 0x20, 8, style::animated, true, false, -1, {small, none, none}, 0},
    {1, 4, 0x39, 0x41, 8, style::animated, true, false, -1, {small, none, none}, 0},
    {1, 5, 0x19, 0x20, 8, style::animated, true, false, -1, {small, none, none}, 0},
    {1, 6, 0x57, 0x2d, 0x12, style::animated, true, false, -1, {bar, none, none}, 0},
    {1, 7, 0x37, 0x35, 0x12, style::animated, true, false, -1, {bar, none, none}, 0},
    {1, 8, 0x17, 0x2d, 0x12, style::animated, true, false, -1, {bar, none, none}, 0},
    {1, 9, 0x48, 0x30, 0xc, style::fixed, false, false, -1, {none, none, none}, 0x39},
    {1, 10, 0x28, 0x30, 0xb, style::fixed, false, false, -1, {none, none, none}, 0x38},
    {1, 11, 0x2f, 0x29, 1, style::kinds, false, false, -1, {pair_a, pair_b, none}, 0},
    // Group 2
    {2, 0, 0xde, 0xa, 5, style::kinds, true, false, -1, {gun_a, gun_b, none}, 0},
    {2, 1, 0xde, 0x3a, 5, style::kinds, true, false, -1, {gun_a, gun_b, none}, 0},
    {2, 2, 0xba, 0x3a, 5, style::kinds, true, false, -1, {gun_a, gun_b, none}, 0},
    {2, 3, 0xba, 0xa, 5, style::kinds, true, false, -1, {gun_a, gun_b, none}, 0},
    {2, 4, 0xdc, 0x20, 0xc, style::fixed, false, false, -1, {none, none, none}, 0x39},
    {2, 5, 0xdc, 0x2d, 0xb, style::fixed, false, false, -1, {none, none, none}, 0x38},
    {2, 6, 0xb8, 0x2d, 0xc, style::fixed, false, false, -1, {none, none, none}, 0x39},
    {2, 7, 0xb8, 0x20, 0xb, style::fixed, false, false, -1, {none, none, none}, 0x38},
    {2, 8, 0xf0, 9, 3, style::animated, true, false, 3, {plain, none, none}, 0},
    {2, 9, 0xf0, 0x39, 3, style::animated, true, false, 4, {plain, none, none}, 0},
    {2, 10, 0x9c, 0x39, 3, style::animated, true, false, 5, {plain, none, none}, 0},
    {2, 11, 0x9c, 9, 3, style::animated, true, false, 6, {plain, none, none}, 0},
    {2, 12, 0xc6, 0x25, 2, style::kinds, false, false, -1, {hull_a, hull_b, hull_c}, 0},
    // Group 3
    {3, 0, 0x46, 0x71, 6, style::animated, true, false, -1, {round, none, none}, 0},
    {3, 1, 0x5a, 0x8d, 6, style::animated, true, false, -1, {round, none, none}, 0},
    {3, 2, 0x46, 0xa9, 6, style::animated, true, false, -1, {round, none, none}, 0},
    {3, 3, 0x26, 0xa9, 6, style::animated, true, false, -1, {round, none, none}, 0},
    {3, 4, 0x12, 0x8d, 6, style::animated, true, false, -1, {round, none, none}, 0},
    {3, 5, 0x26, 0x71, 6, style::animated, true, false, -1, {round, none, none}, 0},
    {3, 6, 0x39, 0x6c, 8, style::animated, true, false, -1, {small, none, none}, 0},
    {3, 7, 0x59, 0x7c, 8, style::animated, true, false, -1, {small, none, none}, 0},
    {3, 8, 0x59, 0xa4, 8, style::animated, true, false, -1, {small, none, none}, 0},
    {3, 9, 0x3a, 0xb5, 8, style::animated, true, false, -1, {small, none, none}, 0},
    {3, 10, 0x19, 0xa5, 8, style::animated, true, false, -1, {small, none, none}, 0},
    {3, 11, 0x19, 0x7c, 8, style::animated, true, false, -1, {small, none, none}, 0},
    {3, 12, 0x29, 0x80, 0, style::kinds, false, false, -1, {core_a, core_b, none}, 0},
    // Group 4
    {4, 0, 0x74, 0x67, 0xc, style::fixed, false, false, -1, {none, none, none}, 0x39},
    {4, 1, 0x84, 0x67, 0xb, style::fixed, false, false, -1, {none, none, none}, 0x38},
    {4, 2, 0x73, 0x78, 1, style::kinds, false, false, -1, {pair_a, pair_b, none}, 0},
    {4, 3, 0x7b, 0x84, 0x12, style::animated, false, false, -1, {bar, none, none}, 0},
    {4, 4, 0x7a, 0x90, 6, style::animated, false, false, -1, {round, none, none}, 0},
    {4, 5, 0x7d, 0xa3, 8, style::animated, false, false, -1, {small, none, none}, 0},
    {4, 6, 0x78, 0xb0, 3, style::animated, false, false, 7, {plain, none, none}, 0},
    // Group 0
    {0, 0, 0xc3, 0x61, 1, style::kinds, true, false, -1, {pair_a, pair_b, none}, 0},
    {0, 1, 0xc3, 0x99, 1, style::kinds, true, false, -1, {pair_a, pair_b, none}, 0},
    {0, 2, 0xf6, 0x79, 6, style::animated, true, false, -1, {round, none, none}, 0},
    {0, 3, 0x9e, 0x79, 6, style::animated, true, false, -1, {round, none, none}, 0},
    {0, 4, 0xea, 0x7a, 4, style::animated, true, false, -1, {wide, none, none}, 0},
    {0, 5, 0xb2, 0x7a, 4, style::animated, true, false, -1, {wide, none, none}, 0},
    {0, 9, 0xca, 0x6d, 7, style::kinds, false, false, -1, {tall_a, tall_b, tall_c}, 0},
    {0, 6, 0xd6, 0x79, 7, style::kinds, false, false, -1, {tall_a, tall_b, tall_c}, 0},
    {0, 7, 0xca, 0x85, 7, style::kinds, false, false, -1, {tall_a, tall_b, tall_c}, 0},
    {0, 8, 0xbe, 0x79, 7, style::kinds, false, false, -1, {tall_a, tall_b, tall_c}, 0},
}};

} // namespace

engine_room::engine_room(assets a) : assets_(std::move(a)) {
    for (const auto& c : assets_.rects_a)
        a_.push_back(slice(*assets_.sheet_a, c.x0, c.y0 + 1, c.x1 - c.x0 - 1, c.y1 - c.y0 - 1));
    for (const auto& c : assets_.rects_b)
        b_.push_back(slice(*assets_.sheet_b, c.x0 + 1, c.y0 + 1, c.x1 - c.x0 - 1, c.y1 - c.y0 - 1));
    for (std::size_t i = 0; i + 1 < assets_.frames.size(); i += 2)
        initial_.push_back(static_cast<std::uint16_t>(assets_.frames[i] | assets_.frames[i + 1] << 8));
}

int engine_room::word(const std::vector<std::uint8_t>& v, std::size_t at) const {
    return at + 1 < v.size() ? static_cast<std::int16_t>(v[at] | v[at + 1] << 8) : 0;
}

engine_room::animation engine_room::start() const {
    animation a;
    for (int i = 0; i < animation_count; ++i) {
        const auto at = static_cast<std::size_t>(list_at[static_cast<std::size_t>(i)]) / 2;
        a.position[static_cast<std::size_t>(i)] = at + 1 < initial_.size() ? initial_[at + 1] : 3;
    }
    return a;
}

void engine_room::animation::advance(const assets& as) {
    for (int i = 0; i < animation_count; ++i) {
        auto& p = position[static_cast<std::size_t>(i)];
        const auto at = static_cast<std::size_t>(list_at[static_cast<std::size_t>(i)]);
        const int length = at + 1 < as.frames.size() ? static_cast<std::int16_t>(as.frames[at] | as.frames[at + 1] << 8) : 3;
        if (++p - length == 3)
            p = 3;
    }
}

void engine_room::sprite_a(render::renderer& r, int index, int x, int y) const {
    if (index >= 0 && static_cast<std::size_t>(index) < a_.size())
        r.draw_sprite(whole_screen(), x + 1, y + 1, a_[static_cast<std::size_t>(index)]);
}

void engine_room::sprite_b(render::renderer& r, int index, int x, int y) const {
    if (index >= 0 && static_cast<std::size_t>(index) < b_.size())
        r.draw_sprite(whole_screen(), x + 1, y + 1, b_[static_cast<std::size_t>(index)]);
}

void engine_room::draw(render::renderer& r, const combat::ship_systems& ship, animation& an) const {
    const auto v = whole_screen();
    r.clear(0, 0);
    r.draw_sprite(v, 0, 0, *assets_.backdrop);
    // The frame a list is showing (the third word of a list, if the piece is standing still).
    const auto frame = [&](int list, bool still) {
        const auto at = static_cast<std::size_t>(list_at[static_cast<std::size_t>(list)]);
        if (still)
            return word(assets_.frames, at + 4);
        return word(assets_.frames, at + 2 * static_cast<std::size_t>(an.position[static_cast<std::size_t>(list)]));
    };
    const auto line = [&](int x0, int x1, int y) {
        r.line(v, render::pen{0x13, render::color_op::replace}, x0, y, x1, y);
    };
    for (const auto& s : board) {
        const int kind = ship.fitted_at(s.group, s.slot);
        const bool working = ship.working_at(s.group, s.slot) != 0;
        const bool hit = ship.stamp_at(s.group, s.slot) != 0;
        const bool present = s.only_one ? kind == 1 : kind != 0;
        if (!present) {
            if (s.flash >= 0) {
                if (an.flash[static_cast<std::size_t>(s.flash)] != 0)
                    sprite_b(r, 0x13, s.x, s.y);
                else if (hit)
                    sprite_b(r, 3, s.x, s.y);
            } else if (hit && (s.how != style::kinds || kind == 0))
                sprite_b(r, s.ghost, s.x, s.y);
        } else if (s.how == style::fixed) {
            sprite_a(r, s.fixed, s.x, s.y);
        } else if (s.how == style::animated) {
            sprite_a(r, frame(s.lists[0], s.checked && !working), s.x, s.y);
        } else if (kind >= 1 && kind <= 3 && s.lists[static_cast<std::size_t>(kind - 1)] >= 0) {
            sprite_a(r, frame(s.lists[static_cast<std::size_t>(kind - 1)], s.checked && !working), s.x, s.y);
        }
        if (s.group == 2 && (s.slot == 1 || s.slot == 2))
            line(s.x, s.x + 10, 0x4d);
    }
    // The lights down the middle.
    for (const int y : {7, 0x17, 0x28, 0x39})
        sprite_a(r, 0x1a, 0x70, y);
    constexpr std::array<int, 4> lit{0x39, 0x28, 0x17, 7};
    if (an.lights >= 0 && an.lights < 4)
        sprite_a(r, 0x1b, 0x70, lit[static_cast<std::size_t>(an.lights)]);
    if (++an.lights > 8)
        an.lights = 0;
    an.advance(assets_);
    // The spares down the right-hand side: each column shows its first row with something in it.
    for (int c = 0; c < spare_columns - 1; ++c) {
        auto& row = an.row[static_cast<std::size_t>(c)];
        if (ship.spares[static_cast<std::size_t>(row * spare_columns + c)] == 0)
            for (int t = 0; t < 3; ++t) {
                row = (row + 1) % spare_rows;
                if (ship.spares[static_cast<std::size_t>(row * spare_columns + c)] != 0)
                    break;
            }
    }
    for (int c = 0; c < spare_columns; ++c) {
        const int cell = c + an.row[static_cast<std::size_t>(c)] * spare_columns;
        if (ship.spares[static_cast<std::size_t>(cell)] == 0 || static_cast<std::size_t>(cell) >= assets_.cells.size())
            continue;
        const auto rec = static_cast<std::size_t>(assets_.cells[static_cast<std::size_t>(cell)]) * 16;
        sprite_a(r, assets_.places[rec + 8], word(assets_.places, rec), word(assets_.places, rec + 2));
    }
}

engine_room_screen::engine_room_screen(std::shared_ptr<const engine_room> room, combat::ship_systems& ship)
    : room_(std::move(room)), ship_(&ship), animation_(room_->start()) {}

ui::screen_action engine_room_screen::update(ui::screen_context& ctx) {
    if (ctx.input.pressed("ui.back"))
        return ui::screen_action::pop();
    return ui::screen_action::none();
}

void engine_room_screen::draw(ui::screen_context& ctx) {
    ctx.renderer.set_palette(0, room_->palette().colors);
    room_->draw(ctx.renderer, *ship_, animation_);
}

} // namespace starspeed::games::screens
