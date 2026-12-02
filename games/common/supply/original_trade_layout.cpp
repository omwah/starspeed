#include "games/common/supply/original_trade_layout.h"

namespace starspeed::games::supply {

screens::trade_page_layout original_trade_layout() {
    screens::trade_page_layout l;
    l.space = {320, 200, core::layout_space::pixel_shape::tall};
    l.label_font = {"body", 0};
    l.button_font = {"body", 1};
    l.colours = {.background = 0,
                 .text = 2,
                 .scroll_bar = 4,
                 .shadow = 8,
                 .button_text = 15,
                 .mark = 0xc,
                 .mark_alternate = 0xbe,
                 .panel = 0x16,
                 .value_even = 0xe,
                 .value_short = 4,
                 .value_over = 2};
    l.pieces.button = {41, 63, 34, 18};
    l.pieces.marked_button = {41, 82, 34, 18};
    l.pieces.blink_area = {1, 1, 31, 15};
    l.pieces.marker = {42, 53, 12, 7};
    l.pieces.bar = {78, 50, 9, 104};

    l.backdrop_at = {0, 0};
    l.title = {2, 2};
    l.species = {0xfa, 2};
    l.heading_lines = {{2, 9, 0x3c, 9}, {0xfa, 9, 0x130, 9}};
    l.list_rows = 6;
    l.left_list = {
        .clear = {0, 10, 0x36, 0x6a}, .bar_at = {0x35, 0xb}, .scroll = {0x37, 0x12, 5, 0x5a}};
    l.right_list = {
        .clear = {0x101, 10, 0x31, 0x69}, .bar_at = {0xf9, 0xb}, .scroll = {0xfb, 0x12, 5, 0x5a}};
    l.list_text = {0x17, 5};
    l.table_line = {0x9c, 0xb, 0x9c, 0x72};
    l.face = {.picture = {-1, -1}, .words = {0x24, 4}, .shadow = {1, 1}};
    l.mark = {-1, -1, 0x13, 0x10};
    l.caption = {0, 0x7f, 0x13a};

    l.value_bar.clear = {1, 0x74, 0x133, 8};
    l.value_bar.frame = {10, 0x75, 300, 0x7b};
    l.value_bar.marker_y = 0x75;
    l.value_bar.light = {2, 0x77, 9, 3};

    auto& r = l.resources;
    r.clear = {1, 1, 0x130, 0x82};
    r.panel = {1, 0x8c, 0x13a, 0x3a};
    r.title = {2, 2};
    r.species = {0xfa, 2};
    r.lines = {{2, 9, 0x3c, 9},
               {0xfa, 9, 0x130, 9},
               {0x3c, 0xb, 0x3c, 0x72},
               {0xfa, 0xb, 0xfa, 0x72},
               {0x9c, 0xb, 0x9c, 0x72}};
    r.left_clear = {0, 10, 0x36, 0x6a};
    r.right_clear = {0x101, 10, 0x31, 0x69};
    r.text = {0x18, 6};
    r.rows = 4;
    r.hit = {0x14, 0x11};

    auto& v = l.values;
    v.name_clear = {0x73, 0x7f, 0xbe, 5};
    v.clear = {0x41, 0xb, 0xb5, 0x68};
    v.lines = {{0x41, 0xb, 0xf5, 0xb},
               {0xf5, 0xb, 0xf5, 0x72},
               {0xf5, 0x72, 0x41, 0x72},
               {0x41, 0x72, 0x41, 0xb},
               {0x9c, 0x18, 0x9c, 0x6d}};
    v.panel = {1, 0x8c, 0x13a, 0x3a};
    v.inner_clear = {0x42, 0xc, 0xb2, 0x65};
    v.inner_lines = {{0x9c, 0x18, 0x9c, 100}, {0x46, 0x20, 0xf0, 0x20}};
    v.heading = {0x42, 0xf, 0xb2};
    v.other = {0x41, 0x6b, 0xb4};
    v.valued = {0x41, 0x1a, 0x5c};
    v.offered = {0x9d, 0x1a, 0x5c};
    v.picture = {0, 4};
    v.number = {0x16, 10};
    return l;
}

} // namespace starspeed::games::supply
