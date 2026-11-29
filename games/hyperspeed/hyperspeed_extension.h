#pragma once
// What makes a Lightspeed-engine campaign Hyperspeed's: its ending, its status page and how its species take stock.
// The campaign holds one of these where the game differs and asks it, so the Lightspeed code names nothing of
// Hyperspeed's.
#include "games/hyperspeed/hyperspeed_events.h"
#include "games/common/campaign/game_extension.h"
#include "games/hyperspeed/hyperspeed_ending.h"

namespace starspeed::games::hyperspeed {

using namespace common;

class hyperspeed_extension final : public game_extension {
public:
    void species_events(std::map<std::string, std::int64_t>& vars) const override;
    void settle_tally(std::map<std::string, std::int64_t>& vars, int species) const override { hyperspeed_settle_tally(vars, species); }
    bool fight_won(campaign& g, std::map<std::string, std::int64_t>& vars, int species, int level, bool& mend) const override;
    std::unique_ptr<ui::screen> ending(campaign& g) const override;
    std::unique_ptr<ui::screen> status_page(campaign& g, screens::status_screen::assets a) const override;
    /// The ending for an expedition in this state (for tests; the game builds it when the colony is made).
    std::unique_ptr<ui::screen> ending_for(campaign& g, const hyperspeed_ending_state& state) const;
    /// The state of the expedition that the ending tells (also for tests).
    static hyperspeed_ending_state ending_state_of_world(const campaign& g);
};

} // namespace starspeed::games::hyperspeed
