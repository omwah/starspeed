#pragma once

#include <array>

namespace starspeed::games::ui {

/// Where the question asked before the game ends (or goes back to the menu) puts its frame, drawn
/// over any screen about the middle of that screen's space, and how it looks. The defaults are the
/// original games'. Colours are as a layout holds them (ui/colour_places.h), entries being those of
/// the screen it is over; one of 256 colours takes the nearest to a colour that is no entry.
struct prompt_layout {
    static constexpr int usual = -2;   ///< a colour: the darkest or lightest there is
    static constexpr int nothing = -1; ///< a colour: it is not drawn

    int margin = 7; ///< from the frame's outside to the letters, above and below
    int side = 8;   ///< more room on each side than the letters take
    /// The frame itself (left, top, width and height), with the words in the middle of it, in the
    /// units of a space of `space`, across and down: over a screen with another it is as large a
    /// part of that. Of no width: the frame is as large as the words need.
    std::array<int, 4> window{};
    std::array<int, 2> space{320, 200};
    int line_step = 0;      ///< from one line to the next (0: as the font needs)
    int fill = usual;       ///< the ground (or `nothing`)
    int frame = usual;      ///< the line about it (or `nothing`)
    int text = usual;       ///< the question
    int text_below = usual; ///< the line under it (`usual`: as the question)

    bool has_window() const { return window[2] > 0 && window[3] > 0; }
    friend constexpr bool operator==(const prompt_layout&, const prompt_layout&) = default;
};

} // namespace starspeed::games::ui
