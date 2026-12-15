# Flight

How a ship turns and moves. These parts are the original's, reproduced exactly:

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

**Speed** (`throttle`, `accelerate`). The throttle keys set a target speed (see [controls](../controls.md)):
full is the ship's top speed, throttle up adds ten up to it, throttle down takes ten off down to zero. Each frame the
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

The mouse's movement comes from the input layer (`mouse_steer_dx`, `mouse_steer_dy`, counted as if the screen were
320 units wide, whatever its size), and
each such unit asks for a 1/256 of a turn. This is only as good as the pointer: unless the window holds it, it stops at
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
- The limit is what the thing flown could turn in the original unless a layer says
  otherwise: it may let it turn faster or slower, up to half a turn a second. A layer that counts by the frame says so
  (`basis`): what it gives is then the frame's turn, held only to an eighth of a full turn (`frame_turn`).
- A layer is chosen by name from a catalogue that the built-in modules fill (`register_flight_layer`); one
  registered under a name already there replaces it.
- `original_flight_controls` is the games' own: the Shift and Alt combinations, one steering or repeating throttle key
  a frame, the mouse summed between frames, the joystick, airplane control.

- `quick_flight_controls` keeps the original's keys and orders and turns much faster: each frame up to a quarter of
  the thing's turn of a second (ship 42 degrees a second, turret 337, flown craft 253; the original's 11, 90 and 67).
  A pixel of the mouse is `0x40` of turn times `mouse_speed`; movement beyond a frame's most is dropped, so the
  turning stops when the mouse does. (A pixel here is a unit of steering, 1/320 of the picture's width.) In a fight
  in the wide world the situation says `fine_mouse`, and the layer reads `input_state::mouse_steer_fine_dx`/`dy`
  (256ths of a unit, the remainder carried by the input state) and turns by them at `mouse_speed` in 256ths,
  carrying the part of a step of turn to the next frame: whole numbers only, so a replay turns the same, and the
  frames' turns add up to the movement's. Without it (the original games' fights) a frame turns by its whole units,
  as before. A held key and a joystick pushed
  all the way turn at the most. From the turret the ship holds its course, as under the original's. Unlike the
  original's, it keeps each view's aim (`keeps_aim`): the turret is found aiming as it was left, in the same
  direction in space however the ship has turned meanwhile (the original's starts straight ahead each time), and a
  turn asked for and not yet made when the view changes between ship and turret is forgotten.

Another layer implements the interface and is added to the list in `catalog.cpp`; `tests/assets/flight_controls_slice_test.cpp`
has a small one. Only the fights go through a layer: the chart, the trading page and the other screens read their
input themselves.

The fights themselves (the cockpit, the other ships, weapons, the stars and the instruments) are in
[combat](combat.md).

## The flight screen

`flight_screen` is a small screen for the tests, which the game does not reach: it flies the player's ship among a
few of the ship catalog's small objects. The camera matrix is built from the ship's angles the way the original
builds it, objects are placed relative to the ship with depth as a negative z, and far objects are drawn first. The
game's own cockpit is `combat_screen` (see [combat](combat.md)).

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
- **13**: the probe the player launches to survey a system.
- **14, 15, 16**: not used as a model number by the flight code. (They look like simplified copies of 0, 1 and
  2.)
