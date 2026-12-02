#include "games/common/screens/engine_room_old.h"

#include <algorithm>

namespace starspeed::games::screens {

namespace old_detail {

constexpr int screen_w = 320, screen_h = 200;

render::view whole_screen() {
    render::view v;
    v.origin_x = 0, v.origin_y = 0, v.max_x = screen_w - 1, v.max_y = screen_h - 1;
    return v;
}

content::image slice(const content::image& from, int x, int y, int w, int h) {
    content::image out;
    out.width = std::max(w, 0), out.height = std::max(h, 0);
    out.pixels.assign(static_cast<std::size_t>(out.width) * static_cast<std::size_t>(out.height),
                      0);
    for (int j = 0; j < out.height; ++j)
        for (int i = 0; i < out.width; ++i) {
            const int sx = x + i, sy = y + j;
            if (sx >= 0 && sx < from.width && sy >= 0 && sy < from.height)
                out.pixels[static_cast<std::size_t>(j * out.width + i)] =
                    from.pixels[static_cast<std::size_t>(sy * from.width + sx)];
        }
    return out;
}

// Where each list of frames starts in the table (a list: how many frames, where it has got to, then
// the frames; the third word is the frame a piece that is not working stands at).
constexpr std::array<int, old_engine_room::animation_count> list_at{
    0x00, 0x0C, 0x1E, 0x30, 0x42,  0x52,  0x62,  0x94,  0xC6,
    0xD4, 0xE0, 0xF2, 0xFE, 0x108, 0x15A, 0x1AC, 0x1C4, 0x1DC};

// The lists the pieces use.
enum list : int {
    plain = 0,
    hull_a = 1,
    hull_b = 2,
    hull_c = 3,
    gun_a = 4,
    gun_b = 5,
    core_a = 6,
    core_b = 7,
    round = 8,
    tall_a = 9,
    tall_b = 10,
    tall_c = 11,
    small = 12,
    wide = 13,
    bar = 14,
    pair_a = 15,
    pair_b = 16,
    none = -1
};

enum class style { animated, kinds, fixed };

/// One place on the board: which slot of which group is drawn there, and how.
struct slot_art {
    int group, slot, x, y;
    int ghost; ///< the faint picture shown where a fitting was knocked out
    style how;
    bool checked;  ///< stands still when it is not working
    bool only_one; ///< shown only for the fitting numbered one
    int flash;     ///< the place that can be lit up (-1: none)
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

// Which fitting each of a group's pick boxes is, in the order the boxes are listed.
constexpr std::array<std::array<int, 13>, 5> pick_slot{{
    {3, 2, 0, 1, 8, 9, 6, 7, 5, 4, 0, 0, 0},
    {2, 0, 1, 5, 3, 4, 8, 6, 7, 10, 9, 11, 0},
    {11, 10, 8, 9, 3, 0, 2, 1, 7, 6, 4, 5, 12},
    {12, 0, 2, 1, 3, 4, 5, 6, 7, 8, 9, 10, 11},
    {0, 1, 2, 3, 4, 5, 6, 0, 0, 0, 0, 0, 0},
}};

// The words each column of spares is listed in: which of the words are the names of its tiers (and
// whether the name takes "y"/"ies" for its ending rather than "s").
struct tiers {
    std::array<int, 3> name;
    bool ies;
};
constexpr std::array<tiers, 11> listing{{{{0, -1, -1}, false},
                                         {{2, 4, 6}, false},
                                         {{8, -1, -1}, false},
                                         {{10, 12, -1}, false},
                                         {{16, 20, -1}, true},
                                         {{22, -1, -1}, false},
                                         {{24, -1, -1}, false},
                                         {{26, -1, -1}, false},
                                         {{28, 30, 32}, false},
                                         {{34, 36, -1}, false},
                                         {{38, -1, -1}, false}}};

} // namespace old_detail
using namespace old_detail;

old_engine_room::old_engine_room(assets a) : assets_(std::move(a)) {
    for (const auto& c : assets_.rects_a)
        a_.push_back(slice(*assets_.sheet_a, c.x0, c.y0 + 1, c.x1 - c.x0 - 1, c.y1 - c.y0 - 1));
    for (const auto& c : assets_.rects_b)
        b_.push_back(slice(*assets_.sheet_b, c.x0 + 1, c.y0 + 1, c.x1 - c.x0 - 1, c.y1 - c.y0 - 1));
    for (std::size_t i = 0; i + 1 < assets_.frames.size(); i += 2)
        initial_.push_back(
            static_cast<std::uint16_t>(assets_.frames[i] | assets_.frames[i + 1] << 8));
}

int old_engine_room::word(const std::vector<std::uint8_t>& v, std::size_t at) const {
    return at + 1 < v.size() ? static_cast<std::int16_t>(v[at] | v[at + 1] << 8) : 0;
}

old_engine_room::animation old_engine_room::start() const {
    animation a;
    for (int i = 0; i < animation_count; ++i) {
        const auto at = static_cast<std::size_t>(list_at[static_cast<std::size_t>(i)]) / 2;
        a.position[static_cast<std::size_t>(i)] = at + 1 < initial_.size() ? initial_[at + 1] : 3;
    }
    return a;
}

void old_engine_room::animation::advance(const assets& as) {
    for (int i = 0; i < animation_count; ++i) {
        auto& p = position[static_cast<std::size_t>(i)];
        const auto at = static_cast<std::size_t>(list_at[static_cast<std::size_t>(i)]);
        const int length = at + 1 < as.frames.size()
                               ? static_cast<std::int16_t>(as.frames[at] | as.frames[at + 1] << 8)
                               : 3;
        if (++p - length == 3)
            p = 3;
    }
}

void old_engine_room::sprite_a(render::renderer& r, int index, int x, int y) const {
    if (index >= 0 && static_cast<std::size_t>(index) < a_.size())
        r.draw_sprite(whole_screen(), x + 1, y + 1, a_[static_cast<std::size_t>(index)]);
}

void old_engine_room::sprite_b(render::renderer& r, int index, int x, int y) const {
    if (index >= 0 && static_cast<std::size_t>(index) < b_.size())
        r.draw_sprite(whole_screen(), x + 1, y + 1, b_[static_cast<std::size_t>(index)]);
}

void old_engine_room::turn_spares(const combat::ship_systems& ship, animation& an) const {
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

void old_engine_room::draw(render::renderer& r, const combat::ship_systems& ship, animation& an,
                           int pointer_x, int pointer_y) const {
    const auto v = whole_screen();
    r.clear(0, 0);
    r.draw_sprite(v, 0, 0, *assets_.backdrop);
    // The frame a list is showing (the third word of a list, if the piece is standing still).
    const auto frame = [&](int list, bool still) {
        const auto at = static_cast<std::size_t>(list_at[static_cast<std::size_t>(list)]);
        if (still)
            return word(assets_.frames, at + 4);
        return word(assets_.frames,
                    at + 2 * static_cast<std::size_t>(an.position[static_cast<std::size_t>(list)]));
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
            sprite_a(r, frame(s.lists[static_cast<std::size_t>(kind - 1)], s.checked && !working),
                     s.x, s.y);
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
    // The spares down the right-hand side.
    for (int c = 0; c < spare_columns; ++c) {
        const int cell = c + an.row[static_cast<std::size_t>(c)] * spare_columns;
        if (ship.spares[static_cast<std::size_t>(cell)] == 0 ||
            static_cast<std::size_t>(cell) >= assets_.cells.size())
            continue;
        const auto rec =
            static_cast<std::size_t>(assets_.cells[static_cast<std::size_t>(cell)]) * 16;
        sprite_a(r, assets_.places[rec + 8], word(assets_.places, rec),
                 word(assets_.places, rec + 2));
    }
    // What the pointer is on: a column of spares is listed, any other part of the board is named.
    render::text_style style;
    style.fg = 2;
    const auto say = [&](int x, int y, const std::string& text, int colour) {
        style.fg = static_cast<render::color_index>(colour);
        r.draw_text(v, assets_.font, style, x, y, text);
    };
    const auto here = at(pointer_x, pointer_y);
    if (here.what == target::kind::spares && here.column < static_cast<int>(listing.size())) {
        const auto& l = listing[static_cast<std::size_t>(here.column)];
        int tier_count = 0;
        for (const int n : l.name)
            tier_count += n >= 0;
        for (int t = 0; t < tier_count; ++t) {
            // (The three columns after the double ones have one name for all their rows: the
            // original lists the count of the row the column is turned to. The other single-name
            // columns keep their parts in one row.)
            const bool turned = tier_count == 1 && here.column >= 5 && here.column <= 7;
            const int row = turned ? an.row[static_cast<std::size_t>(here.column)] : t;
            const int count =
                ship.spares[static_cast<std::size_t>(row * spare_columns + here.column)];
            const auto word_at = [&](int i) {
                return static_cast<std::size_t>(i) < assets_.words.size()
                           ? assets_.words[static_cast<std::size_t>(i)]
                           : std::string();
            };
            std::string name = word_at(l.name[static_cast<std::size_t>(t)]);
            if (l.ies)
                name += count == 1 ? word_at(l.name[static_cast<std::size_t>(t)] - 2)
                                   : word_at(l.name[static_cast<std::size_t>(t)] - 1);
            else
                name += count == 1 ? " " : "s";
            const bool shown =
                tier_count == 1 ||
                an.row[static_cast<std::size_t>(std::min(here.column, spare_columns - 2))] == t;
            say(0x9f, 0xad + 6 * t, std::to_string(count) + " ... " + (l.ies ? name : name),
                shown ? 10 : 2);
        }
    } else {
        for (std::size_t z = 0; z < assets_.zones.size() && z < assets_.zone_text.size(); ++z) {
            const auto& b = assets_.zones[z];
            if (pointer_x >= b.x0 && pointer_y >= b.y0 && pointer_x <= b.x1 && pointer_y <= b.y1) {
                const int width = r.text_width(assets_.font, assets_.zone_text[z]);
                say(0x9c + (0x6e - width) / 2, 0xb3, assets_.zone_text[z], 2);
                break;
            }
        }
    }
}

std::pair<int, int> old_engine_room::flash_slot(int flash) {
    for (const auto& s : board)
        if (s.flash == flash)
            return {s.group, s.slot};
    return {-1, -1};
}

old_engine_room::target old_engine_room::at(int x, int y) const {
    const auto inside = [&](const assets::box& b) {
        return x >= b.x0 && y >= b.y0 && x <= b.x1 && y <= b.y1;
    };
    // The groups are tried in the order the original tries them.
    for (const int g : {1, 2, 3, 4, 0}) {
        const auto& list = assets_.picks[static_cast<std::size_t>(g)];
        for (std::size_t i = 0; i < list.size(); ++i)
            if (inside(list[i].area))
                return {target::kind::slot, g, pick_slot[static_cast<std::size_t>(g)][i],
                        list[i].column};
    }
    for (int c = 0; c < spare_columns; ++c) {
        const auto rec = static_cast<std::size_t>(c) * 16;
        if (rec + 7 < assets_.places.size() &&
            inside({word(assets_.places, rec), word(assets_.places, rec + 2),
                    word(assets_.places, rec + 4), word(assets_.places, rec + 6)}))
            return {target::kind::spares, 0, 0, c};
    }
    return {};
}

cues::name old_engine_room::click(combat::ship_systems& ship, animation& an, sources& from, int x,
                                  int y) const {
    const auto hit = at(x, y);
    if (hit.what == target::kind::slot) {
        auto& fitted = ship.fitted_at(hit.group, hit.slot);
        auto& source =
            from[static_cast<std::size_t>(hit.group)][static_cast<std::size_t>(hit.slot)];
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
            if (an.flash[f] != 0 &&
                flash_slot(static_cast<int>(f)) == std::pair{hit.group, hit.slot}) {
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
            if (ship.spares[static_cast<std::size_t>(next) * spare_columns +
                            static_cast<std::size_t>(hit.column)] != 0) {
                row = next;
                break;
            }
        }
    }
    return {};
}

old_engine_room_screen::old_engine_room_screen(std::shared_ptr<const old_engine_room> room,
                                               combat::ship_systems& ship,
                                               std::function<void()> on_leave)
    : room_(std::move(room)), ship_(&ship), on_leave_(std::move(on_leave)),
      animation_(room_->start()) {
    for (std::size_t i = 0; i < animation_.flash.size(); ++i)
        animation_.flash[i] = ship.flash[i];
    room_->turn_spares(ship, animation_);
}

ui::screen_action old_engine_room_screen::leave() {
    if (on_leave_)
        on_leave_();
    return ui::screen_action::pop();
}

ui::screen_action old_engine_room_screen::update(ui::screen_context& ctx) {
    if (ctx.input.pressed("ui.back"))
        return leave();
    const bool moved = ctx.input.pointer_dx() != 0 || ctx.input.pointer_dy() != 0;
    if (moved || pointer_x_ < 0)
        pointer_x_ = ctx.input.pointer_x(), pointer_y_ = ctx.input.pointer_y();
    // The keys move the pointer about the board.
    constexpr int step = 8;
    if (ctx.input.pressed("ui.left"))
        pointer_x_ = std::max(pointer_x_ - step, 0);
    if (ctx.input.pressed("ui.right"))
        pointer_x_ = std::min(pointer_x_ + step, screen_w - 1);
    if (ctx.input.pressed("ui.up"))
        pointer_y_ = std::max(pointer_y_ - step, 0);
    if (ctx.input.pressed("ui.down"))
        pointer_y_ = std::min(pointer_y_ + step, screen_h - 1);
    room_->turn_spares(*ship_, animation_);
    if (ctx.input.pressed("ui.select"))
        if (const auto sound =
                room_->click(*ship_, animation_, source_row_, pointer_x_, pointer_y_);
            !sound.empty())
            ctx.play(sound);
    room_->turn_spares(*ship_, animation_);
    return ui::screen_action::none();
}

void old_engine_room_screen::draw(ui::screen_context& ctx) {
    ctx.renderer.set_palette(0, room_->palette().colors);
    room_->draw(ctx.renderer, *ship_, animation_, pointer_x_, pointer_y_);
}

} // namespace starspeed::games::screens
