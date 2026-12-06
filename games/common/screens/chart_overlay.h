#pragma once
// What a game's rules put over the star chart as it is drawn: a mark by a system (words, a ring
// round its place, its name in another colour) and a tide that rises over the view. The chart draws
// them where it is drawn as a map (its layout's `map`); the rules give them afresh each time round.
#include <entt/entt.hpp>
#include <string>
#include <vector>

namespace starspeed::games::screens {

/// A mark by one system of the chart.
struct chart_mark {
    entt::entity system = entt::null;
    /// Words set under the system's name (empty: none).
    std::string text;
    /// The palette entry of the words and of the ring.
    int colour = 0;
    /// Half the width of a box drawn round the system's place, in the chart's units (0: none).
    int ring = 0;
    /// The palette entry the system's name is set in (-1: the layout's own).
    int name_colour = -1;
    friend bool operator==(const chart_mark&, const chart_mark&) = default;
};

/// The marks of the chart and how high the tide stands over it.
struct chart_overlay {
    std::vector<chart_mark> marks;
    /// How high the tide stands over the view, from its lower edge: 0 (none) to 100 (the whole
    /// view). It is drawn where the layout's map says how (`tide`).
    int tide = 0;
    friend bool operator==(const chart_overlay&, const chart_overlay&) = default;
};

} // namespace starspeed::games::screens
