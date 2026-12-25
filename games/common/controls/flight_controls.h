#pragma once

#include "games/common/flight/attitude.h"
#include "input/input.h"

#include <cstdint>
#include <functional>
#include <memory>

/// How the pilot's wishes reach a fight. A control layer reads the player's input and says what is wanted; the fight
/// decides what of that is allowed, and how far what is flown can turn.
namespace starspeed::games::controls {

/// What is asked of the ship in one simulation tick. A field is set in the tick its wish arrives (`fire` for as long as
/// it lasts).
struct flight_orders {
    bool leave_practice = false;
    bool pause = false;
    bool escape_pod = false;
    bool save_game = false, load_game = false;
    bool status_page = false, engine_room = false, probe = false, navigate = false;
    /// The hail of a fleet that is meeting the ship on a journey (by radio: no probe is sent).
    bool hail = false;
    bool undock = false; ///< let go of a docking port that holds the ship
    bool board = false;  ///< go through the docking port that holds the ship
    bool hoist = false;  ///< leave the controls by the cockpit's hoist, to the room it goes to
    bool spindrive = false, emergency_spindrive = false;
    bool next_view = false, match_speed = false, return_chassis = false;
    bool next_window =
        false; ///< the view goes to the next window of the ship (a game that has them)
    /// The view goes to the next cinematic view of the game (a camera outside the ship), or from
    /// the last of them back to the ordinary view.
    bool next_cinematic = false;
    bool go_to_origin = false;
    bool lower_detail = false, toggle_airplane = false, toggle_hold = false, toggle_assist = false;
    bool fire = false;
    bool jettison = false, next_target = false;
    bool radar_out = false, radar_in = false;
    bool show_frame_rate = false;
    bool kamikaze = false, guided_missile = false, fighter = false;
};

/// A move of the throttle: a step, or all the way (full speed, or a stop).
enum class throttle_move : std::uint8_t { none, step, all_the_way };

struct throttle_orders {
    throttle_move faster = throttle_move::none;
    throttle_move slower = throttle_move::none; ///< applied after `faster`
};

/// What the maneuvering thrusters are asked for in a frame: -1, 0 or 1 along each axis (right, up,
/// the roll the steering's positive roll turns, and forward along the nose). Opposite keys held
/// together cancel.
struct thruster_orders {
    int sway = 0, heave = 0, roll = 0, surge = 0;
};

/// What a control layer may need to know of the fight.
struct flight_situation {
    int viewpoint = 0;     ///< what is flown or looked from: 0 the ship, 1 its turret, higher a craft
    bool airplane = false; ///< the player has chosen airplane control (up and down the other way round)
    int craft_turn = 0;    ///< what is flown can turn this much a second in the original (65536 to a full turn)
    bool held = false;     ///< a beam holds what is flown: the turn asked for in this frame is not made
    /// How much more than usual a steering key asks, in percent: over 100 for a ship that turns
    /// faster than it did (parts above their count), whose keys would else ask for no more.
    int key_percent = 100;
    /// The mouse steers finely: a layer that can counts parts of a pixel of the mouse's movement
    /// and of a step of turn, carried to the next frame, rather than whole units of steering a
    /// frame (a fight in the wide world; the original games' fights keep the whole units).
    bool fine_mouse = false;
    /// The mouse points at things in the cockpit, and what it moves is no steering.
    bool pointing = false;
};

/// What a layer's `take_turn` answers with.
enum class turn_basis : std::uint8_t {
    share_of_second, ///< what is asked for: the frame turns no further than its share of `turn_limit`
    whole_frame      ///< the frame's own turn, which the fight holds only to an eighth of a full turn
};

/// What the player may set of a control layer that has something to set.
struct flight_tuning {
    double mouse_speed = 1.0; ///< how far the mouse turns what is flown, 1 being the layer's own
};

/// A control layer. The fight asks it, in this order, `orders` in each tick in which it takes orders, `fly` in each
/// of those in which what is flown can be steered, and `take_turn` and then `turn_limit` once in each game frame.
class flight_controls {
public:
    virtual ~flight_controls() = default;
    virtual flight_orders orders(const input::input_state& in, const flight_situation& now) = 0;
    /// Gathers the steering asked for until the next frame, and says what the throttle should do now.
    virtual throttle_orders fly(const input::input_state& in, const flight_situation& now) = 0;
    /// The thrusters' keys held at any time since the last frame, which is then forgotten (a key
    /// tapped between two frames still counts for one). A layer without thrusters asks for none.
    virtual thruster_orders take_thrusters() { return {}; }
    /// The turn asked for since the last frame (before any limit; see `basis`), which is then forgotten.
    virtual flight::asked_turn take_turn(const flight_situation& now) = 0;
    /// The most that what is flown may turn in a second (65536 to a full turn), where `craft` is what it can turn in
    /// the original. A layer may let it turn faster or slower, up to half a turn a second; the original's keeps to it.
    virtual int turn_limit(int craft, const flight_situation&) const { return craft; }
    /// With `whole_frame` the layer limits the turns itself, and `turn_limit` is not asked.
    virtual turn_basis basis() const { return turn_basis::share_of_second; }
    /// With this, going between the ship and its turret leaves each looking as it was: the turret is found aiming
    /// as it was left (without it, straight ahead), and a turn asked for and not yet made is forgotten.
    virtual bool keeps_aim() const { return false; }
};

using flight_controls_factory = std::function<std::unique_ptr<flight_controls>()>;

} // namespace starspeed::games::controls
