# Showing a wide fight

A fight in the wide world has places that do not wrap, so what draws it cannot take 16-bit
offsets. The shared drawing was widened in a way that leaves the original games' pictures as they
were, and the wide fight has its own twins of the functions that read the original's world.

## What was widened, and what was left alone

| Original | Wide twin | What differs |
|---|---|---|
| `flight::project_point` | `flight::project_point_wide` | 32-bit offsets, sums in 64 bits, no cap at 16,383 units; a result off the screen is held to the 16-bit screen numbers |
| `draw_bracket` | `draw_bracket_wide` | puts the bracket with the wide projection |
| `radar::draw_contact` | `radar::draw_contact_wide` | 32-bit offsets; a thing beyond the radar's range on any axis is not drawn (it would not be, at any distance), the rest are narrowed and drawn as before |
| `look_from`, `beam_shapes`, `ray_shape`, `show_target` | `look_from_wide`, `beams_wide`, `ray_shape_wide`, `show_target_wide` (`screens/fight_view_wide.h`) | the offsets from the eye are exact and 32 bits; things are put farthest first by an exact squared distance |

Three things differ from what the flat view does and are worth knowing. `project_point_wide`
agrees with `project_point` to a pixel at the original games' focal length of 256 and to two pixels
at any other. A ship of the tipped owner is tipped about its own right axis after its attitude, so
for a rolled ship it is not the same as adding the tip to the pitch angle (an unrolled ship is the
same either way). `show_target_wide` holds the place of the display to the 16-bit numbers it is
given in (a body of radius over 8191 is shown as far as they reach, not wrapped).

The originals are untouched: `project_point` still divides in 16 bits the way the original games'
drawing does, and `draw_contact` still takes 16-bit offsets.

`present::draw_object` (the thing a screen hands a painter) holds its place as 32 bits. The
original-renderer painter narrows it to 16 bits before it draws; the original games' values are
always in range, so what it is given is unchanged. The mesh painter sums the place in 64 bits.
Both are kept to the pictures the slice tests pin: a change here that moves one of their hashes is
a mistake and is undone.

## What a wide fight can say that a flat one cannot

`combat::wide_fight` (`games/common/combat/wide/wide_fight.h`) forwards every `fight_sim` call to a
`wide::wide_world`. Besides these it has:

 - `look(eye)`, `camera(eye)` and `projection(eye)`: the angles and matrices a screen draws with,
   made from the body's attitude. They agree with what the screen makes from the 16-bit angles to
   within the original's own sine table (its steps are 8 units of angle, so a level camera is 13
   off the true rotation). A craft that has pitched over backwards gets the turned-about camera
   that `combat_screen::view_of` gives it; `projection` does not, as the original's does not.
 - `from_eye(eye, to)`, `offset(from, to)` and `moved(index)`: whole units, exact, nothing wraps
   (the differences of two places are taken in 64 bits; `moved` is the whole units of where the
   body is less those of where it was, so the frames add up to the units travelled).
 - `steer_flown(rates)`: this frame's turn of the flown craft, as `flight::turn` takes it. The
   roll goes to the world with its sign turned, since `flight::turn` makes the roll angle smaller
   for a positive roll and the world makes it bigger.

## Tests

`tests/unit/wide_fight_test.cpp` checks the cameras against the screen's own, the table's copies,
that a ship 100,000 units off is seen and projected where it is, the order and flashes of what is
seen, and the beams. Two of its tests run a fight of toy ships through `fight_sim` alone; they fail
(they are never skipped) if the wide world stops making the species' ships. The flown craft's turn
is checked against `flight::turn` for yaw, pitch and roll, each way, from three attitudes: what the
turn changes agrees within 8 units of Q15 (the original's sine table is what differs), where a sign
turned about makes a difference of a thousand.
