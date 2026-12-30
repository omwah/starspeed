#pragma once
// What a game's rules put over the star chart as it is drawn: a mark by a system (words, a ring
// round its place, its name in another colour) and a tide that rises over the view. The chart draws
// them where it is drawn as a map (its layout's `map`); the rules give them afresh each time round.
#include <cstddef>
#include <entt/entt.hpp>
#include <string>
#include <string_view>
#include <vector>

namespace starspeed::games::screens {

/// A mark by one system of the chart.
struct chart_mark {
    entt::entity system = entt::null;
    /// Words set under the system's name (empty: none).
    std::string text;
    /// The colour of the words and of the ring: a palette entry, or another (ui/colour_places.h).
    int colour = 0;
    /// Half the width of a box drawn round the system's place, in the chart's units (0: none).
    int ring = 0;
    /// The colour the system's name is set in, the same (-1: the layout's own).
    int name_colour = -1;
    /// The whole system is dimmed: its place is drawn from the layout's `map.dim` picture (where
    /// the layout has one) and its name keeps `name_colour` even when it is the chosen system (the
    /// box round the chosen one stays). False: as the marks always were.
    bool dim = false;
    friend bool operator==(const chart_mark&, const chart_mark&) = default;
};

/// The game's variables (as texts) that hold the marks scripts have put on the chart begin with
/// this: `mod_mark.<mod>.<system's number>`.
inline constexpr std::string_view script_mark_prefix = "mod_mark.";

/// The widest box a script's mark may have, as `ring` counts it.
inline constexpr int most_mark_ring = 100;
/// The most letters of a script's mark.
inline constexpr std::size_t most_mark_text = 40;

/// A script's mark (its `system` is not in it) as the text that is kept, and back: numbers a text
/// does not hold are as a mark has them at first.
std::string text_of_mark(const chart_mark& mark);
chart_mark mark_of_text(std::string_view text);

/// The marks of the chart and how high the tide stands over it.
struct chart_overlay {
    std::vector<chart_mark> marks;
    /// How high the tide stands over the view, from its lower edge: 0 (none) to 100 (the whole
    /// view). It is drawn where the layout's map says how (`tide`).
    int tide = 0;
    /// The day of the run (0 to the game's last day), which a dial of the chart's map reads
    /// (`map.dial`); 0 for a game without a clock.
    int day = 0;
    friend bool operator==(const chart_overlay&, const chart_overlay&) = default;
};

} // namespace starspeed::games::screens
