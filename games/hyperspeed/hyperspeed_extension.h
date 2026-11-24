#pragma once
// What makes a Lightspeed-engine campaign Hyperspeed's: its ending, its status page and how its races take stock.
// The campaign holds one of these where the game differs and asks it, so the Lightspeed code names nothing of
// Hyperspeed's.
#include "games/lightspeed/game_extension.h"
#include "games/hyperspeed/hyperspeed_ending.h"

namespace starspeed::games::lightspeed {

class hyperspeed_extension final : public game_extension {
public:
    void race_events(std::map<std::string, std::int64_t>& vars) const override;
    std::unique_ptr<ui::screen> ending(lightspeed_game& g) const override;
    std::unique_ptr<ui::screen> status_page(lightspeed_game& g, screens::status_screen::assets a) const override;
    /// The ending for an expedition in this state (for tests; the game builds it when the colony is made).
    std::unique_ptr<ui::screen> ending_for(lightspeed_game& g, const hyperspeed_ending_state& state) const;
    /// The state of the expedition that the ending tells (also for tests).
    static hyperspeed_ending_state ending_state_of_world(const lightspeed_game& g);
};

} // namespace starspeed::games::lightspeed
