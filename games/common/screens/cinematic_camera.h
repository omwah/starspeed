#pragma once
// The camera of a cinematic view: where the free eye of a wide fight is, and which way it looks,
// at each tick of the fight, as the view's record (`cinematic_view`) says. It is worked out from
// whole numbers only (the wide world's own integer maths), so that the pictures of a replay come
// out the same on every compiler and machine, and it is moved once per tick of the fight and not
// once per drawn frame, so that they come out the same at any frame rate. It reads the fight and
// never writes to it: its result is a `wide::free_eye` that the presentation may put into the
// fight (`wide_fight::set_free_eye`), which changes what is drawn and nothing else.
//
// ## Use
//
//     cinematic_camera camera;
//     camera.reset(view, fight_tick);           // when the view is chosen
//     ...each tick, once, before the picture is made...
//     camera.step({.tick = fight_tick, .at = ship.at, .facing = ship.facing, ...});
//     fight.set_free_eye(camera.eye());
//
// `reset` forgets everything of an earlier view. The first `step` after it starts the motion from
// the ship as it is then (a chase begins at rest, a flyby is put out ahead of the ship). A tick
// that is not one more than the last still works: the motions that depend on time only (fixed,
// orbit, drift) read the tick itself, and a chase takes as many steps of its filter as ticks have
// gone by, towards the ship as it is now (once that is as many as it takes for the filter to have
// caught up with the ship for certain, it is the ship itself, as the steps would have made it). A
// tick that is less than the last one (a replay run again without a `reset`) starts a chase again
// at the ship as it is, as the first step does; the other motions read the tick and need nothing.
//
// ## Units
//
// Places are the world's fine units (256 to a unit, `wide::vec`); the view's own numbers (`at`,
// `look_at`, `to`, `ahead`...) are whole units in the ship's axes (x right, y ahead, z up) and are
// turned into fine ones here. An angle is 2^32 to the turn (`wide::angle`); the view's whole
// degrees are turned into one by `cinematic_turn_units` (65536 to the turn) shifted by 16, and the
// orbit's angle is worked out exactly from the degrees a second, the ticks gone and the tick rate.
// A tick's duration is `1 / ticks_per_second` (the game's `tick_rate`, 70 by default).
//
// ## What each motion does
//
//  * `fixed`: the camera is fixed to the ship's frame. It stands `at` from the ship's centre in
//    the ship's axes, aims at `look_at` in them, and so the ship is still in the picture however
//    it turns; the horizon of the picture is the ship's own up, not the world's.
//  * `orbit`: `at` turns about the ship's up (or ahead) axis, `degrees_per_second` of a turn each
//    second (positive: about up, the camera goes from behind, round to the left, as the ship's
//    heading counts to the right; about ahead, the camera's right side goes down, as a roll does),
//    and the camera keeps aiming at `look_at`. At any tick where the turn is a whole number of
//    turns (11 degrees a second at 70 ticks a second: every 25200 ticks; 45 degrees a second:
//    every 560) it is exactly where it began.
//  * `drift`: the camera goes in a straight line from `at` to `to` in `seconds` (each axis at
//    `from + (to - from) * ticks / total`, cut towards zero), aiming at `look_at`. At `to`: `hold`
//    stays there; `back` goes back to `at` in the same time and stays there; `loop` goes to and
//    fro for ever (it is never moved in a jump).
//  * `chase`: the camera is `at` from a lagged copy of the ship: a place and an attitude that
//    follow the ship's late (`place_lag` and `turn_lag`, hundredths of a second). Each tick the
//    lagged place closes a fixed share of what is left of the gap to where it is aimed (on each
//    axis) and the lagged attitude a fixed share of the angle that is left (about the one axis
//    that carries the ship's nose to where it is now, and about its nose for the part that is a
//    twist); the share is the one that closes all but a sixty-fourth of any gap in the lag (and at
//    least one fine unit, or one unit of angle, a tick, so that it closes it all in the end). It
//    never overshoots (a step is never more than what is left) and has no oscillation. A lag of 0
//    is the ship itself. The ship leaves the middle of the picture while it is turning and comes
//    back as the lag runs out. The camera aims at `look_at`, in the lagged frame.
//    The place is aimed at the ship led on by what the filter would trail behind it at the ship's
//    speed (its speed as it moved between the steps, itself followed late by the place's lag, and
//    at once where the ship slows by more than a quarter): at a steady speed the filter trails by
//    nothing, so the camera keeps `at` from the ship however fast it goes (a plain filter would
//    trail it by the speed times a quarter of the lag, and the ship would drift away as it sped up
//    and come back as it slowed). The lag is then how late the camera is to follow a change: when
//    the ship speeds up the camera falls behind it by at most about a tenth of the change in
//    speed times the lag, and comes back as the lag runs out; when it slows the camera is with
//    it. A move of more than 65536 fine units (256 units) in a tick is a ship set down elsewhere
//    and no speed: the gap is closed as the filter always closed it.
//    The attitude is led in the same way: the ship's turn between the steps, in its own axes, is
//    a rate (taken a quarter of the way a tick, so that a mouse's turns that the fight applies
//    once a frame, 4 or 5 ticks apart, are a steady rate), followed late by the turn's lag; the
//    lagged attitude is aimed at the ship's turned on by that rate times the ticks of the lag, so
//    a steady turn leaves the camera at the angle the view says, and the lag is how late it is
//    to follow a change of the rate. When the rate falls by more than a quarter (against the
//    fastest of the last five ticks') the lead is cut to it; the turn of a stop is told from the
//    gap between two turns after five ticks, in which the camera goes on by about three ticks'
//    turn (at the default lag). A turn of more than a sixteenth of a turn in a tick is an
//    attitude the ship was put in, and is a gap to close.
//  * `flyby`: when the view is chosen (and again when the ship is more than `replace_beyond` units
//    from the camera) the camera is put `ahead`, `side` and `up` units from the ship along the
//    ship's axes as they are then, and left still in the world; it turns to keep the ship (the
//    point `look_at` in the ship's axes) in the middle while the ship passes. `at` is not used.
//
// ## The framing, the walls, the shake
//
// After the motion: with `frame: ship_and_target` and a target given, the camera aims along the
// middle of the directions to the ship and to the target, and is drawn back along the line from
// the middle between them (away from it) in steps of a quarter until the angle between the two
// directions is at most four fifths of the field of view, so both are within half the field of view
// of the line of sight (`look_at` is not used while there is a target; with none, the camera aims
// at `look_at` as a `ship` view does). The field of view is the one across the picture (the
// view's `fov`); a picture wider than it is tall has a smaller one up and down, so a ship or a
// target that is nearly straight above or below the other, and as far from the line of sight as
// they are allowed, can lie just outside the picture's top or bottom edge. It is not made
// smaller for that.
//
// With `avoid_hulls` the camera is then taken out of every hull given: it is moved along the line
// to the ship until it is outside the boxes (or spheres) of every body but the pilot's own ship,
// and then, if it is still in any, along the line from the ship outwards (or behind the ship, for
// a camera at its centre) until it is outside all of them, and failing that out beyond the bounds
// of them all. Each move is held within the world, and if the world's edge leaves the camera in a
// hull, it is moved the other way along the same line. Outside means at least `hull_clearance`
// fine units from every box. It ends outside every hull given, wherever the ship is in the
// world, with one exception: a hull so large that the whole line through the camera (both ways)
// is inside it within the world (a sphere of the largest radius, 2^31 fine units, and the ship
// near the middle of the world) cannot be left, and the camera is then held within the world, in
// it, at the last place tried.
//
// The shake is a wobble of the attitude by a fixed table (nothing random, nothing of the fight's
// own generator): its size is the view's `shake` per cent of `snapshot.blow` (0 to 256, the hit
// shake the combat screen shows at that tick), and its phase is the tick.
//
// Everything is held within the world (about 1.5 * 2^30 fine units from the origin), and no number
// of any size the world holds overflows.

#include "games/common/combat/wide/wide_world.h"
#include "games/common/screens/cinematic_layout.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>

namespace starspeed::games::screens {

/// How far outside the boxes of a body the camera is kept by `avoid_hulls`: 4 units.
inline constexpr std::int32_t hull_clearance = 4 * 256;

/// A body the camera keeps out of: where it is and how it faces, and its boxes (as
/// `wide_world::shape_of_body` gives them); a body with no boxes is the sphere of `radius`.
struct camera_hull {
    combat::wide::vec at;
    combat::wide::mat facing = combat::wide::identity();
    /// The collision shape, or none: a null shape or one without boxes is the sphere `radius`.
    const combat::wide::shape* shape = nullptr;
    std::int32_t radius = 0; ///< whole units
    /// The pilot's own ship: it is the end of the line the camera is moved along (the camera is
    /// moved out of it only by the second move).
    bool own = false;
};

/// The focal length (the picture plane's distance, as `flight::project_point` takes it) of a view
/// `across` pixels wide that shows `fov` whole degrees across, in whole numbers: `across /
/// tan(fov / 2)`, held to 64 up to 8192. The 90 degrees of a view as wide as the focal length is
/// `across`.
int cinematic_focal(int fov, int across);

/// What the camera reads of the fight at one tick.
struct camera_snapshot {
    int tick = 0;   ///< the fight's tick this is for
    int viewer = 0; ///< the body the view is of (the free eye's `viewer`)
    /// The pilot's ship (or craft): its place (fine units) and attitude.
    combat::wide::vec at;
    combat::wide::mat facing = combat::wide::identity();
    /// The target's place, for `frame: ship_and_target`.
    std::optional<combat::wide::vec> target;
    /// The bodies `avoid_hulls` keeps the camera out of (the pilot's own included, marked `own`).
    std::span<const camera_hull> hulls;
    /// The hit shake at this tick, 0 (none) to 256 (the strongest blow).
    int blow = 0;
};

class cinematic_camera {
public:
    /// The game's tick rate when none is given.
    static constexpr int default_ticks_per_second = 70;

    /// Starts the view `view` at the fight's tick `tick0`, forgetting any earlier one. The eye is
    /// not there until the first `step`. `ticks_per_second` (at least 1) turns the view's seconds
    /// and hundredths of a second into ticks.
    void reset(const cinematic_view& view, int tick0,
               int ticks_per_second = default_ticks_per_second);

    /// Works out the eye for `now.tick`. Call it once a tick.
    void step(const camera_snapshot& now);

    /// Whether `step` has been called since `reset`.
    bool ready() const { return ready_; }
    /// The free eye at the last step (place in fine units and a full attitude).
    const combat::wide::free_eye& eye() const { return eye_; }
    /// The view's field of view, whole degrees across the picture (kept as data).
    int fov() const { return view_.fov; }
    const cinematic_view& view() const { return view_; }

private:
    /// A frame the camera's place is measured in: the ship's, or the chase's lagged copy of it.
    struct frame {
        combat::wide::vec64 origin;
        combat::wide::mat att = combat::wide::identity();
    };

    void start(const camera_snapshot& now);
    void ease(const camera_snapshot& now);
    void follow_turn(const combat::wide::vec64& rate, std::uint64_t share);

    cinematic_view view_;
    int tick0_ = 0, rate_ = default_ticks_per_second;
    bool ready_ = false;
    int last_tick_ = 0;
    combat::wide::free_eye eye_;
    // The chase's lagged ship, where the ship was at the last step, and the speed (Q16 fine units a
    // tick) the lagged place is led by, once there is one.
    combat::wide::vec64 lag_at_;
    combat::wide::mat lag_att_ = combat::wide::identity();
    combat::wide::vec64 prev_at_, speed_;
    bool speed_known_ = false;
    // The attitude at the last step, the ship's turn rate in its own axes (Q8 angle units a
    // tick), the rate the lagged attitude is led by, and the last few rates (see `follow_turn`).
    combat::wide::mat prev_att_ = combat::wide::identity();
    combat::wide::vec64 turn_, turn_lead_;
    std::array<combat::wide::vec64, 5> turn_ring_{};
    std::size_t turn_at_ = 0;
    bool turn_known_ = false;
    // The flyby's place in the world.
    bool placed_ = false;
    combat::wide::vec64 fly_at_;
};

} // namespace starspeed::games::screens
