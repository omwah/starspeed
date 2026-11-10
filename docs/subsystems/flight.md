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

The original reads a key press as one whole step of turn: `0x2000`, an eighth of a turn (45 degrees).
It is mostly played with the mouse, where each pixel of movement is a 1/256 step. The flight screen
keeps the keyboard's step. A mouse needs relative motion in the input layer, which is not there yet.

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

Read from how the original uses them, not guessed from pictures:

- **0, 1, 2**: whole ships. The original's ship gallery shows exactly these for the player's people.
- **4 and 17**: shots. Which one is fired depends on the shooter's weapon: a shooter in the state the
  original numbers 5 fires 4, anything else fires 17. Both fly at speed 500.
- **5**: what a shot turns into when it hits something.
- **6 to 12**: the seven frames of an explosion. A destroyed ship is replaced by an explosion object
  whose model number is 6 plus its frame counter, drawn smaller or larger with distance.
- **3, 13, 14, 15, 16**: not traced to a use yet. (The earlier ship viewer shows all of them.)
