#pragma once
// A camera the player moves freely about a place in the wide world: the free camera of a flight and
// of photo mode. It is a small piece of its own: its whole state is `free_camera::pose`, and all it
// is told is a `free_camera_input` a tick, so whatever gives it those (the player's keys, a replay,
// a command) drives it the same way. Whole numbers only, so that the same input gives the same
// pictures on every machine. It reads the hulls it is given and nothing else of the fight, and its
// result is a `wide::free_eye`, which changes what is drawn and nothing of the fight.
//
// ## Where it is
//
// The camera's place is kept as an offset from an *anchor* (the ship it is about), in the world's
// axes: it is carried with the ship as the ship goes, and does not swing as the ship turns. The way
// it looks is three angles (heading, pitch, roll) measured in a *basis*: the attitude of whatever
// was looked from as the camera started, so that its level is the level the player saw.
//
// ## Moving
//
// It moves in its own axes (right, ahead, up), faster the farther it is from the anchor, and no
// farther from it than `most_units`. It is solid: it stops at a hull (and slides along it), and a
// hull that comes over it (a ship that flies or turns into it) puts it out again.

#include "games/wide/screens/cinematic_camera.h"

#include <cstdint>
#include <span>

namespace starspeed::games::screens {

/// What is asked of the camera in one tick.
struct free_camera_input {
    /// How it is to move, each -1, 0 or 1: to its right, ahead and up.
    int right = 0, ahead = 0, up = 0;
    /// How far it turns, in 65536ths of a turn: to the right, up, and rolled (right side down).
    int yaw = 0, pitch = 0, roll = 0;
    /// Steps of the lens: positive takes it closer (a narrower field of view).
    int zoom = 0;
};

class free_camera {
public:
    static constexpr int widest = 100;  ///< the widest field of view, degrees across
    static constexpr int longest = 15;  ///< and the narrowest
    static constexpr int zoom_step = 5; ///< degrees of one step of the lens
    static constexpr int most_units = 48000; ///< the farthest from the anchor (2 km)
    static constexpr int least_speed = 240;  ///< units a second, close to
    static constexpr int most_speed = 4800;  ///< and far off

    /// The whole of the camera.
    struct pose {
        combat::wide::vec64 offset; ///< from the anchor, fine units, the world's axes
        combat::wide::mat basis = combat::wide::identity();
        std::int32_t yaw = 0, pitch = 0, roll = 0; ///< in `basis`, 2^32 to the turn
        int fov = 60;                              ///< degrees across
        friend bool operator==(const pose&, const pose&) = default;
    };

    /// Starts where `from` is and looks as it looks (its roll kept), about `anchor`.
    void start(const combat::wide::free_eye& from, const combat::wide::vec& anchor, int fov);
    /// Starts behind and above a ship turned as `facing`, of `radius` whole units, looking at it
    /// (the ship being the anchor).
    void start_beside(const combat::wide::mat& facing, std::int32_t radius);

    /// One tick: turns, zooms and moves as asked, kept out of `hulls` and near `anchor`.
    void step(const free_camera_input& in, const combat::wide::vec& anchor,
              std::span<const camera_hull> hulls, int ticks_per_second);

    /// The eye for the view of the body `viewer`, the anchor being at `anchor`.
    combat::wide::free_eye eye(const combat::wide::vec& anchor, int viewer) const;

    int fov() const { return pose_.fov; }
    const pose& now() const { return pose_; }
    void set(const pose& p) { pose_ = p; }

private:
    combat::wide::mat facing() const;
    pose pose_;
};

/// The hulls of a wide world's bodies that a camera is kept out of (ships, craft and the solid
/// bodies of the scenery), the one of `own` marked as the camera's ship.
std::vector<camera_hull> world_hulls(const combat::wide::wide_world& world, int own);

} // namespace starspeed::games::screens
