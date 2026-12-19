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

/// The walk's technical ceilings for 3D scenes: the playings of one scene (its branches, its
/// argument tables and the systems it is played at together), and the ticks of one playing (86
/// minutes of the game's clock at 70 ticks a second; `--walk-ticks` sets another).
inline constexpr int walk_scene_playings = 1024;
inline constexpr long long walk_scene_ticks = 360000;
/// The ticks of each later playing of a scene once one of its playings has been seen not to end
/// (a minute of the game's clock), so that its branches and systems do not each run the whole.
inline constexpr long long walk_scene_ticks_after_endless = 4200;

/// What runs the screen of a 3D scene the walk has made, with no window: `start` puts it up
/// alone, `tick` runs one tick (false once the screen has gone), `one_colour` draws it and says
/// whether its picture is all one colour, and `stop` takes it away. Without one the walk plays no
/// 3D scene.
struct scene_runner {
    std::function<void(std::unique_ptr<ui::screen>)> start;
    std::function<bool()> tick;
    std::function<bool()> one_colour;
    std::function<void()> stop;
    /// The most ticks a playing runs (the walk's technical ceiling by default).
    long long most_ticks = walk_scene_ticks;
};

/// The walk's technical ceilings for rooms: the playings from one entry of a room (entering it, each object
/// acted on from it, and the branches of the choices met), the playings of one room, all its entries' together,
/// and the ticks of one playing (about eight and a half minutes of the game's clock; `--walk-ticks` sets
/// another).
inline constexpr int walk_room_playings = 1024;
inline constexpr int walk_room_total_playings = 16384;
inline constexpr long long walk_room_ticks = 36000;

/// What runs the screen of a room the walk has made, with no window: `start` puts it up alone,
/// `tick` runs one tick (false once nothing is on display), `top` is the screen on top, `close_top`
/// takes it away (a page opened over the room: the trade page, a talk's own page), `one_colour`
/// draws what is on display and says whether its picture is all one colour, and `stop` takes all
/// away. Without one the walk enters no room.
struct room_runner {
    std::function<void(std::unique_ptr<ui::screen>)> start;
    std::function<bool()> tick;
    std::function<const ui::screen*()> top;
    std::function<void()> close_top;
    std::function<bool()> one_colour;
    std::function<void()> stop;
    long long most_ticks = walk_room_ticks;
};

/// Starts a new game in `cluster` and asks `engine` for each screen it can be asked for with no
/// window: the chart, the page of each system, the trade page of each species that has prices, the
/// conversation of each species that has one, the cockpit, the page of flying a system's Fly line
/// opens (`flat_flight`) and the engine room if the game has the parts they belong to, and the
/// ending if the game has one. A screen `probe` finds fault with is not made. Then, with `scenes`,
/// each 3D scene a script registered is played to its end with no player, as many times as its
/// branches take (the default answers first, then each other answer shown at each choice met, the
/// defaults after it), with each of its `walk_args` and, for a set in the system it is played for
/// (`"trigger"`), at each system of the cluster: one not made names the playing that failed, and
/// why (an error of its script's, a camera inside a hull at the tick it is first shown, a picture
/// all one colour at every tick looked at, or a scene that never ends and cannot be skipped). It
/// changes the game it makes, which is thrown away.
/// Then, with `rooms`, each room a script registered is entered from each of its entries (once
/// where it has none), with no player, and each object pointed at in it, as it first waits for the
/// player, is acted on once from each, as the keys act on it: each choice met answered at once
/// (the default first, then each other answer shown, as the 3D scenes' branches are), each page
/// opened over the room closed at once. A room is not made where it cannot be entered, its script
/// fails, its picture is all one colour, the player's actor ends short of an object's `walk_to`,
/// or its function or a handler has not returned after the playing's ticks.
walk_report walk_screens(campaign& engine, int cluster, const screen_probe& probe = {},
                         const scene_runner* scenes = nullptr, const room_runner* rooms = nullptr);

} // namespace starspeed::games::common
