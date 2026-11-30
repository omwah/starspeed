#pragma once
#include "games/common/hooks/front_end.h"

namespace starspeed::games::common {

class campaign;

/// Adds to `screens` what the request asks for beyond play: a saved game of the original, the
/// ending, or a practice fight. `engine` is the campaign (null: this copy cannot run one).
core::result<void> add_requested_screens(campaign* engine, const hooks::launch_request& request,
                                         std::vector<std::unique_ptr<ui::screen>>& screens);

} // namespace starspeed::games::common
