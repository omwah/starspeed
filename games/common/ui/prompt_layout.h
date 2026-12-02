#pragma once

namespace starspeed::games::ui {

/// Where the question asked before the game ends (or goes back to the menu) puts its frame, drawn
/// over any screen about the middle of that screen's space. The defaults are the original games'.
struct prompt_layout {
    int margin = 7; ///< from the frame's outside to the letters, above and below
    int side = 8;   ///< more room on each side than the letters take
    friend constexpr bool operator==(const prompt_layout&, const prompt_layout&) = default;
};

} // namespace starspeed::games::ui
