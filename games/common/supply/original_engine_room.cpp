#include "games/common/supply/original_engine_room.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace starspeed::games::supply {

namespace {

using layout = screens::engine_room_layout;

/// Where each list of frames starts in the table, in bytes (a list: how many frames, where it
/// has got to, the frame a piece that is not working stands at, then the frames).
constexpr std::array<int, 18> list_at{0x00, 0x0C, 0x1E, 0x30, 0x42,  0x52,  0x62,  0x94,  0xC6,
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

/// One place on the board as the original keeps it.
struct slot_art {
    int group, slot, x, y;
    int ghost;
    layout::style how;
    bool checked, only_one;
    int flash;
    std::array<int, 3> lists;
    int fixed;
};

constexpr auto animated = layout::style::animated, kinds = layout::style::kinds,
               fixed = layout::style::fixed;

constexpr std::array<slot_art, 55> board{{
    // Group 1
    {1, 0, 0x54, 9, 3, animated, true, false, 0, {plain, none, none}, 0},
    {1, 1, 0x34, 0x52, 3, animated, true, false, 1, {plain, none, none}, 0},
    {1, 2, 0x14, 9, 3, animated, true, true, 2, {plain, none, none}, 0},
    {1, 3, 0x59, 0x20, 8, animated, true, false, -1, {small, none, none}, 0},
    {1, 4, 0x39, 0x41, 8, animated, true, false, -1, {small, none, none}, 0},
    {1, 5, 0x19, 0x20, 8, animated, true, false, -1, {small, none, none}, 0},
    {1, 6, 0x57, 0x2d, 0x12, animated, true, false, -1, {bar, none, none}, 0},
    {1, 7, 0x37, 0x35, 0x12, animated, true, false, -1, {bar, none, none}, 0},
    {1, 8, 0x17, 0x2d, 0x12, animated, true, false, -1, {bar, none, none}, 0},
    {1, 9, 0x48, 0x30, 0xc, fixed, false, false, -1, {none, none, none}, 0x39},
    {1, 10, 0x28, 0x30, 0xb, fixed, false, false, -1, {none, none, none}, 0x38},
    {1, 11, 0x2f, 0x29, 1, kinds, false, false, -1, {pair_a, pair_b, none}, 0},
    // Group 2
    {2, 0, 0xde, 0xa, 5, kinds, true, false, -1, {gun_a, gun_b, none}, 0},
    {2, 1, 0xde, 0x3a, 5, kinds, true, false, -1, {gun_a, gun_b, none}, 0},
    {2, 2, 0xba, 0x3a, 5, kinds, true, false, -1, {gun_a, gun_b, none}, 0},
    {2, 3, 0xba, 0xa, 5, kinds, true, false, -1, {gun_a, gun_b, none}, 0},
    {2, 4, 0xdc, 0x20, 0xc, fixed, false, false, -1, {none, none, none}, 0x39},
    {2, 5, 0xdc, 0x2d, 0xb, fixed, false, false, -1, {none, none, none}, 0x38},
    {2, 6, 0xb8, 0x2d, 0xc, fixed, false, false, -1, {none, none, none}, 0x39},
    {2, 7, 0xb8, 0x20, 0xb, fixed, false, false, -1, {none, none, none}, 0x38},
    {2, 8, 0xf0, 9, 3, animated, true, false, 3, {plain, none, none}, 0},
    {2, 9, 0xf0, 0x39, 3, animated, true, false, 4, {plain, none, none}, 0},
    {2, 10, 0x9c, 0x39, 3, animated, true, false, 5, {plain, none, none}, 0},
    {2, 11, 0x9c, 9, 3, animated, true, false, 6, {plain, none, none}, 0},
    {2, 12, 0xc6, 0x25, 2, kinds, false, false, -1, {hull_a, hull_b, hull_c}, 0},
    // Group 3
    {3, 0, 0x46, 0x71, 6, animated, true, false, -1, {round, none, none}, 0},
    {3, 1, 0x5a, 0x8d, 6, animated, true, false, -1, {round, none, none}, 0},
    {3, 2, 0x46, 0xa9, 6, animated, true, false, -1, {round, none, none}, 0},
    {3, 3, 0x26, 0xa9, 6, animated, true, false, -1, {round, none, none}, 0},
    {3, 4, 0x12, 0x8d, 6, animated, true, false, -1, {round, none, none}, 0},
    {3, 5, 0x26, 0x71, 6, animated, true, false, -1, {round, none, none}, 0},
    {3, 6, 0x39, 0x6c, 8, animated, true, false, -1, {small, none, none}, 0},
    {3, 7, 0x59, 0x7c, 8, animated, true, false, -1, {small, none, none}, 0},
    {3, 8, 0x59, 0xa4, 8, animated, true, false, -1, {small, none, none}, 0},
    {3, 9, 0x3a, 0xb5, 8, animated, true, false, -1, {small, none, none}, 0},
    {3, 10, 0x19, 0xa5, 8, animated, true, false, -1, {small, none, none}, 0},
    {3, 11, 0x19, 0x7c, 8, animated, true, false, -1, {small, none, none}, 0},
    {3, 12, 0x29, 0x80, 0, kinds, false, false, -1, {core_a, core_b, none}, 0},
    // Group 4
    {4, 0, 0x74, 0x67, 0xc, fixed, false, false, -1, {none, none, none}, 0x39},
    {4, 1, 0x84, 0x67, 0xb, fixed, false, false, -1, {none, none, none}, 0x38},
    {4, 2, 0x73, 0x78, 1, kinds, false, false, -1, {pair_a, pair_b, none}, 0},
    {4, 3, 0x7b, 0x84, 0x12, animated, false, false, -1, {bar, none, none}, 0},
    {4, 4, 0x7a, 0x90, 6, animated, false, false, -1, {round, none, none}, 0},
    {4, 5, 0x7d, 0xa3, 8, animated, false, false, -1, {small, none, none}, 0},
    {4, 6, 0x78, 0xb0, 3, animated, false, false, 7, {plain, none, none}, 0},
    // Group 0
    {0, 0, 0xc3, 0x61, 1, kinds, true, false, -1, {pair_a, pair_b, none}, 0},
    {0, 1, 0xc3, 0x99, 1, kinds, true, false, -1, {pair_a, pair_b, none}, 0},
    {0, 2, 0xf6, 0x79, 6, animated, true, false, -1, {round, none, none}, 0},
    {0, 3, 0x9e, 0x79, 6, animated, true, false, -1, {round, none, none}, 0},
    {0, 4, 0xea, 0x7a, 4, animated, true, false, -1, {wide, none, none}, 0},
    {0, 5, 0xb2, 0x7a, 4, animated, true, false, -1, {wide, none, none}, 0},
    {0, 9, 0xca, 0x6d, 7, kinds, false, false, -1, {tall_a, tall_b, tall_c}, 0},
    {0, 6, 0xd6, 0x79, 7, kinds, false, false, -1, {tall_a, tall_b, tall_c}, 0},
    {0, 7, 0xca, 0x85, 7, kinds, false, false, -1, {tall_a, tall_b, tall_c}, 0},
    {0, 8, 0xbe, 0x79, 7, kinds, false, false, -1, {tall_a, tall_b, tall_c}, 0},
}};

/// The slots of the second group drawn with a line after them, the line's length, where it is
/// drawn down and its colour.
constexpr int ruled_group = 2, rule_length = 10, rule_y = 0x4d, rule_colour = 0x13;

/// Which fitting each of a group's pick boxes is, in the order the boxes are listed.
constexpr std::array<std::array<int, 13>, 5> pick_slot{{
    {3, 2, 0, 1, 8, 9, 6, 7, 5, 4, 0, 0, 0},
    {2, 0, 1, 5, 3, 4, 8, 6, 7, 10, 9, 11, 0},
    {11, 10, 8, 9, 3, 0, 2, 1, 7, 6, 4, 5, 12},
    {12, 0, 2, 1, 3, 4, 5, 6, 7, 8, 9, 10, 11},
    {0, 1, 2, 3, 4, 5, 6, 0, 0, 0, 0, 0, 0},
}};

/// The words each column of spares is listed in: which of the words are the names of its tiers
/// (and whether the name's ending for one and for more are the two words before it, rather than
/// a space and "s").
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

/// The columns with one name for all their rows that list the count of the row they are turned
/// to (the other single-name columns keep their parts in one row).
constexpr int first_following = 5, last_following = 7;

/// The lights down the middle of the board, the order they are lit in, their pictures and how
/// many frames a turn of them takes.
constexpr int light_x = 0x70;
constexpr std::array<int, 4> light_y{7, 0x17, 0x28, 0x39};
constexpr std::array<int, 4> lit_y{0x39, 0x28, 0x17, 7};
constexpr int light_off = 0x1a, light_on = 0x1b, light_cycle = 9;

/// The pictures of the second sheet a place that can be lit up shows: lit up, or knocked out.
constexpr int flash_lit = 0x13, flash_hit = 3;

/// Where the words are written: the listing of a column and the name of a part of the board.
const layout::listing_text listing_text{{0x9f, 0xad}, 6, 2, 10, " ... "};
constexpr int zone_x = 0x9c, zone_width = 0x6e, zone_y = 0xb3, zone_colour = 2;

/// The original's key step and where its pointer starts.
constexpr int key_step = 8;
constexpr layout::point pointer_start{300, 100};

/// A signed 16-bit word at `at` (0 past the end).
int word(const core::byte_vector& v, std::size_t at) {
    return at + 1 < v.size() ? static_cast<std::int16_t>(v[at] | v[at + 1] << 8) : 0;
}

/// The corners kept in `bytes`, `stride` bytes apart.
std::vector<layout::box> boxes(const core::byte_vector& bytes, std::size_t stride) {
    std::vector<layout::box> out;
    for (std::size_t i = 0; i + stride - 1 < bytes.size(); i += stride)
        out.push_back({word(bytes, i), word(bytes, i + 2), word(bytes, i + 4), word(bytes, i + 6)});
    return out;
}

} // namespace

std::optional<screens::engine_room_layout>
original_engine_room_layout(const original_engine_room_tables& t) {
    layout out;
    out.pictures = {t.backdrop, t.sheet_a, t.sheet_b, {}};
    out.text_font = {"body", 0};
    // The sheets' corners: the first sheet's pictures start a row in, the second's a row and a
    // column; each is drawn a pixel right of and below its place.
    for (const auto& b : boxes(t.rects_a, 8))
        out.cuts_a.push_back(
            {b.x0, b.y0 + 1, std::max(b.x1 - b.x0 - 1, 0), std::max(b.y1 - b.y0 - 1, 0)});
    for (const auto& b : boxes(t.rects_b, 8))
        out.cuts_b.push_back(
            {b.x0 + 1, b.y0 + 1, std::max(b.x1 - b.x0 - 1, 0), std::max(b.y1 - b.y0 - 1, 0)});
    out.offset_a = out.offset_b = {1, 1};
    // The frame lists: the place a list has got to counts its words, the frames starting at the
    // fourth.
    for (const int at_byte : list_at) {
        const auto at = static_cast<std::size_t>(at_byte);
        if (at + 5 >= t.frames.size())
            return std::nullopt;
        const int length = word(t.frames, at), start = word(t.frames, at + 2) & 0xFFFF;
        if (length < 1 || start < 3 || start > length + 2 ||
            at + 2 * (3 + static_cast<std::size_t>(length)) > t.frames.size())
            return std::nullopt;
        layout::frame_list l;
        l.still = word(t.frames, at + 4);
        l.start = start - 3;
        for (int f = 0; f < length; ++f)
            l.frames.push_back(word(t.frames, at + 2 * (3 + static_cast<std::size_t>(f))));
        out.lists.push_back(std::move(l));
    }
    for (const auto& s : board) {
        layout::place p;
        p.group = s.group, p.slot = s.slot, p.at = {s.x, s.y}, p.ghost = s.ghost, p.how = s.how;
        p.checked = s.checked, p.only_one = s.only_one, p.flash = s.flash, p.lists = s.lists;
        p.fixed = s.fixed;
        if (s.group == ruled_group && (s.slot == 1 || s.slot == 2))
            p.rule = layout::line{s.x, s.x + rule_length, rule_y, rule_colour};
        out.board.push_back(p);
    }
    out.flash_lit = flash_lit, out.flash_hit = flash_hit;
    for (const int y : light_y)
        out.lights.places.push_back({light_x, y});
    for (const int y : lit_y)
        out.lights.lit.push_back({light_x, y});
    out.lights.off = light_off, out.lights.on = light_on, out.lights.cycle = light_cycle;
    // The spares: the first places are also where each column is clicked; each cell names the
    // place its row is shown at.
    const auto word_at = [&](int i) {
        return i >= 0 && static_cast<std::size_t>(i) < t.words.size()
                   ? t.words[static_cast<std::size_t>(i)]
                   : std::string();
    };
    for (int c = 0; c < layout::spare_columns; ++c) {
        auto& column = out.columns[static_cast<std::size_t>(c)];
        if (const auto rec = static_cast<std::size_t>(c) * 16; rec + 7 < t.places.size())
            column.area = layout::box{word(t.places, rec), word(t.places, rec + 2),
                                      word(t.places, rec + 4), word(t.places, rec + 6)};
        for (int r = 0; r < layout::spare_rows; ++r) {
            const auto cell = static_cast<std::size_t>(c + r * layout::spare_columns);
            if (cell >= t.cells.size())
                continue;
            const auto rec = static_cast<std::size_t>(t.cells[cell]) * 16;
            if (rec + 8 < t.places.size())
                column.cells[static_cast<std::size_t>(r)] =
                    layout::cell{{word(t.places, rec), word(t.places, rec + 2)}, t.places[rec + 8]};
        }
        const auto& l = listing[static_cast<std::size_t>(c)];
        for (const int n : l.name) {
            if (n < 0)
                break;
            const std::string name = word_at(n);
            column.tiers.push_back(l.ies
                                       ? layout::tier{name + word_at(n - 2), name + word_at(n - 1)}
                                       : layout::tier{name + " ", name + "s"});
        }
        column.follows_row =
            column.tiers.size() == 1 && c >= first_following && c <= last_following;
    }
    for (std::size_t g = 0; g < t.hits.size(); ++g) {
        const auto& b = t.hits[g];
        for (std::size_t i = 0; i + 15 < b.size(); i += 16)
            out.picks[g].push_back({{word(b, i), word(b, i + 2), word(b, i + 4), word(b, i + 6)},
                                    i / 16 < pick_slot[g].size() ? pick_slot[g][i / 16] : 0,
                                    b[i + 14]});
    }
    out.pick_order = {1, 2, 3, 4, 0};
    const auto zone_boxes = boxes(t.zones, 10);
    for (std::size_t z = 0; z < zone_boxes.size() && z < t.zone_names.size(); ++z)
        out.zones.push_back({zone_boxes[z], t.zone_names[z]});
    out.zone_name = {zone_x, zone_width, zone_y, zone_colour};
    out.listing = listing_text;
    out.key_step = key_step;
    out.pointer_start = pointer_start;
    return out;
}

} // namespace starspeed::games::supply
