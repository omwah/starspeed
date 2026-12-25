# The cinematic views

*Experimental.* A cinematic view is a camera outside the ship, looking at it from an angle: three-quarter from the
front, low from behind, following it. A game with cinematic views gives the player a key that steps through them, and
may show one by itself at a moment of the fight (a craft leaving its bay, the ship arriving, being destroyed). A pack
gives the views in `layouts/cinematic.json`. The [schema](../schemas/cinematic.schema.json) lists every key. A
[3D scene](scenes-3d.md#the-set-file)'s cameras are views of the same keys, and a scene may use one of these views as
it is (`"cinematic": "<id>"`).

A cinematic view draws no readout or mark of any kind over the picture: no aim mark, radar, target mark or message
line. The picture is the ship and what is round it, with one exception: when a view comes up its name is flashed in the
top right corner for a few seconds, so that the pilot can tell which view they are in (see [The name
banner](#the-name-banner)).

**What the program does today.** The file is read and checked by `starspeed-pack check`, and the views are shown:

- F2 (Back, View or Select on a gamepad: the action `flight.cinematic_next`) goes through the views that are in the
  cycle for what is flown, in the order of the file, and back to the ordinary view after the last. In a fight of the
  wide world with a cockpit picture only; in the turret's view, and while the drive, a meeting or the escape pod have the
  cockpit, it does nothing.
- A shown view fills the whole screen with the world as the camera sees it, with the view's `fov` and `roll`, and draws
  nothing else over it but its name for the first seconds. The ship (or craft) is drawn from outside, and lit for a moment when it is struck.
- A view whose `mode` is `look` (or `player`, with the Settings choice at its default, look only) leaves the ship as it is:
  the steering, the throttle and the action keys (fire, launching and recalling craft, matching speed, the jettison, the
  next target, the escape pod, the attitude hold and the flight assist) are not heard. The pause, the chart, the status
  page, the engine room, the probe, the hail, the spindrive and F2 itself work. A view whose `mode` is `steer` hears them
  all as in the ordinary view; it aims by the ship's own nose, and has no mark for it.
- Space (the turret and the craft) and V (the windows) end a cinematic view and then do what they always do. So does
  what is flown changing (a craft launched, lost or recalled) and the drive, a meeting or the pod taking the cockpit over.
  A page over the cockpit (the pause menu, the chart, the Settings) leaves the view as it was, and its camera stands
  while the page is over it. When the ship breaks up the view stays and the camera stands where it was: the blast is
  watched from there. (The bursts of its breaking up, if the game has them, are laid about the wreck in the ship's own
  axes; from the cockpit they are laid before the eye.)
- Between two of the fight's frames (the fight is run a frame in four ticks) the view is drawn again from where the
  camera now is. The ships' flashes and the pictures of the blasts are those of the last frame, so that a ship that is
  struck is lit for as long as in the cockpit.
- The stars of a game with no sky (no `sky` in the cockpit layout, or `"stars": 0` in it) are the cockpit's: they turn
  with the ship's attitude and not with the camera, and fill the screen. A game that wants stars that follow a view
  has a sky.
- The camera is worked out each tick from whole numbers and changes only what is drawn: the fight, its saved state and its
  recordings are the same with a view shown and without.

- The shots that come by themselves (`auto`) are shown for `launch`, `recall_home`, `arrive`, `dock_approach`,
  `docked` and `destroyed`; what each one means, and when a shot does not begin, is under
  [Automatic shots](#automatic-shots).

**The player's choices.** Settings, Display has two lines in a game that has views (and none in a game that has not;
the original games' Settings are as they were):

- *Cinematic views: Steer / Look only / Off* (arrows, Return or a click go through the three, round). *Look only*, the
  default, is what a view whose `mode` is `player` does when the pilot picks it: the flying keys do nothing. *Steer*
  makes such a view hear the keys as the ordinary view does. *Off* gives no view: F2 does nothing, and a view shown
  when the player turns this off (in the Settings opened over it) ends. A view whose `mode` is `steer` or `look` is as
  it says whatever the player chose, until the player chooses *Off*.
- *Automatic shots: On / Off*. Off stops the shots that come by themselves (the `auto` events); the pilot's own F2 is
  not affected.

The lines are in the program's own English, like the other Settings lines: a pack cannot rename them. They are kept in
the settings file under `[video]`, as `cinematic = "steer"`, `"look"` or `"off"` (left out when `"look"`) and
`cinematic_auto = false` (left out when true); any other word is an error naming the key, as for the other settings.

Not yet: the free camera. A pack that gives its key is read in full, and its fights show only what is listed above.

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
  "burn_glow": {"strength": 60, "reach": 70, "most": 12, "each": "lamp"},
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
| `glow` | up to 8 points of the ship its drive burns from (the throats of its bells): `at` `[x, y, z]`, `radius` (1 to 2000 units: the flame's width there), `colour` (palette entry, 0 to 255), `throttle` (true, the default: as strong as the throttle; false: always whole). A 3D scene draws them as flames (see `b:glow` in [3D scenes](scenes-3d.md)) | none |
| `burn_glow` | how the glows of the burn's lamps (its white-hot throat and the band out of the bell) are drawn in a 3D scene: `strength`, `reach`, `most` and `each`, as a list of meshes' `lamp_glow` gives them for its models (see [the meshes](ship-content.md#models-as-meshes-modelssetjson)). With `"each": "lamp"` the throat glows once, about the middle of the nozzle, where its middle is in sight | as they always were: a glow at each triangle of the throat and the band in sight |
| `free` | the free camera, see below | none: no free camera |
| `hud` | what is drawn over a view: `port_readout`, see [docking ports](#docking-ports) | the cockpit's places |
| `banner` | how the view's name is flashed when the view comes up, see below | shown, 5 seconds |

The glow, the muzzle and the free camera are for the game's own ship. A craft's view shows no glow.

## A view

| Key | Meaning | Values | Default |
|---|---|---|---|
| `id` | the view's name; used by `auto`, and by a docking port's `camera` | lower case letters, digits and `_`, starting with a letter, 1 to 24 long; no two views have the same | needed |
| `label` | the name flashed in the top right corner when the view comes up | 1 to 20 printable ASCII characters (letters, numbers, spaces, punctuation), with no space at either end | the `id` in capitals, with spaces for the `_`s (`craft_chase` is `CRAFT CHASE`) |
| `at` | where the camera is, from the ship's centre | `[x, y, z]`, each a whole number from -32767 to 32767 | needed |
| `look_at` | the point the camera aims at | `[x, y, z]` as `at` | `[0, 0, 0]` |
| `frame` | `"ship"`: aim at `look_at`. `"ship_and_target"`: aim between the ship and what it is docking with (the port's mark), or else its target, so that both stay in the picture (`look_at` is used only while there is no target: the camera then aims at it, as a `"ship"` view does). The camera is drawn back until the angle between the two directions is at most four fifths of `fov`, so each is within two fifths of `fov` of the line of sight. `fov` is the angle across the picture: in a picture wider than it is tall, a ship and a target that are nearly one above the other can lie just outside its top or bottom edge | `"ship"`, `"ship_and_target"` | `"ship"` |
| `roll` | the camera's tilt, whole degrees, clockwise as seen | -180 to 180 | 0 |
| `fov` | the field of view across the picture, whole degrees | 20 to 120 | 60 |
| `for` | what the view is for: `"ship"` (the game's own ship), `"craft"` (the craft the ship launches and the player flies: the hornet, the maul...) or `"both"`. The places of a craft's view are in the craft's own units and axes | `"ship"`, `"craft"`, `"both"` | `"ship"` |
| `mode` | who flies while the view is shown: `"steer"` (the pilot flies and fights as usual), `"look"` (the flying and fighting keys do nothing: the ship keeps its throttle and holds its attitude), or `"player"` (the Settings choice between the two) | `"steer"`, `"look"`, `"player"` | `"player"` |
| `motion` | how the camera moves (below) | an object | fixed to the ship |
| `shake` | how much of the cockpit's hit shake the view shows, per cent | 0 to 200 | 100 |
| `cycle` | whether the cinematic key reaches the view. `false`: only an automatic shot, or a docking port's `camera`, shows it | `true`, `false` | `true` |
| `auto` | the events that show the view by themselves (below) | a list of at most 8 | none |
| `avoid_hulls` | the camera is kept out of every body's hit boxes and 4 units beyond them (for a view that can end up inside a station), and kept near the ship: it is put along the line from the ship toward where the view would have it, just short of the first other body that line meets, so that nothing is between it and the ship. Where that is near the ship's own hull (the ship is close against another body, docked or skimming a station, or flying nose first into one), it goes smoothly aside to the nearest free place about the ship: out along the ship's own axes, just clear of it and then as far out as the view has it, with nothing between it and the ship; it keeps to one such place while it serves, and where it has to change to another it cuts to it (the camera can cut at such a change; it is not eased). A camera only in the ship's own hull is moved out of it along the line from the ship's centre (behind the ship, for a camera at the centre). Only where no free place about the ship can be found is it marched outward from the ship through what is in the way, which can take it through a body to its far side, and failing that to a place beyond the bounds of them all. A place out of every body but behind a thin part of one stays there (the camera is kept out of bodies, not from behind them), and one only just inside a body on its far side from the ship (16 units or less) is put just outside that side. A body of scenery (a station, the ark) is kept out of by its own `hull` boxes, as the fight keeps ships out of them, or by the sphere of `body_radius` where it has none. The world's edge does not stop it (it is moved the other way along the line instead); only a body larger than the world, with the ship in the middle of it, can hold the camera | `true`, `false` | `true` |

The cinematic key (F2; Back on a gamepad) goes through the views in the order of the list, the views for the ship
you are flying only (the ship's, or a craft's: a view `for` `"both"` is in both), and the press after the last goes
back to the ordinary view. The Space and V keys leave a cinematic view and then do what they always do.

Angles you type are whole degrees: the program turns them into its own 65536-to-the-turn units itself.

## The name banner

When a view comes up, its name is drawn in the top right corner of the picture for a few seconds, so that the pilot can
tell which view (or mode) they are in. It is the one thing a view draws over the picture: there is no other readout.
It is shown each time a view is entered: when the cinematic key goes to it, when an automatic shot begins (the shot of the
loss of the ship too), and when an automatic shot ends and gives the pilot's own view back. It is not shown again when a
page (the pause menu, the chart, the Settings) closes back onto a view, nor when the view is already up. The ordinary
cockpit view has no banner. A name that would be wider than the picture leaves room for (the picture's width less the margin each side) is cut short and ends in "..." (if the font has the full stop; else it is cut without them), and the pack's check cannot know the font or the picture: keep names short (the limit is 20 characters, which fit a 320-pixel picture in the game's own fonts). A letter that the banner's font has no glyph for is drawn in capitals if the font has that (a font of capitals only shows `chase` as `CHASE`), and a character it has no glyph for in either case is left out.

`banner` is one record for the whole file, and every key of it is optional. A pack that does not want the names switches
them off with `"show": false`.

| Key | Meaning | Values | Default |
|---|---|---|---|
| `show` | whether the name is flashed at all | `true`, `false` | `true` |
| `seconds` | how long it stays, at the game's tick rate; it counts the ticks the cockpit runs, so the pause and any page over the cockpit stop it and it goes on after | whole seconds, 1 to 60 | 5 |
| `colour` | the letters' palette entry | 0 to 255 | the entry nearest the toolkit's text colour (a near white) |
| `shadow` | a palette entry for a shadow a pixel down and to the right of the letters | 0 to 255 | the darkest entry (black) |
| `outline` | a palette entry for an outline all round the letters; it is used in place of the shadow (give one of the two) | 0 to 255 | none |
| `font` | the font it is set in: the game's body font, or its small one (the font of the cockpit's messages, where the game has one) | `"body"`, `"small"` | `"body"` |
| `margin` | how far it is from the top and the right edge, in pixels of the picture | 0 to 64 | 4 |

In the last half second the letters dim in steps through up to three darker entries of the palette (those nearest to
55 per cent of the colour, as the cockpit's view label does); where the palette has none darker the name just goes at
the end. The banner is a drawing only: it is not part of the fight, so the fight, its saved state and its recordings are
the same with banners and without. It has its own clock, which counts the ticks the cockpit runs.

```json
{
  "banner": {"seconds": 4, "colour": 14, "outline": 0, "font": "small"},
  "views": [
    {"id": "bow", "label": "FROM AHEAD", "at": [720, 1104, 360], "look_at": [0, 96, 24]},
    {"id": "craft_chase", "for": "craft", "at": [0, -300, 90], "look_at": [0, 120, 0]}
  ]
}
```

The second view here is shown as `CRAFT CHASE`.

## Motions

`motion` is an object with `kind` and the keys of that kind. A key of another kind is refused (`'seconds' is a key of a
drift motion, and this one is chase`). Left out, the view is `fixed`. All motions are only in the picture: they never
change the fight.

| `kind` | What the camera does | Keys |
|---|---|---|
| `fixed` | moves and turns with the ship, so that the ship stays still on screen and the stars wheel behind it (a window outside the hull) | none |
| `orbit` | `at` goes slowly round the ship | `degrees_per_second` (needed: whole degrees, -180 to 180, not 0; negative goes the other way), `axis` (`"up"`, the default, or `"ahead"`) |
| `drift` | goes in a straight line from `at` to `to`, then at `to` stays (`hold`), goes back to `at` in the same time and stays there (`back`), or goes to and fro for ever without a jump (`loop`) | `to` (needed: `[x, y, z]`), `seconds` (needed: 1 to 120), `then` (what it does at `to`: `"hold"` the default, `"back"` or `"loop"`) |
| `chase` | follows `at` and the ship's attitude late, so that when the ship turns the camera swings after it. The lag is the time in which the camera closes all but a sixty-fourth of a sudden gap (the ship's place and the angle of its turn); it never overshoots, and it is exact again once it has caught up. 0 is no lag at all. `place_lag` is how late the camera is to follow a *change* of the ship's place: at a steady speed the camera stays `at` from the ship however fast it flies (a plain lag would trail it by the speed times a quarter of the lag, so the ship would drift away as it sped up and come back as it slowed). When the ship speeds up the camera falls behind by at most about a tenth of the change in speed times the lag, and catches up as the lag runs out; when it slows by more than a fifth, stops, or turns back (its course bends by more than 60 degrees) the camera keeps with it at once and does not run on past it. A ship that brakes smoothly is run ahead of by a little (about the braking times the square of a quarter of the lag: 3 units for a ship of 8 units a tick that stops in two seconds), and one on a steady curve is off its place by about the speed times the turn (in radians a tick) times the same square, twice, while it curves. A ship set down elsewhere (a move of more than 256 units in a tick) is a gap the camera closes in the lag. `turn_lag` is how late the camera is to follow a *change* of the ship's turning, in the same way: under a steady turn (a mouse swept steadily) the camera stays at the angle the view says, and does not fall behind by the turn rate times the lag; when the turn starts the camera swings after it by less than a tick's turn and catches up, and when it stops the camera is on the ship's heading at once (it does not go past it). The views are drawn from the ship as the screen draws it, which moves and turns a little at every tick between the fight's frames. After a page or the pause was over the cockpit the camera keeps its place from the ship and takes its leads afresh from the first tick the ship moves | `place_lag` (hundredths of a second, 0 to 1000, default 50), `turn_lag` (the same, default 30) |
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
| `dock_approach` | the ship comes in to a docking port |
| `destroyed` | the ship is destroyed |

- `"seconds": 0` means for as long as the event lasts, and is only for `docked` and `dock_approach`; the other events
  last no time, so they need a time.
- A view names an event once. Two views for the same ship that name the same event: the first in the list is used.
- Any flying or fighting key ends an automatic shot at once (except the shot of an approach to a port, which is
  flown through), and that key does what it always does. So do the cinematic
  key (the cycle goes on from the view the pilot had), Space and V. A turn asked for with the mouse or a stick ends
  it once it comes to more than a little (about two pixels of the original's mouse, since the shot began; a pixel
  back and forth, or a stick within the dead zone round its middle, does not; a stick held out of that zone
  adds up and ends it): the ship is steered all the same.
- An automatic shot does not start while the pilot flies a craft (except for a craft's own view) or while a hostile
  ship is within the radar's range, except for `destroyed`.
- The player can turn automatic shots off in Settings, Display, Automatic shots (`cinematic_auto = false` under
  `[video]` in the settings file).

### What the program does today

Each event is shown from the moment it happens in the fight, in a fight of the wide world with a cockpit picture, if the
player's choice "automatic shots" is on and the views are not off.

| Event | When the program takes it to have happened |
|---|---|
| `launch` | a craft has left the bay (the launch keys), whether or not the pilot flies it. A view for the ship is shown if the ship is still flown, a view for the craft if the pilot now flies the craft (a view `for` `both` is either) |
| `recall_home` | a recalled craft is in its bay and taken aboard |
| `arrive` | the ship has come out of the drive into a system and stands (the end of the drive's way in). Nothing is shown while the ship is in the drive or coming in, nor when a meeting or a warning has the cockpit |
| `docked` | the ship has docked at a docking place of the system's bodies. With `seconds` 0 the shot lasts while the ship stays docked, and ends when it leaves the dock; at a [port that holds the ship](ports.md#holding-the-ship) it lasts 4 seconds instead, and the docking line is then said again |
| `destroyed` | the ship is breaking up (see below) |
| `dock_approach` | the ship has come within a [docking port](ports.md)'s `guide` from farther out (see [the approach](#the-approach)) |

### The approach

The shot of `dock_approach` helps the pilot bring the ship in, so it is unlike the others:

- It begins when the ship, flown by the pilot, comes within a port's `guide` (without one, its `approach`) from
  outside it. A ship that begins there, and one that a port has just let go, have come in from nowhere and are shown
  nothing. To be shown the approach again the ship must first go a quarter farther off than `guide`.
- The port's own [`camera`](ports.md), where it names one, is the view shown; its `seconds` are those of its
  `dock_approach` entry, or 0. Without a `camera` it is the first view whose `auto` names `dock_approach`.
- The flying keys, the thrusters, the mouse and the stick fly the ship while it is shown, and do not end it, whatever
  the view's `mode`. The cinematic key, Space and V leave it as they leave any view.
- With `"seconds": 0` it lasts until the ship docks, goes off beyond that quarter, or a hostile ship comes within the
  radar's range (the pilot then has the cockpit back).
- When the ship docks, the shot of `docked` takes over. A view named for both goes on without a jump, for the time
  its `docked` entry gives.
- A view with `"frame": "ship_and_target"` keeps the port's mark in the picture with the ship.

- **How long.** `seconds` are whole seconds at the game's tick rate (a shot of 4 seconds at 70 ticks a second is shown for
  280 ticks, counting the tick it begins in). A page over the cockpit (the pause menu, the chart, the Settings) stops the
  count, as it stops the camera, and the shot goes on after it. When the shot ends the view the pilot had comes back
  (the ordinary view, if the pilot had none), also when a flying key ended it.
- **Which view.** The first view in the file that names the event in `auto` and is for what is flown at that moment.
- **Hostiles.** No shot begins (other than `destroyed`) while a hostile ship is within the longest range of the radar,
  whatever the player has zoomed it to: a ship of the species met (not one that is leaving the fight) that the
  radar would show at its widest level. A hostile that comes while a shot is shown does not end it. An event that
  is not shown (a hostile is near, the setting is off, there is no view) is not kept: it is not shown later.
- **One at a time.** While a shot is shown no other begins; only the loss of the ship goes over a shot. An event
  is shown once. A shot goes over a view the pilot picked with the cinematic key and gives it back.
- **The loss of the ship.** When the ship breaks up the `destroyed` view is shown from the camera's motion at that
  moment on (an orbit goes on turning round the wreck, a fixed camera stays fixed), over whatever was shown. The
  fight is not run while the ship breaks up, so the state of the fight is the same with and without the shot. Where the shot is
  longer than the breaking up (48 frames, about 3 seconds), the cockpit is left when the shot is over, not before: the
  game goes on to its usual end (the next page, or the way out of the fight) the same way, only later by the rest of the
  shot. The shot of the loss reads no key: it cannot be skipped, so keep its `seconds` short. Nothing in the fight is
  held; the fight stands as it ended. A game with no view for `destroyed`, or with
  the setting off, has the breaking up as it was.
- **The drive.** While the ship is in the drive only the stars are drawn and no camera is made for it: the tug is not
  drawn against the streaking stars (a [3D scene](scenes-3d.md#the-drive) can show it), so `arrive` is shown when the
  ship has come out.
- **Drawing only.** The shots are the same views as the ones the pilot picks, only begun by the program: the fight
  (its state, saves and recordings) is the same with the shots and without them.

## Smooth motion between the frames

The game's clock runs 70 ticks a second (`tick_rate` in the settings). A fight's frame is four ticks of the clock, and the
clock skips one tick in seven, so a frame comes every 4.67 ticks on average (4 or 5 ticks, 57 or 71 milliseconds): 15
frames a second, 67 milliseconds a frame. At its ticks the cockpit shows the fight at that pace, in steps, as the original
does. A view from outside would show the same steps, with a camera that moves smoothly over bodies that jump, so a view draws the
ships, craft, shots and missiles that move, and the bodies of scenery that turn, part of the way from where they stood
at one frame to where they stood at the next, on a steady clock: it counts the frames at their average rate (3 in 14
ticks), about one frame behind the newest, so that a body that goes the same way in every frame is drawn going at the
same speed in every picture, whether the frame took 4 ticks or 5 (drawing it by the share of each frame's own ticks would
move it a quarter faster in a frame of 4 than in one of 5). The clock keeps to the frames' times (the mean of the last
three) by at most a 512th of a frame a tick, so its speed never changes by more than about 1%; it never goes back and
never runs past the newest frame. The camera is stepped once a tick from the bodies as they are drawn at that tick, so it
keeps its place from the ship it follows; a picture between two ticks (a window drawing at the display's rate, which it
does while a view is shown) draws the bodies and the camera that part of the way between the last two ticks, each place to
a 256th of a unit where it is drawn as a mesh (at a tick, to the whole unit, as before). The flash and sparks of a blow
stay on the hull of the body that was struck, as it is drawn. The dust that streaks past goes by as the camera moves, at
every tick, and between the ticks it is seen from where the camera is drawn.

In a window with smooth motion on (Settings, Display, Smooth motion; `[video] interpolation`; see the controls' notes) the
view flown from, the cockpit's, a craft's and the turret's, is drawn between the ticks on the same clock: every body, the
one flown from among them, is drawn where the clock has it, so the eye and what it sees move together, and the dust is
seen from where the eye is drawn. It is then about a frame and a tick late as the views from outside are; at a tick, and
with smooth motion off, it is drawn as the fight stands, with no delay.

- **About a frame late.** The picture shows the fight as it was about one frame and a tick before: some 80 milliseconds.
  Nothing but the picture is late: the sights, the guns, the lit state of a ship that was struck and the sounds are as
  they are.
- **Never between two places it was set down at.** A body that was set down somewhere else (a launch into a slot, a
  recall, one sent to the origin: the world counts each in `set_downs` on the body, which survives a frame that is not
  drawn) is drawn at the place it was put from the frame it was put there in, never part of the way to it. A body that
  appeared in a frame is drawn where it first stood until the clock reaches that frame, one that was removed is not
  drawn, and one that turned by more than a third of a turn in a frame is drawn as the later frame has it. The camera
  is not drawn between two ticks where it jumped (more than 256 units) or turned more than a sixteenth of a turn.
- **Not smoothed.** The worlds and the sun of the sky turn in steps. So do the stars of a layout with no sky (the 2D
  starfield). The bursts that show a body's end, and the sparks of a blow, go by their own motion at the frames. A beam
  that comes from a part on a ship runs from where the part stands at the frame.
- **Drawing only.** The fight's state, saves and recordings are the same with the views and without them, and with
  pictures drawn between the ticks or not. A picture at a tick (every picture of a run with no window, and every one
  with smooth motion off) draws the cockpit exactly as it always was, with no added delay.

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

A port of [`rules/ports.json`](ports.md) may name the view that is to show [its approach](#the-approach), by a
`camera` key (the `id` of a view of this file). A name that is no view of this file is refused:

    rules/ports.json: harbour.cradle: 'camera' names the view "dock", which layouts/cinematic.json does not have (its views: bow, stern)

The [docking readout](ports.md#the-readout) is drawn over a view of the ship while it is near a port. It goes where
the cockpit layout's `dock_readout` puts it, or where the views' own `hud.port_readout` does, which has the same keys
([the docking readout](layouts-cockpit.md#the-docking-readout)):

```json
{
  "hud": {"port_readout": {"x": 480, "y": 460, "line": 16, "colour": 14, "lit": 212, "shadow": 0}},
  "views": [{"id": "bow", "at": [720, 1104, 360]}]
}
```

A game whose cockpit layout has no `dock_readout` and that gives no `hud.port_readout` shows none.

## What `starspeed-pack check` says

Refused (stops the game, so the checker reports it as a problem):

- text that is not JSON, with its line and column;
- a key the file does not know, a value of the wrong kind, a number out of its range (`views[2]: 'fov' must be a
  whole number from 20 to 120`);
- a `label` that is empty, longer than 20 characters, not printable ASCII or with a space at either end; a banner
  that gives both `shadow` and `outline`;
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
