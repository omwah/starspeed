#pragma once
// This game's ending and status page, which its module puts over the common ones.
#include "games/common/ui/screen.h"
#include "games/hyperspeed/hyperspeed_ending.h"

#include <memory>

namespace starspeed::games::common {
class campaign;
}

namespace starspeed::games::hyperspeed {

/// The state of the expedition that the ending tells.
hyperspeed_ending_state ending_state_of_world(const common::campaign& game);
/// The ending for an expedition in this state with this outcome (null if the game's files lack what
/// it needs).
std::unique_ptr<ui::screen> ending_screen_for(common::campaign& game,
                                              const hyperspeed_ending_state& state,
                                              const common::ending_outcome& outcome);
/// This game's status page (null likewise).
std::unique_ptr<ui::screen> status_page_for(common::campaign& game);

} // namespace starspeed::games::hyperspeed
