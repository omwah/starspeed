#pragma once
/// The numbers of a fight in the wide world: how bodies bump, drift, spin and take damage from each
/// other. A game gives them in a file of its own; a game that gives none flies the original games'
/// world, and these numbers are never read. Every one is a whole number so that a fight comes out
/// the same on every machine.
///
/// Speeds are in the fight's speed units (a frame moves a body `speed * move_ticks * 8` fine
/// units, 1/256 of a unit), so a number that is a speed means what a speed does everywhere else.
/// Angles are in 16-bit units of a turn (65536 to the turn) so that they read like the numbers the
/// species' scripts use. Per-mille numbers are thousandths.
#include <cstdint>
#include <span>

namespace starspeed::games::combat {

struct fight_world {
    /// Which world the fight is flown in: the original games' (narrow) or the wide one.
    enum class kind : std::uint8_t { narrow, wide } world = kind::narrow;

    // Moving and cutting a frame into parts.
    int substeps_most =
        32; ///< a frame is cut into at most this many parts so that nothing passes through a body
    /// A pair that would need more parts than that is tested at this many places along the frame
    /// at most, for just the pair (a frame that is not cut to this many parts for everything).
    int pair_steps_most = 4096;

    // How two bodies bump (per mille, except `scrape_speed`).
    int restitution = 300; ///< how much of the closing speed comes back
    int friction = 100;    ///< how much of a bump's push along the hull is lost to sliding
    int scrape_speed = 90; ///< sliding faster than this (speed units) scrapes
    int spin_scale = 250;  ///< how much a bump off the centre turns a body
    /// The most a bump turns a body about one axis, in 16-bit angle units a frame: 160 is about
    /// 0.88 degrees a frame, 15 degrees a second at 17.5 frames a second. 0: bumps give no spin.
    int spin_cap = 0x00A0;
    /// A spin dies away with this time constant, in frames. 0: it never does (a body keeps its
    /// angular rate and its axis until something bumps it).
    int spin_decay_frames = 17;

    // Inertia (see `wide_world.h` for the model): drift is the part of a body's velocity that is
    // not along its nose. It starts from bumps and lasts until the body thrusts.
    /// While a body thrusts (it has a speed or is asked for one) its drift is cancelled by this
    /// much each frame, in fine units a frame: 800 is about 40 metres a second each second at 24
    /// units to the metre and 17.5 frames a second.
    int thrust_cancel = 800;
    /// While a body does not thrust, its drift shrinks by this much each frame (fine units a
    /// frame). 0: it never does (true inertia).
    int drift_decay = 0;
    /// While a body that cannot thrust (its top speed is 0: a ship that is never meant to move, or
    /// a craft whose engines are gone) does not thrust, its drift shrinks by this much each frame
    /// (fine units a frame) if that is more than `drift_decay`. 0: such a body drifts like any
    /// other. A ship that can thrust keeps its true inertia; one that cannot is not left drifting
    /// away for ever.
    int unpowered_drift_decay = 0;

    // What a ram costs (speed units, points, and a mass).
    int damage_ref_speed =
        740; ///< the closing speed at which a ram of the reference masses costs `damage_ref`
    int damage_ref = 80;          ///< points of damage at that speed
    int damage_cap = 120;         ///< the most one ram costs
    int damage_floor_speed = 220; ///< below this closing speed a ram costs nothing
    int damage_ref_mass = 441;    ///< the reduced mass `damage_ref` is for (a 512 and a 3200 body)

    // Who bumps, and how often it counts.
    int bump_rest_frames =
        30; ///< a pair that has bumped does not cost, sound or count again for this many frames
    int player_mass = 512; ///< the mass of the player's ship
    int ship_ship =
        1; ///< 1: ships bump each other (and take damage from it), 0: only the player's side bumps

    // What a bump leaves behind (for the screen).
    /// A damaging or heavy bump throws off up to `debris_most` sparks of the model `debris_model`
    /// (0: none, the default), each living `debris_life` frames plus or minus 5 and flying at up to
    /// `debris_speed` (speed units, on each axis) from the bodies' own velocity.
    int debris_most = 0, debris_life = 15, debris_speed = 300, debris_model = 5;
    int bump_sound = 10, heavy_sound = -1, scrape_sound = -1, heavy_impulse = 0;
    int shake_least = 4, shake_most = 24, shake_frames = 8;

    // Shots and blasts (both off by default: a shot starts at its muzzle speed alone and a blast
    // stops dead where its victim was).
    /// 1: a bolt or missile fired from a ship starts with the shooter's velocity (its nose times
    /// its speed, plus its drift) added to its own, and keeps the drift for its whole life: a shot
    /// is never thrust-cancelled or decayed. 0: a shot's drift is 0.
    int shots_inherit_velocity = 0;
    /// 1: the blast of a destroyed body carries the body's velocity for its whole life (it is
    /// never thrust-cancelled or decayed) instead of stopping where the body was. 0: it stops.
    int explosion_keeps_velocity = 0;

    /// 1: a bump is that of two rigid bodies: the contact point's velocity (with the spin), the
    /// effective mass with the rotational terms, the inertia of each shape about its centre of mass
    /// and the impulse applied as a change of velocity and of spin (`spin_scale` is then ignored;
    /// `spin_cap`, `rigid_spin_cap` and `spin_decay_frames` still hold). 0: the scaled kick of
    /// `spin_scale`.
    int rigid_contacts = 0;

    /// Where a body's attitude pivots when it turns. 0: about its origin (as the original games'
    /// ships do). 1: its spin pivots it about its centre of mass (the shape's, from its boxes), so
    /// that the centre of mass keeps a straight line while it spins, and a turn it is asked for
    /// still pivots about the origin. 2: every turn pivots about the centre of mass.
    int spin_about_centre = 0;

    /// With `rigid_contacts`, the most a bump turns a body about one axis, and the most a body's
    /// spin about one axis can be, in 16-bit angle units a frame, in place of `spin_cap`. A bump
    /// that would turn a body by more is worked out again with that body's inertia raised until it
    /// turns by this much. 0: `spin_cap` (the default, and the only choice without
    /// `rigid_contacts`).
    int rigid_spin_cap = 0;

    // Attitude hold: a ship's flight assist brings its spin toward nothing by a limited torque, so
    // that a ship a ram has left tumbling stops by its own steering, in a time that depends on its
    // torque. (A body has a spin aim the hold works toward, which is reserved: it is 0 in every
    // fight today and only the unit tests set it; a later `turn_accel` would be its writer.)
    /// The most the assist changes a ship's spin about one axis in a frame, in sixteenths of a
    /// 16-bit angle unit a frame (16 is 1 unit: `spin_cap` and `rigid_spin_cap` count in whole
    /// ones). It never carries the spin past its aim (0), and it works on ships only (not on shots,
    /// parts or craft). The player's ship holds only while the player has the hold switched on.
    /// 0: no assist (the default: a spin goes only by `spin_decay_frames`).
    int hold_torque = 0;
    /// With `hold_torque`: the mass at which a ship has the whole torque; a ship of mass `m` has
    /// `hold_torque * hold_mass_ref / m` (a heavy ship turns itself less, a light one more). 0:
    /// every ship has `hold_torque` whatever its mass.
    int hold_mass_ref = 0;
    /// With `hold_torque`: the power capacity (the player's top speed: what the working power
    /// cells give) at which the player's ship has the whole torque; with `p` it has
    /// `hold_torque * min(p, hold_power_ref) / hold_power_ref`, so a ship whose power is gone does
    /// not steer itself. 0: the torque does not depend on power. Other ships are not tied to it.
    int hold_power_ref = 0;

    // Thrust: the player's ship has a velocity of its own that only its engines and impacts
    // change, so that it turns without its velocity turning. With the flight assist on, the
    // throttle is a speed along the nose and the engines push the velocity toward it; with the
    // assist off the throttle is a thrust setting and the ship coasts. Other ships keep their
    // speed-set flight.
    /// The most the engines change the player's velocity in a frame (fine units a frame: 256 are
    /// one unit; a speed of 1 is 32 of them), along the nose with the assist off and in any
    /// direction with it on. 0: the speed-set flight (the default: the throttle sets a speed along
    /// the nose and `thrust_cancel` takes the drift off), which the assist key does not change.
    int thrust_accel = 0;
    /// With `thrust_accel`: the power capacity (the player's top speed: what the working power
    /// cells give) at which the engines have the whole thrust; with `p` they have
    /// `thrust_accel * min(p, thrust_power_ref) / thrust_power_ref`, so a ship whose power is gone
    /// does not thrust. 0: the thrust does not depend on power.
    int thrust_power_ref = 0;
    /// With `thrust_accel` and the assist off: the share (per mille of the thrust) the engines
    /// have pointing backward, used while the throttle is at its least and the ship still moves
    /// forward along its nose; it takes that motion off and no more. 0: no reverse thrust (the
    /// default: the ship is braked only by being turned against its velocity).
    int reverse_fraction = 0;
    /// The player's top speed in a fight, as a percent of the power its ship's working parts give
    /// (the ship's rules say that power). Only the player's ship: a craft it launches and the other
    /// ships keep their own speeds. `thrust_power_ref` and `hold_power_ref` stay in the ship's
    /// power (they are read at this percent too), so this changes the top speed and not the thrust
    /// or the torque, and the cockpit's speed slider shows the speed at the same share.
    int player_speed_percent = 100;
    /// How fast the fights are, in percent: every speed and acceleration of what flies, and the
    /// distances flown and seen over, are taken at this share (`fight_pace.h` says which numbers,
    /// and which stay), so that what takes a second still takes a second. The numbers of the
    /// files are written for 100. 100: nothing is changed.
    int pace_percent = 100;
    /// How fast every ship flies, in percent of what the files give: the top speed of the
    /// player's ship (`player_speed_percent`), its thrust (`thrust_accel`) and its retro
    /// thrusters' catch-up (`throttle_catch_up`), the speed, top speed and acceleration of each
    /// launched craft (`fight_shape.json`), the speeds the recall and the Wingman fly a craft or
    /// the tug at (`recall_speed`, `wingman_speed`, `wingman_tug_speed`) and the step the
    /// Wingman's speed changes by are taken at this share as each fight is made (with the pace),
    /// and a species written in Lua reads it as `fight.ship_speed` for its own ships' top speeds
    /// and accelerations. So a ship takes the time it took to reach its top speed and to stop
    /// from it and flies this much farther in each. Nothing else changes: not the shots, the
    /// probe, the turns, the maneuvering thrusters' speeds, the sights, the leash, the masses,
    /// the damage a ram costs. 100: nothing is changed.
    int ship_speed_percent = 100;

    // Scenery: bodies that are in the fight's space and not part of its fighting.
    /// The most bodies of scenery a fight may hold: a world, a sun, a ring that does not turn with
    /// its world. A scenery body is solid to ships and craft (a keep-out sphere they are pushed
    /// out of, sliding along it) and nothing else: it has no hit points, is never a target or a
    /// radar contact, is not struck by shots, is not removed when a fight ends and is not seen by
    /// the ships' own thinking. 0 (the default): none, and a fight is as it was.
    int scenery_bodies = 0;
    /// The most bodies of sky a fight may hold: worlds and suns at their true size and distance, kept
    /// outside the fight's integer space (that is 2^30 fine units across, a few million units; a
    /// world as large as a world is a hundred million and a sun ten thousand million off). A body of
    /// sky has a place and a size in whole units, up to 2^40, and a mass; it is not solid, is no body
    /// of the table, a target or a radar contact, and is drawn by its direction and its angular size
    /// from where the eye is. It pulls by the law of gravity (`gravity_constant`) from where it
    /// truly is. 0 (the default): none, and a fight is as it was.
    int sky_bodies = 0;

    // Rigid bodies, further: the turning of a body whose inertia differs about its axes.
    /// 1: a body's spin precesses as a free rigid body's does: with the squared radii of gyration
    /// `K` of its shape about its own axes (from its boxes), the spin `w`
    /// changes by `K_x dw_x = (K_y - K_z) w_y w_z` (and the cyclic others) in a frame, worked out
    /// by the implicit midpoint rule, which keeps the energy and the size of the angular momentum
    /// (a long hull spun about its middle axis flips over and over, one spun about its shortest or
    /// longest axis turns steadily). The attitude is turned by the mean of the spin over the frame
    /// as one turn about its axis. Ships and craft only; the hold and the decay then act on the
    /// result. 0: a spin is the same every frame, and the attitude takes its three parts one
    /// after another.
    int gyro_terms = 0;
    /// With `rigid_contacts`: the most points a bump is worked out over, counting the deepest
    /// point. 0 or 1: one point, where the deepest pair of boxes meets (the default). More: where
    /// two faces lie on each other the bump knows the patch they share, as up to this many points
    /// (the deepest point, then the corners of the face of one clipped to the face of the other,
    /// and the same of every pair of boxes that touches the same way, each the farthest from those
    /// taken; 5 holds the middle and the four corners of a rectangular patch). The bump's
    /// impulse acts at the point of the patch nearest the two centres of mass (toward the one
    /// that turns more easily), so a hull lying with its centre of mass over the patch is not
    /// turned and one with its centre past the patch's edge tips about the edge; then the other
    /// points, in three rounds, each stop what is still closing there (by half a speed unit or
    /// more) with no restitution, so that a body that turns as it lands is stopped at its far
    /// corner too, and a pair gains no energy from them. The push apart, the damage and the
    /// sound are those of the bump as with one point.
    int contact_points = 0;
    /// 1: the boxes of a model weigh what the model gives each (`mass` in the hit boxes' file; a
    /// model that gives none, a box's volume), and a body that loses a box (`lose_part`) loses its
    /// share of mass and its centre of mass and its radii of gyration follow the boxes that are
    /// left. 0: every box weighs its volume, and a body keeps all its boxes.
    int part_mass = 0;
    // Momentum of shots and blasts (all off by default: a shot that strikes moves nothing, a blast
    // pushes nothing and firing gives the shooter no kick).
    /// The mass of a bolt, and of a missile a ship launches, in thousandths of a mass
    /// unit (the units of `player_mass` and of a ship's mass). A shot that strikes a ship, craft or
    /// the player's ship gives it momentum: the body takes the shot's momentum against its own,
    /// `mu * v` for the reduced mass `mu` of the two and their closing velocity `v` (the shot
    /// is spent or tumbles away on the strike), at the place the shot struck, so that the body's
    /// velocity and its spin change as a bump's would (the same cap holds the spin). 0: that shot
    /// moves nothing and has no recoil.
    int bolt_mass = 0, missile_mass = 0;
    /// The mass of a bolt of the blasters of a launched craft that is flown, in the same
    /// thousandths: what the craft takes back by `recoil_fraction` and what the bolt gives what it
    /// strikes both follow from it. Its damage, speed and life do not. 0: `bolt_mass`.
    int blaster_bolt_mass = 0;
    /// How much of the momentum of what a ship fires or launches it takes back, the other way, at
    /// the muzzle, in per mille (1000: all of it, as momentum is kept; the shot's momentum is its
    /// mass times its muzzle speed along its nose). Needs `bolt_mass` or `missile_mass`. 0: none.
    int recoil_fraction = 0;
    /// 1: the recoil of a launched craft's guns (a craft is category 3: the flown fighter) acts
    /// through its centre of mass, so that it pushes the craft back and does not turn it (a craft
    /// that is flown has no hold, and its guns are not on the line of its centre of mass); a ship's
    /// and the player's recoil is taken where the shot is made. 0: all at the muzzle, as before.
    int craft_recoil_centre = 0;
    /// A body that is destroyed (a ship, or a missile that bursts) pushes the ships, craft and the
    /// player's ship near it away: at its middle the impulse is its mass times this many
    /// thousandths of a speed unit, and it falls in proportion to the distance to nothing at
    /// `blast_radius` units, so a body at the middle of a ship's blast gains that much speed times
    /// the ratio of the two masses. It acts at the middle of the nearest box of the body it pushes,
    /// so it turns a body as well as moving it. 0: no blast pushes. Needs `blast_radius`.
    int blast_impulse = 0;
    int blast_radius = 0; ///< whole units; 0: no blast pushes
    /// 1: a blast gives a body the share of its push that the body's size takes of it: the square
    /// of its radius against the square of the player's ship's (`player_radius`), and never more
    /// than the whole, so that the player's ship and any body as large or larger are pushed as
    /// with 0, and a smaller one less. 0: every body the same push, whatever its size.
    int blast_by_size = 0;
    /// 1: a ram costs damage by the energy its bump takes out of the two bodies (what the normal
    /// impulse of the bump takes out along the normal: `(1 - e) * J * closing / 2` for the
    /// impulse `J`), against the energy the reference ram (`damage_ref_mass` at
    /// `damage_ref_speed`) takes out, so that `damage_ref` is still what the reference costs and
    /// a head-on ram through the centres costs as before; a ram that turns a body (`rigid_contacts`
    /// puts some of the closing into its spin) or strikes slanted costs less, for it took less out.
    /// 0: damage by the closing speed squared and the reduced mass.
    int damage_by_energy = 0;

    // Gravity: bodies pull each other and the scenery pulls them, by Newton's law (all off by
    // default: nothing pulls, and a fight is as it was).
    /// The constant of gravity in thousandths, in whole units, mass units and frames: a body of
    /// mass `m` pulls another at a distance of `r` units by `gravity_constant / 1000 * m / r^2`
    /// units a frame, each frame, toward it (the acceleration) (inside the body's own radius `R` the pull falls in
    /// proportion to the distance, `m * r / R^3`, as inside a ball of even density, so that it never
    /// grows without end). The pull is a tiny part of a fine unit a frame, so a body keeps the part
    /// of its velocity below a fine unit (`body::drift_frac`) and the pulls add up instead of
    /// rounding away. The scenery pulls by the `mass` it is given (`scenery_spec::mass`, mass units
    /// up to 2^31 - 1; a body of scenery is pulled by nothing and never moves); a body of the fight
    /// pulls by its mass (`mass_of`) where `gravity_between` is 1. 0: no gravity.
    int gravity_constant = 0;
    /// With `gravity_constant`: which bodies feel the pull, the bits added: 1 ships (the player's
    /// too), 2 craft, 4 shots. 3, ships and craft, by default.
    int gravity_feel = 3;
    /// With `gravity_constant`: the farthest a pull reaches, whole units; a body farther from
    /// another than this does not feel it, which bounds the work of a crowded fight. 0: no limit.
    int gravity_reach = 0;
    /// With `gravity_constant`: 1: the bodies that feel the pull pull one another too (each by its
    /// mass; the two take equal and opposite momentum from each other). 0: only the scenery pulls.
    int gravity_between = 0;
    /// With `gravity_constant`: 1: what a pull adds to a body's velocity is not cancelled by the
    /// pack's thrust cancelling or drift decay (nor by the player's flight assist) in the frames
    /// that follow: the body keeps it as a `fall` that those take no part of, so that a ship whose
    /// engines are at work is pulled as a coasting one is. (The fall is also taken off by what
    /// stops the body, a solid sphere.) 0: those act on the whole drift, gravity's part too, and a
    /// body whose engines cancel its drift feels almost no pull.
    int gravity_through_thrust = 0;

    // The leash of a flown craft (off by default).
    /// 1: the console says so (an event, `leash`) when the craft the player flies first strays
    /// farther than `come_home_distance` from the ship on any axis and the leash takes its
    /// steering, and again only after the craft has come back inside. 0: the leash is silent.
    int leash_banner = 0;

    // The recall of a launched craft (off by default: the recall key takes a craft out of the
    // fight at once, from wherever it is, as in the original games).
    /// Above 0: the recall key does not remove the craft flown but starts a recall: for at most
    /// this many frames the craft steers itself to its own bay (the kind's `launch_at` mark, or
    /// the place under the ship it leaves from where none is given) and is taken aboard only
    /// when it is in the bay, lined up with the ship. The pilot's steering is not heard while it
    /// does; the key pressed again cancels the recall, and one that runs out of time gives the
    /// craft back to the pilot. 0: no recall.
    int recall_frames = 0;
    /// With `recall_frames`: the speed (speed units, no more than the craft's top speed) of the
    /// approach from afar. The craft takes the ship's velocity, so this is its speed against the
    /// ship.
    int recall_speed = 200;
    /// With `recall_frames`: the speed against the ship (speed units) it comes in to the bay at;
    /// the approach slows toward it as the bay nears (the speed falls by a unit for each four
    /// units of distance above it).
    int recall_close_speed = 8;
    /// With `recall_frames`: how near the bay's mark (whole units) the craft must be, and lined up
    /// with the ship (within a sixteenth of a turn on each axis), to be taken aboard.
    int recall_tolerance = 40;
    /// With `recall_frames`: how far below the bay (whole units, in the ship's own axes) the
    /// craft first flies to, going round the ship's hull to get there, before it rises into the
    /// bay (the last stage, in which the ship's hull does not bump it). 0: straight to the bay.
    int recall_standoff = 600;

    // The ship's turret fighting by itself (off by default), where the ship's shape names a part
    // that does it (the turret role's `mind`) and that part works.
    /// Above 0: how far from the ship (whole units, to the target's surface) it takes a target.
    int gunner_reach = 0;
    /// How far its aim turns in a frame on each axis (65536 to a full turn).
    int gunner_turn = 256;
    /// The most its aim is off on each axis (65536 to a full turn), drawn anew now and then from a
    /// generator of its own.
    int gunner_error = 0;
    /// How many frames a drawn error is kept.
    int gunner_error_frames = 15;
    /// How many frames it waits on a new target before it fires.
    int gunner_settle_frames = 0;
    /// It fires only when its aim is within this of where it means to aim, on each axis.
    int gunner_fire_within = 512;
    /// How much of the target's own movement it aims ahead by, in a hundred.
    int gunner_lead = 100;
    /// How many frames pass between two of its volleys.
    int gunner_wait_frames = 6;

    // A fighter craft flying and fighting by itself (off by default), where the ship's shape names
    // a part that does it (the fighter role's `mind`) and that part works.
    /// Above 0: it attacks the player's chosen target while that is within this of the ship (whole
    /// units, to its surface).
    int wingman_range = 0;
    /// With no chosen target to attack: how near the ship a ship that can move must be for it to
    /// be attacked.
    int wingman_guard = 0;
    /// How near the craft the target must be for it to fire.
    int wingman_fire_range = 2000;
    /// The gap from a ship ahead of the craft at which it breaks off, so that it never rams.
    int wingman_clear = 600;
    /// The most speed (speed units) it flies the craft at; 0: the craft's top speed.
    int wingman_speed = 0;
    /// How far it turns the craft in a frame on each axis (65536 to a full turn), no more than the
    /// craft's own turn.
    int wingman_turn = 256;
    /// The most its aim is off on each axis (65536 to a full turn), drawn anew now and then from a
    /// generator of its own.
    int wingman_error = 0;
    /// How many frames a drawn error is kept.
    int wingman_error_frames = 15;
    /// How many frames it waits on a new target before it fires.
    int wingman_settle_frames = 0;
    /// It fires only when its aim is within this of where it means to aim, on each axis.
    int wingman_fire_within = 512;
    /// How much of the target's movement against the craft's it aims ahead by, in a hundred.
    int wingman_lead = 100;
    /// How many frames pass between two of its volleys.
    int wingman_wait_frames = 12;

    // The player's ship held by that mind while the player flies a fighter (off by default).
    /// Above 0: it holds the ship, and this is how many frames ahead it looks for a ship, or a
    /// solid body of scenery, that would run into it.
    int wingman_tug_look = 0;
    /// The room (whole units) it wants between the two sizes as something passes.
    int wingman_tug_room = 0;
    /// How many frames it takes to act on what it sees: something in the way, or bolts.
    int wingman_tug_react = 0;
    /// How far it turns the ship in a frame on each axis (65536 to a full turn), no more than the
    /// ship's own turn.
    int wingman_tug_turn = 256;
    /// The most the way it takes out of danger is off (65536 to a full turn).
    int wingman_tug_error = 0;
    /// The speed (speed units) it weaves at, and twice what it flies back at; 0: the ship's top
    /// speed.
    int wingman_tug_speed = 0;
    /// How far (whole units) from the place it was left it may be before it flies back there.
    int wingman_tug_home = 0;
    /// A bolt that would pass this near the ship (whole units beyond its radius) sets it weaving;
    /// 0: it does not weave.
    int wingman_tug_near = 0;
    /// How many frames it goes on weaving after the last such bolt.
    int wingman_tug_weave_frames = 45;
    /// The size (whole units across half) of the loop it weaves in, round the place it was left.
    int wingman_tug_loop = 600;

    // A fighter the player has left (off by default: it flies on as it was).
    /// Above 0: a fighter craft the player has flown and left, while the ship has a working mind
    /// that flies its fighters (the layout's `fighter_mind`), comes back and keeps a place this far
    /// (whole units) from the ship's middle, going with the ship, when the mind is not flying it at
    /// a target. It does not fire. Without that mind it flies on as it was.
    int craft_station = 0;

    // Turrets (off by default: `wide_world::turret_think` does nothing).
    /// The damage a turret's hit does to the player's missile or craft it works on, in hull points
    /// (the flat world's turret does 25, 0x19; a target is gone at its hull times
    /// `damage_per_hull`). 0: no turret thinks, and a script that asks for it is refused.
    int turret_damage = 0;

    // Maneuvering thrusters (off by default: `wide_world::player_thrusters` is not read). They work
    // in a fight whose player flies by thrust (`thrust_accel` above 0) and are scaled by the
    // working power cells as the thrust is (`thrust_power_ref`).
    /// The force of the sideways thrusters (mass units times fine units a frame squared): the
    /// player's velocity changes along its own right axis by this over its mass (`player_mass`) in
    /// a frame. 0: no sway.
    int thruster_sway = 0;
    /// The same for the thrusters along the player's own up axis. 0: no heave.
    int thruster_heave = 0;
    /// The same for the surge thrusters along the player's own nose: a burst forward or astern
    /// (the main drive cannot go astern; the burst can). 0: no surge.
    int thruster_surge = 0;
    /// The angular acceleration of the roll thrusters about the nose, in the units of `hold_torque`
    /// (sixteenths of a 16-bit angle unit a frame, each frame). 0: no roll.
    int thruster_roll = 0;
    /// The most speed (speed units) a thruster raises the player's velocity to along its axis;
    /// a speed already past it is neither raised nor lowered by pushing the same way. 0: the
    /// player's top speed.
    int thruster_top = 0;
    /// The frames a thruster takes to go from no force to its whole force while its key is held
    /// (the force rises by an equal share each frame; letting go ends the push at once, and the
    /// speed it gave fades as `thruster_settle` says). The roll thrusters ease in the same way.
    /// 0: the whole force from the first frame.
    int thruster_ramp = 0;
    /// With the flight assist on: how much of the speed the thrusters have given (a burst) the
    /// assist takes off each frame once the thruster is let go, in thousandths of what is left of
    /// it (at least one fine unit a frame, so it comes to rest). The burst's speed is the assist's
    /// goal along with the throttle's, so the ship keeps its momentum and the assist does not match
    /// it away at once. 0: the assist takes it off by its whole thrust, as it always did.
    int thruster_settle = 0;

    // Throttle feel (off by default; with `thrust_accel`).
    /// With the flight assist on: the most speed (fine units a frame: 32 are a speed of 1) the
    /// assist takes off the player's speed along the nose in a frame while the throttle asks for
    /// less than the ship has, so that a lowered throttle (even to nothing) leaves the ship its
    /// forward momentum until the retro thrusters have caught up, and a stop comes gently. It is
    /// held to the thrust itself. 0: the assist matches the speed to the throttle's by its whole
    /// thrust, as it always did.
    int throttle_catch_up = 0;
    /// The frames the engines take to reach their whole thrust while more speed is asked for than
    /// the ship has (with the assist off: while the throttle is above 0). The thrust rises by an
    /// equal share each frame and starts again from the first share after a frame in which no
    /// more was asked. 0: the whole thrust at once, as it always was.
    int throttle_spool = 0;

    // What a blow that does harm shows and does (all off by default: a hit is as it was).
    /// 1: the world keeps a record of each blow that struck a body (a bolt, a missile, a ram, a
    /// beam, a ray: where it struck, what it did, how hard) for the screen to show as it likes
    /// (`fight_sim::strikes`). The record is not part of the fight's hash.
    int hit_effects = 0;
    /// With `hit_effects`: the damage at which the shake a blow gives the flown ship is as strong
    /// as `shake_most` (a lesser blow shakes from `shake_least` up to it in a straight line; a
    /// shot, a ray or a beam that the shields turn aside shakes nothing). 0: only a ram shakes.
    int hit_shake = 0;
    /// With `hit_effects`: how much a blow that does harm pushes the ship, in thousandths of a
    /// speed unit for each point of damage (at its place of striking along the blow, or against its
    /// nose for one that has no place: a beam from the front pushes it back), unless the blow
    /// carries a momentum of its own (`bolt_mass`, `missile_mass`). 0: no push.
    int hit_nudge = 0;

    // Thrusters of the craft that is flown (off by default: `wide_world::craft_thrusters` is not
    // read). They work in a fight whose player flies by thrust, on the craft the player has gone
    // out in (the fighter), by the same orders, `thruster_ramp` and `thruster_settle` as the
    // tug's. A craft has no power cells to scale them: each number is the whole push in fine
    // units a frame (32 are a speed of 1), on top of the speed its throttle gives.
    /// The sideways push of a flown craft's thrusters. 0: no sway.
    int craft_thruster_sway = 0;
    /// The push along the craft's own up axis. 0: no heave.
    int craft_thruster_heave = 0;
    /// The push along the craft's nose, ahead or astern. 0: no surge.
    int craft_thruster_surge = 0;
    /// The angular acceleration about the craft's nose, in the units of `thruster_roll`. 0: no
    /// roll.
    int craft_thruster_roll = 0;
    /// The most speed (speed units) the thrusters of a craft raise its burst to along an axis.
    /// 0: `thruster_top`, or the craft's own top speed where that is 0 too.
    int craft_thruster_top = 0;

    /// Which numbers the game gave in its file (the loader's concern): one bit each, in the order
    /// of `fight_world_fields()` (which is not the struct's), the first 64 in
    /// `given` and those after them in `given_more` (its bit 0 is the 65th).
    std::uint64_t given = 0;
    std::uint64_t given_more = 0;

    friend bool operator==(const fight_world&, const fight_world&) = default;
};

/// One of the numbers as a file gives it: its name, where it is kept, and its range.
struct fight_world_field {
    const char* key;
    int fight_world::* member;
    int least, most;
};

/// Every number a file may give.
std::span<const fight_world_field> fight_world_fields();

} // namespace starspeed::games::combat
