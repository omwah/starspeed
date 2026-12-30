# The wide world

*Experimental.* A pack's fights are flown in the wide world, a world made for games of their own; the original
games' world (places of 16 bits that wrap round, ships that move only along their nose, what a ship runs into stops it
dead or throws it back) is theirs alone. A pack that has fights gives `rules/fight_world.json` with `"world": "wide"`,
and its fights are flown there:

- places are whole numbers of 32 bits (a fine unit is 1/256 of a unit, and the world is about 4 million units across),
  so nothing wraps and a ship 100,000 units off is seen and aimed at where it is;
- a body has an attitude that can point anywhere, and a velocity that is its nose times its speed **plus a drift**:
  what a bump gave it carries on until the body thrusts (see [inertia](#inertia));
- ships and the player's craft are solid: they are bumped apart, however fast they go, with an impulse that turns
  them a little and costs hull when it is hard (see [contacts](#how-contacts-resolve));
- a shot cannot pass through a thin hull at any speed.

The file is read only from the pack itself (a mod cannot change it). A pack whose file says `"world": "narrow"` is
refused at start, naming the file. A pack that does not give the file flies no fight and has no cockpit (not even to
travel in): `starspeed-pack check` says so for a pack with `fights` and `ship`. A pack with no fights may leave the file
out (or give it, for its 3D scenes).

```json
{
  "world": "wide",
  "restitution": 300,
  "thrust_cancel": 800,
  "drift_decay": 0
}
```

Every key but `world` may be left out; a key left out has the default below. The file is refused, naming it and the
key, for a key that is not here, a value that is not a whole number within its range (the error says the range),
`shake_least` above `shake_most`, or numbers given with `"world": "narrow"` (which a pack may not give anyway). The [schema](../schemas/fight_world.schema.json)
lists them.

A wide pack is also refused at start, naming the file, when:

- a species that fights (one whose entry in `species.json` has a `fight`) has no rules for the wide world. A species
  made by the program's own rules for the original games (or built from the player's data files) has none; a species
  written in a mod's Lua flies the wide world when its script and the species beneath it do;
- `rules/fight_shape.json` gives more than 64 `objects`.

## Units

| Quantity | Unit |
|---|---|
| place, drift | fine units: 1/256 of a unit (a drift is fine units a frame) |
| speed (`scrape_speed`, `damage_ref_speed`, ...) | the fight's speed units, as `speed` is everywhere: a frame moves a body `speed * 4 * 8` fine units at the usual four ticks to a frame, exactly |
| angle (`spin_cap`, `want_yaw`, `turn_rate`) | 16-bit units of a turn: 65536 to the turn, as the species' scripts count them |
| `restitution`, `friction`, `spin_scale` | per mille (300 is 0.3) |
| mass | whole numbers from 1 to 65535; a ship that gives none has its hull for a mass |
| time | frames (15 to the second) |

Everything is whole numbers, so a fight comes out the same on every machine.

## The keys

Moving and cutting a frame into parts:

| Key | Meaning | Range | Default |
|---|---|---|---|
| `substeps_most` | a frame is cut into at most this many parts so that nothing passes through a body | 1 to 256 | 32 |
| `pair_steps_most` | a pair that would need more parts than that is tested at this many places along the frame at most, for the pair alone | 1 to 65536 | 4096 |

How two bodies bump:

| Key | Meaning | Range | Default |
|---|---|---|---|
| `restitution` | how much of the closing speed comes back (per mille) | 0 to 1000 | 300 |
| `friction` | how much of a bump's push along the hull is lost to sliding (per mille) | 0 to 1000 | 100 |
| `scrape_speed` | sliding faster than this scrapes (speed units) | 0 to 32767 | 90 |
| `spin_scale` | how much a bump off the centre turns a body (per mille) | 0 to 1000 | 250 |
| `spin_cap` | the most a bump turns a body about one axis, in 16-bit angle units a frame; 160 is about 0.88 degrees a frame. 0: bumps give no spin (there is no setting for a bump with no cap: the cap also holds the total spin a body can have about an axis, so that a body that is struck again and again, with the decay off, stays within it) | 0 to 32767 | 160 |
| `spin_decay_frames` | a spin dies away with this time constant, in frames. 0: it never dies away, and a spinning body keeps its angular rate and axis until something bumps it (an exact integer rate, so it does not drift: see `spin_cap` for the one limit) | 0 to 10000 | 17 |

Rigid bumps (see "Rigid bumps" below):

| Key | Meaning | Range | Default |
|---|---|---|---|
| `rigid_contacts` | 1: a bump is that of two rigid bodies; `spin_scale` is then ignored. 0: the scaled kick above | 0 to 1 | 0 |
| `rigid_spin_cap` | with `rigid_contacts`, in place of `spin_cap`: the most a bump turns a body about one axis, and the most a body's spin about one axis can be, in 16-bit angle units a frame (400 is about 2.2 degrees a frame, 33 degrees a second at 15 frames a second). A bump that would turn a body by more is worked out again with that body's inertia raised until it turns by this much (see below). 0: `spin_cap` | 0 to 32767 | 0 |
| `spin_about_centre` | where a body's attitude pivots: 0 about its origin; 1 its spin pivots it about its centre of mass and a turn it is asked for about its origin; 2 every turn about its centre of mass (see "Where a body turns") | 0 to 2 | 0 |
| `hold_torque` | the attitude hold (see "Attitude hold"): the most a ship's flight assist changes its spin about one axis in a frame, in sixteenths of a 16-bit angle unit (16 is one unit, as `spin_cap` counts). 0: no hold, a spin goes only by `spin_decay_frames` | 0 to 1000000 | 0 |
| `hold_mass_ref` | with `hold_torque`: the mass at which a ship has the whole torque; a ship of mass `m` has `hold_torque * hold_mass_ref / m`. 0: every ship has the whole torque | 0 to 65535 | 0 |
| `hold_power_ref` | with `hold_torque`: the power capacity (the player's top speed) at which the player's ship has the whole torque; with power `p` it has `hold_torque * min(p, hold_power_ref) / hold_power_ref`. 0: no tie to power | 0 to 32767 | 0 |
| `thrust_accel` | the player's thrust (see "Thrust and the flight assist"): the most its engines change the player's velocity in a frame, in fine units a frame (a speed of 1 is 32 of them). 0: the speed-set flight, the throttle setting a speed along the nose | 0 to 1000000 | 0 |
| `thrust_power_ref` | with `thrust_accel`: the power capacity (the player's top speed before `player_speed_percent`) at which the engines have the whole thrust; with power `p` they have `thrust_accel * min(p, thrust_power_ref) / thrust_power_ref`. 0: no tie to power | 0 to 32767 | 0 |
| `player_speed_percent` | the player's top speed in a fight as a percent of its ship's power (the power the working parts give). Only the player's ship has it: a launched craft and the other ships keep their own speeds. `thrust_power_ref` and `hold_power_ref` stay in the ship's power, so this changes the top speed and not the thrust or the torque; the cockpit's speed slider shows the speed at the same share, so its `full` stays in power too | 1 to 1000 | 100 |
| `pace_percent` | how fast the fights are: speeds, accelerations and the distances flown over are taken at this percent ([more](#the-pace-of-a-fight)) | 50 to 400 | 100 |
| `ship_speed_percent` | how fast every ship flies, in percent of what the files give: the player's top speed, thrust and retro catch-up, each launched craft's speed, top speed and acceleration, the recall's and the Wingman's speeds, and a Lua species' own ships (`fight.ship_speed`); not shots, turns, the thrusters or any distance ([more](#every-ship-faster)) | 1 to 5000 | 100 |
| `reverse_fraction` | with `thrust_accel` and the assist off: per mille of the thrust the engines have pointing backward, used with the throttle at its least to take off forward motion along the nose. 0: none | 0 to 1000 | 0 |
| `bolt_mass` | the mass of a bolt in thousandths of a mass unit; a bolt that strikes gives the body its momentum (see "Shots, blasts and recoil"). 0: none | 0 to 1000000 | 0 |
| `blaster_bolt_mass` | the mass of a bolt of the blasters of a launched craft that is flown (a fighter), in the same thousandths: its recoil and the push on what it strikes follow from it. Damage, speed, life and all other bolts are the same. 0: `bolt_mass` | 0 to 1000000 | 0 |
| `missile_mass` | the same for a missile a ship launches (its strike and its recoil), and the mass the launched body has from then on, in whole units (rounded, at least 1): its recoil, a bump and a blast of its own all use that one mass, so momentum is kept through them. A pod or a probe is put out, not fired: it gives no recoil, its strike gives nothing and it has its own mass as it was. 0: none | 0 to 1000000 | 0 |
| `recoil_fraction` | per mille of the momentum of what a ship fires or launches that the ship takes back, the other way. Needs `bolt_mass` or `missile_mass`. 0: none | 0 to 1000 | 0 |
| `craft_recoil_centre` | 1: the recoil of the guns of a launched craft that is flown (a fighter) acts through its centre of mass, so it pushes the craft back along its nose and does not turn it; a ship's and the player's recoil stays where the shot is made. 0: all at the muzzle | 0 or 1 | 0 |
| `blast_impulse` | a destroyed body pushes the bodies near it away: at its middle its mass times this many thousandths of a speed unit. Needs `blast_radius`. 0: none | 0 to 100000 | 0 |
| `blast_radius` | the reach of that push, in whole units | 0 to 32767 | 0 |
| `blast_by_size` | 1: a body smaller than the player's ship takes less of a blast, by the square of its radius | 0, 1 | 0 |
| `damage_by_energy` | 1: a ram costs by the energy its bump takes out of the pair (see "Shots, blasts and recoil"). 0: by the closing speed squared and the reduced mass | 0 to 1 | 0 |
| `gravity_constant` | the constant of gravity in thousandths, in whole units, mass units and frames (see "Gravity"): a body pulls another by `constant / 1000 * mass / distance^2`. 0: no gravity | 0 to 1000000 | 0 |
| `gravity_feel` | with `gravity_constant`: which bodies feel the pull, the bits added: 1 ships (the player's too), 2 craft, 4 shots | 0 to 7 | 3 |
| `gravity_reach` | with `gravity_constant`: the farthest a pull reaches, in whole units (a body of the sky farther off than this pulls nothing either). 0: no limit | 0 to 8388607 | 0 |
| `gravity_between` | with `gravity_constant`: 1: the bodies that feel the pull pull each other too, by their mass. 0: only the scenery pulls | 0 to 1 | 0 |
| `gravity_through_thrust` | with `gravity_constant`: 1: what the pulls add to a body's velocity is kept apart (`fall`) from the drift that `thrust_cancel`, `drift_decay`, `unpowered_drift_decay` and the player's flight assist act on, so engines do not cancel gravity for nothing (see "Gravity"). 0: they act on the whole drift | 0 to 1 | 0 |
| `leash_banner` | 1: the console says so when the craft the player flies first strays farther than `come_home_distance` (`fight.json`) from the ship on any axis and the ship's leash turns it back, and again only after it has come back inside (the words are `leash` in `fight_words.json`). 0: silent | 0 to 1 | 0 |
| `recall_frames` | above 0: the recall key (`flight.missile_return`) flies the craft into its bay instead of removing it (see "Recalling a craft"): the most frames the recall may take. 0: no recall, the key removes the craft at once | 0 to 30000 | 0 |
| `recall_speed` | with `recall_frames`: the speed of the approach from afar, against the ship's velocity (speed units, no more than the craft's top speed) | 1 to 255 | 200 |
| `recall_close_speed` | with `recall_frames`: the speed against the bay at its mark (speed units; the approach slows toward it, a unit of speed less for each four units of distance). Not above `recall_speed` | 1 to 255 | 8 |
| `recall_tolerance` | with `recall_frames`: how near its bay's mark (whole units) the craft must be, and lined up with the ship, to be taken aboard | 1 to 2000 | 40 |
| `recall_standoff` | with `recall_frames`: how far below the bay (whole units, ship's axes) the craft first flies to before it rises into the bay. 0: straight to the bay | 0 to 4000 | 600 |
| `gunner_reach` | Above 0: the ship's turret fights by itself while the player is not in it, where the ship's shape names a part that does it (the turret role's `mind`) and that part works (see "A turret that works by itself"): how far, in whole units to the target's surface, it takes a target. 0: it does not | 0 to 32767 | 0 |
| `gunner_turn` | with `gunner_reach`: how far its aim turns in a frame on each axis (65536 to a full turn) | 1 to 16384 | 256 |
| `gunner_error` | with `gunner_reach`: the most its aim is off on each axis (65536 to a full turn) | 0 to 8192 | 0 |
| `gunner_error_frames` | with `gunner_error`: how many frames an error is kept before another is drawn | 1 to 1000 | 15 |
| `gunner_settle_frames` | with `gunner_reach`: how many frames it waits on a new target before it fires | 0 to 1000 | 0 |
| `gunner_fire_within` | with `gunner_reach`: it fires only when its aim is within this of where it means to aim, on each axis | 1 to 16384 | 512 |
| `gunner_lead` | with `gunner_reach`: how much of the target's own movement it aims ahead by, in a hundred | 0 to 100 | 100 |
| `gunner_wait_frames` | with `gunner_reach`: how many frames pass between two of its volleys | 1 to 1000 | 6 |
| `craft_station` | above 0: a fighter craft the player has flown and left comes back and keeps a place this far, in whole units, from the ship's middle, going with the ship, while the ship's working fighter mind is not flying it at a target; it does not fire (see "A fighter that is left"). Without that mind, or at 0: it flies on as it was | 0 to 8000 | 0 |
| `wingman_range` | Above 0: a launched fighter craft flies and fights by itself while the player does not have its view, where the ship's shape names a part that does it (the fighter role's `mind`) and that part works (see "A fighter that flies by itself"): how far, in whole units from the ship to the target's surface, it takes the player's chosen target. 0: it does not | 0 to 32767 | 0 |
| `wingman_guard` | with `wingman_range`: with no chosen target, how near the ship a ship that can move must come to be attacked | 0 to 32767 | 0 |
| `wingman_fire_range` | with `wingman_range`: how near the craft the target must be for it to fire | 1 to 32767 | 2000 |
| `wingman_clear` | with `wingman_range`: the gap from a ship ahead of the craft at which it breaks off, so that it does not ram | 0 to 8000 | 600 |
| `wingman_speed` | with `wingman_range`: the most speed it flies the craft at; 0: the craft's top speed | 0 to 32767 | 0 |
| `wingman_turn` | with `wingman_range`: how far it turns the craft in a frame on each axis (65536 to a full turn), no more than the craft's own turn | 1 to 16384 | 256 |
| `wingman_error` | with `wingman_range`: the most its aim is off on each axis (65536 to a full turn) | 0 to 8192 | 0 |
| `wingman_error_frames` | with `wingman_error`: how many frames an error is kept before another is drawn | 1 to 1000 | 15 |
| `wingman_settle_frames` | with `wingman_range`: how many frames it waits on a new target before it fires | 0 to 1000 | 0 |
| `wingman_fire_within` | with `wingman_range`: it fires only when its aim is within this of where it means to aim, on each axis | 1 to 16384 | 512 |
| `wingman_lead` | with `wingman_range`: how much of the target's movement it aims ahead by, in a hundred | 0 to 100 | 100 |
| `wingman_wait_frames` | with `wingman_range`: how many frames pass between two of its volleys | 1 to 1000 | 12 |
| `wingman_tug_look` | Above 0: while the player flies a fighter craft, the part that flies fighters (the fighter role's `mind`) holds the ship (see "The ship held while a fighter is flown"): how many frames ahead it looks for a ship, or a solid body of scenery, that would run into it. 0: the ship coasts | 0 to 600 | 0 |
| `wingman_tug_room` | with `wingman_tug_look`: the room, in whole units, it wants between the two sizes as something passes | 0 to 8000 | 0 |
| `wingman_tug_react` | with `wingman_tug_look`: how many frames it takes to act on something in the way, or on bolts coming near | 0 to 600 | 0 |
| `wingman_tug_turn` | with `wingman_tug_look`: how far it turns the ship in a frame on each axis (65536 to a full turn), no more than the ship's own turn | 1 to 16384 | 256 |
| `wingman_tug_error` | with `wingman_tug_look`: the most the way it takes out of danger is off (65536 to a full turn) | 0 to 8192 | 0 |
| `wingman_tug_speed` | with `wingman_tug_look`: the speed it weaves at, and twice the most it flies back at; 0: the ship's top speed | 0 to 32767 | 0 |
| `wingman_tug_home` | with `wingman_tug_look`: how far, in whole units, from the place the ship was left it may be before it flies back there | 0 to 32767 | 0 |
| `wingman_tug_near` | with `wingman_tug_look`: a bolt that would pass this near the ship (whole units beyond its radius) sets it weaving; 0: it does not weave | 0 to 8000 | 0 |
| `wingman_tug_weave_frames` | with `wingman_tug_near`: how many frames it goes on weaving after the last such bolt | 0 to 10000 | 45 |
| `wingman_tug_loop` | with `wingman_tug_near`: half the width, in whole units, of the loop it weaves in round the place the ship was left | 1 to 32767 | 600 |
| `turret_damage` | what one hit of a turret does to the player's missile or craft it works on (the flat world's turret does 25); the target is gone at its hull times `damage_per_hull` (see "Turrets"). 0: no turret thinks | 0 to 10000 | 0 |
| `thruster_sway` | the force of the sideways maneuvering thrusters (mass units times fine units a frame squared): the player's velocity changes along its own right axis by this over `player_mass`, with the power cells' share as the thrust has. Needs `thrust_accel` (see "Maneuvering thrusters"). 0: none | 0 to 10000000 | 0 |
| `thruster_heave` | the same along the player's own up axis. 0: none | 0 to 10000000 | 0 |
| `thruster_roll` | the angular acceleration of the roll thrusters about the nose, in the units of `hold_torque` (sixteenths of a 16-bit angle unit a frame, each frame). 0: none | 0 to 100000 | 0 |
| `thruster_surge` | the same along the player's own nose: a burst forward or astern (the main drive cannot go astern; the burst can). It does not touch the throttle. 0: none | 0 to 10000000 | 0 |
| `thruster_top` | the most speed (speed units) sway, heave and surge raise the velocity to along their axis. 0: the player's top speed | 0 to 32767 | 0 |
| `thruster_ramp` | the frames a thruster takes to go from no force to its whole force while its key is held (the roll thrusters too); letting go ends the push at once. 0: the whole force from the first frame | 0 to 1000 | 0 |
| `thruster_settle` | with the flight assist on: how much of the speed the thrusters gave the assist takes off each frame once they are let go, in thousandths of what is left of it (at least one fine unit a frame). 0: the assist takes it off by its whole thrust | 0 to 1000 | 0 |
| `throttle_catch_up` | with the flight assist on: the most speed (fine units a frame, 32 are a speed of 1) the assist takes off the speed along the nose in a frame while the throttle asks for less than the ship has, so a lowered throttle leaves it its momentum and a stop is gentle (see "Throttle feel"). Held to the thrust. 0: the whole thrust, as it was | 0 to 100000 | 0 |
| `throttle_spool` | the frames the engines take to reach their whole thrust while more speed is asked for (with the assist off, while the throttle is above 0). 0: the whole thrust at once | 0 to 1000 | 0 |
| `hit_effects` | 1: the fight keeps a record of each blow that struck a body (a bolt, a missile, a ram, a beam, a ray: where, what it did, how hard) for the screen to show; see "What a blow shows" below and `rules/fight_effects.json`. The record is not part of the fight's hash. 0: none | 0 or 1 | 0 |
| `hit_shake` | with `hit_effects`: the damage at which the shake a blow gives the flown ship is as strong as `shake_most` (a lesser blow shakes from `shake_least` up to it, in a straight line, for `shake_frames`). A blow the shields turn aside shakes nothing. 0: only a ram shakes | 0 to 32767 | 0 |
| `hit_nudge` | with `hit_effects`: how much a blow that does harm pushes the ship, in thousandths of a speed unit for each point of damage, at its place of striking and along the blow (a beam that has no place pushes along the nose: from the front it pushes back). A blow that carries a momentum of its own (a shot with a `bolt_mass` or `missile_mass`) or is a ram pushes as it always did, with no nudge on top. 0: no push | 0 to 100000 | 0 |
| `craft_thruster_sway` | the sideways push of the thrusters of the craft that is flown (the fighter), in fine units a frame (32 are a speed of 1), on top of the speed its throttle gives; needs `thrust_accel`, and works with the tug's own orders, `thruster_ramp` and `thruster_settle` (see "The flown craft's thrusters"). 0: no sway | 0 to 100000 | 0 |
| `craft_thruster_heave` | the same along the craft's own up axis. 0: no heave | 0 to 100000 | 0 |
| `craft_thruster_surge` | the same along the craft's nose, ahead or astern. 0: no surge | 0 to 100000 | 0 |
| `craft_thruster_roll` | the angular acceleration of the craft's roll thrusters about its nose, in the units of `thruster_roll`. 0: no roll | 0 to 100000 | 0 |
| `craft_thruster_top` | the most speed (speed units) the craft's thrusters raise their burst to along an axis. 0: `thruster_top`, or the craft's own top speed where that is 0 too | 0 to 32767 | 0 |
| `sky_bodies` | the most bodies of sky a fight may hold: a world or a sun at its true size and distance, kept outside the fight's integer space (see "Sky"). 0: none | 0 to 8 | 0 |
| `scenery_bodies` | the most bodies of scenery a fight may hold (a world, a sun, a ring, a second body). A scenery body is placed by the game, has a size and a keep-out sphere that ships and craft slide along, and is never a target, a radar contact, struck by a shot or removed when the fight ends. 0: none | 0 to 16 | 0 |
| `gyro_terms` | 1: a ship's or craft's spin precesses as a free rigid body's does (see "Gyroscopic terms"): a long hull spun about its middle axis flips over and over, and the energy and the angular momentum of a spin are kept. 0: a spin is the same every frame | 0 to 1 | 0 |
| `contact_points` | with `rigid_contacts`: the most points a bump is worked out over, counting the deepest (see "Contact points"). 0 or 1: the one point of the deepest pair of boxes. 5 holds the middle and four corners of a rectangular patch | 0 to 8 | 0 |
| `part_mass` | 1: the boxes of a model weigh what the model gives each (`mass` of a box in `content/hit_boxes.json`; the box's volume where it gives none), and a body that loses a box (`lose_part`) loses its share of mass, with its centre of mass and radii of gyration following the boxes left (see "Part masses"). 0: every box weighs its volume, a body keeps all its boxes | 0 to 1 | 0 |

Inertia:

| Key | Meaning | Range | Default |
|---|---|---|---|
| `thrust_cancel` | while a body thrusts, its drift is cancelled by this much each frame (fine units a frame) | 0 to 1000000 | 800 |
| `drift_decay` | while it does not, its drift shrinks by this much each frame; 0 is true inertia: it never does | 0 to 1000000 | 0 |
| `unpowered_drift_decay` | while a body that cannot thrust (its top speed is 0) does not, its drift shrinks by this much each frame when that is more than `drift_decay`; 0: like any other | 0 to 1000000 | 0 |

What a ram costs:

| Key | Meaning | Range | Default |
|---|---|---|---|
| `damage_ref_speed` | the closing speed at which a ram of the reference masses costs `damage_ref` (speed units) | 1 to 32767 | 740 |
| `damage_ref` | the points of damage at that speed | 0 to 32767 | 80 |
| `damage_cap` | the most one ram costs | 0 to 32767 | 120 |
| `damage_floor_speed` | below this closing speed a ram costs nothing | 0 to 32767 | 220 |
| `damage_ref_mass` | the reduced mass `damage_ref` is for (a 512 and a 3200 body make 441) | 1 to 65535 | 441 |

Who bumps, and how often it counts:

| Key | Meaning | Range | Default |
|---|---|---|---|
| `bump_rest_frames` | a pair that has bumped does not cost, sound or count again for this many frames | 1 to 1000 | 30 |
| `player_mass` | the mass of the player's ship | 1 to 65535 | 512 |
| `ship_ship` | 1: ships bump each other and take damage from it; 0: only the player's side bumps | 0 to 1 | 1 |

What a bump sounds like:

| Key | Meaning | Range | Default |
|---|---|---|---|
| `bump_sound` | the sound of a bump (a number of the species' sounds; -1: none) | -1 to 255 | 10 |
| `heavy_sound` | the sound of a bump whose impulse is above `heavy_impulse` (-1: the bump's own sound) | -1 to 255 | -1 |
| `scrape_sound` | the sound of a scrape (a number of the species' sounds), at most once in eight frames while it lasts; -1: none | -1 to 255 | -1 |
| `heavy_impulse` | what makes a bump heavy (mass times fine units a frame) | 0 to 1000000000 | 0 |

Shots and blasts (both off by default):

| Key | Meaning | Range | Default |
|---|---|---|---|
| `shots_inherit_velocity` | 1: a bolt or missile fired from a ship starts with the shooter's velocity (its nose times its speed, plus its drift) added to its own, so that it moves at the shooter's velocity plus its muzzle velocity in the world's axes, and an unguided shot keeps that drift for its whole life (it is never thrust-cancelled or decayed). A guided craft (a homing missile), and any craft the player launches (flown at its throttle, armed or not), has an engine of its own: it starts with the same velocity, but its thrust cancels the inherited drift as it does any craft's, so its steering is not fighting a sideways velocity it cannot null, and with its engines stopped it does not go on with the ship's velocity. 0: a shot moves at its own speed alone | 0 to 1 | 0 |
| `explosion_keeps_velocity` | 1: the blast of a destroyed body goes on with the body's velocity for its whole life (never cancelled or decayed). 0: it stops where the body was | 0 to 1 | 0 |

A ship that flies along its nose fires along its nose with `shots_inherit_velocity` on, so the sights are as true as
before; a ship that is drifting (after a bump, say) fires shots that go on along the drift as well, and the sights, which
point the nose at the target's place, do not lead for it.

What a bump throws off. A bump that costs something, or whose impulse is above `heavy_impulse` (when that is more
than 0), throws sparks, once in the pair's rest window:

| Key | Meaning | Range | Default |
|---|---|---|---|
| `debris_most` | the most sparks one bump throws (a harder bump throws more, from 1 up to this); 0 turns debris off | 0 to 64 | 0 |
| `debris_life` | how many frames a spark lasts, give or take 5 | 1 to 1000 | 15 |
| `debris_speed` | the spread of a spark's flight on each axis, around the velocity of one of the two bodies (speed units) | 0 to 32767 | 300 |
| `debris_model` | the model of a spark (an object of the game's own models) | 0 to 127 | 5 |

A spark is a free-flying object with no weight in the fight: it hits nothing and costs nothing. Sparks are made only
into free places of the fight's table (`objects` of `rules/fight_shape.json`, at most 64), and only while at least 8 places stay free afterwards, so that a spark never
takes the place of a ship. With `debris_most` 0 (the default) a fight draws no random numbers for debris and is as it
would be without the keys.

A scrape is a sliding contact faster than `scrape_speed`: the `impact` event then has bit 8 set (and the body's last
bump says so). A pack's sound for it is `scrape_sound`, played at most once in eight frames while the scrape lasts
(-1: none).

The `impact` event is sent for every frame the player's ship or craft is in contact with something. Its bits 0 to 7
are the strength (0 to 255), bit 8 says the two slid along each other, bit 9 that the bump cost something, and bit 10
that the world announced the bump: the first of the pair's rest window, or a ram that costs after earlier bumps of the
window that did not. The sounds, the sparks and the picture's shake follow the announced bumps; a ship that thrusts
against a hull sends an impact each frame and none of them is announced after the first.

A spark is seen for its whole life: `debris_life` frames, give or take 5, at least 1. The sparks slow to a stop by
`unpowered_drift_decay`, as they cannot thrust (their top speed is 0), when a pack gives that number.

What a blow does to the picture, when the player's ship or craft is struck:

| Key | Meaning | Range | Default |
|---|---|---|---|
| `shake_least` | the amplitude of the shake of the lightest blow, in pixels of the screen's own space (the layout's `space`: 320 by 200 for the original games' cockpit, whatever size a pack's layout gives) | 0 to 255 | 4 |
| `shake_most` | the amplitude of the shake of the hardest blow, in pixels of the same space (not below `shake_least`) | 0 to 255 | 24 |
| `shake_frames` | how many frames a shake lasts (0: a blow does not shake the picture, and the original games' shake along the rows is kept for rams and bumps) | 0 to 100 | 8 |

The whole screen moves, on both axes, by an amplitude of `shake_least + (shake_most - shake_least) * strength / 255`
pixels, where the strength is the closing speed over twice `damage_ref_speed` (at most 255). The amplitude falls in a
straight line to nothing over `shake_frames` frames. The picture goes to and fro on each axis by a fixed pattern
counted in frames (the two axes have different beats, so it does not run along a line); the first jolt goes away from
the blow, to the left of a blow from the right and down from a blow from above. Only an announced bump (bit 10 of
the `impact` event) with a closing speed of at least `damage_floor_speed` starts a shake, so that a ship pushing
against a hull gives one shake in each rest window and not one at every frame. A harder blow replaces a weaker shake
under way, a weaker one does not cut a harder one short. A scrape alone only makes its sound. A hit by a beam in the
same frame as a ram shakes by the larger of the two, once. The edge the picture
leaves open is black. A ram's cost is shown by the panels and the hull bar, as before, and the shake is not repeated by
the hit.

## Where a body turns

A body's place is its origin (where its model's axes cross), and the rigid bump takes its arm from its centre of
mass, which is somewhere else in a lopsided ship (a tug's is about 33 units from its origin, a long hammer's about
145). With `spin_about_centre` at 0 (the default) the attitude turns about the origin, so a spinning body's centre of
mass moves on a circle of the radius of that offset instead of a straight line, and the velocity the bump sees is
not the one the body has. With 1 the spin turns the body about its centre of mass: each part of a frame moves the
origin by the difference of the centre of mass's offset (the shape's centre turned by the attitude) before and after
the spin's share of the turn, in whole numbers, so the centre of mass keeps its straight line to the rounding of one
rotation (a few 1/256 units) however long the spin goes on. The attitude itself is the same as with 0. A turn that
is asked for (a pilot's controls, an AI's `want_yaw`, the bank) still pivots about the origin with 1, as it does
for the flown ship's eye and guns, which are measured from the origin; with 2 it pivots about the centre of mass
as well. A body whose centre of mass is its origin is not moved by either. The spin is not tracked between the parts
of a frame at the places where a fast pair is tested between them: those use the origin's straight run, which is off
by the shift of a part at most.

## Rigid bumps

With `rigid_contacts` at 0 (the default) a bump turns a body by a scaled share of the impulse's moment
(`spin_scale`), as above. With 1 a bump is that of two rigid bodies, and a hit at the end of a long body gives the
shove and the spin that physics gives:

- The speed of a body at the contact point is its velocity plus its spin crossed with the arm from its centre of
  mass, so a body that spins into another (or into a wall) strikes it, and a point that moves away from a hull while
  the body drifts toward it does not. The closing speed (and so the damage, `damage_ref` times the square of the
  closing speed over `damage_ref_speed`, and the shake) and the scrape are those of the contact point.
- A turn the body is asked to make in the frame (its pilot's or script's yaw, pitch and roll, not its spin) carries the
  contact point too, as a motion no bump can change (the body is as heavy as it needs to be to keep it): a hammer
  swung at a still ship strikes it with the speed of its swinging nose. The arm of that term runs from the origin
  (`spin_about_centre` 0 and 1) or from the centre of mass (2). A body that is asked nothing is bumped as before.
- The impulse is `(1 + restitution) * closing / K`, where `K` is the sum over the two bodies of
  `1/mass + (arm x normal) . I^-1 (arm x normal)`: a hit off the centre of a body is shared with its turning, so it
  shoves less and spins more than a hit through the centre.
- Each shape has a centre of mass and an inertia about each of its own axes through it. The boxes of the shape are
  taken as solid and equally dense (a box weighs as its volume), the inertia is the sum of each box's inertia about its
  own middle and the parallel-axis term for its distance, and only the diagonal is kept (the products of inertia are
  left out: ships' hulls are nearly symmetrical about their axes). The arm is measured from the centre of mass.
  A body's position is that of its origin, which the world moves by the body's velocity: a shape whose centre of mass
  is far from its origin is not quite consistent, so keep a shape's origin near its middle.
- The impulse is applied as a change of velocity (`J / mass`) and a change of spin (`I^-1 (arm x J)`); there is no
  scale. `spin_scale` is ignored. A bump that gives a body no spin (`spin_cap` 0) leaves the body's turning out of
  its effective mass too, as though it could not turn. `spin_cap` (or `rigid_spin_cap`, when it is given) still holds the
  change of spin of one bump about each axis, and the total spin of a body about each axis; `spin_decay_frames` still
  makes a spin die away. A spin that does not die away (a large
  `spin_decay_frames`) leaves a body tumbling for a long time after a hard hit: pick the decay for the look you want.
- Friction is a second impulse along the contact point's sliding after the normal one, with the effective mass of
  that direction, held to `friction` times the normal impulse and to the impulse that would stop the sliding, so
  that it only ever takes energy away.

Total energy (linear and rotational) never rises in a bump, up to rounding, and `restitution` 1000 keeps it;
linear momentum is kept to within the two masses a bump. Angular momentum about any point is kept to the rounding only
in a bump that no cap holds (neither the bump's own turn nor a body's total spin is over `spin_cap`, or
`rigid_spin_cap`); in a bump the cap holds it is kept for the raised inertia only (below), and the spin that dies away
(`spin_decay_frames`) and the turn a ship is asked to make (its yaw, pitch and roll) are not part of the bump's
balance at all.

When the cap holds (the bump would turn a body about one axis by more than `spin_cap`, or `rigid_spin_cap` when it is
given), the bump is not the free one with a clipped turn, which would push as if the body turned freely and then not
let it turn. It is worked out again with the inertia of the body that would turn too far raised, in the same
proportion about all three axes, until its largest axis turns by the cap and no more (and the other body's too if it is
over: raising one makes the other turn more). The contact points then part at `restitution` times the speed they
closed at, as in a free bump; the shove is harder (a body that turns less gives the other a harder push) and the
turn is smaller than the free one. Linear momentum is kept, and angular momentum for the raised inertia, but not for
the shape's own, so it is not kept about the contact in that case; the energy of the bump with the raised inertias
is not made either, though a body that was already spinning has that old spin counted with its raised inertia, so
slowing it can give back half the difference of the two inertias times its old spin squared. With friction a body can
end up turning somewhat less than the cap (its inertia is raised more than it need be).

## Gyroscopic terms

A body whose inertia is the same about every axis keeps its spin from one frame to the next. One whose inertia
differs does not: with `gyro_terms` at 1, each ship and craft (categories 3, 5 and 6) turns by Euler's equations for a
free body, `K_x dw_x = (K_y - K_z) w_y w_z` and the other two the same way round, where `K_x`, `K_y`, `K_z` are the
squared radii of gyration of the shape's boxes about the body's own axes through its centre of mass (the shape's
`gyration2`, the numbers the rigid bump uses; the mass divides out) and `w` is the spin about those axes. The effects
are the ones of a spinning book or a tennis racket: a spin about the longest or the shortest axis of a hull is
steady; one about the middle axis is not, and a spin a little off it swings round onto the other axes and the hull
flips, over and over; a spin about two axes at once swings between them. A body whose three radii are alike (a cube,
a sphere) or whose spin is about one axis only does not change.

The equations are worked out once a frame in whole numbers, by the implicit midpoint rule, with sixteen more bits
below the whole units of the spin (kept in the body, `spin_frac`, and part of the fight's hash once it is not 0), so
that the energy `sum K_i w_i^2` and the size of the angular momentum stay what they were to a few parts in a
billion over thousands of frames, with no drift from rounding. A frame is cut into more steps when a spin is fast (a
sixteenth of a radian a step at most, up to 64), and a result that would have more energy than the spin began with
is thrown away (the spin stays as it was that frame); a spin of a quarter of a turn a frame or more about an axis is
left as it is. The attitude turns by the mean of the spin over the frame (and whatever turn was asked of the body)
as one turn about its axis, so the angular momentum keeps its direction in the world to a few parts in 10,000
over thousands of frames. The spin cap still holds: a spin the precession carries past `rigid_spin_cap` is held to
it (which takes energy away, never adds). A bump in the frame changes the spin as it does without the terms; the
hold and the decay act after the precession.

## Contact points

A hull that lies on another touches it over a patch, not at a point. With `contact_points` at 0 or 1 a bump is worked
out at the one point where the deepest pair of boxes meets (for two faces lying on each other, the middle of the
stretch where they overlap), so a plank resting on a slab with its centre of mass off that middle is turned by every
push, however gently. With `contact_points` above 1, a bump also finds the patch: for every pair of overlapping boxes
whose normal is within about 25 degrees of the deepest pair's, the face of one box that looks squarely at the other
(within about 11 degrees) is clipped to the side planes of the other box and its corners kept where they are no more
than `4 + depth / 4` fine units outside the other face (each moved half the way to it); a pair that meets edge to edge
gives its own point. The manifold is the deepest point and then, up to `contact_points` in all, each time the point
farthest from those taken (at least 32 fine units from each). Ties go to the lower box and the lower corner.

The bump's impulse then acts at the point of the patch (the convex hull of the manifold's points) nearest the two
centres of mass, the point between them nearer the one with the less moment of inertia (the one that turns more
easily): a body with its centre of mass over the patch is pushed there and does not turn; one with its centre past the
patch's edge is pushed at the edge and tips about it. After that impulse, three rounds go over the points, each
stopping what is still closing at that point by half a speed unit or more, with no restitution (so a body that turns as
it lands is stopped at its far corner too, and the later points can only take energy out). A point that closes by less
is at rest against the other: the rounding of the first impulse leaves that much, and a long lever arm would turn it
into a spin. The push apart, the damage, the sound and the shake are worked out as with one point. A patch of one
point (a corner into a face, an edge across an edge) is a bump as before.

## Part masses

The boxes of a model are its parts. With `part_mass` at 1 each box weighs the `mass` its entry in
`content/hit_boxes.json` gives (0 to 65535, a number against the other boxes of the model, not a mass in the fight's
units; a box that gives 0 weighs nothing, and a model none of whose boxes gives one weighs them by volume, as every
model does with `part_mass` at 0). The model's centre of mass and its radii of gyration about its axes (what the rigid
bump and the gyroscopic terms use) follow the weights, where the boxes overlap and are not equally dense that is better
than their volumes.

A game takes a part off a ship or craft with `lose_part(index, box)`: the box is no longer solid or hit, the body's mass
is its share of the boxes left (`mass_of` times the weight left over the weight of all), and its centre of mass and radii
of gyration are those of the boxes left. The body goes on with the velocity of its new centre of mass: with
`spin_about_centre` above 0 its drift changes by its spin crossed with how far the centre moved. A box already lost,
one the model does not have and the last box a body has are refused. Nothing in the fights of the original games, or of
a pack that does not call it, loses a part.

## Attitude hold

With `hold_torque` above 0 each ship (a body of category 5 or 6: not a shot, a part, a spark or a craft) has a flight
assist that works on the spin a bump leaves it with, in the same frame step that `spin_decay_frames` works in. About each
axis, it moves the spin toward its aim by at most the ship's torque, and stops there: the spin reaches the aim in
`ceil(distance / torque)` frames and stays, and it never goes past it. The aim is nothing (a ship that is not asked to
turn is not left spinning), so the ship's own steering ends a tumble in a time that depends on its torque and not on a
fixed decay; set `spin_decay_frames` to 0 and the hold alone does it. The torque is an engine's, so angular momentum
is not kept while it works; it only ever takes spin away (the aim is held to the spin cap, so the hold never raises a spin
past it), and each body's spin is worked on by itself, so the order of the bodies does not matter.

A turn a ship is asked to make (its own `want_yaw`, `want_pitch`, the player's keys) is made at once and is added to the
spin, so the hold does not work against it: the steering does not fight itself, and the AI's turns are not held back.
A later `turn_accel` (a commanded turn that builds up at a limited rate, as the spin would) would slot in here: the
asked turn rate would be put in the body's spin aim (`body::spin_aim`, which the world already works toward and
clamps), and the instant turn taken out of the frame's turn, so that the hold's torque brings the spin to the asked rate
by itself. The aim is reserved: it is 0 in every fight today, nothing in a game or a pack can set it, and only the
unit tests set it to check the world's handling of it.

Each ship's torque is the pack's number made to fit it:

| Ship | Torque (units of a sixteenth of a 16-bit angle unit a frame) |
|---|---|
| any ship, `hold_mass_ref` 0 | `hold_torque` |
| a ship of mass `m` | `hold_torque * hold_mass_ref / m` (a heavier ship turns itself less), cut to whole angle units |
| a ship whose script gives `hold_mass` | the above with `hold_mass` for `m`: a ship may be light in a bump and keep the hold of a heavier one |
| the player's ship, `hold_power_ref` above 0 | the above times `min(power, hold_power_ref) / hold_power_ref`: with its power cells gone, it has none |

The player's ship has the hold only while the player has it on (`wide_world::hold_player`, which the cockpit sets each
frame from the player's key: see [controls](../../controls.md#attitude-hold)); the other ships always have theirs.
With `hold_torque` 0 (the default) nothing is added to a fight or its hash. A fight with the player's hold off adds one
word to its hash. (The hash would also tell a body with a spin aim apart, but the aim is reserved and always 0 in a
fight today, so that part is not used outside the unit tests.)

## Thrust and the flight assist

With `thrust_accel` above 0 the player's ship (this number is for that one alone: another ship flies by thrust only when
its script says so, see "Ships that fly by thrust") has a velocity of its own that only its engines and impacts change. Turning the
ship turns its nose and leaves its velocity where it was. Each frame the world holds the velocity whole while the ship
moves and bumps, and at the end of the frame the engines act on it, and it is put back as a speed along the nose
(forward, to the whole speed) and a drift (the rest).

The engines' thrust is `thrust_accel` fine units a frame, times `min(power, thrust_power_ref) / thrust_power_ref` when
`thrust_power_ref` is above 0 (the power is what the working power cells give; the player's top speed is that at `player_speed_percent`): with the cells
gone there is no thrust and the ship coasts for ever (the decays of `drift_decay` and `unpowered_drift_decay` still act
on it). In the assist's two settings the throttle (a speed, 0 to the top speed, which the cockpit passes in each frame
as `wide_world::player_throttle`; -1 when another craft is flown, and the ship then coasts) means:

| Assist | The throttle | Each frame |
|---|---|---|
| on (the start of every fight) | the speed wanted along the nose | the velocity moves toward the nose times that speed by at most the thrust, from wherever it is: braking, speeding up and burning off sideways motion are all the same push, so a turn or a ram leaves a velocity that takes `distance / thrust` frames to take off |
| off | the thrust setting: `throttle / top speed` of the thrust | that share of the thrust is added along the nose; nothing brakes (the throttle at nothing is a coast), so to stop, the ship is turned against its velocity and burned. The engines add nothing once the speed is at the top speed, though a speed a ram gave stays |

With the assist off and `reverse_fraction` above 0 the throttle at nothing also pushes backward by that share of the
thrust, but only while the ship moves forward along its nose, and by no more than that motion: it never carries the
ship backward.

The player's key switches the assist (Alt-B, `flight.flight_assist`: see [controls](../../controls.md#flight-assist);
`wide_world::assist_player`, which the cockpit sets each frame). It is not saved, and a fight with no thrust ignores
it. With `thrust_accel` 0 (the default) nothing is added to a fight or its hash, and the original games' fights are
flown as they were; with thrust, a fight with the assist off adds one word to its hash. The words of the key's banner
are `assist_on` and `assist_off` in `fight_words.json` (English if absent), and the key is listed on the Keys page only
in a game whose fight numbers have thrust.

## Ships that fly by thrust

A species' script can give a ship of its fleet the same kind of flight: with the object's `thrust_flight` set to 1, and
`accel` and `top_speed` above 0, a ship (category 5, not the player's) has a velocity of its own. Turning it turns its
nose and leaves its velocity where it was. Each frame the world holds the velocity whole while the ship moves and bumps,
and at the end of the frame its engines move it toward the nose times `want_speed` (held to the top speed either way; a
`want_speed` below 0 backs off) by at most `accel` speed units, whatever the direction, as the player's engines do with
the flight assist on. `thrust_cancel` and the drift decays do not act on such a ship, and `speed` is not stepped toward
`want_speed`: it reads, as the player's, the part of the velocity along the nose, forward, and `vx`, `vy`, `vz` the rest.
`fight.velocity(i)` gives the whole. The field is 0 unless a script sets it, and a fight in which none does is flown,
and hashed, as before. A script has to steer such a ship for its drift: point off it to fire (a bolt takes the ship's
velocity where `shots_inherit_velocity` is 1), slow early enough, and keep it clear of what it would run into;
`fight.velocity` and `fight.aim_point` are for that.

## Maneuvering thrusters

In a fight with `thrust_accel` the player can also be pushed sideways, up and down, and rolled, by thrusters the pack
gives numbers for. The cockpit says which are worked each
frame in `wide_world::player_thrusters` (-1, 0 or 1 for sway, heave, roll and surge; it reads them only while the player's
engines are worked, `player_throttle` 0 or more, so a flown craft has none). With the player's own axes from its facing:

- Sway and heave change the velocity along the right and the up axes, and surge along the nose (forward is 1; the
  main drive cannot go astern, the burst can, and it never changes the throttle), by `force / player_mass` fine units
  a frame (`thruster_sway`, `thruster_heave`, `thruster_surge`, times `min(power, thrust_power_ref) / thrust_power_ref` as the thrust is). The
  push never takes the velocity along its axis past `thruster_top` speed units (or the player's top speed when that is
  0), and a speed already past it is not changed by pushing the same way; pushing the other way is not held.
- With the flight assist on, the assist leaves alone the axes being pushed (the rest of the velocity is held as ever);
  when the order is let go it takes the speed off by the main thrust, or with `thruster_settle` gently: the speed the
  thrusters have given (their "burst", kept as a velocity of its own) is added to the throttle's speed as the assist's
  goal and loses that share of itself each frame on every axis not being pushed (rounded up, so it ends at rest), so the
  ship keeps its momentum. With the flight assist off the velocity stays.
- With `thruster_ramp` the force of a held order grows by an equal share each frame over that many frames (a push the
  other way starts again from its first share); the roll eases in the same way. Letting go ends the push at once. The
  roll's spin is taken off by the attitude hold at the hold's own torque, so a hold gentler than the roll thrusters
  (The Long Ebb has 40 against 160) lets the ship come to rest gently, not at once.
- Roll adds `thruster_roll` (times the power share) in the units of `hold_torque` to the spin about the nose each frame
  the order is given, up to the spin cap (the cap a bump's spin is held to). The attitude hold, where there is one, takes
  spin off at its own torque, so the pack should give a roll above it.
- Equal and opposite orders cancel; nothing is drawn or counted, and all of it is whole numbers. With the numbers
  at 0 (the default) a fight is as it was and its hash is the same; the easing levels and the fading burst are added to
  the hash only while they are not 0.

### The flown craft's thrusters

With `craft_thruster_sway`, `craft_thruster_heave`, `craft_thruster_surge` and `craft_thruster_roll` (any above 0, in a
fight with `thrust_accel`) the keys that work the tug's thrusters work the thrusters of the craft that is flown (the
fighter; the turret has none) while it is flown, by the same orders, `thruster_ramp` and `thruster_settle`. A craft is
small and has no power cells to scale them, so each number is the whole push itself, in fine units a frame (32 are a
speed of 1) along the craft's own right, up and nose axes, and `craft_thruster_roll` the torque about its nose in the units
of `thruster_roll` (held to the spin cap). The push goes to a burst kept in the craft's drift, out of the reach of the thrust
cancelling (which otherwise takes a craft's drift off at once); on the axes not pushed the burst loses `thruster_settle`
thousandths of itself a frame (rounded up, so it ends at rest; with 0 it is gone at once). The burst along an axis never
passes `craft_thruster_top` speed units (`thruster_top`, or the craft's top speed, when that is 0); the speed the throttle
gives is its own, as before. The tug's orders are not heard while a craft is flown, and the craft's are not heard
while the tug is. A craft being pushed out of its bay or flying itself home is not given them. The use the cockpit's dial reads
(`thruster_use`) is the craft's while it is flown. The levels and the burst are added to the hash only while they are not 0.

## Throttle feel

Two numbers soften how the engines follow the throttle, in a fight with `thrust_accel`; both 0 (the default) is the flight
of before and changes no hash. `throttle_catch_up` limits the way down: with the flight assist on, the part of the
assist's change that takes speed off along the nose is held to that many fine units a frame (and never above the thrust),
so when the throttle is lowered, even to nothing, the ship keeps its forward momentum until the retro thrusters have
caught up; a stop from a speed of `s` takes `32 * s / throttle_catch_up` frames (with Shift on the throttle-down key too,
it still reaches rest, only gently). The sideways drift is still burned off by the whole thrust. `throttle_spool` limits
the way up: the thrust is `thrust_accel` times `level / throttle_spool`, with the level one more each frame in which more
speed is asked for than the ship has (with the assist off: in which the throttle is above 0), and back to 0 after a frame
in which not. The level is hashed while it is not 0. Both are whole numbers and deterministic.

## Turrets

The original games' turret (a part riding on a carrier or a monitor) is a point defence: it does not shoot at the
player's ship but wears down the player's missiles and craft that come within its reach. The wide world has the same
rule, off unless the pack gives `turret_damage` above 0, and only for a body whose script asks for it: `fight.turret(i)`
(see "What a script sees") runs one frame of the turret at `i`, usually from the species' `think` for a part
(category 7 of the enemy side). The numbers are the flat world's, with exact distances:

- The target is an object of category 2 or 3 owned by the player (a missile or a craft; not a bolt, not the ship).
- Its reach is the part's `top_speed` times 16 units from the part's surface (both radii added). Its cone is the
  part's `turn_rate` as a cosine in Q15: the target must lie in front of the part's own nose (the part's heading and
  pitch, which turn when it spins) by an angle whose cosine is above it. 0 is the whole half of space ahead, 32767
  almost nothing.
- With no target it looks for one only on every fourth beat of the fight's slow clock (the beat counts about every
  sixteen move-ticks), taking the first in the table. With one it works on it on the beats, odd or even, that a draw of the
  fight's random generator matches (about every other beat), and lets it go when it is out of reach or cone.
- A quarter of the times it works (a draw of the generator), a hit does `turret_damage`; the target is gone at its hull
  times `damage_per_hull`. A target that is gone bursts and is removed as a ship's is (a craft the pilot is flying
  burns for a frame count first, as a flown ship does). The turret's mark is then clear.
- When the target is the missile or craft the pilot flies, a hit shows as a ray that struck, a miss as a ray from the
  turret, each with the sound 4 (once for a miss while a ray is already up).

A turret's rate of fire and its turn are the beats and the part's own turning (the spin a script gives it, the part
following its ship). Nothing here fires at the player's ship: a script that wants a gun uses `fire_bolt`.
Nothing changes in a pack without `turret_damage`, and in one with it until a script asks: the hash of a fight is as it was.

## Recalling a craft

With `recall_frames` above 0 the recall key does not remove the craft the pilot flies (as the original games' key does,
from any distance); the craft flies itself into its own bay and is taken aboard there, back in the store, only when it
is inside the bay. The bay is the `launch_at` mark of the craft's kind in `fight_shape.json` (the place under the ship the
kind leaves from where none is given). The pilot keeps the view but not the steering, and the console says `recall_on`;
the key again cancels the recall (`recall_off`) and gives the craft back at the speed it has. A recall that takes more
than `recall_frames` gives up (`recall_failed`) and gives the craft back: nothing is ever removed at a distance.

The craft goes in two stages, with the ship's velocity as its own (its speed is its approach against the ship, so a ship
that moves or turns does not leave it behind; in the last stage it takes the velocity of the bay's own place, which swings
with the ship's turns). First it flies at `recall_speed` (slowing as it nears and when it is turned far from its line) to the
place `recall_standoff` units below the bay in the ship's own axes, going round the ship's hull (a sphere a quarter wider
than the ship's radius) if its line to that place would cross it. Then, once it is in the funnel under the bay (below it,
no farther across than it is deep, within twice the standoff), it lines up with the ship's attitude at its turn rate and
rises into the bay at a speed that falls to `recall_close_speed`; in the funnel the ship's hull does not bump it (a craft
that is a ship's own is solid to the ship everywhere else, and to every other body at all times). It is taken aboard when
it is within `recall_tolerance` units of the mark and within a sixteenth of a turn of the ship's attitude on each axis.
A craft that is shot down on the way is lost, and a craft that is a missile is still armed (it bursts on an enemy it
meets, never on its own ship). A recalled craft is not thrust-cancelled or steered by the leash, and it hashes with its
frames left and its stage only while it is recalled. The craft's events are `craft_docked` (its kind of craft) and
`recall_timeout`.

## A turret that works by itself

With `gunner_reach` above 0, a ship whose shape names a part for its turret (`mind` of the `turret` role of
`rules/ship.json`) and has that part fitted and working fires the turret by itself while the player does not have the
turret's view: from the cockpit, from the windows and while a craft is flown. It fires only once a fight has begun (not
while a fleet is met, warns or is under a treaty), and only at a ship of the fight's fleet that is alive, that a bolt can
hurt and that is within `gunner_reach`: the player's chosen target if it is one of those, else the nearest that can move
(it keeps the one it has until another is a fifth nearer). It does not shoot at missiles or craft, and launches nothing.
Its aim starts at the ship's nose, turns toward where the target will be by `gunner_turn` a frame, is off by an error of
up to `gunner_error` that changes every `gunner_error_frames`, and fires a volley every `gunner_wait_frames` once it has
had the target for `gunner_settle_frames` and is within `gunner_fire_within` of its mark. The volleys are the turret's own:
its barrels, their shots and their refilling, and its bolts. The error is drawn from a generator of the gunner's own, so
the fight's other draws are as they were. The console says the `gunner` line of `fight_words.json` the first time in a
fight that it fires. Its state is in the fight's hash only while it is at work.

## A fighter that is left

With `craft_station` above 0, on a ship whose shape names a part that flies its fighters (`mind` of the `fighter` role of
`rules/ship.json`) and has that part fitted and working, a fighter craft that the player has flown and then left (for the
ship or the turret), and that the part is not flying at a target (see "A fighter that flies by itself"), does not fly on:
it flies back, round the ship's hull if need be, to a place `craft_station` units from the ship's middle (to the
right, the left or above, one for each of up to four) and goes with it, at no more than
`recall_speed` and `recall_close_speed` near its place. It flies nose first on the way and, once at its place, keeps the
heading, pitch and roll it has: it does not turn to the ship's, whichever way the ship turns. It does not fire, the leash leaves it alone, and the player has it
back by turning the view to it. The recall's numbers (`recall_tolerance`) apply to its place. Missiles are as they were.
Without that part (none named, none fitted, or one that does not work) a fighter that is left is on its own, as with
`craft_station` 0: it flies on at its own throttle, its velocity left to its own engine (with thrust cancelling it stops
when its throttle is at 0, as when it is flown), and the leash turns it back when it strays too far.

## A fighter that flies by itself

With `wingman_range` above 0, a ship whose shape names a part for it (`mind` of the `fighter` role of `rules/ship.json`)
and has that part fitted and working flies a launched fighter craft by itself while the player does not have its view. It
launches nothing. It has one craft at a time, the oldest it may fly (one out of its bay, with blasters, not being
recalled), and only once a fight has begun (not while a fleet is met, warns or is under a treaty). It attacks the
player's chosen target while that is a ship of the fight's fleet that is alive, that a bolt can hurt and that is within
`wingman_range` of the ship; else the nearest such ship that can move and is within `wingman_guard` of the ship (it keeps
the one it has until another is a fifth nearer). With neither, the craft is let go, and keeps its station
(`craft_station`). It turns by `wingman_turn` a frame toward where the target will be, with an error of up to
`wingman_error` that changes every `wingman_error_frames`, flies at no more than `wingman_speed` (half of that when it is
near the target), and fires the craft's blasters every `wingman_wait_frames` once it has had the target for
`wingman_settle_frames`, is within `wingman_fire_range` of it and within `wingman_fire_within` of its mark. Where a ship
ahead, or its own ship, is nearer than `wingman_clear` allows for the speed they close at (a quarter of that for its own
ship), it breaks off to a side (from a ship going across its way at a unit a frame or more, to the side that ship is
coming from) and does not come round again until that ship is no longer in its way and is three times `wingman_clear`
off (once that for its own ship), or after 120 frames. It looks only ahead of its nose: it does not get out of the way
of a ship that comes up behind it. It is not slowed by the craft's own charge: its pace is
`wingman_wait_frames`. The error is
drawn from a generator of its own. The console says the `wingman` line of `fight_words.json` the first time in a fight
that it fires. Its state is in the fight's hash only while it is at work.

## The ship held while a fighter is flown

With `wingman_tug_look` above 0, in a wide fight whose ship flies by thrust (`thrust_accel`), the same part that flies a
fighter by itself (`mind` of the `fighter` role) holds the player's ship while the player has the view of a fighter craft
(one with blasters). It does nothing from the ship's own view or its windows, from the turret or from any other craft,
before a fight has begun, or with engines that give nothing (no top speed or no thrust). Without it, or with
`wingman_tug_look` 0, the ship coasts with its engines idle. It has the controls the player has and no more: the
throttle with the flight assist on, the maneuvering thrusters (not the roll) and a turn of at most `wingman_tug_turn` a
frame, never faster than the ship's own. It fires nothing. Each frame it does the first of these that applies:

1. A ship, or a solid body of scenery, would come within the two sizes and `wingman_tug_room` of the ship in the next
   `wingman_tug_look` frames: after `wingman_tug_react` frames it turns to the side away from where that will pass (the
   way its nose is already on, for one that comes straight at it), off by up to `wingman_tug_error`, and goes there at
   the ship's top speed with the thrusters helping. It keeps on until what it clears would no longer come near the ship
   even if the ship stopped where it is. Of two, a heavy and near one counts for more.
2. A bolt of the other side would pass within `wingman_tug_near`: after `wingman_tug_react` frames it weaves at
   `wingman_tug_speed` in a loop round the place it was left, `wingman_tug_loop` from its middle to its edge and laid
   across the line the bolts come on, going round it the way the ship is already going. It goes on for
   `wingman_tug_weave_frames` after the last such bolt.
3. It is more than `wingman_tug_home` from the place it was left: it flies back until it is half that far.
4. Else it comes to rest.

The place it was left is where the ship was when it first took it; it is kept until the player has the ship's own view
again, also while the part or the engines do not work.

As soon as the player's view is no longer a fighter's, the throttle, the flight assist and the thrusters are the
player's again as they were set: the throttle is not moved to the ship's speed, as it is on return to a ship that was
left to coast. The console says the `wingman_tug` line of `fight_words.json` the first time in a fight that it takes the
ship (while a craft is flown the view has no console, so the line is seen only if the player is back in time). Its
numbers are drawn from a generator of its own, and its state is in the fight's hash only while it has the ship or
remembers the place it was left.

## The pace of a fight

`pace_percent` makes a game's fights faster as a whole, with one number. The numbers in the game's files are written
for 100; at 200 everything flies twice as fast over twice the distances, so that a pass, an approach or a bolt's
flight takes the time it took before. It is applied as each fight is made.

Taken at the pace:

- of `rules/fight.json`: `player_top_speed`, `probe_speed`, `gun_speed`, `bolt_speed`, `meeting_still_speed`,
  `meeting_approach_gain`, `sight_range`, `bolt_range`, `come_home_distance`, `flee_distance` and the three
  `*_sight_range`
- of `rules/fight_world.json`: `player_speed_percent`, `thrust_accel`, `thrust_cancel`, `drift_decay`,
  `unpowered_drift_decay`, `throttle_catch_up`, the maneuvering thrusters (`thruster_sway`, `thruster_heave`,
  `thruster_surge`, `thruster_top` and the `craft_thruster_*` of the same), `recall_speed`, `recall_close_speed`,
  `gunner_reach`, `wingman_range`, `wingman_guard`, `wingman_fire_range`, `wingman_clear`, `wingman_speed`,
  `wingman_tug_room`, `wingman_tug_speed`, `wingman_tug_home`, `wingman_tug_near`, `wingman_tug_loop` and the step the Wingman's speed
  changes by
- of `rules/fight_shape.json`: each launch type's `speed`, `top_speed` and `accel`
- of the cockpit: a launched craft's speed gauge (`speed_full`), the flight path marker's `least_speed`, the step of a
  press of the throttle's keys and how far the radar sees. The speed slider, with its true speed, its mark along the
  nose and its throttle tick, reads the speed over the paced `player_speed_percent`: it stands as high for the same share of the top speed,
  and its `full` stays in power

Not taken: times (shot lives, cooldowns, timers), turn rates, sizes and places on a hull, hit points and damage,
masses, `damage_ref_speed` and `damage_floor_speed` (so a ram at the same share of top speed costs more at a faster
pace), the push a craft is put out of its bay with, what a bump, a hit or a blast does and shows, the escape pod, the
drive and arrival motions, scenery, sky and gravity. A species written in Lua takes its own speeds and distances at
`fight.pace` (and its ships' at `fight.ship_speed` too); a species built into the program has
numbers of its own, which are not paced.

Each paced number is cut to a whole number, so a very small one (an `accel` of 1) does not take every pace exactly.

## Every ship faster

`ship_speed_percent` makes every ship faster than the files have it, with one number, as each fight
is made (before the pace, to the same copies of the game's numbers), so that the ships keep their
proportions. Taken at it:

- the player's ship: `player_speed_percent` (the top speed the ship's power makes; the speed slider
  follows by itself, and `thrust_power_ref` and `hold_power_ref` are read at it, so the thrust and
  the torque keep their share of the power; a top speed is cut at 32767 speed units, and so are
  those references, so they keep it at a very high percent too), `thrust_accel` (the most the
  engines change the velocity in a frame) and `throttle_catch_up` (the most the retro thrusters
  take off the speed along the nose in a frame)
- each launched craft of `rules/fight_shape.json`: `speed`, `top_speed` and `accel`. A top speed is
  cut at 32767 as the player's is, and `accel` is taken down by as much, so the craft still takes
  the time to its top speed that the percent says
- the speeds a craft or the tug is flown at by the game: `recall_speed`, `wingman_speed` and
  `wingman_tug_speed`, and the step the Wingman's craft changes its speed by (its acceleration)
- the species written in Lua: a script reads `fight.ship_speed` and takes the top speed and the
  `accel` of each ship it makes (and the speeds it compares them with) at it

So each ship takes as long to reach its top speed and to stop from it as it did, and flies as many
times farther in each as the percent says: 1000 is ten times the speed, the thrust and the braking,
over ten times the distance, in the same times (The Long Ebb's tug, which takes three seconds to its
top and six to stop, still takes three and six, and so does each of the enemy ships and the craft).
Left as they are: shots and bolts (`gun_speed`, `bolt_speed`, a script's bolt speed), the probe,
turns, the maneuvering thrusters (`thruster_top` too) and the craft's, `recall_close_speed`, the
push a craft is put out of its bay with, every distance (sights, the leash, how far a bolt is
aimed, the reach of the Gunner and the Wingman), times, masses, what a ram costs
(`damage_ref_speed` and `damage_floor_speed`: a faster ship rams harder) and the throttle's step (a
key moves it as many speed units as before). The percent may be under 100 as well: the ships are
slower. To make the player's ship alone faster and no stronger, `player_speed_percent` raises the
top speed and leaves the thrust and the braking: the ship then takes as many times longer to reach
and to leave its speed. 100: nothing is changed.

## How fast it is

A fight of a few ships costs a few microseconds a frame, and a pile-up of 64 bodies about a millisecond; a
frame is 67,000 microseconds at 15 frames a second. Measured on a 12th Gen Intel Core i7-12700K (one thread,
gcc 15, release build), 2,000 frames each; the original games' world is the "flat" column:

| Fight | flat, us a frame | wide, us a frame | wide, frames a second | wide, worst frame |
|---|---|---|---|---|
| 64-object melee: 62 ships packed so that their boxes overlap, all chasing the player | 2.2 | 1,107 | 903 | 1.4 ms |
| 3 skiffs that circle and fire | 0.2 | 4.2 | 240,000 | 11 us |
| 2 hammers that ram | 0.2 | 5.5 | 184,000 | 11 us |
| worst case: a ship at speed 12,800 turning about every frame in 62 overlapping boxes | 2.2 | 209 | 4,800 | 4.1 ms |

The wide world is slower than the flat one because ships are solid: every near pair is tested box against box
after each part of a frame. What costs is the number of pairs that overlap, so keep crowds from piling up in one
place. A very fast ship (a speed of thousands) among many boxes is swept along the frame, up to
`pair_steps_most` places for each pair; lower that key for a game that has them.

## Limits

| Thing | Limit | Beyond it |
|---|---|---|
| world | 4,194,304 units from the origin on each axis (+-2^30 fine units) | a ship that leaves it is removed, and it counts as destroyed (its hull is scored and the fleet is one ship fewer: nothing tells a ship that left from one that was shot); the player's ship stays at the edge |
| table | `objects` 3 to 64 | `allocate()` is -1 and no body is overwritten; sparks leave 8 places free |
| boxes | 64 to a model, 192 to a body of scenery's `hull`, 128 models, a corner -32768 to 32767 and a size 0 to 32767 units | the file is refused; a side counts for at least one unit |
| mass | 1 to 65535 | a body with none has its hull for a mass |
| parts of a frame | `substeps_most`, 1 to 256 | a frame is never cut finer |
| the sweep of a pair | `pair_steps_most`, 1 to 65536 places a frame | a pair that needs more can pass through (it takes a closing travel of 2,000 times the thinnest side in a frame) |
| speed | whole 32 bits; a frame moves `speed * 32` fine units | a script's `want_speed` (or `speed`, `accel`) beyond +-1048576 is refused with a Lua error, which switches the mod off |

## How contacts resolve

Ships (the kinds that fight) and the player's craft are solid: their hit boxes (`content/hit_boxes.json`), turned with
them. Pairs that bump:

- the player's side against everything else (a craft that has just left the ship passes through it for a short time);
- ships against ships, when `ship_ship` is 1;
- never shots, pods and probes, parts riding on a ship, explosions, or a body that is being destroyed.

A frame is cut into as many parts as keep every near pair from travelling more than half of the thinner shape's thinnest
side in one part (at most `substeps_most`, and a pair that needs more is also tested along the frame, up to
`pair_steps_most` places). After each part, every pair that overlaps is bumped, in index order: the two are pushed
apart by the ratio of their masses (always, so that nothing is left inside another), the velocities change by an
impulse with the `restitution` and the `friction`, and the spin changes by the impulse's moment, held to `spin_cap`.

What a bump costs is worked out from the closing speed and the two masses: nothing below `damage_floor_speed`, then
`damage_ref` points at `damage_ref_speed` for the reference mass, in proportion, held to `damage_cap`. The player's
ship takes it through its shields, the others on their hulls. A pair that has bumped sounds once in `bump_rest_frames`,
and what it costs is paid once in that time too, by the first ram that costs anything: a touch at a crawl costs nothing
and leaves the cost of the window for a harder ram that follows.

A shot's path in a frame is tested against its target's boxes as a segment as thick as the shot, so a fast shot hits a
thin hull wherever it started.

## Inertia

A body's velocity is its nose times its speed plus its **drift**. A bump changes the drift (and the spin), never the
nose or the speed: they are the engines' business. While a body thrusts (it has a speed, or is asked for one with
`want_speed`) its drift is cancelled by `thrust_cancel` fine units a frame, straight toward 0, so that its velocity
comes round to its nose times its speed. While it does not thrust the drift stays, and shrinks only by `drift_decay`
(0: never). So a ship that is rammed and then closes its throttle goes on the way it was thrown until it thrusts.

A body that cannot thrust at all, because its top speed is 0 (a ship that is meant to hold still, or the player's
craft once its engines are gone), could never cancel its drift that way. It shrinks by `unpowered_drift_decay` instead,
when that is more than `drift_decay`, so that a pack can bring such a body to a stop in a few seconds and still leave
true inertia to every ship that can thrust. 0 (the default) leaves it like any other body.

800 fine units a frame is about 29 metres a second each second at 24 units to the metre and 15 frames a second.

## What the pilot sees

The picture is the same cockpit: the radar, the sights, the target's display and its bracket are drawn from the bodies'
exact places, and a thing is drawn however far off it is. A craft that has pitched over backwards is looked out of the
right way up. The player's turret is flown as in the original games. The cabin eye the layout gives is where the view,
the sights and the gun go from. The key that brings what is flown back to the origin (Home) puts it there level, still
and with no drift; if a hull lies across the origin, it is put just clear of that hull instead, moved along one axis.

## What a script sees

A species written in Lua that flies the wide world has the same fields and functions as in the original games'
([How ships fight](../README.md)), in the same units: a place is read and written in whole units (`x`, `y`, `z`), the
angles in 16 bits, and `speed` as it was. A wide fight gives more: the exact place and the drift (`x_fine`, `vx`, ...),
`want_speed` (-1048576 to 1048576) and `accel` (a body whose `accel` is above 0 chases its `want_speed`), `mass`, a
bank (`bank_gain`, `bank_limit`, and `bank`, the roll it has banked now), `hold_mass` (0 to 65535: the mass the
attitude hold's torque is worked out against in place of the ship's own; 0, its own), `thrust_flight` (see "Ships that
fly by thrust"), and the functions `impact(i)`, `distance(i, j)`, `closing(i, j)`, `velocity(i)`,
`aim_point(i, x, y, z)` and `turret(i)` (one frame of the turret at `i`, true if it worked on a target; an
error unless the pack gives `turret_damage`; see "Turrets"). The table holds at most 64 objects, and `allocate()` gives -1 when it is full.

The full list of an object's fields in a wide fight is the flat world's (`model`, `x`, `y`, `z`, `previous_x`, ...,
`part_offset`) and `x_fine`, `y_fine`, `z_fine`, `vx`, `vy`, `vz`, `want_speed`, `accel`, `mass`, `hold_mass`,
`thrust_flight`, `bank_gain`, `bank_limit` and `bank`.

Things to know when a script writes:

- A write in whole units (`x`, `y`, `z`) drops the fine fraction of the place; write `x_fine` to keep it.
- Writing an angle back as it was read snaps the attitude to 16 bits and stops any spin a bump gave the body.
- The attitude can point anywhere, and a body that turns has its three angles given again after every frame in
  which it turns: `pitch` reads from -16384 to 16384 (as 49152 to 65535 and 0 to 16384), and past the vertical `heading`
  and `roll` read half a turn (32768) on. `s.pitch = s.pitch + 4096` on a ship that turns will not go over the top: turn
  such a ship with `want_yaw`, `want_pitch` and `turn_rate`. A body that does not turn in a frame reads back what was
  written.

`fight.pace` is the fight's pace in percent ([the pace of a fight](#the-pace-of-a-fight)), 100 where the game gives
none.

A script that serves a flat fight and a wide one asks which it is in with `fight.wide`, which is true in a wide fight
and is no name in a flat one (reading it there raises an error), so it is asked with `pcall`:
`local ok, wide = pcall(function() return fight.wide end)`.

## Scenery

With `scenery_bodies` above 0 the game may place bodies of scenery in the fight's space (category 8 of the
table). Each has a place, a size in whole units, a mesh number, an attitude and a turn about its own up in a frame. A
solid one keeps ships, craft and the player's ship out of its sphere (the radius plus the body's own reach): a body
inside it is put on the surface along the line from its middle and loses the drift it had toward the middle, so
it slides along the surface and is never stopped dead or caught. The nose speed is not touched. Shots pass through
scenery, the ships' thinking does not see it, the target key skips it, and nothing the fight does removes it. The
hash of a fight gains words only while bodies exist.

A body may also be given hit boxes of its own (`hull`, up to 192 boxes in the body's frame, whole units, each box
optionally turned) and docking ports (`dock`, or a list `ports`; see [docking ports](ports.md)). With a hull the body keeps ships, craft and the player's ship out of
its boxes and not out of the sphere: a body that overlaps a box is put out along the deepest overlap and loses the
drift it had into the hull (it slides along it), so it passes through a gap between boxes and is stopped at a face
where the sphere would have kept it far off; a frame is cut into enough parts that no body goes through a box. The
keep-out gives no bump, damage or spin, as the sphere gives none. A docking place is a mark and an orientation in the
body's frame (it turns with the body): the player's ship has docked when for `hold` frames in a row its middle is
within `tolerance` units of the mark, its nose and up within `lined` (16-bit units) of the mark's, and its speed
(nose and drift together) at most `speed` (speed units); the event `docked` (value: the body's index) comes once, and
again only after the ship has been farther than twice the tolerance. Within `approach` units of the mark the player's
ship is not kept out of the hull. Nothing else happens, unless the port has a clamp, which holds the ship and later
lets it go with a push ([holding the ship](ports.md#holding-the-ship)). With several ports, each is met and left by
itself. A body with neither is
the sphere it was, and a fight without them hashes as it did.

## Sky

The fight's space reaches about six million units, and a world as large as a world (a hundred and fifty million units
across its radius) is farther off than that, and a sun farther still. With `sky_bodies` above 0 the game may place
bodies of the sky: each has a place in whole units from where the fight's space starts (each part up to 2^40), a size
in whole units (1 to 2^40), a mass (`mass` 0 to 2^48 times 2^`mass_shift`, a shift of 0 to 24, in mass units), a mesh
number, an attitude and a turn. A body of the sky is not in the table: it is not solid (a ship flies through its
place), no target, no contact of the fight's own radar and is not seen by the ships' thinking. It is drawn by its
direction and its angular size from where the eye is: the direction is that of its true place from the eye, and its
size the radius over the distance, as the true geometry gives them, so that a ship that has flown a million units in
the fight sees a world a hundred million units off move by about a hundredth of its angle, as it truly would.
With `gravity_constant` above 0 it pulls ships, craft and shots by the law of the scenery's, `G m / r^2` from where it
truly is, worked out in 128 bits (`wide_gravity.cpp`: a body of the sky of a given mass pulls exactly as a body of
scenery of that mass at the same distance does; the mass over the square of the distance sets the pull, so that a
world a hundred times as far off of ten thousand times the mass pulls as before). `gravity_reach` limits it as it
limits the others' pull: a ship, craft or shot farther than that many units from a body of the sky feels nothing
from it, however large its mass (set the reach past the sky's distances, or 0, for a sky that pulls). The hash of a fight gains words only while bodies of the sky exist (their place, size and
mass; not their attitude).

## What a blow shows

With `hit_effects` 1 the fight keeps a record of each blow that struck a body (`fight_sim::strikes`; not part of the
fight's hash, and the screen clears it every frame): what struck (a bolt, a missile, a ram, a beam of an enemy ship,
a ray of an enemy part), what it did (the hull took it and was harmed, the shields took it or the body cannot be
hurt, or the armour turned it aside), the damage, the box of the victim's model that was struck, and where, in the
world's axes and in the victim's. A bolt or missile gives the place its path met the boxes; a ram the contact's
point; a ray the craft's middle; a beam or a ram on the ship that tells no place of its own (an enemy species'
beam) is struck at the ship's bow when it came from the front and at its stern when it came from behind.

The screen shows what a pack's `rules/fight_effects.json` says
([schema](../schemas/fight_effects.schema.json)), from the cockpit and from a flown craft, over the ships' meshes:

- `dealt` (what the player's side does to others) and `taken` (what is done to the ship and its craft: a look of its
  own) give, for each weapon (`bolt`, `missile`, `ram`, `beam`, `ray`) and what the blow did (`hull`, `shield`,
  `turned`), a look: `colours` (palette entries, the brightest first), the flash's `size` (units, at its start, shrinking
  over its `life` in frames), the number of `sparks` and how far they fly (`reach`, units). The flash is discs of the
  colours, the brightest in the middle; a spark is a short line from the place, in the colours as they dim. The look
  follows the body that was struck while it lasts. A look may name a `picture`: a strip of the file's `sheet` (see below), drawn over
  the flash and sparks.
  A look may also name `particles`, one to four kinds of [`content/particles.json`](lighting.md#particles) with a
  `burst`: they fly out of the hull from the place and hulls hide them, and where particles are drawn they take the place
  of the `sparks` (see [Particles in flight](lighting.md#particles-in-flight)).
- `viewport` flashes and marks the cockpit's window when the ship's own hull is harmed and the view is from the ship: a blow on
  the box `cabin_box` of the ship's model counts in full, a blow on any other box by `other_per_mille`; every
  `damage_per_mark` of what counts makes a mark (one at least; the window holds at most `most_marks`, the oldest goes
  first): soot of `scorch_colour` and cracks of `crack_colour`, bigger for a heavier blow, on the side of the window the
  blow came to. The window also flashes in `flash_colour` for up to `flash_frames` (a blow of twice `damage_per_mark` or
  more flashes for all of it). `most_marks` and `life_frames` go together: a `viewport` that gives neither only flashes
  the window, and no mark is made or kept. A mark stays `life_frames` and then fades over `fade_frames`. The marks are kept for the
  fight only; a new fight starts with a clean window. A shield that took the blow marks nothing. With `picture` (and the
  file's `sheet`) each mark also lays a sprite of soot and one of cracks over the window, over the drawn ones.
- `sheet` names a picture of the pack's (`pictures/<sheet>.png`, a palette picture whose colour 0 is clear, or
  [one in full colour](#sprites-of-a-blow-in-full-colour)) with `pictures/<sheet>.cuts.json` beside it, which says where everything is: `cuts` (a name to `[x, y, width, height]`),
  `strips` (a name to `frames` (cut names, in order), the `centre` of a frame, which is the place of the blow, and
  whether it `loops`) and `marks` (`scorch` and `crack`, each a list of cut names, and their `centre`). A look's
  `picture` is the name of a strip. The strip runs through its frames over the look's `life` (frame = age x frames /
  life), or round and round, a frame to a fight frame, if it loops. A look with a `size` draws the frame as wide as
  the flash is across at that distance (never wider than a third of the window); one without draws it as it is in the
  picture. The sprite goes over the flash and sparks, which the look still draws as it says. With `"disc": false`
  the flash's discs are left out under the sprite, which then has whatever edge its own pixels give it (one thinned out
  a pixel at a time reads as a glow or smoke, where a disc shows as a hard circle) and is still as wide as `size` says;
  the discs come back where the picture is missing. (`size` 0 leaves the discs out too, but then the sprite is the same
  size at every distance.) A mark's sprites are `(size + 8) x 4` pixels across, a soot and a crack
  picked by the mark's place; they fade with it, pixel by pixel, as the drawn ones do. A picture or strip the pack
  lacks is told of once on stderr and not drawn; the rest of the effect is drawn as ever. Drawn only, never part of the
  fight. A game whose file names no `picture` draws as it always did.
- `destroyed` says what a destroyed body shows in place of the models of a blast (see "What a destroyed body shows"
  below). A file without it shows the models, as it always did.

The player can turn all of it off (Settings, Display, Hit effects; `hit_effects = false` under `[video]` in the settings
file) but the bursts of `destroyed`, which are how the fight shows a body's end; the shake and the nudge below are part
of the fight's feel and stay. A pack that gives the file without `hit_effects` 1 is refused.

### Sprites of a blow in full colour

The `sheet` may be an RGB or RGBA PNG: its strips, its marks and the pieces and embers of a
destroyed body are then drawn in their own colours, and the fight is seen through what is clear or half clear, so a
glow or smoke may have a soft edge. An RGB picture has nothing clear: save one with alpha. The flash, the sparks and
the drawn soot and cracks keep their palette entries. On a display of 256 colours the game draws the sheet in the
nearest colours of the fight's palette, what is less than half opaque being clear and the rest opaque; no palette
picture is needed beside it. A sheet in full colour needs `format = 11`. `starspeed-pack check` says so, and warns of a
sheet or its cuts that are not there or cannot be read, and of a strip a look names that the cuts lack.

### What a destroyed body shows

A destroyed body (a ship, a craft, a missile that bursts) is replaced in the fight by a blast: a body that counts down
`explosion_life` frames and is drawn as the models 6 to 12 of the player's side, one after another, each scaled by the
destroyed body's radius. With `destroyed` in `rules/fight_effects.json` the screen draws a burst in its place and
leaves the models undrawn. The blast itself is as it was (its life, its sound, its push on the bodies near it): the
burst is only drawn, it reads where the blast is and how it moves when it appears and nothing after, and its
scatter comes from a count of the bursts shown, never from the fight's random numbers. The fight's hash is the same
with and without it.

`destroyed` is a list of at most eight bursts, from the smallest body to the largest: a body takes the first whose
`radius_to` (units) is not under its own radius, and the last may leave `radius_to` out to take every body. A body
that no entry holds shows the models. Lengths and speeds are thousandths of the destroyed body's radius (so a larger
body gives a larger burst), times are fight frames (15 a second), colours are palette entries.

| Field | What it is | Range |
|---|---|---|
| `radius_to` | the largest radius the burst is for; left out: any | 1 to 2^30 |
| `life` | frames from the body's end to the last of the burst | 1 to 600 |
| `before` | frames before the flash in which only the early small flashes of `pops` show where the hull was | 0 to 60, under `life` |
| `flash` | `colours` (the first in the middle, the rest in rings that thin to the rim), `size` (its radius in its first frame), `frames` (it shrinks away in them, by the square of what is left), `least` (the least radius in pixels, so that a far burst is seen). It is never wider than two thirds of the window | size to 20000, frames to 60, least to 32 |
| `shell` | a thin shell of gas: `dots` short strokes round a ring that begins at `start` and grows by `speed` a frame, in the `colours` one after another, fewer every frame until none are left after `frames`; one stroke in four is gas left behind inside the ring | speed to 5000, frames to 600, dots to 512 |
| `pieces` | pieces of hull: `count` of them, each one of the strips `pictures` of the file's `sheet` (a strip that turns: its frames are stepped every one to three frames, either way), about `size` across (half to one and a half), leaving at about `speed` a frame (0.4 to 1.6 of it), each on its own way; one under four pixels is a dot of `colour` | count to 64 |
| `embers` | glowing pieces: `count`, the strip `picture` whose frames run from the hottest to the coolest over `frames` (the last is kept after), `size`, `speed`; one under four pixels is a dot of the `colours` in turn | count to 64 |
| `sparks` | `count` thin streaks along their flight (three quarters of a frame's flight long), at about `speed` a frame, in the `colours` in turn, each gone within `frames` | count to 64 |
| `particles` | one to four kinds of [`content/particles.json`](lighting.md#particles) with a `burst`, let off from the middle with the flash. Where particles are drawn they take the place of the `shell`, the `sparks` and the pieces and embers under four pixels (see [Particles in flight](lighting.md#particles-in-flight)). Their sizes and speeds are in units | 1 to 4 names |
| `pops` | small flashes in the flash's colours: `early` of them in the frames of `before`, on the hull; `count` at pieces of the hull on their way, within `frames` after the flash; `size` is their radius | count and early to 16 |

Every part is optional and a part left out is not drawn. Each piece, ember and spark flies in a straight line at the
speed it left with, added to the velocity the blast has (the destroyed body's own with `explosion_keeps_velocity` 1,
none without): nothing slows down, and the pieces are placed in the world, so a piece that flies toward the eye grows
and the whole burst is seen from the side as the eye moves. A piece ends between 0.65 and 1 of the burst's life, its
picture thinning over its last three frames. The bursts are drawn over the ships (as the looks of a blow are), from
the cockpit and from a flown craft; the screen holds at most 32 at once.

`hit_shake` makes a blow that harms what is flown shake the picture, by the same machinery as a bump
(`shake_least`, `shake_most`, `shake_frames`): from `shake_least` for a light blow up to `shake_most` at `hit_shake`
damage and above, the first jolt going away from the side the blow came to. A ram has its own shake, a blow the
shields turned shakes nothing, and the old shake of a hit on the ship (a whole-screen scroll when the damage crosses a
part) is not added to it. `hit_nudge` pushes the ship a little as well: `hit_nudge` thousandths of a speed unit for each
point of damage, at the place of the blow and along it (a bolt or missile along its nose; a beam that tells no place along
the ship's nose, so one from the front pushes it back). A shot that carries a momentum of its own (`bolt_mass`,
`missile_mass`) and a ram push as they always did, with no nudge on top. The nudge changes the ship's velocity and so
is part of the fight's hash; the record is not.

## Shots, blasts and recoil

With `bolt_mass` (or `missile_mass`) above 0 a shot that strikes a ship, a craft or the player's ship gives it
momentum. The shot is spent (or tumbles away) on the strike, so the two stick for that moment: the body takes
`mu * v`, with `mu` the reduced mass of the shot and the body (the shot's mass is the pack's thousandths of a mass
unit, the body's is the mass a bump uses) and `v` the shot's velocity against the body's (the shot's velocity
includes the shooter's with `shots_inherit_velocity`). What the body gains the shot loses: the momentum of the pair is
kept. The impulse acts at the place the shot struck, so it changes the body's drift and its spin as a bump's
impulse would (with `rigid_contacts` by the body's inertia about its centre of mass, without it by `spin_scale`; the
cap on a bump's spin holds). A shot hits only once, however many bodies its path crosses.

With `blaster_bolt_mass` above 0 the bolts of the blasters of a launched craft that is flown weigh that instead of
`bolt_mass`, both for what they give what they strike and for the craft's recoil below, so that a light craft is not
thrown about by its own guns and momentum is still kept.

With `recoil_fraction` above 0 a ship that fires a bolt, or launches a missile, takes
`recoil_fraction / 1000` of the shot's momentum in its own frame (its mass times its muzzle speed along its nose)
the other way, at the muzzle. A barrel off the ship's centre line turns the ship as well as pushing it. With
`recoil_fraction` 1000 the momentum of ship and shot together is kept. A craft that is flown has no attitude hold, and
the barrels of a model are not on the line of its centre of mass, so with the recoil taken at the muzzle each volley
turns it about its sideways axis and holding the fire key spins it up to the spin cap; with `craft_recoil_centre` 1 the
recoil of a launched craft (category 3) acts through its centre of mass instead: the push is the same and the turn is
none.

A kind of craft that is pushed out of its bay (`eject_speed` and `eject_frames` in `launch_types`) may also give
`eject_release_frames`. When the push ends, the push's own drift (not the ship's velocity the craft carries) is taken back
in that many equal steps, one a frame, the last taking what is left, so that the craft then goes where its nose points
relative to the ship's way at the launch. The push's momentum was given to the ship at the launch; taking it back is the
craft's own engine at work, not a reaction on the ship, so the ship takes nothing more. 0 or without it: the push stays in
the craft's drift as before.

A kind of craft in the wide fight may give a `model` (0 to 127, the number of a mesh of the player's side's list, and of
the player's list of `content/hit_boxes.json`). The craft is then drawn as that model and is struck, bumped, pushed and
weighed by its boxes, instead of the fight's own choice (model 2, the one missile, for a craft that does damage; model 0
for one that does none, as the pack that leaves the key out has them). Its state (what it does and how it is hit) is not
changed, only what it looks like and the boxes it has. A pack with `models/ships.json` must give a number that is one of
its meshes.

With `blast_impulse` and `blast_radius` above 0 a body that is destroyed (a ship, or a missile that bursts) pushes the
ships, craft and the player's ship within `blast_radius` units of it away (a launched missile weighs its `missile_mass`; pods and probes are exempt from the recoil and the strike: they weigh what a body of their hull does). At its middle the impulse is the destroyed
body's mass times `blast_impulse` thousandths of a speed unit; it falls in proportion to the distance to nothing at the
radius. It acts at the middle of the nearest box of the body that is pushed, away from the blast, so a blast beside a
ship turns it too. Parts, shots and scenery are not pushed.

Without more, every body takes the same push whatever its size, so a light one is flung far. With `blast_by_size` 1 a
body takes the share that the area it shows takes: the square of its radius against the square of the player's ship's
(`player_radius` of the fight's numbers), and never more than the whole. The player's ship, and any body as large or
larger, is pushed as without it; a smaller one less, a launched craft (radius `missile_radius`) as a rule very little.

With `damage_by_energy` 1 a ram costs by the kinetic energy its bump takes out of the two bodies along the normal,
`(1 - e) * J * closing / 2` for the normal impulse `J` and the restitution `e`, against the energy that the reference
ram (the reduced mass `damage_ref_mass` at `damage_ref_speed`) takes out, `(1 - e^2) * damage_ref_mass *
damage_ref_speed^2 / 2`. `damage_ref` is still what the reference costs, `damage_cap` and `damage_floor_speed` hold, and
a head-on ram of two bodies through their centres costs what it does by speed and reduced mass (to a point of rounding). A ram that turns a
body (with `rigid_contacts` part of the closing goes into the spin, and the effective mass of the contact is less than the
reduced mass) or strikes slanted takes out less, and costs less. With `contact_points` above 1 the energy is what all the points' impulses take out together (the further points' at restitution 0, `J * closing / 2` each), so a body slapped flat onto another costs what it took out, not only what the first point did.

## Gravity

With `gravity_constant` above 0 a body of scenery that has a mass pulls the ships, craft and (with `gravity_feel` 4)
shots of the fight toward its middle, by Newton's law: a mass `m` pulls a body `r` units away by
`gravity_constant / 1000 * m / r^2` units a frame, each frame, in the line between them. The mass of a body of scenery
is given where the game places it (the pack's `scenery`; a body with no mass pulls nothing); with `gravity_between` 1
the ships and craft (and shots, if they feel it) pull each other too, each by its mass as the fight weighs it (`mass_of`:
`player_mass` for the player's ship, else the hull or the mass the body has), and the two of a pair take exactly
opposite changes of velocity for equal masses. A body of scenery is never pulled and never moves.

The pull is worked out from the places at the start of a frame, added to each body's velocity (its `drift`) before
the frame's motion, in the order of the table, so the result does not depend on how the bodies are visited. A real
pull at a real distance is far below one fine unit (1/256 of a unit) of velocity a frame, so each body keeps the part
of its velocity below a fine unit (in 2^-16 of one, on each axis) and the pulls add up until they make whole fine units;
that part is in the fight's hash once it is not 0 on any axis, so a fight without gravity hashes as it did. A body whose
drift the pack's drift decay or thrust cancelling takes off each frame loses what gravity gave it in the same way as it
loses any drift; a ship that coasts keeps it. That is the default (`gravity_through_thrust` 0): a ship whose engines are
at work (`thrust_cancel`, 800 fine units a frame, against a pull of a few thousandths of one) and the assisted player feel
almost no pull. With `gravity_through_thrust` 1 the sum of what the pulls have added is kept apart as the body's `fall`:
thrust cancelling, the decays and the assist act on the drift without it and it is put back after, so every body falls
as a coasting one does, and the engines work against a pull only by thrusting along it. A solid sphere that holds a body
up takes the inward part of its fall off, so a body at rest on a world does not gather one without end. (The fall is in
the fight's hash once it is not 0.)

Inside a body's own radius `R` (a body of scenery's `radius`, a ship's) the pull falls in proportion to the distance
(`m * r / R^3`, as inside a ball of even density), so it never grows without end where bodies overlap, and it is 0 at the
body's middle. A pull is held to 65536 fine units a frame, each frame; with `gravity_reach` a body farther than that many
units from another does not feel it, which bounds the work of a crowded fight (the work is the number of pulling bodies
times the number of bodies that feel it, at most 80 times 64). The arithmetic is whole numbers throughout; the bounds are
in `games/wide/combat/wide_gravity.cpp`.
