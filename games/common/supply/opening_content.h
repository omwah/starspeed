#pragma once
// What the game opens with: the pictures, animations and words of its opening, and the title's.

#include <string>
#include <vector>

namespace starspeed::games::supply {

/// A page of ships in a briefing: the file of their models, which of them are shown, and how far
/// each comes.
struct ship_page {
    std::string file;
    std::vector<int> models, distances;
};

/// Content a game does not have is empty. Names are files'.
struct opening_content {
    std::vector<std::string> pictures; ///< what the game opens with
    std::vector<std::string> presents; ///< the pictures that follow them
    std::string title_animation;       ///< the animation of the title
    std::string backdrop_animation;    ///< the one drawn over the title's backdrop
    std::string briefing_animation, walk_animation, drop_animation;
    std::string briefing_text, briefing_font;
    std::string briefing_colours, closing_colours; ///< names of colours
    std::vector<ship_page> ship_pages;
};

} // namespace starspeed::games::supply
