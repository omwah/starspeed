#pragma once
#include "games/common/hooks/front_end.h"

namespace starspeed::games::common {

class campaign;

/// What every game's front end shares: the port's own pages.
class port_front_end : public hooks::front_end {
public:
    std::unique_ptr<ui::screen> quit_prompt(hooks::host_view& host, bool holds_mouse) override;
};

/// Adds to `screens` what the request asks for beyond play: a saved game of the original, the
/// ending, or a practice fight. `engine` is the campaign (null: this copy cannot run one).
core::result<void> add_requested_screens(campaign* engine, const hooks::launch_request& request,
                                         std::vector<std::unique_ptr<ui::screen>>& screens);

} // namespace starspeed::games::common
