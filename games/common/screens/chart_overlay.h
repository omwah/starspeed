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
    /// The whole system is dimmed: its place is drawn from the layout's `map.dim` picture (where
    /// the layout has one) and its name keeps `name_colour` even when it is the chosen system (the
    /// box round the chosen one stays). False: as the marks always were.
    bool dim = false;
    friend bool operator==(const chart_mark&, const chart_mark&) = default;
};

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
