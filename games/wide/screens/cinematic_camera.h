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
//    speed (its speed as it moved between the steps, itself followed late by the place's lag): at
//    a steady speed the filter trails by nothing, so the camera keeps `at` from the ship however
//    fast it goes (a plain filter would trail it by the speed times a quarter of the lag, and the
//    ship would drift away as it sped up and come back as it slowed). The lag is then how late
//    the camera is to follow a change: when the ship speeds up the camera falls behind it by at
//    most about a tenth of the change in speed times the lag, and comes back as the lag runs out.
//    The lead is cut to the ship's speed at once where the ship slows by more than a fifth, or
//    its course bends by more than 60 degrees, so a stop or a turn back leaves the camera with the
//    ship and not running on past it. A ship that brakes evenly is slowed less than a fifth at a
//    time and is run ahead of by about the braking times the square of the filter's time constant
//    (a quarter of the lag), 3 units for a ship of 8 units a tick that stops in two seconds at
//    the default lag; a course that curves at a steady rate is kept to within about the speed times
//    the turn in radians a tick times the same square, twice. A change of more than 16 units a
//    tick from one tick's speed to the next is a jump (a push, a place that could not be blended),
//    no speed to follow: it cuts the lead only where it falls far below it or bends back. A move of
//    more than 65536 fine units (256 units) in a tick is a ship set down elsewhere and no speed:
//    the lead is dropped and the gap is closed as the filter always closed it. The attitude is led
//    in the same way: the ship's turn between the steps, in its own axes, is a rate, and the lagged
//    attitude is aimed at the ship's turned on by that rate times the ticks of the lag, so a steady
//    turn leaves the camera at the angle the view says. The lead follows the rate quickly (a
//    quarter of the turn's lag) and is cut to it at once where the rate falls by more than a fifth,
//    so the camera is within a tick's turn of where the ship has turned to when a turn starts and
//    does not go past its heading when it stops. The camera is given the ship as it is drawn, which
//    turns a little at every tick (the combat screen draws it between the fight's frames): input
//    that came once in a frame's ticks and stood between would be a rate of 5 or 0 and the lead
//    would lurch. A turn of more than a sixteenth of a turn in a tick is an attitude the ship was
//    put in: the lead is dropped and the gap is closed. When `camera_snapshot::resumed` says that
//    time went by with the ship not drawn moving (a page or the pause), the move or turn of that
//    step is no speed: the camera is moved on by it, however far, so it keeps its place from the
//    ship, the leads are dropped, and they are taken from the first tick in which the ship moves
//    (not from the ticks it stands, which would cut them to nothing and rebuild them over a lag).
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
// With `avoid_hulls` the camera is then taken out of every hull given. It is put along the line
// from the ship to where the view would have it, just short (2 units, and the clearance) of where
// that line first comes into the boxes (or sphere) of a body other than the pilot's own ship, so
// that nothing is between it and the ship. Where that place is nearer the ship's own hull than
// the ship's size (`shape::bound`), it is taken a share of the way towards the nearest free place
// about the ship (below): none of it at the ship's size from the hull and all of it at the hull,
// times the share of the ship's size (or of the room between the ship's hull and the view's
// place, if that is less) by which it was taken in, so that it is the view's own place where that
// is only just in the other hull; where the straight way to the free place grazes a hull, the
// place on it is moved towards the ship out of that hull, and failing that it is the free place.
// So a ship that comes up against a wall with the camera between them (the bow's camera of a ship
// flying into a hull), or rocks against one, takes the camera aside smoothly. Where the line meets
// the other hull within the ship's own (the ship is against it), it is the free place. Where the
// camera is in the ship's own hull only, it is taken along the line from the ship outwards (or
// behind the ship, for a camera at its centre) until it is outside, where that takes no more than
// twice the ship's size and goes through no other hull, and otherwise it is the free place. Where
// the ship is itself in another hull, the camera is first moved along the line to the ship until
// it is out of the hulls but the pilot's own, as near to where the view would have it as that
// allows, and if it is still in one, it is the free place.
//
// The nearest free place about the ship: out from the ship along each of the 26 ways of its own
// axes (straight, and between them, turned with the ship however it is turned) and the way to where
// the view would have it (not that way where the camera is being taken towards the free place from
// that line), just clear of every box of the ship's own hull and then on, up to 2 units short of
// the next hull, as far from the ship as the view has it; of the places so found from which nothing
// is between the camera and the ship, the one nearest to where the view would have it (only failing
// every such way, one that a march out of the hulls within that distance and twice the ship's size
// reaches, which can be beyond a thin wall). Only the hulls whose bounding spheres come within that
// reach of the ship are searched, but every place found is checked against every hull given. The
// camera keeps the way it took at the step before while it still gets out and is of the same kind
// and no more than the ship's size further from the view's place than the nearest, or while the
// nearest is only a crack (clear for less than a quarter of the ship's size beyond the ship): so a
// ship that rocks against a wall does not make it go to and fro between two ways. That way is all
// the camera keeps from step to step of the hulls (`reset` and the first step forget it); it is its
// own and no part of the fight. Where the way does change, the camera is at the new place at once:
// a cut.
//
// So near a station a ship docked or skimming its hull is seen from beside it at about the view's
// distance, and the camera is not sent through the station to its far side, unless no way about the
// ship gets out within that reach: failing all of the above, the camera is marched out along the
// line from the ship outwards with no limit, through whatever is in the way, and failing that out
// beyond the bounds of them all. Each move is held within the world, and if the world's edge leaves
// the camera in a hull, it is moved the other way along the same line. Outside means at least
// `hull_clearance` fine units from every box. It ends outside every hull given, wherever the ship
// is in the world, with one exception: a hull so large that the whole line through the camera (both
// ways) is inside it within the world (a sphere of the largest radius, 2^31 fine units, and the
// ship near the middle of the world) cannot be left, and the camera is then held within the world,
// in it, at the last place tried. A view's place that is out of every hull but behind a part of one
// thinner than its distance stays there: the camera is kept out of hulls, not from behind them. But
// a camera that was held short of a hull at the step before is held short of it still when the
// view's place comes out on the far side (the bow's camera of a ship that flies at a thin wall),
// and until nothing is between the view's place and the ship: it does not go through the wall. It
// then goes back to the view's place at 2,240 units a second, and not in one step, unless a hull is
// on that way or the view was put elsewhere meanwhile. And one only just inside a hull on its far
// side from the ship (16 units or less, along the line from the ship) is put just out of that side,
// as a place a little further out would be, so that a ship rocking beside a thin wall does not make
// the camera go to and fro between the wall's far side and the ship.
//
// The hulls are the bodies' as the fight keeps ships out of them: a ship's or craft's model boxes,
// and a body of scenery's own hull boxes (`wide_world::scenery_hull`, a station's or the ark's) or,
// with none, the sphere of its radius (never the boxes `shape_of_body` gives for a body of
// scenery, which are a ship's list's or a cube of its radius: a cube 94,000 units on a side for
// the largest station, which held the camera tens of thousands of units from a ship beside it).
//
// The shake is a wobble of the attitude by a fixed table (nothing random, nothing of the fight's
// own generator): its size is the view's `shake` per cent of `snapshot.blow` (0 to 256, the hit
// shake the combat screen shows at that tick), and its phase is the tick.
//
// Everything is held within the world (about 1.5 * 2^30 fine units from the origin), and no number
// of any size the world holds overflows.

#include "games/common/screens/cinematic_layout.h"
#include "games/wide/combat/wide_world.h"

#include <cstdint>
#include <optional>
#include <span>

namespace starspeed::games::screens {

/// How far outside the boxes of a body the camera is kept by `avoid_hulls`: 4 units.
inline constexpr std::int32_t hull_clearance = 4 * 256;

/// A body the camera keeps out of: where it is and how it faces, and its boxes (a ship's as
/// `wide_world::shape_of_body` gives them, a body of scenery's as `wide_world::scenery_hull`
/// does); a body with no boxes is the sphere of `radius`.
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

/// The first of `hulls` a camera at `at` (fine units) is inside, its boxes (or its sphere) grown
/// by `hull_clearance` as `avoid_hulls` keeps a camera out of them; -1 where it is in none.
int hull_holding(const combat::wide::vec& at, std::span<const camera_hull> hulls);

/// What the camera reads of the fight at one tick.
struct camera_snapshot {
    int tick = 0;   ///< the fight's tick this is for
    int viewer = 0; ///< the body the view is of (the free eye's `viewer`)
    /// The pilot's ship (or craft): its place (fine units) and attitude.
    combat::wide::vec at;
    combat::wide::mat facing = combat::wide::identity();
    /// The target's place, for `frame: ship_and_target`.
    std::optional<combat::wide::vec> target;
    /// A place in the world the camera aims at instead of the view's `look_at` (a 3D scene's
    /// camera that looks at a body); not used while it frames a target.
    std::optional<combat::wide::vec> aim;
    /// The bodies `avoid_hulls` keeps the camera out of (the pilot's own included, marked `own`).
    std::span<const camera_hull> hulls;
    /// The hit shake at this tick, 0 (none) to 256 (the strongest blow).
    int blow = 0;
    /// Time went by since the last step in which the ship was not drawn moving (a page or the pause
    /// was over the cockpit): the move or turn since then is no speed, and the chase takes its
    /// leads afresh from the first tick in which the ship moves.
    bool resumed = false;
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
    /// The free eye at the step before the last (the last's, after the first step).
    const combat::wide::free_eye& eye_before() const { return eye_before_; }
    /// The free eye `part` 65536ths of the way from the step before the last to the last: a
    /// picture drawn that far into the tick after the last step is drawn from there (one tick
    /// late, as the bodies are, so that it is as smooth between the ticks as at them). The place
    /// goes in a straight line and the attitude turns the short way (made a rotation again);
    /// where the camera jumped (more than 256 units in the step) or turned more than a sixteenth of
    /// a turn it is not blended: it is the last eye. 65536 or more is the last eye, 0 the one
    /// before.
    combat::wide::free_eye eye_between(std::int32_t part) const;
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
    void follow_speed(const combat::wide::vec64& speed, std::uint64_t share, bool jumped);
    void follow_turn(const combat::wide::vec64& rate, std::uint64_t share);

    cinematic_view view_;
    int tick0_ = 0, rate_ = default_ticks_per_second;
    bool ready_ = false;
    int last_tick_ = 0;
    combat::wide::free_eye eye_, eye_before_;
    /// A step of the eye of more than this (fine units, on an axis) is a jump: 256 units.
    static constexpr std::int64_t jump_fine = 256 * 256;
    /// Two attitudes whose likeness (the sum of the products of their parts, Q30: 1 + 2 cos of the
    /// angle between them) is below this are more than a sixteenth of a turn apart: 1 + 2
    /// cos(22.5 degrees), in Q30.
    static constexpr std::int64_t turn_likeness_least = 3'057'758'012LL;
    // The chase's lagged ship, where the ship was at the last step, and the speed (Q16 fine units a
    // tick) the lagged place is led by, once there is one.
    combat::wide::vec64 lag_at_;
    combat::wide::mat lag_att_ = combat::wide::identity();
    combat::wide::vec64 prev_at_, speed_;
    // The speed measured at the last tick (Q16), and whether there was one.
    combat::wide::vec64 measured_;
    bool measured_known_ = false;
    // Whether a lead (the speed's, the turn's) is still to be taken from the ship: `fresh`, from
    // the first measure; `covered`, after time that went by under a page or the pause, from the
    // first measure of a ship that moves; `known`, followed as it moves.
    enum class lead_state { fresh, covered, known };
    lead_state speed_state_ = lead_state::fresh, turn_state_ = lead_state::fresh;
    // The attitude at the last step, and the rate (Q8 angle units a tick, in the ship's own
    // axes) the lagged attitude is led by.
    combat::wide::mat prev_att_ = combat::wide::identity();
    combat::wide::vec64 turn_lead_;
    // The flyby's place in the world.
    bool placed_ = false;
    combat::wide::vec64 fly_at_;
    // The way about the ship the camera was put out along at the last step, where the hulls left
    // it no place nearer (see the header's walls; -1: none; -2: just out of a hull's far side).
    // Kept from step to step so that the camera keeps to one way while it still serves; no part of
    // the fight.
    int way_ = -1;
    // Whether the camera was held short of a hull between it and the ship at the last step.
    bool held_ = false;
    // How far from the view's place that left it, in the ship's axes; once it is let go, what is
    // left of it on the camera's way back (0: it is there).
    combat::wide::vec64 short_by_;
};

} // namespace starspeed::games::screens
