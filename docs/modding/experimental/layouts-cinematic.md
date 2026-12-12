# The cinematic views

*Experimental.* A cinematic view is a camera outside the ship, looking at it from an angle: three-quarter from the
front, low from behind, following it. A game with cinematic views gives the player a key that steps through them, and
may show one by itself at a moment of the fight (a craft leaving its bay, the ship arriving, being destroyed). A pack
gives the views in `layouts/cinematic.json`. The [schema](../schemas/cinematic.schema.json) lists every key.

A cinematic view draws no readout or mark of any kind over the picture: no label, aim mark, radar, target mark or
message line. The picture is the ship and what is round it. (That is why a view's name is never shown, and the file
has no words.)

**What the program does today.** The file is read and checked by `starspeed-pack check`, and the views are shown:

- F2 (Back, View or Select on a gamepad: the action `flight.cinematic_next`) goes through the views that are in the
  cycle for what is flown, in the order of the file, and back to the ordinary view after the last. In a fight of the
  wide world with a cockpit picture only; in the turret's view, and while the drive, a meeting or the escape pod have the
  cockpit, it does nothing.
- A shown view fills the whole screen with the world as the camera sees it, with the view's `fov` and `roll`, and draws
  nothing else over it. The ship (or craft) is drawn from outside, and lit for a moment when it is struck.
- A view whose `mode` is `look` (or `player`, with the Settings choice at its default, look only) leaves the ship as it is:
  the steering, the throttle and the action keys (fire, launching and recalling craft, matching speed, the jettison, the
  next target, the escape pod, the attitude hold and the flight assist) are not heard. The pause, the chart, the status
  page, the engine room, the probe, the hail, the spindrive and F2 itself work. A view whose `mode` is `steer` hears them
  all as in the ordinary view; it aims by the ship's own nose, and has no mark for it.
- Space (the turret and the craft) and V (the windows) end a cinematic view and then do what they always do. So does
  what is flown changing (a craft launched, lost or recalled) and the drive, a meeting or the pod taking the cockpit over.
  A page over the cockpit (the pause menu, the chart, the Settings) leaves the view as it was, and its camera stands
  while the page is over it. When the ship breaks up the view stays and the camera stands where it was: the blast is
  watched from there.
- The camera is worked out each tick from whole numbers and changes only what is drawn: the fight, its saved state and its
  recordings are the same with a view shown and without.

Not yet: the Settings lines for the choice between steer and look only and for the shots that come by themselves, the
shots themselves (`auto`), the free camera and the docking ports' `camera`. A pack that gives these keys is read in full,
and its fights show only the views the key reaches.

- A pack without the file has no cinematic views, no key for them and no Settings line: nothing changes.
- Only a game whose fights are flown in the wide world may have the file (`rules/fight_world.json` says
  `"world": "wide"`).
- A file the program cannot read stops the game, saying the file and the place in it.

## A complete minimal example

One view, from above the ship's right front, looking at its middle. Put this in `layouts/cinematic.json`:

```json
{
  "views": [
    {"id": "bow", "at": [720, 1104, 360], "look_at": [0, 96, 24]}
  ]
}
```

That is all a view needs: a name (`id`) and the place of the camera (`at`). Everything else has a default: a field of
view of 60 degrees, no tilt, fixed to the ship (it moves and turns with it), the player's Settings choice for who
flies, the ship's own hit shake, in the cinematic key's cycle, and no automatic shot.

Units are the fight's own: 24 to a metre. Places are measured from the ship's centre, along the ship's own axes: `x` to
the right, `y` ahead, `z` up. So `[720, 1104, 360]` is 30 metres to the right, 46 ahead and 15 up, and `[0, 96, 24]`
(4 metres ahead of the middle, 1 up) is the point the camera aims at. To add a view, copy a line of `views`, give it a
new `id` and change `at`.

## A fuller example

```json
{
  "muzzle": [-200, 520, -40],
  "glow": [{"at": [-120, -540, -60], "radius": 40, "colour": 87}],
  "free": {"allowed": true, "photo_mode": true, "speed": 240, "max_distance": 48000, "solid": true},
  "views": [
    {"id": "bow", "at": [720, 1104, 360], "look_at": [0, 96, 24], "fov": 50},
    {"id": "stern", "at": [-624, -1200, -312], "look_at": [0, -144, 0], "fov": 50,
     "motion": {"kind": "orbit", "degrees_per_second": 2, "axis": "up"}},
    {"id": "hero", "at": [-360, 768, -192], "look_at": [0, 192, 72], "fov": 70, "roll": 5,
     "mode": "look"},
    {"id": "chase", "at": [0, -1920, 432], "look_at": [0, 720, 0], "fov": 45, "mode": "steer",
     "motion": {"kind": "chase", "place_lag": 50, "turn_lag": 30}},
    {"id": "dock", "at": [768, -864, 528], "frame": "ship_and_target", "fov": 60,
     "motion": {"kind": "chase", "place_lag": 20, "turn_lag": 20}, "cycle": false,
     "auto": [{"on": "dock_approach", "seconds": 0}]},
    {"id": "launch", "at": [336, -432, -360], "look_at": [0, 288, -120], "mode": "look",
     "cycle": false, "auto": [{"on": "launch", "seconds": 4}]},
    {"id": "hornet_chase", "for": "craft", "at": [0, -300, 90], "look_at": [0, 120, 0], "fov": 55,
     "motion": {"kind": "chase"}}
  ]
}
```

## The file

| Key | What it is | Default |
|---|---|---|
| `views` | the list of views, at most 16 (see below). The file must give at least one, or allow the free camera | none |
| `muzzle` | where the ship's lance beam starts, `[x, y, z]`: a beam seen from outside leaves the lance, not the ship's centre | the ship's centre |
| `glow` | up to 8 lamps at points of the ship, drawn for the ship's drive: `at` `[x, y, z]`, `radius` (1 to 2000 units), `colour` (palette entry, 0 to 255), `throttle` (true, the default: as bright as the throttle; false: always) | none |
| `free` | the free camera, see below | none: no free camera |

The glow, the muzzle and the free camera are for the game's own ship. A craft's view shows no glow.

## A view

| Key | Meaning | Values | Default |
|---|---|---|---|
| `id` | the view's name; used by `auto`, and by a docking port's `camera` | lower case letters, digits and `_`, starting with a letter, 1 to 24 long; no two views have the same | needed |
| `at` | where the camera is, from the ship's centre | `[x, y, z]`, each a whole number from -32767 to 32767 | needed |
| `look_at` | the point the camera aims at | `[x, y, z]` as `at` | `[0, 0, 0]` |
| `frame` | `"ship"`: aim at `look_at`. `"ship_and_target"`: aim between the ship and what it is docking with, or its target, so that both stay in the picture (`look_at` is used only while there is no target: the camera then aims at it, as a `"ship"` view does). The camera is drawn back until the angle between the two directions is at most four fifths of `fov`, so each is within two fifths of `fov` of the line of sight. `fov` is the angle across the picture: in a picture wider than it is tall, a ship and a target that are nearly one above the other can lie just outside its top or bottom edge | `"ship"`, `"ship_and_target"` | `"ship"` |
| `roll` | the camera's tilt, whole degrees, clockwise as seen | -180 to 180 | 0 |
| `fov` | the field of view across the picture, whole degrees | 20 to 120 | 60 |
| `for` | what the view is for: `"ship"` (the game's own ship), `"craft"` (the craft the ship launches and the player flies: the hornet, the maul...) or `"both"`. The places of a craft's view are in the craft's own units and axes | `"ship"`, `"craft"`, `"both"` | `"ship"` |
| `mode` | who flies while the view is shown: `"steer"` (the pilot flies and fights as usual), `"look"` (the flying and fighting keys do nothing: the ship keeps its throttle and holds its attitude), or `"player"` (the Settings choice between the two) | `"steer"`, `"look"`, `"player"` | `"player"` |
| `motion` | how the camera moves (below) | an object | fixed to the ship |
| `shake` | how much of the cockpit's hit shake the view shows, per cent | 0 to 200 | 100 |
| `cycle` | whether the cinematic key reaches the view. `false`: only an automatic shot, or a docking port's `camera`, shows it | `true`, `false` | `true` |
| `auto` | the events that show the view by themselves (below) | a list of at most 8 | none |
| `avoid_hulls` | the camera is kept out of every body's hit boxes and 4 units beyond them (for a view that can end up inside a station): it is moved toward the ship's centre until it is out of every body but the ship's own, then, if it is still in one, outward from the ship's centre (behind the ship, for a camera at the centre), and failing that to a place beyond the bounds of them all. The world's edge does not stop it (it is moved the other way along the line instead); only a body larger than the world, with the ship in the middle of it, can hold the camera | `true`, `false` | `true` |

The cinematic key (F2; Back on a gamepad) goes through the views in the order of the list, the views for the ship
you are flying only (the ship's, or a craft's: a view `for` `"both"` is in both), and the press after the last goes
back to the ordinary view. The Space and V keys leave a cinematic view and then do what they always do.

Angles you type are whole degrees: the program turns them into its own 65536-to-the-turn units itself.

## Motions

`motion` is an object with `kind` and the keys of that kind. A key of another kind is refused (`'seconds' is a key of a
drift motion, and this one is chase`). Left out, the view is `fixed`. All motions are only in the picture: they never
change the fight.

| `kind` | What the camera does | Keys |
|---|---|---|
| `fixed` | moves and turns with the ship, so that the ship stays still on screen and the stars wheel behind it (a window outside the hull) | none |
| `orbit` | `at` goes slowly round the ship | `degrees_per_second` (needed: whole degrees, -180 to 180, not 0; negative goes the other way), `axis` (`"up"`, the default, or `"ahead"`) |
| `drift` | goes in a straight line from `at` to `to`, then at `to` stays (`hold`), goes back to `at` in the same time and stays there (`back`), or goes to and fro for ever without a jump (`loop`) | `to` (needed: `[x, y, z]`), `seconds` (needed: 1 to 120), `then` (what it does at `to`: `"hold"` the default, `"back"` or `"loop"`) |
| `chase` | follows `at` and the ship's attitude late, so that when the ship turns the camera swings after it. The lag is the time in which the camera closes all but a sixty-fourth of a sudden gap (the ship's place and the angle of its turn); it never overshoots, and it is exact again once it has caught up. 0 is no lag at all | `place_lag` (hundredths of a second, 0 to 1000, default 50), `turn_lag` (the same, default 30) |
| `flyby` | when the view is chosen the camera is put ahead of the ship and stays still in the world while the ship passes; it is put ahead again once the ship is farther than `replace_beyond` | `ahead` (needed: units ahead of the ship, -32767 to 32767), `side`, `up` (default 0), `replace_beyond` (needed: 1 to 60000 units) |

## Automatic shots

`auto` lists events. When one happens the game shows the view by itself, and after `seconds` goes back to the view the
pilot had. Each entry is `{"on": <event>, "seconds": <whole seconds>}`; `seconds` is 1 to 60 and left out means 4.

| `on` | The event |
|---|---|
| `launch` | a craft leaves its bay |
| `recall_home` | a craft is taken back in |
| `arrive` | the ship is out of the drive in a system |
| `docked` | the ship has docked |
| `dock_approach` | the ship enters the corridor of the port it has targeted |
| `destroyed` | the ship is destroyed |

- `"seconds": 0` means for as long as the event lasts, and is only for `docked` and `dock_approach`; the other events
  last no time, so they need a time.
- A view names an event once. Two views for the same ship that name the same event: the first in the list is used.
- Any flying or fighting key ends an automatic shot at once, and that key does what it always does.
- An automatic shot does not start while the pilot flies a craft (except for a craft's own view) or while a hostile
  ship is within the radar's range, except for `destroyed`.
- The player can turn automatic shots off in Settings.

## The free camera

`free` is a camera the pilot moves round the ship without being tied to it, with the thrusters' keys. It is a last step
of the cinematic key's cycle, off unless the file allows it.

| Key | Meaning | Values | Default |
|---|---|---|---|
| `allowed` | the free camera may be used | `true`, `false` | `false` |
| `photo_mode` | it may also be used with the fight paused (needs `allowed`) | `true`, `false` | `false` |
| `speed` | how fast it moves, units a second (240 is 10 metres a second) | 1 to 9600 | 240 |
| `max_distance` | how far from the ship it may go, in units | 1 to 60000 | 48000 |
| `solid` | it is kept out of every body's hit boxes (`false`: it passes through hulls and shows their insides) | `true`, `false` | `true` |

A file with a `free` that allows the free camera need not give any view.

## Docking ports

A docking port will be able to name the view that shows its approach, by a `camera` key (the `id` of a view of this file)
in `rules/ports.json`, once that file exists. A name that is no view of this file is refused:

    rules/ports.json: harbour.cradle: 'camera' names the view "dock", which layouts/cinematic.json does not have (its views: bow, stern)

Without a `camera` the approach shows the first view that has the event `dock_approach` in its `auto`. Today the file of
ports is not read, so this key has no effect yet; the program has the check ready for it.

## What `starspeed-pack check` says

Refused (stops the game, so the checker reports it as a problem):

- text that is not JSON, with its line and column;
- a key the file does not know, a value of the wrong kind, a number out of its range (`views[2]: 'fov' must be a
  whole number from 20 to 120`);
- a missing key that is needed (`views[1]: 'at' is needed`);
- a view's name given twice (`views[1]: 'id' "bow" is given twice (views[0] has it)`);
- a motion that is not one of `fixed`, `orbit`, `drift`, `chase`, `flyby`, or a key given to the wrong kind of motion;
- an event of `auto` that is not one of `launch`, `recall_home`, `arrive`, `docked`, `destroyed`, `dock_approach`, an
  event named twice in a view, or `"seconds": 0` for any but `docked` and `dock_approach`;
- more than 16 views, 8 glows or 8 automatic shots in a view;
- a file with no view and no allowed free camera;
- a pack whose fights are not flown in the wide world;
- a view `for` `"craft"` in a game that launches no craft (`rules/fight_shape.json` has no `launch_types`).

Warned (the game runs, but the author probably did not mean it):

- a camera that sits at the point it aims at;
- `look_at` given with `"frame": "ship_and_target"`: it is used only while the ship has no target to frame;
- a flyby whose `ahead`, `side` and `up` put the camera farther from the ship than `replace_beyond`: it would be put
  again at every tick and never stay still in the world;
- a camera more than 20000 units (830 metres) from the ship: the ship is a few pixels across;
- a view that is not in the cycle and has no automatic shot, so only a port's `camera` can show it;
- every view for one kind of ship out of the cycle, so that the key does nothing;
- two views for the same ship started by the same event: the second never starts (a view for both is never started when views for the ship and for the craft before it have its event between them);
- `photo_mode` without `allowed`.
