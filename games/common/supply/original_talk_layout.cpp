// The original games' translator display: where they put its parts (read from their code and
// checked against their frames), with the panel's places and the keys' moves from their tables.
#include "games/common/supply/talk_content.h"

#include <cstddef>
#include <cstdint>
#include <utility>

namespace starspeed::games::supply {

namespace {

using layout = screens::talk_layout;

/// The 16-bit word `at` of the place numbered `id` in the original's table of places.
int region_word(const core::byte_vector& table, int id, int at) {
    const auto i = static_cast<std::size_t>(id * 14 + at * 2);
    return static_cast<int>(static_cast<std::int16_t>(table[i] | table[i + 1] << 8));
}

/// Everything but the tables.
layout fixed_parts() {
    layout l;
    l.space = {320, 200, core::layout_space::pixel_shape::tall};
    l.scene = {0, 0};
    l.clear_colour = 0;
    l.scene_colours = 128; // (the original keeps only the animation's first 128 colours)
    // The colours each kind of terrain turns (the first, how many, which way); terrain 2 flickers.
    const auto turning = [](int terrain, std::vector<layout::colour_turn> turns) {
        return layout::terrain_colours{terrain, false, std::move(turns)};
    };
    l.terrains = {
        turning(1, {{0xC0, 16, 1}}),  {2, true, {{0xB0, 16, 1}, {0xC0, 16, 1}, {0xD0, 16, 1}}},
        turning(3, {{0xB0, 32, 1}}),  turning(4, {{0xD0, 16, 1}, {0xB0, 16, 1}}),
        turning(5, {{0xE0, 4, 1}}),   turning(6, {{0xF0, 12, 1}}),
        turning(8, {{0x80, 32, 1}}),  turning(9, {{0xD0, 32, -1}}),
        turning(10, {{0xD0, 32, 1}}), turning(13, {{0xD0, 16, 1}}),
        turning(14, {{0xD0, 16, 1}}), turning(15, {{0x90, 32, 1}}),
        turning(16, {{0x90, 32, 1}}), turning(19, {{0x70, 16, 1}})};
    l.probe = {3, 2};
    // The buttons' picture holds its sprites under each other, 20 rows apart.
    l.scroll_up_cut = {0, 0, 11, 19};
    l.scroll_down_cut = {0, 20, 11, 19};
    l.button_cut = {0, 100, 13, 7};
    l.scroll_up_lit_cut = {0, 120, 11, 19};
    l.scroll_down_lit_cut = {0, 140, 11, 19};
    l.button_lit_cut = {0, 160, 13, 7};
    l.bar = {{0x3c, 0xae, 0xd0, 0x1a}, 0x16};
    l.button_area = {{0x110, 0xb0, 0x29, 0x15}, 0x15};
    l.scroll_up_at = {0x31, 0x78};
    l.scroll_down_at = {0x31, 0x8c};
    l.window = {0x3f, 0x6f, 0xf8, 0x3d};
    l.window_colour = 0;
    l.text_x = 0x41;
    l.text_depth = 0x3c;
    l.centred_width = 0xf6;
    l.text_colour = 10;
    l.left_label = {0x11, 1};
    l.right_label_x = 0x121;
    l.right_label_dy = 1;
    l.shadow = {1, 1};
    l.label_colour = 15;
    l.label_shadow = 8;
    l.lit_inset = {2, 2};
    l.choice_colour = 0x1d;
    l.choice_flash = 0x0c;
    l.arrow_colour = 0x13;
    l.arrow_flash = 0x11;
    l.more_above = {{0x32, 0x79, 9, 0x12}, 0x13, 0x11};
    l.more_below = {{0x32, 0x8d, 9, 0x12}, 0x13, 0x11};
    return l;
}

} // namespace

std::optional<screens::talk_layout> original_talk_layout(const core::byte_vector& regions,
                                                         const core::byte_vector& arrangements,
                                                         const core::byte_vector& moves) {
    constexpr int places = layout::place_count;
    if (regions.size() < (places + 1) * 14 || arrangements.size() < 20 || moves.size() < 840)
        return std::nullopt;
    auto l = fixed_parts();
    for (int id = 1; id <= places; ++id) {
        auto& p = l.places[static_cast<std::size_t>(id - 1)];
        p = {region_word(regions, id, 0),
             region_word(regions, id, 1),
             region_word(regions, id, 2),
             region_word(regions, id, 3),
             {region_word(regions, id, 4), region_word(regions, id, 5)}};
    }
    l.arrangements.assign(arrangements.begin(), arrangements.end());
    // (The original reads a place's moves at four bytes for each of the arrangement's ten places
    // before it, counting the places from 1: the last place of the last arrangement is past the
    // table, and goes nowhere.)
    const std::size_t count = (moves.size() / 4 - 1) / places + 1;
    l.moves.resize(count);
    for (std::size_t a = 0; a < count; ++a) {
        l.moves[a].assign(places, {});
        for (int p = 1; p <= places; ++p)
            for (int d = 0; d < 4; ++d) {
                const auto at =
                    static_cast<std::size_t>(d) + (a * places + static_cast<std::size_t>(p)) * 4;
                const int to = at < moves.size() ? moves[at] + 1 : 0;
                l.moves[a][static_cast<std::size_t>(p - 1)][static_cast<std::size_t>(d)] =
                    to <= places ? to : 0;
            }
    }
    return l;
}

} // namespace starspeed::games::supply
