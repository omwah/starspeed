#include "games/common/supply/original_ending_layout.h"

#include <utility>
#include <vector>

namespace starspeed::games::supply {

common::ending_layout original_ending_layout(std::vector<common::ending_fade> fades) {
    common::ending_layout l;
    l.space = {}; // 320 by 200, tall pixels
    l.text_colour = 10;
    l.text_shade = {0, 63, 0}; // green
    l.fonts = "talk";
    l.text_font = 8;  // (the program asks for number 9 of the file)
    l.title_font = 3; // (and number 4 for the closing title)
    l.stars.centre = {159, 99};
    l.stars.width = 320, l.stars.height = 200;
    l.stars.spread = 1;
    l.scene = {0, 0};
    l.page = {{0, 0}, 320};
    l.narration = {{0, 20}, 320}; // (from the twenty-first line down)
    l.closing_title = {0x5F, 1};
    l.closing_line = {0, 0xBE};
    l.planet.cut_x = 0x28, l.planet.cut_y = 0, l.planet.width = 0xEE, l.planet.height = 0xC6;
    l.planet.x = 0x28, l.planet.start_y = 0x7D, l.planet.stop_y = 1, l.planet.gone_y = -200;
    l.glow_first = 0x40, l.glow_last = 0x5F;
    l.fades = std::move(fades);
    // The fades each outcome runs: first three or four at once, then three.
    l.outcomes = {{"foothold", {{{9, 11, 7}, {10, 12, 8}}}, {}, {}, {}, {}},
                  {"safe_haven", {{{3, 5, 1}, {4, 6, 2}}}, {}, {}, {}, {}},
                  {"supremacy", {{{3, 5, 1, 0}, {4, 6, 2}}}, {}, {}, {}, {}}};
    return l;
}

} // namespace starspeed::games::supply
