# Flight

How a ship turns and moves. These parts are the original's, reproduced exactly (compared
with it over hundreds of thousands of random cases):

**Arithmetic** (`flight_math`). Angles are 16-bit fractions of a turn. Sine and cosine come from a
257-word table (one entry per 1/256 turn) interpolated on the low byte; products are Q15 and round.
`arcsin` and `arccos` search the table backwards and interpolate. Flight uses this table, not the one
the 3D renderer uses.

**Turning** (`attitude`, `turn`). Each tick the pilot's controls give three turn rates: yaw (left and
right), pitch, and roll (Shift with left and right). Controls are read afresh every tick, so a rate is
zero unless a key was pressed. The ship's orientation matrix is multiplied by a rotation for each
non-zero rate (roll, then pitch, then yaw), the three angles are read back from the matrix (with the
special cases for pointing straight up or down and for angles that jump nearly half a turn), and the
matrix is rebuilt from the angles so rounding never accumulates.

**Moving** (`advance`). A free-flying object covers `speed * ticks / 32` units a frame. That is split
by the pitch into a climb (sine) and a level run (cosine), and the level run by the heading into x
(sine) and y (cosine). The axes are x east, y ahead at heading zero, z up. The previous position is
kept.

**Speed** (`throttle`, `accelerate`). `F` (full throttle) and the `+`/`-` keys set a target speed:
full is the ship's top speed, `=` adds ten up to it, `-` takes ten off down to zero. Each frame the
ship's speed closes on the target by at most `top_speed * ticks / 128` (rounded up), and the engines
report starting from rest and coming to a stop (the original plays a sound for each).

## What a key press means

A steering key asks for `0x2000` of turn, which is far more than anything can turn in a frame, so in the fight
a press turns what is flown as fast as it can for one frame. The fight takes one such key a frame: the press, and
then each automatic repeat the system makes while the key is held (as the original reads its keys from the
keyboard's buffer). What a key asks is added to what the mouse asks before the limit (`original_asks`).

What a ship can turn is counted by the second: each of the fight's frames (15 a second) turns a fifteenth of it at
the most (`limit_turn`). The escape pod's flight and the sight of a fleet passed on a journey are timed in seconds
the same way.

The mouse's movement comes from the input layer (`pointer_dx`, `pointer_dy`, in the 320x200 logical space), and
each pixel asks for a 1/256 of a turn. This is only as good as the pointer: unless the window holds it, it stops at
the window's edge, where the original reads raw motion.

A joystick (a gamepad's left stick) asks in proportion once it is more than 16 of 127 from the middle
(`stick_asks`), for each turn the mouse says nothing about; holding the left shoulder makes its sideways motion roll.
The throttle keys work again with each repeat as well. Home puts what is flown at the middle of space, level and
standing, and Alt-Z shows ten times the frames in a second.

## Control layers

What the player wants and what the fight allows are kept apart (`games/common/controls`):

- A control layer (`flight_controls`) reads the input. In each tick it gives `flight_orders` (the commands, and
  whether the fire is held) and `throttle_orders`; in each game frame it gives the turn asked for (`take_turn`) and
  the most that may be turned in a second (`turn_limit`).
- The fight decides what is allowed: what may be done from the view or in a battle, that the fire has to be let go
  after the view changes, and that a beam holds what it has caught. No layer gets round these. Each frame turns no
  further than its share of the layer's limit (`limit_turn`).
- The limit is what the thing flown could turn in the original (less with damaged engines) unless a layer says
  otherwise: it may let a ship turn faster, up to half a turn a second.
- `original_flight_controls` is the games' own: the Shift and Alt combinations, one steering or repeating throttle key
  a frame, the mouse summed between frames, the joystick, airplane control.

Another layer implements the interface and is added to the list in `catalog.cpp`; `tests/assets/flight_controls_slice_test.cpp`
has a small one. The chart, the trading page and the other screens still read their input themselves.

## Not done yet

- Objects other than the player's ship are drawn where they are but do not move or fly themselves
  (the 19 ship AIs are not decoded). Objects attached to other objects (the original's "carried"
  kind) and the knock a ship gets from a hit are not moved yet.
- The ship's top speed (a ship statistic), the frame rate (the original counts timer ticks per
  frame) and the scene itself are stand-ins in `flight_screen`.
- No starfield, HUD or cockpit, weapons, targeting or planets and terrain.

## The flight screen

`flight_screen` (FLY on a system page) flies the player's ship among a few of the ship catalog's small
objects. The camera matrix is built from the ship's angles the way the original builds it, objects are
placed relative to the ship with depth as a negative z, and far objects are drawn first.

## What the player's ship models are

Read from how the original uses them (its models are numbered; the player's catalog is `us3d`):

- **1**: the player's own ship.
- **0 and 2**: things the player launches. Weapon types 0 and 1 (damage 400 and 100) launch model 2,
  a homing missile; weapon type 2 (no damage) launches model 0. The original's ship gallery also
  shows 0, 1 and 2 as the player's people's ships, so these shapes are doing double duty.
- **3**: the player's cannon bolt, fired from either side of the ship.
- **4 and 17**: an enemy's shot (which one depends on the shooter's weapon).
- **5**: what a shot turns into when it hits.
- **6 to 12**: the seven frames of an explosion. A destroyed ship is replaced by an explosion object
  whose model number is 6 plus its frame counter.
- **13**: the probe the player launches to survey a system ("(a line of the game)" when it ends).
- **14, 15, 16**: never used as a model number anywhere in the flight code, so probably unused in
  Lightspeed. (They look like simplified copies of 0, 1 and 2.)
