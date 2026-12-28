#pragma once

#include "games/common/combat/fight_sim.h"
#include "games/common/combat/fight_world.h"
#include "games/wide/combat/body.h"
#include "games/wide/combat/contact.h"
#include "games/wide/combat/manifold.h"
#include "games/wide/combat/wide_species.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <functional>
#include <map>
#include <optional>
#include <span>
#include <vector>

/// The wide world: the things of a fight in space with places that cannot wrap, an attitude that
/// can point anywhere, velocities that carry on, and bodies that are solid. The rules of the fight
/// (the approach, the demand, salvage, the weapons, what a hit does) are the original games' and
/// are kept as they are; what moves and what touches is new.
///
/// ## What moves
///
/// A frame moves every body by its velocity: its nose times its speed, plus its `drift`. The turn
/// it makes in the frame (what it was asked to turn, what the flown craft's controls give, its
/// bank, its spin) is made at the same time. The frame is cut into `n` equal parts (as many as the
/// fastest closing pair of near bodies needs, at most `substeps_most`) and after each part every
/// pair of bodies that can touch is tested box against box and bumped. A pair that would need more
/// parts than the cap is also tested at places between the ends of the parts (for that pair alone:
/// at most `pair_steps_most` places in a frame) and bumped where it first overlaps. The parts add
/// up to exactly the frame's motion.
///
/// No body passes through another as long as a pair's closing travel in a frame (nose, drift and
/// the arc the far point of a turning shape sweeps, of both) is at most `pair_steps_most` half
/// thinnest sides, which is some 2000 times the thinnest side (about 50,000 units a frame for a
/// box 25 units thin). Past that a pair can still pass through. What a bump does to a
/// third body mid-frame (it changes a drift, and so the rest of the frame's travel) is tested
/// where the parts are, but the number of parts is worked out once from the frame's start.
///
/// A body that turns follows a path of straight steps (one nose direction a part) so the path of a
/// turning body depends a little on how many parts the frame has: the ends of the frame (the
/// attitude, the total of what it moved by speed along a fixed nose) do not. A body that turns
/// as it travels at high speed arrives in the same attitude but not exactly at the same place when
/// another body nearby makes the frame be cut finer.
///
/// ## Inertia
///
/// A body's velocity is its nose times its speed plus its `drift`. A bump changes only the drift
/// (and the spin), so a body that is struck keeps going the way it was thrown until something
/// stops it:
///
///  - while a body thrusts (its speed is not 0, or it is asked for one) its drift is cancelled by
///    `thrust_cancel` fine units a frame, straight toward 0, so that its velocity comes round to
///    its nose times its speed (the thrust counters the drift);
///  - while it does not thrust, its drift stays, and shrinks only by `drift_decay` a frame
///    (0 is no decay at all: a struck ship that is left alone drifts for ever);
///  - a body that cannot thrust at all (its top speed is 0: a ship meant to hold still, a craft
///    whose engines are gone) shrinks its drift by `unpowered_drift_decay` a frame instead when
///    that is more, so that it is not left drifting away for ever.
///
/// A ship that is rammed and then lets go of the throttle goes on drifting until it thrusts. The
/// pack's numbers are in `fight_world`.
///
/// ## What touches
///
/// Ships, the player's craft and the player's ship are solid (their hit boxes, turned with them).
/// Shots are not: a shot's path of the frame, set against the motion of what it may hit, is tested
/// as a segment (`segment`), so that a fast shot cannot pass through a thin ship. A pair that
/// touches is separated every time, and bumped (an impulse, friction, a spin); it makes a sound
/// once in `bump_rest_frames`, and what it costs is paid once in that time as well, by the first
/// ram that costs anything (a touch at a crawl costs nothing and does not use the window up, so a
/// hard ram a moment later still costs and is heard).
///
/// ## The order of a frame
///
///  1. `approach_step`, `advance_beat` (as the original's frame begins);
///  2. `move_all`: the plan of every body, the parts of the frame, the bumps after each part, the
///     drift and spin dying away, the parts of ships following;
///  3. `think_all`: shots against what they may hit, the ships' own thinking (`enemy_ai`), the
///     pods, explosions counting down, speeds chasing what they are asked for;
///  4. `end_frame`.
///
/// `step` runs all of them in that order.
namespace starspeed::games::combat::wide {

/// How `from` sees `to`: whole units (exact, nothing wraps), the turns to make in 16-bit angle
/// units about the body's own axes (right positive and up positive), and the gap between their
/// surfaces.
struct wide_aim {
    std::int32_t dx = 0, dy = 0, dz = 0, yaw_error = 0, pitch_error = 0, gap = 0;
    std::int64_t distance = 0; ///< fine units between the two centres
};

/// A docking place on a body of scenery. The ship has docked when, for `hold` frames in a row, its
/// middle is within `tolerance` units of the mark, its nose and up are within `lined` (16-bit
/// angle units) of the mark's, and its speed (the nose's and the drift together) is at most
/// `speed` (the fight's speed units). Then `event::kind::docked` is emitted once (its value the
/// body's index, its `port` the port's number on the body); it is emitted again only after the
/// ship has been farther than twice `tolerance` from the mark. Without `clamp` nothing else
/// happens: the ship is not held, moved or removed. With it the ship is held (below). Within
/// `approach` units of the mark the player's ship is not kept out of the body's hull boxes (the
/// final approach goes through the cradle). The mark and its orientation are in the body's own
/// frame, so they turn with the body.
///
/// With `clamp` the speed is measured against the mark's own motion (a mark on a turning body
/// moves), and on docking the ship is held: over `settle` frames it is drawn to the mark and its
/// attitude, and it is placed there every frame after. While it is held it has no speed, drift or
/// spin; its throttle, steering and thrusters do nothing, and gravity, recoil and rams do not move
/// it (rams and shots still do their damage). `release_clamp` lets it go: it is pushed along `out`
/// at `release_speed` for `release_frames` frames, `undocked` is emitted, and the port cannot take
/// the ship again until it has been farther than twice `tolerance` from the mark.
struct dock_spec {
    std::array<std::int32_t, 3> at{};   ///< the mark, whole units, within +-2^20
    std::array<std::int16_t, 3> turn{}; ///< yaw, pitch, roll of the ship at the mark (16-bit)
    std::int32_t tolerance = 20;        ///< units, 1 to 2^16
    std::int32_t approach = 80;         ///< units, `tolerance` to 2^16
    std::int32_t speed = 2;             ///< speed units, 0 to 255
    std::int32_t lined = 2048;          ///< 16-bit angle units, 0 to 32767 (a half turn)
    std::int32_t hold = 15;             ///< frames, 1 to 65535
    /// How near the mark the reading for the pilot begins (`read_port`), units; 0: `approach`.
    /// Only the screen reads it.
    std::int32_t guide = 0;
    bool clamp = false;               ///< the ship is held on docking
    std::int32_t settle = 15;         ///< frames the clamp draws the ship in, 0 to 600
    std::int32_t release_speed = 13;  ///< speed units, 0 to 255
    std::int32_t release_frames = 30; ///< frames the push lasts, 0 to 600
    /// The way a released ship is pushed, in the body's frame (any length); all zero: from the
    /// body's middle through the mark.
    std::array<std::int32_t, 3> out{};
};

/// A body of scenery as `add_scenery` takes it: a world, a sun, a ring, placed in the fight's
/// space.
struct scenery_spec {
    /// The most boxes a body of scenery may have (a ship's model has 64, which its lost parts are
    /// counted by).
    static constexpr std::size_t most_hull_boxes = 128;
    vec at;                  ///< where its middle is (fine units)
    std::int32_t radius = 0; ///< its size, and the keep-out sphere's if it is solid (whole units)
    std::uint16_t model = 0; ///< which mesh is drawn for it (the screen's own numbering)
    mat facing = identity(); ///< its attitude: the model's right, nose and up in the world
    angle turn = 0;          ///< its turn about its own up in a frame (2^32 to the turn)
    bool solid = true;       ///< ships and craft are kept out of its sphere
    /// What it weighs for the pull of gravity (`gravity_constant`), mass units; 0: it pulls
    /// nothing. Scenery is never pulled.
    std::int32_t mass = 0;
    /// The body's own hit boxes, in its own frame (the model's right, nose and up; whole units, as
    /// `hit_box` has them, each box may be turned). Given: a solid body keeps ships, craft and the
    /// player's ship out of these boxes (the hull's true shape, concave and with gaps) and not out
    /// of the sphere of its radius. Empty: the sphere, as before. At most
    /// `most_hull_boxes` boxes.
    std::vector<hit_box> hull;
    /// Each number of the boxes (corner and size) is this many units (1 to 64): a body larger than
    /// 16-bit boxes reach, such as a station, holds its boxes in units of 16. 1: as before. No box
    /// may reach beyond 262,144 units from the body's middle, or the body is refused.
    std::int32_t hull_unit = 1;
    /// Places on the body where the player's ship can dock, at most eight: see `dock_spec`. They
    /// do not need boxes. Each is met and left by itself.
    std::vector<dock_spec> ports;
    /// With ports and hull boxes: the speed into the hull (speed units) at which the player's ship
    /// is struck and hurt, anywhere on the hull and inside `approach` too (below it `approach`
    /// lets the ship through as ever). 0: the hull never hurts.
    std::int32_t bump_speed = 0;
    /// The strength of that damage against the energy rule of a ram, a percent (0 to 1000).
    std::int32_t bump_percent = 100;
};

/// A body of the sky as `add_sky` takes it: a world or a sun at its true size and distance, outside
/// the fight's integer space. Places and sizes are in whole units (up to 2^40), from the place the
/// fight's own space starts at.
struct sky_spec {
    std::array<std::int64_t, 3> at{}; ///< where its middle is (units, each part at most 2^40)
    std::int64_t radius = 0;          ///< its size (units, 1 to 2^40)
    /// What it weighs for the pull of gravity: `mass` (0 to 2^48) times 2^`mass_shift` (0 to 24)
    /// mass units. 0: it pulls nothing.
    std::uint64_t mass = 0;
    int mass_shift = 0;
    std::uint16_t model = 0; ///< which mesh is drawn for it (the screen's own numbering)
    mat facing = identity(); ///< its attitude, as a body of scenery has it
    angle turn = 0;          ///< its turn about its own up in a frame (2^32 to the turn)
};

/// How an eye sees a body of the sky: the offset to its middle in fine units (256 to a unit) and
/// its length (the distance, rounded down).
struct sky_sight {
    vec64 offset;
    std::int64_t length = 0;
};

/// A window the player looks out of, instead of the eye: the eye's place from the ship's centre
/// along the ship's own axes (whole units, as `eye_offset`), and the way it looks relative to the
/// ship's nose, a yaw to the right and a pitch up (65536 to a turn). It changes what is drawn and
/// nothing of the fight: the sights, the guns and the readings keep the ship's own eye. `viewer`
/// is the body whose view looks out of it (0, the player's ship, in a fight; any body's view may
/// have one, from that body's centre and turned with it), and no other view is moved by it.
struct view_window {
    std::array<std::int32_t, 3> offset{};
    std::uint16_t yaw = 0, pitch = 0;
    int viewer = 0;
    friend bool operator==(const view_window&, const view_window&) = default;
};

/// A place of the view's own, outside any ship: where the eye of the body `viewer` is for what is
/// drawn, and the way it looks (a full attitude, roll included, as a body's `facing`). While it is
/// set the view of `viewer` (`wide_world::view_eye_at`, `view_facing` and everything drawn from
/// them) is from here and not from the ship's eye or a window, and the view draws the viewer's own
/// body like any other ship, read-only. It is a presentation's choice and no part of the fight:
/// nothing reads it but the drawing, the hash does not, and the sights, the guns and the readings
/// keep the ship's own eye. `wide_world::aimed_eye` and `eye_beside` make one.
struct free_eye {
    /// The body whose view it is: 0 for the player's ship, a craft's number while it is flown. The
    /// turret's view (the ship's body seen from the turret) is the view 1: an eye for it has
    /// `viewer` 1 (set after `eye_beside(0, ...)` made it), and an eye of viewer 0 is not used
    /// while the turret is flown.
    int viewer = 0;
    /// The eye's place, in fine units (256 to a unit), as a body's `at`.
    vec at;
    /// The attitude, as a body's `facing`: right, ahead and up in the world.
    mat facing = identity();
    friend bool operator==(const free_eye&, const free_eye&) = default;
};

/// A frame's turn asked for the flown craft (16-bit units, about its own axes: yaw to the right
/// positive, pitch up positive, roll down to the right positive).
struct turn_asked {
    std::int32_t yaw = 0, pitch = 0, roll = 0;
};

class wide_world {
public:
    wide_world(environment env, fight_world numbers);

    environment& env() { return env_; }
    const environment& env() const { return env_; }
    const fight_world& numbers() const { return numbers_; }

    // ---- the table -------------------------------------------------------------------------

    /// The places in the table.
    int capacity() const { return static_cast<int>(bodies.size()); }
    std::vector<body> bodies;
    int count = 0;

    /// The body at `index`, a ship's part say. Beyond the table, where a ship stands too near its
    /// end for the part to be there, a free body that belongs to nothing: what is written to it is
    /// lost.
    body& beside(int index);

    /// A free body, cleared; -1 when the table is full (nothing is overwritten and no slot is
    /// handed out twice).
    int allocate();
    /// Removes a body (and the parts riding on it); updates the score for an enemy ship.
    void remove(int index);
    /// Is any body still on the given side?
    bool side_alive(int owner) const;
    /// A destroyed body is replaced by an explosion at its place.
    void explode(int victim);
    /// A body's velocity in fine units a frame (its nose times its speed, plus its drift).
    vec velocity_of(const body& o) const;
    /// The same of the body at `index` in speed units, as `x`, `y`, `z` of the world.
    std::array<std::int32_t, 3> velocity_in_speed_units(int index) const;
    /// How the body at `index` is moving, in speed units to the nearest: the size of its whole
    /// velocity, and the part of it along its nose (less than 0 going backward). For what shows
    /// the motion; the fight itself does not read it.
    struct nose_motion {
        std::int32_t speed = 0, ahead = 0;
    };
    nose_motion motion_by_nose(int index) const;
    /// Whether a body's drift is exempt from the end-of-frame decays (an inheriting shot, a blast
    /// that keeps its victim's velocity).
    bool keeps_drift(const body& o) const;
    /// The model to draw for an explosion's next frame (6 plus the frame counter); advances it.
    std::uint16_t next_explosion_model(int index);
    /// The model `next_explosion_model` will give, without advancing anything.
    std::uint16_t explosion_model_next(int index) const;

    /// Sets the attitude of the body at `index` from the flat world's three 16-bit angles.
    void face(int index, std::uint16_t heading, std::uint16_t pitch, std::uint16_t roll);
    /// Puts the body at the origin, level and still (its speed, drift and spin 0).
    void to_origin(int index);

    // ---- scenery ---------------------------------------------------------------------------

    /// Puts a body of scenery in the table (at the end of what is there, after the ships): a
    /// category 8 body with no hit points, which is never a target, a radar contact, a thing the
    /// ships' thinking sees, struck by a shot or removed (not even when the fight ends). A solid
    /// one keeps ships, craft and the player's ship out of its sphere: a body that is inside it, or
    /// goes in, is put on its surface along the line from the middle, and what drift it had toward
    /// the middle is taken off (it slides, and is never stopped dead or caught). The body's own
    /// nose speed is not touched. Returns its index, or -1 when the pack allows no scenery
    /// (`scenery_bodies`) or no more, the radius is not 1 to 8388607 or the table is full.
    int add_scenery(const scenery_spec& spec);
    /// Takes every body of scenery out of the table again (a set that could not be placed whole is
    /// not placed at all).
    void clear_scenery();
    /// Turns every body of scenery and of the sky about its own up by its turn, as a step of the
    /// fight does once a frame (a world that is never stepped, a 3D scene's, turns them so).
    void turn_scenery();
    /// How many bodies of scenery the fight holds.
    int scenery_count() const { return scenery_; }
    /// Whether the ship is docked at any port of the body of scenery `index` now (it has met the
    /// terms of its `dock_spec` and has not left since).
    bool is_docked(int index) const;
    /// The same for the body's port number `port` (from 0).
    bool is_docked(int index, int port) const;
    /// Where the port number `port` of the body of scenery `index` is now, and the attitude it
    /// asks of the ship (none where the body has no such port).
    struct dock_place {
        vec64 at;
        mat facing;
    };
    std::optional<dock_place> dock_place_of(int index, int port = 0) const;
    /// How the port's mark will move in the next frame as its body turns (fine units a frame,
    /// world axes); nothing for a body that does not turn or a port that is not there.
    vec mark_velocity(int index, int port = 0) const;
    /// A port: the body of scenery and the port's number on it.
    struct port_ref {
        int body = 0, port = 0;
        friend bool operator==(const port_ref&, const port_ref&) = default;
    };
    /// The player's ship measured against a port: what the pilot is shown, and what the port
    /// itself judges.
    struct port_reading {
        port_ref port;
        /// Where the mark is from the ship, along the ship's own axes (right, ahead, up), fine
        /// units.
        std::array<std::int64_t, 3> off{};
        std::int64_t distance = 0; ///< fine units from the ship's middle to the mark
        /// The cosine (Q30) of the angle off: the worse of the nose's and the up's.
        std::int32_t cosine = 0;
        std::int64_t speed = 0;   ///< fine units a frame, against what the port measures from
        std::int64_t closing = 0; ///< how much of it goes toward the mark (negative: away)
        bool in_position = false, lined_up = false, slow_enough = false;
    };
    /// The nearest port, within its `guide`, that could take the ship: none for a port the ship
    /// has docked at or been let go by, none while a clamp holds it. Changes nothing.
    std::optional<port_reading> read_port() const;
    /// How far the middle of the player's ship is from a port's mark, and how near the port begins
    /// to guide the pilot (`guide`, else `approach`), both in fine units; none where the body has
    /// no such port. Changes nothing.
    struct port_range {
        std::int64_t distance = 0, guide = 0;
    };
    std::optional<port_range> port_range_of(int index, int port) const;
    /// Every docking port of the bodies of scenery, in the bodies' order.
    std::vector<port_ref> docking_ports() const;
    std::optional<port_ref> clamped_to() const;
    /// Lets the held ship go, at once, and begins the push away. False when no port holds it.
    /// `undocked` is told in the next frame.
    bool release_clamp();
    /// Puts the player's ship at the port of the body of scenery `index`, held, as if it had
    /// docked there before: nothing is told of it. False where the port is not there or has no
    /// clamp.
    bool dock_at(int index, int port);
    /// Whether the push away from a port is still on: the ship's engines and thrusters are not
    /// heard until it is over (it may be turned).
    bool being_released() const { return release_left_ > 0; }
    /// The hull boxes of the body of scenery `index` as the fight keeps ships out of them (its
    /// `scenery_spec::hull`, at its `hull_unit`), or none: a solid body of scenery without them is
    /// the sphere of its radius. (Not `shape_of_body`, which is the boxes of a ship's model.)
    const shape* scenery_hull(int index) const;

    // ---- sky -------------------------------------------------------------------------------

    /// Puts a body of the sky in the sky (not in the table: it has no index there). It is not
    /// solid, never a target, a radar contact or a thing the ships' thinking sees, and is seen by
    /// the screen by its direction and angular size from the eye (`sky_from_eye`). With
    /// `gravity_constant` it pulls ships, craft and shots as a body of scenery of the same mass
    /// does, from where it truly is. Returns its number, or -1 when the pack allows no sky
    /// (`sky_bodies`) or no more, a size or place is out of its range or the mass is.
    int add_sky(const sky_spec& spec);
    /// Takes every body of the sky out again.
    void clear_sky();
    int sky_count() const { return static_cast<int>(sky_.size()); }
    const sky_spec& sky_body(int index) const { return sky_[static_cast<std::size_t>(index)]; }
    /// How the eye of `eye` (see `eye_at`) sees body `index` of the sky.
    sky_sight sky_from_eye(int eye, int index) const;
    /// As `sky_from_eye`, from where the view is (the free eye's place, or the window's place for
    /// the ship's, if it has a window).
    sky_sight sky_from_view(int eye, int index) const;
    /// How a body of the sky is seen from the place `at`.
    sky_sight sky_seen_from(const vec& at, int index) const;

    // ---- looking ---------------------------------------------------------------------------

    /// How `from` sees `to`: the offsets in whole units, the turns to make about `from`'s own
    /// axes and the gap between the surfaces. Exact (the difference of two places, a square root
    /// by `isqrt64`, an arctangent by `atan2_turn`).
    wide_aim aim_at(int from, int to) const;
    /// As `aim_at`, but from where the eye of `from` is (see `eye_offset`).
    wide_aim aim_from_eye(int from, int to) const;
    /// How the body at `from` sees a place (fine units): `gap` is the distance to the place less
    /// the body's own size.
    wide_aim aim_at_place(int from, const vec& place) const;
    /// Where the eye of `index` is (fine units): the ship's place moved by `eye_offset` along its
    /// own axes for the player's ship, the body's place for anything else.
    vec eye_at(int index) const;
    /// Where the view of `index` is from (fine units): `eye_at`, but the free eye's place for the
    /// body it is the view of, and the window's place for the player's ship while it looks out of
    /// one.
    vec view_eye_at(int index) const;
    /// The attitude the view of `index` has: the body's, but the free eye's for the body it is the
    /// view of, and the player's ship turned by the window it looks out of.
    mat view_facing(int index) const;
    /// The window the view of a body (`view_window::viewer`, the ship's in a fight) looks out of,
    /// if any. A presentation's choice, no part of the fight: the hash does not read it.
    std::optional<view_window> window;
    /// The place the view of a body looks from, outside every ship, if the presentation has put it
    /// somewhere (it replaces `window` for the viewer it names). No part of the fight: the hash
    /// does not read it, and the same fight with it set or not comes out the same.
    std::optional<free_eye> camera;
    /// What the view from the free eye shows of the viewer's own flash, read as a body's `flash`
    /// is (above 0: struck on the hull, drawn all bright; below 0: its shield drawn as boxes) and
    /// counted down by the drawing in place of the body's own, which the drawing never changes.
    /// Nothing counts a ship's own `flash` down from its own eye, so it holds the last blow for
    /// good and cannot be shown as it is: whoever shows the blows sets this when one lands.
    std::int8_t camera_flash = 0;
    /// Whether the view of `index` is from the free eye (`camera`).
    bool view_is_free(int index) const { return camera && camera->viewer == index; }
    /// Whether the view of `index` is from anywhere but the body's own eye: the free eye, or the
    /// window the ship looks out of.
    bool view_is_moved(int index) const {
        return view_is_free(index) || (window && window->viewer == index);
    }
    /// A free eye at `at` (fine units) for the body `viewer`, looking at the place `look_at` (fine
    /// units), with the roll `roll` about the line of sight (a positive roll lowers the right
    /// side, as a body's). Whole numbers only. A `look_at` that is `at` itself looks along +y.
    static free_eye aimed_eye(int viewer, const vec& at, const vec& look_at, angle roll = 0);
    /// A free eye for the body `viewer` placed from it: `offset` whole units from its centre along
    /// its own axes (right, ahead, up), looking at the place `look_at`, also whole units from its
    /// centre along its own axes, with the roll `roll` about the line of sight. It is made from the
    /// body as it is now and does not follow it (make it again each frame to keep it). None for a
    /// `viewer` outside the body table (an empty slot inside it still gets an eye).
    std::optional<free_eye> eye_beside(int viewer, const std::array<std::int32_t, 3>& offset,
                                       const std::array<std::int32_t, 3>& look_at,
                                       angle roll = 0) const;
    /// The offset from `from` to `to` in whole units (exact; each component floored).
    std::array<std::int32_t, 3> offset(int from, int to) const;
    /// The units a body moved in the last frame, per axis (the dust uses it): the whole units of
    /// where it is less the whole units of where it was, so that the frames' numbers add up to the
    /// whole units it has travelled (a drift of a tenth of a unit a frame gives a unit every ten).
    std::array<std::int32_t, 3> moved(int index) const;
    /// The distance between two bodies' centres in whole units, rounded down.
    std::int32_t distance(int from, int to) const;
    /// How fast two bodies are closing on each other in speed units (positive when nearing).
    std::int32_t closing(int a, int b) const;

    /// What the sights of `eye` (the ship, or a craft the player is flying) are on.
    sighting in_sight(int eye = 0) const;
    /// The thing the target key moves on to from `current`, as `combat::next_target` does.
    int next_target(int current, const fight_traits& traits, int species) const;
    bool target_held(const fight_traits& traits, int species) const;

    /// Where the player's eye is from the ship's centre, along the ship's own axes, whole units.
    std::array<std::int32_t, 3> eye_offset{};

    // ---- moving ----------------------------------------------------------------------------

    /// Asks the body at `index` to turn by this much in the coming frame (the flown craft's
    /// controls; 16-bit units about its own axes). The turn is made in the frame's parts together
    /// with what the body's own `want_yaw` and `want_pitch` ask, and then forgotten.
    void set_turning(int index, const turn_asked& turn);

    /// Everything moves one frame (see the order of a frame above).
    void move_all();
    /// What each body decides and does in a frame.
    void think_all();
    /// The whole frame as the combat screen runs it: the ship's fields come in, the approach, the
    /// beat, every body moves, every ship thinks, the frame ends.
    void step(const frame_input& in, const enemy_species* species);
    /// Writes a fight's start into the world: the player's two bodies, the setup's fields, the
    /// phase and the species' ships (`species` is null for an empty cockpit).
    void begin(const fight_setup& setup, const enemy_species* species);

    // ---- bumps -----------------------------------------------------------------------------

    /// The mass of the body at `index`: the pack's number for the player's ship, its own `mass`
    /// if it has one, else its hull (1 to 65535).
    std::int32_t mass_of(int index) const;
    /// `whole` less the share of the boxes the body at `index` has lost, with `part_mass`.
    std::int32_t share_left(int index, std::int64_t whole) const;
    /// The most the attitude hold changes the spin of the body at `index` about one axis in a
    /// frame (angle units of `body::spin`); 0 when it has none (the pack gives none, it is not a
    /// ship, the player has switched the hold off, or the player's power is gone).
    std::int32_t hold_torque_of(int index) const;
    /// Whether the player's ship (index 0) has its attitude hold on. The ships of the fight
    /// always have theirs.
    bool hold_player = true;
    /// What the player's top speed and the main drive's thrust are as a percent of what its power
    /// makes them (100: the same; more with drive parts above their count). Set by the cockpit,
    /// which gives the body its top speed with the percent already in it. The attitude hold and
    /// the maneuvering thrusters go by the power alone.
    std::int32_t player_drive_percent = 100;
    /// Gives the player's ship the percent of the pack's `player_turn_rate` it turns at.
    void set_player_turn_percent(std::int32_t percent);
    /// Whether the player's ship has its flight assist on (with `thrust_accel` in the pack's
    /// numbers: the throttle is a speed along the nose and the engines push the velocity toward it;
    /// off, the throttle is the thrust setting and the ship coasts). The cockpit sets it each frame
    /// from the player's key; the other ships never use it.
    bool assist_player = true;
    /// The throttle the cockpit has set for the player's ship (speed units: 0 to its top speed),
    /// or -1 when its engines are not being worked (another craft is flown). Set each frame; it
    /// is an input, not part of the fight's state.
    std::int32_t player_throttle = -1;
    /// What the maneuvering thrusters are asked for this frame: -1, 0 or 1 for each of sway (right
    /// is 1), heave (up is 1), roll (the way a positive roll of the steering turns) and surge
    /// (forward along the nose is 1; last, so a list of three orders is still valid). Read when
    /// the pack gives thrusters and the player's engines are worked (`player_throttle` 0 or more);
    /// an input, not part of the fight's state.
    struct thruster_orders {
        std::int32_t sway = 0, heave = 0, roll = 0, surge = 0;
    } player_thrusters;
    /// What the flown craft's thrusters are asked for this frame (as `player_thrusters`). Read
    /// when the pack gives `craft_thruster_*` numbers and `viewpoint` is a craft (2 or above); an
    /// input, not part of the fight's state.
    thruster_orders craft_thrusters;
    /// What a thruster of `force` changes the player's velocity by in a frame (fine units): the
    /// force over the player's mass, made to fit the working power cells as the thrust is.
    std::int32_t thruster_accel_of(std::int32_t force) const;
    /// How much the maneuvering thrusters are used this frame: the size of the shares the four
    /// axes have of their whole force (as the ramp has eased them in), in thousandths of the use of
    /// all four at their whole force, so one axis alone reads 500. 0 while another craft is flown
    /// or the pack gives no thrusters. For the cockpit's dial.
    std::int32_t thruster_use() const;
    /// The most the engines change the player's velocity in a frame (fine units): the pack's
    /// `thrust_accel` made to fit the working power cells (0 with no thrust in the pack, or no
    /// power).
    std::int32_t thrust_of_player() const;
    /// What last happened to the body at `index` if a bump struck it within `bump_rest_frames`.
    std::optional<bump_record> impact_of(int index) const;
    /// The ship that last bumped the player's ship (-1: none) and the frames since.
    int bumped_by = -1, bumped_frames = 0;
    /// How many closing bumps have been worked out since the fight began (each changes the
    /// momentum of its two bodies by at most their masses' sum, from rounding).
    std::int64_t bumps = 0;
    /// How many parts the last frame's motion was cut into (1 or more).
    int parts_last = 1;
    /// The blows on the flown craft since `impacts.clear()`, as `fight_sim::impacts` gives them.
    std::vector<combat::impact> impacts;
    /// The blows that struck a body since `strikes.clear()` (kept only with the pack's
    /// `hit_effects`; not hashed), as `fight_sim::strikes` gives them.
    std::vector<combat::strike> strikes;

    // ---- the fight's rules (the original's, with exact numbers) ----------------------------

    std::vector<event> events;
    int score = 0;
    /// How well the player's ship is shielded against a hit from the front and from behind, and how
    /// much damage makes one point of ship damage.
    int shield_front = 0, shield_back = 0, damage_unit = 0x40;
    /// The percent of all hits from ahead and from behind turned aside over and above the shields.
    int shield_front_extra = 0, shield_back_extra = 0;
    std::uint8_t fifth_group_third = 0;
    int fade_stretch = 0;
    std::array<std::int16_t, 2> fade_level{-1, -1};
    /// Shows stretch `which` at `level` (asking for the whole 256 changes nothing).
    void fade(int which, std::int16_t level);
    int system_number = 0;

    /// The state of the fight: 2 the fight itself, 3 an enemy runs, 0 and 1 the approach.
    int phase = 2;
    approach_facts approach;
    std::int16_t warning_clock = 0;
    approach_rules approach_answer;
    void approach_step();
    bool weapon_chosen(int weapon);
    int retreat_score = 0;
    int absorbed = 0;
    bool probe_out = false;
    std::array<std::uint8_t, 8> salvage{0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};
    void finish(fight_message text);
    bool over = false;
    int level = 2;
    int sight;

    /// An enemy ship at `index` that is `gap` away turns tail: it is gone when it has gone more
    /// than `flee_distance`, and the fight is now one the enemy is running from.
    void flee(int index, std::int32_t gap);

    std::uint16_t beat = 0xFFFF;
    int beat_clock = 0;
    std::uint16_t beat_count = 0;
    void advance_beat();

    int alarm_frames = 0;
    bool fired_now = false;
    void end_frame();

    std::vector<int> launched, unguided;
    int viewpoint = 0;
    bool held = false;
    bool give_up(int craft);
    /// The recall key for the craft `craft`: 0 when this world has none for it (the pack gives no
    /// `recall_frames`, the craft is not one the player launched, or a beam holds the view; the
    /// caller gives it up as always), 1 when it has begun to fly itself into its bay, 2 when the
    /// recall it was making has been cancelled and the craft is the pilot's again.
    int recall(int craft);
    int take_back_unguided(std::array<int, weapon_stats::types>* by_type = nullptr);
    int matching_speed(int craft, int target) const;
    int last_struck = 0;
    void shot_heard(int target);
    void come_home(int index);
    /// Where a craft of `type` leaves the ship from and returns to (whole units, the ship's own
    /// axes: x across, y ahead, z up).
    std::array<std::int32_t, 3> bay_offset(int type) const;
    /// The recalled craft's frame, after the move: its steering, its speed, its velocity and the
    /// end (taken aboard in the bay, or out of time). True when the craft was removed.
    bool recall_step(int index);
    /// Whether the craft at `index` is a fighter of the player's that they have flown and left, and
    /// that is not flying by itself, so that it comes back to keep its place by the ship
    /// (`craft_station`). Only while the ship has a working mind that flies its fighters
    /// (`set_fighter_mind`): without one a fighter that is left is on its own.
    bool keeps_station(int index) const;
    /// Whether the player's ship has a working mind that flies its fighters (the cockpit tells it
    /// each frame, before the frame is run; false until it does).
    void set_fighter_mind(bool working) { fighter_mind_ = working; }
    bool fighter_mind() const { return fighter_mind_; }
    /// That craft's frame, after the move: its steering, its speed and its velocity.
    void station_step(int index);

    // The turret working by itself (`gunner_reach`).
    /// A frame of its aim: it takes `chosen` if that is an enemy ship in its reach, else the
    /// nearest that can move, turns toward where that will be, and gives that ship's index when it
    /// would fire now, else -1.
    int gunner_aim(int chosen);
    /// It is not at work this frame: it forgets its target, and next starts from the ship's nose.
    void gunner_rest();
    /// A bolt of the turret's cannon along its aim (as `fire_cannon`, from the turret's body).
    void gunner_fire(int side, int range, bool heavy);
    /// Whether it would take the body at `index`: an enemy ship of the fight's species, alive,
    /// that a bolt can hurt, within its reach.
    bool gunner_may_take(int index) const;

    // A fighter craft flying by itself (`wingman_range`).
    /// A frame of its flying, before the frame's moving. It has one craft at a time: the one it
    /// had while it may still fly it, else the oldest it may. With a ship to attack (`chosen` if
    /// that is an enemy ship within `wingman_range` of the ship, else the nearest that can move
    /// within `wingman_guard`) it steers the craft and sets its speed, breaking off before it
    /// would ram, and gives that ship's index when it would fire now, else -1. With no craft or no
    /// ship it rests.
    int wingman_fly(int chosen);
    /// It is not at work this frame: the craft it had is let go (a fighter that was left keeps its
    /// station again, with `craft_station`, while the mind is working).
    void wingman_rest();
    /// The craft it is flying (-1: none).
    int wingman_craft() const { return wingman_.craft; }
    /// The ship it is flying that craft at (-1: none).
    int wingman_target() const { return wingman_.craft >= 0 ? wingman_.target : -1; }
    /// Whether it may fly the body at `index`: a fighter craft of the player's with blasters, out
    /// of its bay, not recalled and not the one the player has the view of.
    bool wingman_may_fly(int index) const;

    // The player's ship held by that same mind while the player flies a fighter
    // (`wingman_tug_look`; `wide_tug.cpp`).
    /// A frame of it, before the frame's moving and after the cockpit's own orders: where it may
    /// (`wingman_may_hold_tug`) it sets the ship's throttle, flight assist, thrusters and turn,
    /// gets out of the way of what would run into the ship, weaves when bolts come near and else
    /// settles where it was first taken. It fires nothing. Where it may not, it lets go. True
    /// while it has the ship.
    bool wingman_hold_tug();
    /// Whether it may have the ship now: the player's view is a fighter craft of theirs with
    /// blasters, the ship flies by thrust and its engines give something.
    bool wingman_may_hold_tug() const;
    /// It lets go of the ship: what it had left in the ship's turn and thrusters is cleared. The
    /// throttle, the assist and the thrusters' orders are the caller's to set again.
    void wingman_leave_tug();
    bool wingman_has_tug() const { return tug_.active; }

    int launch_missile(int type, int target);
    int launch_pod();
    int launch_probe();
    /// One frame of the turret at `index` (a part of the enemy side that rides on a ship; the
    /// flat world's `think_turret` in whole numbers). It works on the player's missiles and
    /// craft (category 2 or 3, owner 1) within `top_speed * 16` units of its surface (the radii
    /// added to the reach) and in front of its line of sight (its own nose, which a spinning part
    /// turns) by a cosine above `turn_rate` (Q15: 0 is a quarter turn each way). With no target it
    /// looks for one on every fourth beat; with one it works on it on the beats, odd or even, that
    /// a draw of the random generator matches, and drops it when it has left the reach. A quarter
    /// of the times it works, a hit does `turret_damage` to the target, which is gone at its hull
    /// times `damage_per_hull` (a ship's way: it bursts, or a missile that is the view burns
    /// first). A ray is told of to the pilot of the missile that is flown. True when it worked on a
    /// target this frame. Does nothing, and draws nothing, when the pack's `turret_damage` is 0.
    bool turret_think(int index);
    int fire_bolt(int index, int side, int range, std::int32_t damage, std::int32_t life,
                  std::int32_t mass = 0);
    void fire_cannon(int index, int side, int range, bool heavy = false);
    void fire_blasters(int index, int count, int range);
    int fire_main_gun(int damage);

    /// A shot's frame: homing, whatever it hits (its path of the frame set against the path of
    /// what it may hit), and the end of its life.
    void shot_step(int index);

    /// The player's ship is hit by `damage` from the direction `from` (16-bit angle, from the
    /// ship's nose).
    void hit_player(std::int32_t damage, std::int32_t from);
    /// A ship at `index` that is `gap` from the player looks for the nearest of the player's other
    /// craft that is closer, and makes it its target; otherwise the player is.
    void retarget_nearest(int index, std::int32_t gap);

    std::vector<std::pair<int, int>> beams;
    static constexpr int ray_struck = -1;
    std::optional<int> ray;
    void clear_lights();

    std::int16_t demand_count = -1, demand_clock = 0;
    int surrender();
    void begin_demand();
    void tick_demand();

    /// Nine angles that turn all the time at different rates (parts of models that spin).
    std::array<std::int16_t, 9> spin_angles{};

    /// Records the second-to-last species of ships keeps (see `world`).
    std::array<std::uint8_t, 10> chain{};
    std::uint8_t chain_guard = 0;
    std::int16_t drones = 0;
    std::array<std::uint8_t, 2> launch_side{};
    std::int16_t leader = -1;

    /// Called with an enemy ship's index to let its species' AI decide.
    std::function<void(wide_world&, int)> enemy_ai;
    /// Called at the start of removing a body, while it still stands.
    std::function<void(wide_world&, int)> on_remove;

    /// A hash of everything the fight decides (not part of any campaign state).
    std::uint64_t hash() const;

    void emit(event::kind what, int value = 0, int other = 0) {
        events.push_back({what, value, other});
    }
    /// Whether a ship or shot of this owner is the enemy's: of the fight's species, or of one
    /// fighting beside it. (Not of an explosion's owner.)
    bool is_enemy(int owner) const {
        return owner == env_.species ||
               std::find(env_.allies.begin(), env_.allies.end(), owner) != env_.allies.end();
    }
    /// The species whose boxes a model has: its file's (`environment::allies`), else the fight's.
    int box_species(std::uint16_t model) const {
        const auto file = static_cast<std::size_t>(model >> 8);
        return file >= 2 && file - 2 < env_.allies.size() ? env_.allies[file - 2] : env_.species;
    }
    /// The species of each enemy ship destroyed, in order, where several fight (their wreckage is
    /// salvaged by turns).
    std::vector<std::uint8_t> wrecks;
    /// Where several species fight: those that have run (`flee`), the one whose ship is thinking
    /// now, and whether a ship is being destroyed by another species' shot (which is no kill of
    /// the player's: it adds nothing to the score and leaves nothing to salvage).
    std::vector<std::uint8_t> ran;
    int thinking = 0;
    bool crossfire = false;
    /// The fight's phase as the thinking ship's species has it: a species that has run is in its
    /// retreat, as it would be alone, while the others fight on.
    int phase_seen() const {
        return phase == 2 && std::find(ran.begin(), ran.end(), thinking) != ran.end() ? 3 : phase;
    }
    std::vector<std::array<std::uint8_t, 8>> ally_salvage;

    /// Tells that the body at `index` is destroyed (`ship_destroyed`), with its model and, where it
    /// is an enemy's ship or a part of one, the enemy's species. (Only told: nothing changes.)
    void emit_destroyed(int index) {
        const auto& o = bodies[static_cast<std::size_t>(index)];
        const int owner = o.owner & 0x7F;
        if (!env_.allies.empty() && !crossfire && o.category > 2 && is_enemy(owner))
            wrecks.push_back(static_cast<std::uint8_t>(owner));
        events.push_back({event::kind::ship_destroyed, index, static_cast<int>(o.model),
                          o.category > 2 && owner > 1 ? owner : 0});
    }

    /// The collision shape of the body at `index` (from its model's boxes, or a cube of its
    /// radius; with `part_mass`, the boxes weighed as the model gives and without the ones the
    /// body has lost).
    const shape& shape_of_body(int index) const;
    /// With `part_mass`: the body at `index` (a ship or craft) loses box `box` of its model's
    /// list: the box is no longer solid or hit, its mass goes with it (`mass_of` is the share of
    /// the boxes left), and its centre of mass and radii of gyration are those of the others. The
    /// body keeps the velocity of its new centre of mass (the old velocity plus the spin crossed
    /// with how far the centre moved, with `spin_about_centre`) and its spin. Returns false when
    /// nothing was done: the pack gives no part masses, the body is not a ship or craft, the box
    /// is not in the list, already lost, or the last the body has.
    bool lose_part(int index, int box);
    /// The body's place and attitude as the contact library takes them.
    pose pose_of(int index) const;

private:
    struct rest {
        int a = 0, b = 0, left = 0;
        bool costly = false; ///< a ram that cost something has been paid for in this window
    };
    /// What a body is asked to do in the frame about to be moved.
    struct plan {
        bool moves = false;                        ///< it takes part in the frame's motion
        bool turns = false;                        ///< it turns in the frame
        mat start = identity();                    ///< its attitude at the start of the frame
        std::int64_t yaw = 0, pitch = 0, roll = 0; ///< the frame's turn, 2^32 to the turn, signed
        std::int64_t linear = 0; ///< the most it travels in the frame (fine units)
        std::int64_t tip = 0;    ///< the most the farthest point of its shape travels by turning
        vec64 acc, emitted;      ///< the motion so far, summed over the parts and given out
        /// The turn that was asked for (the frame's turn without the spin), as `yaw` and the rest.
        std::int64_t ask_yaw = 0, ask_pitch = 0, ask_roll = 0;
        vec64 shifted; ///< what the origin has been moved by so far, to keep the centre of mass
        /// With `gyro_terms`: the spin precesses this frame. `turn` is the frame's turn about the
        /// body's own axes, right-handed (the pitch, the roll and minus the yaw, 2^32 to the turn,
        /// signed), `spin_from` the spin it began with and `spin_to` and `frac_to` the spin it
        /// comes to.
        bool gyro = false;
        vec64 turn;
        vec spin_from, spin_to, frac_to;
    };
    void keep_centre(body& o, plan& p, const shape& s, int k, int parts);
    void begin_precession(int index, plan& p);
    void end_precession(body& o, const plan& p);
    void part_follows(int index, int parent);
    void settle_parts();
    void test_between(int k, int parts);
    void run_contacts(const std::vector<std::int32_t>& moving);
    contact_numbers contact_numbers_of() const;
    bool may_touch(int a, int b) const;
    void bump(int a, int b, const overlap& o);
    int bump_extra(int a, int b, const overlap& o, const manifold& points);
    // Shots, blasts and recoil (`wide_impulse.cpp`).
    void push_body(int index, const vec& point, const vec64& impulse);
    std::int64_t shot_mass_milli(const body& shot) const;
    void shot_strikes(int shot, int target, const vec& from, const vec& to, std::uint32_t t);
    void recoil_from(int index, int shot);
    void blast_from(int victim);
    void wound(int index, std::int32_t amount);
    /// What struck the player's ship, told to `hit_player` by whoever knows (a shot, a ram); a
    /// hit with none told is a beam from the front or the back, by the angle it is given.
    struct blow_cause {
        bool set = false;
        combat::strike::weapon how = combat::strike::weapon::beam;
        int shooter = -1, box = -1;
        vec at;                                ///< where it struck, in the world
        std::array<std::int32_t, 3> heading{}; ///< the way it was going (Q30, world axes)
        bool carries_momentum = false; ///< a shot with a mass of its own, which pushed already
    };
    blow_cause cause_;
    /// Keeps a record of a blow that struck `victim` at `at` (a place in the world), when the pack
    /// asks for one.
    void record_strike(combat::strike::weapon how, combat::strike::result what, int victim,
                       int shooter, const vec& at, int damage, int box);
    /// Pushes the player's ship, for a blow of `damage` that struck at `at` going the way
    /// `heading` (Q30) and brought no momentum of its own (`hit_nudge`).
    void nudge_player(int damage, const vec& at, const std::array<std::int32_t, 3>& heading);
    /// The place `t` 65536ths of the way from `from` to `to`.
    static vec along_path(const vec& from, const vec& to, std::uint32_t t);
    void spawn_debris();
    std::int32_t to_fine_speed(std::int32_t speed) const;
    bool thrust_flown() const;
    void thrust_player();
    /// Whether the body at `index` is a ship that flies by thrust (`body::thrust_flight`) and has
    /// engines to do it with (`accel` and `top_speed` above 0).
    bool ship_by_thrust(int index) const;
    /// The engines' work on such a ship's velocity, held whole in its drift, at the end of a frame.
    void thrust_ship_toward(body& ship);
    /// A velocity held whole put back as a speed along the nose and a drift.
    void split_velocity(body& o, const vec64& v);
    /// A power the pack names for the player's ship as the top speed it makes.
    std::int64_t as_top_speed(std::int32_t power) const;
    /// The player's top speed as its power alone makes it (`player_drive_percent` taken out).
    std::int64_t powered_top() const;
    /// Moves each thruster's ease-in level (`thruster_ramp`) a step toward its order, or to 0.
    void advance_thruster_levels(bool flown);
    /// The share of a thruster's whole force it has this frame, signed, in the ramp's frames (the
    /// order itself, -1, 0 or 1, with no ramp: the whole force is then 1).
    std::int32_t thruster_share(int axis, std::int32_t order) const;
    /// What the thrusters have given the velocity that the assist has not yet taken off (with
    /// `thruster_settle`), and how far each thruster has eased in (sway, heave, surge, roll).
    vec64 burst_;
    /// How far the engines have spooled up (`throttle_spool`): the frames of more speed asked for.
    std::int32_t spool_level_ = 0;
    std::int32_t thruster_level_[4] = {};
    /// The flown craft's thrusters: whether the craft at `index` is the one flown with thrusters
    /// to work, the ease-in of each (sway, heave, surge, roll), the speed they have given it that
    /// has not yet faded (fine units a frame, world axes; part of the craft's drift) and the body
    /// it belongs to.
    bool craft_thrusters_work(int index) const;
    void advance_craft_levels();
    void thrust_craft(body& craft);
    std::int32_t craft_level_[4] = {};
    vec craft_burst_;
    int craft_burst_of_ = -1;
    void keep_out_of_scenery();
    void slide_off(body& o, const vec& n);
    void keep_out_of_hull(int i, int s, const shape& hull);
    vec64 dock_mark(const body& ark, const dock_spec& dock) const;
    port_reading measure_port(int index, int port, const dock_spec& dock) const;
    void check_docks();
    void pull_by_gravity(); // (`wide_gravity.cpp`)
    vec64 pull_by_sky(const body& o) const;
    bool feels_gravity(const body& o) const;

    /// Where the turret that works by itself aims (in the world's own axes) and at what.
    struct gunner_state {
        int target = -1;
        bool laid = false; ///< its aim has been set from the ship's nose
        angle yaw = 0, pitch = 0;
        std::int32_t off_yaw = 0, off_pitch = 0; ///< the error it aims with
        int error_left = 0, settle_left = 0;
        std::uint32_t draws = 0x47554E31; ///< its own generator
    };
    gunner_state gunner_;
    std::int32_t gunner_draw();
    /// Whether the body at `index` is an enemy ship of the fight's species, alive, that a bolt can
    /// hurt.
    bool fleet_ship_to_shoot(int index) const;
    /// The fighter craft that flies by itself: which, at what, and the break away it is making.
    struct wingman_state {
        int craft = -1, target = -1;
        std::int32_t off_yaw = 0, off_pitch = 0; ///< the error it aims with
        int error_left = 0, settle_left = 0;
        int break_left = 0;               ///< frames left at most of a break (0: attacking)
        int break_from = -1;              ///< the ship it is breaking off from
        vec away;                         ///< the way it breaks off (Q30, world axes)
        std::uint32_t draws = 0x57494E47; ///< its own generator
    };
    wingman_state wingman_;
    bool fighter_mind_ = false; ///< `set_fighter_mind`
    std::int32_t wingman_draw();
    /// The ship ahead of the craft that it is about to run into (-1: none).
    int wingman_in_the_way(int craft) const;
    /// The player's ship held by the mind: the place it was first taken, what it is getting out of
    /// the way of and which way, and whether it is under fire.
    struct tug_state {
        bool active = false;
        bool placed = false; ///< `home` is set (until the player has the ship's view again)
        vec home;
        int threat = -1;
        int seen = 0;       ///< frames it has seen that something is in the way
        vec away;           ///< the way out of it (Q30, world axes)
        int under_fire = 0; ///< frames of weaving left
        int alerted = 0;    ///< frames it has been under fire
        vec fire_from;      ///< the way the last bolt came from (Q30)
        bool returning = false;
        std::uint32_t draws = 0x54554731; ///< its own generator
    };
    tug_state tug_;
    std::int32_t tug_draw(std::int32_t most);
    int tug_danger(vec64& offset, vec& line, std::int64_t& need) const;
    bool tug_under_fire(vec& from) const;

    int scenery_ = 0;
    /// What the fight knows of one port of a body of scenery.
    struct port_state {
        dock_spec dock;
        int held = 0;        ///< frames the ship has met the dock's terms in a row
        bool docked = false; ///< the ship has docked and has not yet left
        /// The ship has come within `approach` of the mark, and not yet gone twice as far: told
        /// only (nothing in the fight reads it, and it is not in the fight's hash).
        bool approached = false;
        bool looked = false; ///< the ship has been measured against it once (told only)
        /// The ship was at the docking place as the fight was first stepped and has not left it:
        /// its docking then is told with `other` 1 (no arrival; told only).
        bool there_at_start = false;
        /// The ship was let go by this port's clamp and has not yet been twice `tolerance` from
        /// the mark: it is not taken again until then.
        bool released = false;
    };
    /// What a body of scenery has beyond the sphere: hull boxes and docking ports, by the body's
    /// index (empty for a fight whose scenery has neither).
    struct scenery_extra {
        std::optional<shape> hull;
        std::vector<port_state> ports;
        std::int32_t bump_speed = 0, bump_percent = 100; ///< as `scenery_spec` has them
    };
    std::map<int, scenery_extra> extras_;
    /// The clamp that holds the player's ship: the port, the frames it has held, and what the ship
    /// was off the mark by when it was taken (in the body's frame, and its attitude in the
    /// mark's), which the settling takes away.
    struct clamp_state {
        port_ref at;
        int frames = 0;
        vec64 off;
        std::array<angle, 3> lean{};
    };
    std::optional<clamp_state> clamp_;
    int release_left_ = 0;                   ///< frames of the push away still to go
    vec release_velocity_;                   ///< the push (fine units a frame, world axes)
    std::optional<port_ref> untold_release_; ///< `undocked` still to be told
    /// Above 0: the player's ship has been struck by a hull and has not yet been clear of it for
    /// `bump_rest_frames`; this many frames are left. No new blow meanwhile, and the hull stays
    /// solid inside `approach`.
    int hull_contact_left_ = 0;
    /// How fast the player's ship and the hull of the body of scenery `s` close along `normal` at
    /// `point` (fine units a frame), the hull's own turning counted; 0 or less when they part.
    std::int64_t closing_on_hull(int s, const vec& point, const vec& normal) const;
    /// The blow of a hull on the player's ship: the damage by the energy rule, and what a ram
    /// shows and sounds.
    void strike_hull(int s, const overlap& o, std::int64_t closing, std::int32_t percent);
    /// Whether the player's ship's motion is a port's: held, or being pushed away.
    bool ship_is_ported() const { return clamp_.has_value() || release_left_ > 0; }
    /// Forgets the clamp and the push (a ship set down elsewhere, or a new fight).
    void drop_clamp();
    /// The velocity, spin and engine state of a ship that a port has.
    void still_ported_ship();
    /// Puts the held ship where the clamp has it this frame.
    void place_held_ship();
    void engage_clamp(int index, int port);
    std::vector<sky_spec> sky_;
    environment env_;
    fight_world numbers_;
    body beyond_{};
    std::vector<turn_asked> asked_;
    // Buffers of a frame's moving, kept so that a frame allocates nothing (what they hold is
    // rebuilt in every `move_all` and is no part of the fight's state).
    std::vector<plan> plans_;
    std::vector<std::int32_t> solid_;
    std::vector<const shape*> shape_ptr_; ///< the shape of each solid body (points into `shapes_`)
    std::vector<char> near_;              ///< count * count: pairs that can touch within the frame
    std::vector<char> dirty_;             ///< bodies a bump has moved or turned in the frame
    /// A pair that needs `per_part` places tested in each part (`need` until the parts are
    /// counted).
    struct deep_pair {
        int a = 0, b = 0, per_part = 0;
    };
    std::vector<deep_pair> deep_;
    std::vector<char> in_deep_, dirty_part_;
    std::vector<vec> part_at_; ///< where each body was when the part began
    std::vector<rest> rests_;
    /// A bump that throws off debris: where, how many pieces and the velocities of the two bodies
    /// (the pieces are made once the frame's bumps are done, so that the table does not grow in
    /// the middle of them).
    struct spray {
        vec at, velocity_a, velocity_b;
        int pieces = 0;
    };
    std::vector<spray> spray_;
    std::vector<std::int32_t> ram_damage_;
    std::vector<std::int32_t> pulls_; ///< the sources of a frame's gravity (a frame's buffer)
    mutable std::map<std::pair<std::uint64_t, std::uint64_t>, shape> shapes_;
};

/// The player's own two bodies, as the flight set-up creates them.
void spawn_player(wide_world& w);

} // namespace starspeed::games::combat::wide
