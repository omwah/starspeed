# Showing a wide fight

A fight in the wide world has places that do not wrap, so what draws it cannot take 16-bit
offsets. The shared drawing was widened in a way that leaves the original games' pictures as they
were, and the wide fight has its own screen, which answers in its own way what the original games'
screen answers from their world.

## What was widened, and what was left alone

| Original | Wide twin | What differs |
|---|---|---|
| `flight::project_point` | `flight::project_point_wide` | 32-bit offsets, sums in 64 bits, no cap at 16,383 units; a result off the screen is held to the 16-bit screen numbers |
| `draw_bracket` | `draw_bracket_wide` | puts the bracket with the wide projection |
| `radar::draw_contact` | `radar::draw_contact_wide` | 32-bit offsets; a thing beyond the radar's range on any axis is not drawn (it would not be, at any distance), the rest are narrowed and drawn as before |
| `look_from`, `beam_shapes`, `ray_shape`, `show_target` | `look_from_wide`, `beams_wide`, `ray_shape_wide`, `show_target_wide` (`games/wide/screens/fight_view_wide.h`) | the offsets from the eye are exact and 32 bits; things are put farthest first by an exact squared distance |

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

`combat::wide_fight` (`games/wide/combat/wide_fight.h`) forwards every `fight_sim` call to a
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

## How the combat screen reaches them

`combat_screen` (games/common/screens/screens.h) is what the cockpits of both worlds share: the frame
loop, the player's orders, the ship, the console's lines and the cockpit's picture. The screen of each
world derives from it and answers its hooks: `dos_combat_screen` (dos_combat_screen.h, in the original
games' library of screens) flies a `dos_fight`, `wide_combat_screen` (wide_combat_screen.h, in the wide
world's library of views; its flying and seeing in `combat_screen_wide.cpp`) a `wide_fight`. A game's
rules make them through `screens::cockpit_maker`: the program's makes the wide screen when the assets'
`world_numbers.world` is `wide` (it comes from the game's `rules/fight_world.json`, see
`docs/modding/experimental/fight-world.md`), and the original games' screen otherwise.

| Hook of the shared screen | The original games' screen | The wide screen |
|---|---|---|
| `steer` | the limits, then the screen's attitude | the same limits, then `steer_flown`; the stars follow what was turned |
| `move_flown` | the speed toward the throttle on the world's object | the speed toward the throttle; the world turns and moves the body |
| `move_dust` | the eye's movement in 16 bits | `move_dust_wide`: the eye's exact movement in whole units |
| `take_frame_view` | `look_from`, `beam_shapes`, `ray_shape` | `look_out_wide`: `look_from_wide`, `beams_wide`, `ray_shape_wide` through the body's camera |
| `draw_objects_into` | `seen_object`s with the screen's camera | `seen_wide` with the body's camera; a frame drawn before it settles is shown from `clone()` |
| `draw_sky_of_world` | the screen's camera | the projection of the body that looks |
| `draw_radar_contacts` | `draw_contact` | `draw_contact_wide` at the exact offsets from the eye |
| `draw_target_bracket` | `draw_bracket` | the layout's mark, or `draw_bracket_wide` |
| `target_now` | `show_target`, on a copy until the frame has settled | `show_target_wide`, the same |
| `situation` | from the world's object | from the body |

What only the wide world has (its minds, before the step: `before_step`; its scenery; its clock of the
views between the ticks; its blows' and bursts' effects; the cinematic views and the shots that come by
themselves; the compass, the true speed and the flight path marker) is the wide screen's, reached through
hooks that do nothing in the original games' screen.

The drawing itself is not the screen's: `look_out_wide`, `draw_sky_of_world`, `draw_objects_into` and
`radar_marks` keep what is the screen's (which look is settled, where the dust was last moved, the mesh
layer, the chosen target) and hand the rest to `wide_view_painter` (`games/wide/screens/wide_view_painter.h`),
which draws any `wide_fight` from the eye of any body: the sky and the dust, the bodies from the model
catalogue at the high byte of their model number, the shields as their boxes, the scenery's and the sky's
meshes, the beams, the ray and the glare, and the radar's marks. It changes nothing of the world but what a
look counts down, so a world whose bodies are placed by hand, which no fight runs, is drawn by the same code
(`tests/unit/wide_view_painter_test.cpp`, which also pins the cockpit's pictures as they were drawn before
the painter was taken out). A window (`wide::view_window`) moves the view of its `viewer` alone: the ship's
(0) in a fight, any body's elsewhere.

What only needed a number the interface gives (`view_sound`, `engine_sound`, `streak_percent`,
`move_stars`, the target's hull) is the shared screen's, which reads it from `sim_` for both worlds.

The turret is flown as in the original's fight: the steering of a wide body cannot reach it (the world
leaves parts alone), so the screen turns its own attitude and the wide screen's `move_flown` gives the turret's body
that heading with `face`. The screen's `attitude_` and `missile_attitude_` are not read in the wide
fight, except for the turret; the camera, the projection and the dust come from the bodies.

`tests/unit/fight_world_screen_test.cpp` flies a practice fight headless in the wide world twice (same
hash), in the original's without the flag, and the turret, the ship's turn and a given speed in both.
