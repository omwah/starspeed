#pragma once
#include "games/common/hooks/front_end.h"

#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace starspeed::vfs {
class vfs;
}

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

/// What `--walk` found: a line for each screen asked for, and how many were made.
struct walk_report {
    std::vector<std::string> lines; ///< each begins "walk: "; the last is the count
    int made = 0;
    int not_made = 0;
};

/// The cluster a new game starts in for the walk: the one the first line that starts a game, on
/// the game's first menu page, names (cluster 1 for a game with no menus).
int walk_cluster_of(const vfs::vfs& files);

/// What draws a screen the walk has made and says what is wrong with its picture: empty if
/// nothing is, else the words (the picture is all one colour). Without one the walk only asks for
/// the screens.
using screen_probe = std::function<std::string(std::unique_ptr<ui::screen>)>;

/// Starts a new game in `cluster` and asks `engine` for each screen it can be asked for with no
/// window: the chart, the page of each system, the trade page of each species that has prices, the
/// conversation of each species that has one, the cockpit, the page of flying a system's Fly line
/// opens (`flat_flight`) and the engine room if the game has the parts they belong to, and the
/// ending if the game has one. A screen `probe` finds fault with is not made. It changes the game
/// it makes, which is thrown away.
walk_report walk_screens(campaign& engine, int cluster, const screen_probe& probe = {});

} // namespace starspeed::games::common
