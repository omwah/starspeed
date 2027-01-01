# Controls

Keys and buttons are bound to **actions**. The table at the end lists every action with its default keys and
buttons; `starspeed --controls` prints the same table from the program. The defaults are the original games' keys,
with gamepad buttons beside them. A game may give some actions other keys; [The Long Ebb's](#the-long-ebb) are below.

## Frame times

**F3** shows or hides the frame-time readout over the window: the path that draws, which executor makes the pictures
(`frames made by the gpu executor`, in a pack game on a GPU, or with `--gpu-executor`, `STARSPEED_GPU_EXECUTOR=1` or an original game's models drawn by
the GPU, and the GPU in use, or `frames made in software`), the frame time (average and worst of the last
second) with the frames per second (counted from the times of the frames of that second; a dash until there are two), and the
split between simulation, drawing and present. Two more lines count the game's ticks over the last second: the ticks run, the
pictures presented, the ticks never drawn (a pass of the loop that runs two ticks or more shows only the last, which looks like a
judder in smooth motion: a display that presents at 60 Hz, or a picture that takes longer than 14.3 ms, does it), and the longest
gap between two presented pictures in milliseconds. Starting the game with the environment variable `STARSPEED_TICK_STATS=1`
also writes those four numbers to the standard error stream once a second (`ticks 70/s, frames 60/s, never drawn 10/s, longest
gap 20.1 ms, vsync on`), with or without the readout, so a player can capture them; counting changes nothing in the game.
Six lines more split the drawing and the present of a picture into stages, in milliseconds a frame (each stage counts only
the time not spent in another): `2d` the screens' own 2D drawing (panels, HUD, text, pages: what no other stage names),
`world` the cockpit's picture of the world in layout units (stars, sky, dust, the original games' models) and its copy
to the page, `blend` the mesh layer laid over the page (in a pack game when the picture is made, which is when the painters'
meshes are drawn on the layer: their time is in the stages that follow); `mesh` placing the meshes and building their draws, `paint` the
software painter's triangles, `glow` the lamps' glows; `submit` recording and handing the GPU its pass, `wait` waiting for
the GPU to draw the layer and copy it out, `read` mapping that copy and taking it into a picture (only where a picture of the layer is asked for); `copy` the
read-back layer laid over the screen's mesh layer straight from the memory it was read into, `comp` the page made into the
picture, `rgba` the picture made RGBA for the window (nothing now, except where the texture cannot be locked); `upload` the
picture written into the window's texture (an indexed picture's palette lookup is counted here), `present` the texture drawn to the window and presented
(with vsync on, the wait for the refresh is in it); and the megabytes a frame sent to the GPU and the window's texture (`up`)
and read back from the GPU (`back`). Where the GPU executor makes the pictures a seventh line, `gpu:`, has its stages: `up`
the rows of the frame's planes that changed since the frame before (found by comparing each row with a copy of what the GPU holds), its
palettes when they changed and its colours waiting on what is under them, sent to the GPU (where the layer of meshes
is drawn on the processor, as a layer with a body's fade cut into it is, that drawing and the GPU's read back count in the
mesh stages); `comp` the passes that make the picture recorded; `present` the window's picture had from the swapchain (with vsync on, the wait
for the refresh is in it), the picture shown on it with the overlay, and handed to the GPU. An eighth line,
`gpu: rows compared`, is the time of that comparing, every row of every plane, which is not counted in `up`, and then
`meshes`, the layer of meshes and its lamps' glows drawn by the GPU in the frame's own pass (recorded: no wait and no
read back), which is not counted in `comp`; `submit`, `wait`, `read` and `copy` are then nothing. The stages of the window's
texture (`upload`, `present`) are nothing then, and `blend` is the frame before made whole on the processor where a
screen draws on it. After the megabytes, `cpu` is the share of those frames whose layer of meshes held a pass drawn on
the processor (the software painter's, or the mask a body's fade cuts into the layer). With `STARSPEED_TICK_STATS=1` the same stages go to the standard error stream once a
second, after the ticks' line (`stages, ms a frame: screen 1.204, world 0.312, ...; kB a frame: up 8294, back 8294; cpu
layers 0%`, the executor's stages named `frame upload`, `compose`, `gpu present`, `row compare` and `gpu meshes`). The
stages are timed only while the readout or that log is on; otherwise they cost no clock reads.
The last line says how pictures reach the display: `vsync on` (each waits for the display's refresh, the default), `low
latency (no vsync)` (Settings, Display, Vsync, or `--vsync low-latency`: they do not wait, and may tear), `vsync asked, not
possible: paced` (the display cannot sync, and the game paces them by its clock), or `low latency not possible: vsync` (the
window has no way to present that does not wait). With the GPU executor the swapchain presents in FIFO for vsync, and for low
latency immediately where the window can, else by mailbox (never torn, the newest picture at the next refresh), else in FIFO;
where vsync is asked for and FIFO cannot be had, by mailbox or immediately, paced by the game's clock. The window's own
renderer asks for vsync, else adaptive vsync (a late picture is shown at once), else paces by the clock. A picture is drawn
only when something may have changed: a tick ran, input came, the window was shown or resized, or what is shown moves
between the ticks; nothing is drawn while the window is minimised, hidden or covered (the game, its sound and its music go
on). Between pictures the game sleeps until a millisecond before the next tick and spins (yielding) for that millisecond, a
few per cent of one processor core.

**Smooth motion** (Settings, Display, Smooth motion; `[video] interpolation`; `--interpolation on|off` or
`STARSPEED_INTERPOLATION`, over the settings; on by default, and only in a window). The game runs 70 ticks a second and a
fight's world moves once a frame of 4 or 5 ticks; a display shows 60, 144 or 30 pictures a second. On, a pass of the loop
reads the clock just before it draws, runs the ticks due, and draws the picture the part of the next tick gone by (the
fraction is never fed back into the game, which runs whole ticks only: a recording, a replay and a walk are the same with it
and without). With vsync working, the time a pass runs the game to and draws is the refresh its picture is expected to be
shown at, not the moment the pass woke: the refreshes are found from the presents that waited for them (SDL tells no
time of presentation), and once they are known (after some 16 presents that came back within a tenth of a refresh of
them, on average) what moves goes on by the time between the refreshes it is shown at, however late the loop woke
(about 1.7 ms of varying lateness on a real desktop, a tenth of the motion between two pictures). Until they are known,
with vsync off, with smooth motion off, or where the presents do not wait, the time the pass woke is taken, as before.
Only when the ticks are run changes (up to a refresh and a half sooner than the wake, never more), not what they do;
where the refreshes come to be known, or are let go (a fifth of a refresh off on average, or no present that waited for a
refresh for 120 refreshes: two seconds at 60 Hz, under one at 144), the time moves to the new rule over two or three pictures, never standing still and never jumping two
refreshes. In a pack game's fight (the wide world) what is drawn then moves evenly with the time between two pictures,
not by whole ticks or frames: the bodies (ships, craft, shots, missiles, the bodies of the scenery that move) are drawn part
of the way between where they stood at two frames on a steady clock about one frame and a tick behind the fight, to a
256th of a unit (not to the whole unit) where they are meshes, and each turned as it is turned there (a turning ship
does not run ahead of its place, the camera and the sky; what a hit lights, a blast's picture and a struck ship's shield
are kept as the frame showed them until the next frame); the eye is drawn on the same clock, the ship's own body
among the bodies in the cockpit's view, a craft's and the turret's, and the camera between its steps in a view from
outside (F2); the target's mark and its box go with the target as it is drawn; the dust is seen from where the eye is
drawn, moved back by the same rule that moves it (the eye's move, the glide of the ship's speed and, in the drive, its
faster pace), in whole units, and placed from the eye's part of a unit too. In a pack game's fight, with smooth motion
on or off, the stars and the specks of dust are plotted at the nearest unit (two pixels in a 1920 by 1080 picture) of
their finer places, which the GPU executor draws them at, so that as the view turns they move a unit at a time with the
meshes and do not stand still and then hop several units (the original games' fights keep the original's whole-number
places). A body that was set down (launched into a slot, recalled, sent to the origin, new) is never drawn part of the way
to where it was put. A picture is not drawn between two ticks of before a page or the pause: one of the fight under a page, and the first after it, is drawn where the clock stood when the page opened, and it goes on from
there when the page closes, so nothing is drawn back. The cost: what is shown, the cockpit's view too, is about one frame
and a tick behind the fight: 71 to 86 milliseconds (about 81 on average: a frame of 4 or 5 ticks, 57 or 71 ms, and a
tick, 14.3 ms), the same at 60 and at 144 pictures a second, and the picture can take one or two refreshes more to reach
the screen with vsync (as it does with smooth motion off): about 100 to 115 milliseconds from a key to what the view
shows; the sight, the sounds, what was struck and the guns are as they are. Two ways to take some of that delay off are
not done: drawing a tick ahead of the clock's reading (towards where it will read next, held at the newest frame: about
14 ms less), and drawing the ship's own view ahead by the turn it is making and the turn asked for and not yet flown
(turning then shows at once, the world staying on the clock). With a display faster than the ticks the pictures are
drawn at its rate (a picture is drawn for every refresh while a pack game's fight is shown); with the software painter
the cockpit is then drawn in full at every refresh, 144 times a second on such a display, which costs processor time:
turning smooth motion off draws it only when a tick has run. Off, each picture shows its last tick as
the original does, and the cockpit adds no delay. What stays at the ticks either way: the original games (their fights
are drawn as the original draws them, a frame at a time), the 2D starfield of a layout with no sky, the worlds and the sun
of the sky (they turn in steps), the bursts and sparks of a blow (their own motion, at the frames) and every page and
panel. A run with no window (a replay, a walk, a shot, `--picture-hashes`) draws each picture at its tick, whatever the
setting. F3 is the program's own key, not an action: it cannot be rebound, the game never
sees it, and it is not part of a recording.

**Scene anti-aliasing** (Settings, Display, Scene anti-aliasing: Off, 4x, 8x; `[video] antialias = 0`, `4` or `8`;
`--antialias off|4|8` or `STARSPEED_ANTIALIAS`, over the settings; off by default). The 3D scenes of a pack game are drawn
with the edges of their models smoothed: each pixel is looked at in 4 or 8 places and shows the mean of what is seen, so
that the stair steps of a long edge do not slide along it as the camera moves, and a window or a lamp smaller than a pixel
fades rather than blinks. The menu offers it in a window, in a game that has 3D scenes, and it is taken at the scene's
next picture. The stars, the words, the pictures and the bursts of a scene are as they were; the views flown in and the
original games are never smoothed. It costs drawing the models so many times over: the graphics card's work where there is
one; with the software painter the samples are shared among the processor's cores.

**Lights and particles** (Settings, Display, Lights and particles: Off, Medium, High; `[video] lights = "auto"`,
`"off"`, `"medium"` or `"high"`; `--lights`, over the settings). Offered in a pack game that asks for
[lighting](modding/experimental/lighting.md). As "auto", which a player who never chose has, it is Medium with a
graphics card and Off without one. It is taken at the next picture.

**Surface detail** (Settings, Display, Surface detail: On, Off; `[video] surface_detail = "auto"`, `"on"` or `"off"`;
`--surface-detail`, over the settings). Offered in a pack game whose models have
[textures](modding/experimental/textures.md): the patterns on their surfaces and the markings painted on them. As
"auto", which a player who never chose has, it is On with a graphics card and Off without one. It is taken at the next
picture.

**See-through glass** (Settings, Display, See-through glass: On, Off; `[video] glass = "auto"`, `"on"` or `"off"`;
`--glass`, over the settings). Offered in a pack game whose models have [glass](modding/experimental/lighting.md#glass);
turned off, their panes are left open. As "auto", which a player who never chose has, it is On with a graphics card and
Off without one. It is taken at the next picture.

**The original games' cockpit at 60 Hz.** Their fight world moves 15 times a second: a frame every 4 ticks of the game's
clock, which skips one tick in 7, so frames come 4, 5 and 5 ticks apart (57, 71 and 71 ms). Shown as they came, each
frame stayed 3, 4 or 5 refreshes of a 60 Hz display, or 4, 4, 4, by the phase of the refreshes against the ticks alone,
which drifts on a display a little off 60 Hz (measured on a modelled display: 3, 4 and 5 a third each at the worst
phases, a spread of 0.20 of the mean). In a window with vsync working, on a display at 59.5 to 60.5 Hz, once its
refreshes are known (some 16 presents after the window is shown or changed), the cockpit of an original game (not a
pack game's) is presented at every refresh and each frame is held for 4 refreshes: a picture in which a new frame has
come before its refresh is not drawn, and the last picture is presented again until that refresh. A frame that comes
late is shown at once and held 4 from there; one that would wait two refreshes or more (a display slower than 60 Hz
falls behind the frames by a refresh every minute or so, at 59.95 Hz) is shown a refresh sooner, a hold of 3. In the
measurement every frame then stays 4 refreshes at every phase (at 59.95 Hz a hold of 3 every 20 seconds or so, at
59.996 one in five minutes), none waits more than a refresh (16.7 ms) past the refresh it could have been shown at, and
none is dropped. The fight is not made smooth:
its world still moves 15 times a second, and what each frame draws, the ticks, the recordings, the replays and the
state's hash are the same; only the refresh each frame is first shown at changes. Between two frames the cockpit's
pixels do not change, but its colours do at every tick (the sight's blinking and the glowing colours) and a blow shakes
its rows at every tick: the picture presented again keeps those as they were when it was drawn, so while a new frame
waits for its refresh (at most a refresh in the measurement, two at worst) they stand, and then go on where they are
now. At other rates (144, 120, 75, 50 Hz), on a display whose rate is not known, without vsync and before the refreshes
are known, the frames are shown as they come, as before. With the original games' models drawn by the GPU the frames are
held in the same way.

## The original games' models drawn by the GPU

Settings, Display, **GPU-drawn models: On** (`[video] gpu_models = true`; off by default) has the GPU draw the ships,
stations and other 3D models of Lightspeed and Hyperspeed at the window's own pixels, with sharp straight edges in place
of 320x200's blocks: in the cockpit and its views, the fights, the ship viewer, the opening, the arrival at the home
base and Hyperspeed's briefing. The shapes, the colours and what goes over what are the original's, and everything else
(the panels, the stars, the words, the pictures) is as it was. It is taken at once, either way.

The line is there only where it can work: in an original game, in a window, on a computer with a GPU (Vulkan), and not
with the software renderer or while recording (`--record`). Turned on, the GPU makes the whole picture (as
`--gpu-executor` has it do). Where the GPU cannot be had after all, or is lost while playing, the game goes on with the
usual picture, the line says `(not available)` and the log says why; turning it off and on again tries anew. A pack game
leaves the setting alone. It changes only what is shown: recordings, replays and saved games know nothing of it.

The models are drawn at as many pixels a unit of the 320x200 picture as the window shows it on, rounded up, from 2 to 8,
and follow the window as it changes size (with the sharp scaling, at the whole number of times the picture fits in the
window). `STARSPEED_GPU_MODELS` is taken over the setting: `0`, `false`, `no` or `off` for off, `1`, `on`, `true` or
`yes` for 4 pixels a unit, or a number from 2 to 16; any other value is not taken, and the log says so.

With the smooth scaling (`linear`) the whole picture, the panels too, looks a little sharper than without it: the
filter works on the finer picture.

## The graphics path

A game that draws on the GPU (a pack game) draws its models there or with the software painter. Which is asked for
is, in this order: the command line's `--renderer=auto|gpu|software` (`--software` is `--renderer=software`), else the
environment variable `STARSPEED_RENDERER` (the same words, in any case; a value that names none of them is not taken,
and the log says so), else `STARSPEED_SOFTWARE=1`, else the settings' `[video] renderer` (Settings, Display,
Renderer), else `auto`. `auto` is the GPU where one can be had and software where not; `gpu` is the same, and where the
GPU cannot be had the log says that it was asked for; `software` never opens a GPU. The GPU is had in steps: a Vulkan
device, then the features the game needs of it (a depth format for the meshes), then its shaders and pipelines; the
first step that fails gives the reason the game falls back to software, told once in the start-up log
(`graphics: software (no vulkan device)`, `(no depth format)`, `(pipelines not made)`, `(device creation failed)`, `(the window cannot use the gpu)`;
`(forced)` from the command line or the environment, `(chosen)` from the settings) with the line after it saying the
choice and where it was made (`graphics: renderer auto (default)`). The Display page's Graphics line shows the path in
use; its Renderer line (only in a window, and only in a game that draws on the GPU) chooses Auto, GPU or Software, which
holds from the next start (the line says `(next start)` until then).

On the GPU, on `auto` or `gpu` alike, a pack game's whole picture is made there, by the GPU executor. It differs very
slightly from the software painter's: partly clear colours by a shade, lamps' glows and the stars a little softer.
A pack game's pictures are made either wholly by the GPU or wholly by the processor: where the
GPU cannot be had, cannot take the window or fails while playing, everything is drawn by the processor, and the log says
why. (`--no-gpu-executor` and `STARSPEED_GPU_EXECUTOR=0`, which earlier versions took, are ignored with a line in the
log; use `--renderer=software`.) The original games draw their 320x200 pictures in software and open no GPU;
asked for the executor (and not `software`), they open one for it alone: the GPU looks up the palette of each picture
and scales it to the window, the picture the same as without it (at the nearest pixel, pixel for pixel at a whole
multiple of its size). A run with no window (`--shot`, `--replay`, `--walk`) never opens a GPU, whatever is asked for:
its pictures are the software painter's. (The benchmark is apart: it opens the GPU for its GPU path without a window,
and with `--benchmark-window` opens windows of its own, which are to be left alone while they are measured; see
[benchmarks](modding/experimental/benchmarks.md).)

## Scaling and aspect

How the picture is scaled to the window is `[video] scaling` (Settings, Display, Scaling, in a window; taken at once):
`auto` (the game's own: the nearest pixel, or the linear filter where a pack asks for a smooth picture), `nearest`
(each pixel repeated), `sharp` (sharp-bilinear: the picture as if scaled up by the largest whole number with the
nearest pixel and the rest of the way with the linear filter, so the pixels stay square and only their seams are
blended) or `linear` (Smooth on the page). The GPU executor does each of them; the window's own renderer takes the
nearest pixel and the linear filter as before, and `sharp` as SDL's pixel-art scaling (SDL 3.4 and later; the linear
filter where SDL has none).

The original games' 320x200 picture is shown in the window as it is: square pixels, 16:10, with bars where the
window's shape is another (the window is a multiple of 320x200). Their pictures were made for displays that showed
320x200 as 4:3, each pixel taller than wide: `[video] correct_aspect = true` (Settings, Display, Aspect: 4:3, only in
an original game's window; taken at once) shows it 4:3, stretched to 320x240's shape, and sizes the window as a
multiple of 320x240. It changes only how the picture is shown (the pointer is still told in the picture's pixels);
a pack game's picture, of its own size, keeps its shape.

## Changing the keys

In the game: "Settings" on the first menu or the Pause menu, then "Keys". Choose an action and press the key or
button for it. The new one takes the place of the action's others of the same kind (a key replaces its keys, a
gamepad button its buttons). A key that another action on the same screen already has is allowed, and both lines
say so. Each Keys page has a line that restores its defaults. A game that has rooms has a page of the rooms' keys
(Rooms), and one whose mods add actions a page of theirs (Mods).

In the settings file (see the [settings](playing.md#settings)):

    [bindings]
    "flight.fire" = ["key:f", "pad:south"]

An action that is listed takes exactly the codes given; the others keep their defaults. At start-up the program
warns about a name that is not an action, and about a code bound to two actions that are used on the same screens.

Codes are:

- `key:<name>`: the key's name in lower case, with spaces and hyphens written as `_` (`key:return`, `key:w`, `key:left_shift`,
  `key:keypad_8`; the minus key is `key:_`);
- `mouse:left` and `mouse:right`, and `mouse:wheel_up` and `mouse:wheel_down` (a notch of the wheel each way:
  pressed and let go at once, and no action is bound to them by default);
- `pad:<button>` for a gamepad: `south`, `east`, `west` and `north` (the four face buttons, by where they are),
  `dpad_up`, `dpad_down`, `dpad_left`, `dpad_right`, `left_shoulder`, `right_shoulder`, `left_stick`, `right_stick`,
  `back`, `start` and `guide`; and the right stick and the triggers, pushed half way or more: `right_stick_left`,
  `right_stick_right`, `right_stick_up`, `right_stick_down`, `left_trigger` and `right_trigger`.

Alt-Q (leave the program) and Alt-V (all sound off and on) are not actions and cannot be bound to other keys.

A pack game's Settings and Pause pages are made of controls (buttons, check boxes, sliders and choices, on a panel
in the view). Up and down move, left and right change a slider or a choice, Return or South takes a button or turns a
check box, and the pointer works them all; Escape, East or a right click goes back. For pages of words that hold the
same lines, add `new_pages = false` under `[menus]` in the settings file, or start with `--menus old` (`--menus new`
for the pages of controls for one run). A recording made with the pages of controls says so (`menus 1`) and plays with
them; one without that line plays with the pages of words. The original games always have the pages of words.

## Control layers

What the steering actions do in a fight is up to the control layer:

- `original`, the default, behaves as the games did.
- `quick` has the same keys and orders, but what is flown turns up to 3.75 times as fast, and the mouse is as much
  more sensitive, scaled by the mouse speed setting (0.25 to 4). The blaster turret keeps its aim while the ship is
  flown, where the original's starts straight ahead each time it is looked from.

Choose one under Settings, Controls, with `[controls] flight = "quick"` in the settings file, or with
`--flight-controls quick` for one run. A change made in the Pause menu's Settings holds as soon as the fight goes
on. How the layers work is in [flight](subsystems/flight.md#control-layers).

How the `quick` layer counts the mouse. The pointer's movement is counted as steering, a unit being 1/320 of the
picture's width (6 pixels of a picture 1920 across); a fight turns once a frame (15 a second, a frame being 4 or 5
ticks) by what the mouse moved since the last, at 0x40 of turn (65536 to a full turn) a unit times the mouse speed,
held to the frame's most (a quarter of what the craft turns in a second), and movement beyond it is dropped.

- In a fight flown in the wide world (a pack game's whose fight world is `wide`, as The Long Ebb's is) the movement
  is counted finely: in 256ths of a unit, and the turn in 256ths of a step, what is left over of either carried on
  to the next tick or frame, all in whole numbers.
  A frame turns by what the mouse moved in it however little, so a slow drag turns the view in every frame and a
  pixel of movement is never lost (a pixel is a sixth of a unit at 1920 pixels across); what a movement turns in
  all is what it always turned, to within a step of turn, at every mouse speed. Measured on the layer at mouse speed
  1.25 and 1920 pixels across, with the pointer seen at every tick, the spread of a tick's turn from frame to frame
  (its standard deviation over its mean) for a steady drag of 300 pixels a second went from 0.12 to 0.02, and for a
  slow drag of 40 pixels a second from 1.15 to 0.08, where it had turned a frame and stood for one or two (49
  frames of 90 turned nothing; now none does). What is left is the mouse's own: it moves in whole pixels, 2 or 3
  of them a frame in the slow drag.
- In the original games' fights, a frame turns by the whole units the mouse moved in
  it, rounded down, the part of a unit kept for later: a drag of fewer than 6 pixels at 1920 across turns nothing
  until the next pixels make up the unit, and then the whole unit (0.44 degrees at mouse speed 1.25) at once. This
  is as it was.

What a frame turns by depends only on the ticks the pointer's movement reached. A recording keeps the pointer at the
tick each place was seen, so a replay turns as the run did. In the window, the pointer is read once a pass of the
loop (60 a second at 60 Hz), and everything read in a pass reaches the first tick the pass runs; the ticks are 70 a
second, so a frame may get three passes' movement or five. That can still move a little of a turn from one frame
to the next (read so, the spread is 0.11 for the steady drag, against 0.26 in whole units, and 0.25 for the slow
one, against 1.12; again the pointer's own movement frame by frame, no more), but it cannot change what the
movement turns in all. Recordings of mouse steering in a wide fight made before the fine counting play back
differently: their turns are now the fine ones, so the fight goes another way.

## Mouse and gamepad

The mouse steers in a fight and points on the other screens. The window holds it in the cockpit, on the star chart
and on the status page. The menus (the Pause menu among them) and the save and load dialog leave it free: the
pointer chooses the line it is over, and a click takes it. Where Escape has no other use (a cockpit that is taking
no orders, as while the ship comes out of the drive), it lets the mouse go, and a click in the window takes it
back.

### The star map in three dimensions

A pack may show its star chart in three dimensions (The Long Ebb and the example Small Flight do; see [the chart's
layout](modding/experimental/layouts-chart.md)). The map turns slowly by itself.

- **Mouse:** pointing at a system chooses it, and a click on the chosen system goes there, as the button is let go. The
  left button held and dragged turns and tips the map, the right one moves it along, and the wheel goes nearer or
  farther. A drag never sends the ship anywhere. A system the turning brings under a pointer at rest is not chosen.
- **Keys:** the arrows, comma and period choose, H chooses the home base, and Return goes. A and D turn the map, W
  and S tip it; with Shift they move it along. Z goes nearer and X farther away. Home shows the map from straight
  above, and pressed again goes back.
- **Gamepad:** the direction pad chooses, South goes and East leaves. The right stick turns and tips the map, and the
  triggers go nearer and farther away.
- **Stopping it:** Space, the gamepad's North button or a click on the sign in the corner stops the turning, or starts
  it, until the map is left. "Star map turns" (Settings, Display; `[video] star_map_turns = false`) says
  whether it turns when it opens. A drag or a turning key holds it for a moment.
- S does not set out here, as it does on the other charts: it tips the map. Over a fight Alt with S or Return is
  still the emergency spindrive.

These are the `starmap.` actions, and the Keys page's Chart line opens them in such a game. A mod's own chart key may
be one of these letters: both then happen.

A cockpit with a hoist (The Long Ebb's; `hoist` of [the cockpit layout](modding/experimental/layouts-cockpit.md#the-hoist))
frees the pointer to click it, at the ship's own controls with no fleet near: all the while a docking port holds the
ship, where there is nothing to steer, and elsewhere while `flight.point` (the middle mouse button) is held. Until it is
let go the mouse does not steer, and a click fires nothing.

A gamepad types no name, so in the dialog that saves it can name a new file: up from the top row of the files puts
`SAVE1` (or the first number no saved game has) where a typed name stands, down takes it away again, and the choosing
button saves under it. Where there is no saved game yet, the choosing button alone saves under that name.

A list or a menu longer than its page (the Keys pages, the saved games of the save and load dialog, a pack's menus
and choices, a mod's page) has a scroll bar at its side: an arrow at each end, bright while there is more that way
and dim while there is not, and between them a block that shows which part of the list is on the page. The mouse's
wheel moves the list: three lines a notch in a menu, a column in the save and load dialog, where the bar runs over
the columns, and a row in the lists of a trade page with a picture of its own. A click on an arrow of the bar does
what a notch does (a row, on a mod's page) and a click above or below the block moves a page. Page Up and Page Down
move a page in the program's menus, a pack's menu pages and the save and load dialog. Every notch of a quick turn
counts. A click, or Return, takes the line the page shows: a notch in the same moment is passed over. The other
keys and the gamepad do what they always did. A list that fits its page has no bar, and the wheel does nothing
there. In a talk with the translator the wheel over the page moves the words as its two scroll buttons do, where
there are more of them. A pack's talk may show captions instead ([its
keys](modding/experimental/layouts-talk.md#captions)), as The Long Ebb's does.

In the ship viewer (a menu page, so the mouse is free) the left button held and dragged turns the model by hand:
sideways turns it about its own vertical axis, up and down tips it about the screen's horizontal axis (dragging up lifts
the end nearest you, whichever way the model faces), and its own turn waits until the button is let go.
The wheel zooms the model (a notch is an eighth of its usual size, from half to three times it; a notch is no key to
move on to the next ship, which comes at the usual size). A viewer that goes round (`loop` in a pack's
`content/viewer.json`) shows the first ship again after the last, and only Escape leaves it; the originals' viewers end
after the last.

A gamepad's left stick works as the original's joystick: in a fight it steers, and on the other screens it moves
the pointer. Its buttons are bound to actions like keys.

In a pack's [room](modding/experimental/rooms.md) the pointer points at what is under it, which shows its name, and a
click acts on it. Tab, the arrow keys and a gamepad's shoulder buttons go from one thing to the next (Shift-Tab, Left,
Up and the left shoulder back), framed, and Return, Space or the South button acts on the one chosen; Escape or the
East button leaves the room. While what was acted on runs (a wheel spinning), only the leave key does anything, with
two exceptions: Return, Space, South and a click skip the words it waits on, and a choice it puts up in the strip at
the bottom of the room takes the pointer, the arrows, Tab and the shoulders (to go through its answers) and Return,
Space or South (to take one). A talk shown in a room is answered the same way; Settings, Display, Talks as menus
(offered by a game with rooms) shows such talks on their own page instead.

A pack may have the arrows and a gamepad's directional pad walk the captain in its rooms instead, for as long as they
are held ([rooms](modding/experimental/rooms.md#walking-with-the-arrow-keys)): Tab and the shoulder buttons then go from
one thing to the next, and Return or South chooses the nearest, then acts on it. In some of those rooms the keys play the
captain altogether ([rooms](modding/experimental/rooms.md#playing-the-actor-with-the-keys)): E or the West button acts on the
nearest thing or person, whose name then has the key before it, and the space bar or the North button jumps, but for the
time that words or a choice are up, when the space bar goes on as it does elsewhere.

## Pausing and leaving

In a cockpit that is taking orders, Escape (without Shift) or a gamepad's Start button opens the Pause menu:

- on a journey: Resume, Save game, Load game, Settings, Main menu and Quit game. Save and Load are refused during
  a battle. Main menu asks first, since what is not saved is lost.
- in a practice fight: Resume, Leave practice, Settings and Quit game.

A room that holds the player for a time, as The Long Ebb's ark does until the Warden's briefing is over, opens the same
menu with the key that otherwise leaves it (Escape, or a gamepad's East button).

A game that says where it may be saved (a game of its own, see [the saved game](modding/experimental/saves.md)) also
opens the save dialog with Alt and G, and the load dialog with Alt and L, on its star chart and on a system's page;
the originals have them in the cockpit alone.

Escape, the right mouse button or a gamepad's east button resumes. Nothing in the cockpit goes on while the menu is
up. Shift with Escape is the escape pod.

Alt-Q on any screen, backing out of the first menu and the "Quit game" lines all ask before the program ends: Y (or
a gamepad's south button) ends it, anything else goes back. The window's close button ends it at once. While a
script of a mod or a pack holds the game up there is no asking: the close button stops the script and ends the program,
and so does Alt-Q once the game has stood still for two seconds; nothing is saved.

## Graphics detail

Alt-D in a fight (Ctrl-D in The Long Ebb) steps the graphics detail down, and after the least comes the most again:

- **Full**: everything is drawn.
- **Still Target**: the picture of the chosen target stands still, seen from one side, instead of turning.
- **Simple Ships**: also, the ships are drawn in their simpler shapes (where they have one) at every distance.

The detail, airplane control (Alt-A; The Long Ebb has it only in the Settings) and sound on or off (Alt-V) are remembered from one run to the next.

A game with windows or a blaster turret on its ship (The Long Ebb) names the view at its top left (FORE, STARBOARD, AFT, PORT, TURRET; none in a launched craft's view). FORE fades out after ten seconds in the forward view and comes back each time that view is switched to again; the others stay as long as their view is on. Settings, Display, View label switches it off and on (on by default; `view_label = false` under `[video]` in the settings file); the original games have no such label.

## Attitude hold

A game whose fights are flown in the wide world can give its ships an attitude hold (`hold_torque` in
[the fight's world](modding/experimental/fight-world.md#attitude-hold)): the ship's steering works against any
spin a bump has left it with, as hard as its torque allows. The player's ship has it on at the start of each fight;
Alt-H switches it off and on again for the rest of that fight (it is not saved, and in a game without a hold in its
numbers, the originals among them, the key does nothing). A ship with no power left has no torque to hold with.

## Flight assist

A game whose fights are flown in the wide world can give the player's ship thrust (`thrust_accel` in
[the fight's world](modding/experimental/fight-world.md#thrust-and-the-flight-assist)): its velocity is its own, and
only its engines and impacts change it, so turning the ship does not turn its velocity. With the flight assist on
(the start of each fight) the throttle is the speed you want along the nose, and the engines push the velocity there
as hard as they can, taking off any sideways motion too. Alt-B switches the assist off and on again for the rest of the
fight (it is not saved, and in a game without thrust in its numbers, the originals among them, the key does nothing):
with it off the throttle is the engines' thrust setting (full is all of it, and there is no braking), the ship coasts,
and to stop it you turn it against its velocity and burn. Other ships fly as they did.

## A pack's default pages

The chart, system, trade and talk pages that a [pack](modding/experimental/packs.md#the-pages-a-pack-gets-by-default)
gets when it gives no layout for them are moved with the arrow keys alone: Up and Down move, Left and Right go
between buttons and pages, Return chooses (and travels, on the chart) and Escape goes back. They use the menu
actions (`ui.up`, `ui.down`, `ui.left`, `ui.right`, `ui.select`, `ui.back`) so the bindings above change them, and
the gamepad works as in the menus. The mouse works as in the menus too: point at a line or a button to choose it,
click it to do what Return does there (on the chart, travel), click empty space or a dimmed line to do nothing,
and turn the wheel to go through a long list.

The trade page has the deal, the clear and the way out under its goods (Down from the last good). Over a room, or on
a small display, its goods are one list: Left gives one, Right takes one, and Return puts on one more; a click on the
arrows of a line does the same. With no room behind it, it has two lists and a table between them: Left and Right go
from one to the next, and Return, or a click, puts a good on the table or takes it back.

The chart's comma, period, S, H, I and M, and the
trade page's A, C, Tab and Space, belong to the original games' pages and do nothing on a default page. A page a
pack gives its own layout for takes the arrow keys, Return and Escape as well as those keys; the original games
keep their own keys, which the table at the end lists.

## The Long Ebb

The Long Ebb's tug has maneuvering thrusters (see [the fight's world](modding/experimental/fight-world.md#maneuvering-thrusters)),
and its fights have these keys where the table below, which is the original games', has others. Everything not listed keeps its key.
The thrusters work on the tug and, where the game's numbers give them (`craft_thruster_*`), on the craft that is flown (the fighter; not the kamikaze craft or the turret), each with its own force: a held key pushes by the force the game's numbers give, and
equal and opposite keys cancel. R and F are surge thrusters, a short burst forward along the nose and astern (the main
drive cannot go astern); they do not move the throttle, which keeps `=` and `-`. Roll is a spin about the nose, which the attitude hold takes
off again; Shift with the turn keys still rolls as it did.

The tug's cabin has four windows, and V looks out of each in turn (see [the cockpit's layout](modding/experimental/layouts-cockpit.md#the-windows-of-the-ship)): the first press
looks out of the window ahead, then the one to the right, the one astern and the one to the left (clockwise), and the press after that goes back to the first.
Only the picture changes: the ship, its sights and guns, the radar, the compass and the thrusters keep the tug's own nose. A lamp on the console under the
view shows which window is in use. The view from a craft that is flown, and from the blaster turret, is as it was.

A game with [cinematic views](modding/experimental/layouts-cinematic.md) (cameras outside the ship) has F2 (the gamepad's
Back, View or Select button) for them: the first press shows the first view, each press after it the next, and the press
after the last goes back to the ordinary view. The picture is then the whole screen, the world from the camera, with
nothing over it (no cockpit, sight, radar or message). Whether the flying and fighting keys work meanwhile depends on the
view, or on the Settings: in a look-only view they do nothing (the pause, the chart and the other pages still open, and F2
goes on), in a steer view they fly the ship as ever. Space and V leave a cinematic view and then do what they always do. The
original games have no such views, and F2 does nothing in them.

Such a game has three more lines on Settings, Display: "Cinematic views" (Look only, the usual choice; Steer; or Off, which
gives no view at all and ends one that is shown), "Automatic shots" (On or Off: the views a game shows by itself) and
"Free camera" (On, the usual choice, or Off).
They are kept in the settings file under `[video]` as `cinematic = "steer"` or `"off"` and `cinematic_auto = false`
(left out while they are the usual choices; "Free camera" Off is `free_camera = false`). A game without views does not
show the lines.

**The free camera** is the last stop of F2: after the last view (or at the first press, with "Cinematic views" Off) comes
a camera that you move yourself, and the press after it goes back to the ordinary view. It starts where the last view
stood. It only looks: the ship holds its course, and the flying and fighting keys do nothing to it while it is shown.
Its name stands at the top right for five seconds, and nothing else is over the picture.

| To | Keys | Mouse and gamepad |
|---|---|---|
| go left and right, up and down | the thruster keys A and D, W and S | the direction pad |
| go forward and back | the thruster keys R and F | |
| turn | the arrows (the ship's turn keys) | move the mouse; the left stick |
| tilt | the roll thrusters Q and E, or Shift with Left and Right | X and Y (West and North) |
| zoom in and out | | the wheel; the shoulder buttons |

The keys are the thrusters' own, so changing those changes these too. The camera goes faster the farther it is from the
ship (no farther than 2 km), and it is solid: it stops at a hull and slides along it. Its Keys page ("Free camera") holds
the zoom and photo mode's keys. While it is on, the probe key does nothing; a call that rings is shown at the top left
and is answered with the hail key (the gamepad's right shoulder zooms here and does not answer).

**Photo mode** is the free camera with the game stopped: "Photo mode" in the Pause menu, over the cockpit. The camera
moves, turns, tilts and zooms as above (its lens goes from 100 degrees across to 15), and:

| To | Keys | Gamepad |
|---|---|---|
| save the picture | P | A (South) |
| move the frozen moment on by one step (held: on and on) | . (full stop) | the right stick pressed |
| leave | Escape or F2 | B (East), Start or Back |

A saved picture is a PNG file in the folder `pictures` of the save folder (`photo-0001.png` and on; no file is written
over), twice the size of the game's frame, with the edges of the ships smoothed. Stepping the moment on moves what is
in flight as it was going: shots and missiles fly on and hit, and the ships coast, as no one flies them and no enemy
thinks. Leaving photo mode goes back to the moment you paused at, so nothing that happens in the steps is kept.

**In a 3D scene** of the story, F2 (the gamepad's Back button) goes into photo mode at once: the scene stands, its words
and its cockpit are hidden, and the camera starts where the scene's was (beside the ship, from a cockpit). Its keys are
photo mode's; the step key moves the bodies on by the motions they already have (the scene's script does not run). Escape
or F2 goes back to the scene where it was, and there Escape still skips it.

**Aboard the tug and the ark**, whose rooms are flat paintings, F2 is photo mode over the picture: the words, names and
choices are hidden and the room stands still.

| To | Keys | Mouse and gamepad |
|---|---|---|
| zoom in and out (up to four times) | R and F | the wheel; the shoulder buttons |
| move over the picture | A, D, W, S or the arrows | move the mouse; the left stick |
| save the picture | P | A (South) |
| leave | Escape or F2 | B (East), Start or Back |

In the blaster turret (Space) the fire key fires its barrels, T chooses the next target as in the cockpit, and G lets a
gnat go at the chosen target without leaving the turret. On a gamepad the South button fires; the view, the target and
the guided missile have no button there, in the turret as in the cockpit. The right shoulder button hails (O), in the
cockpit; the same button switches the lists in the trading screen, which has no hail, so the two never meet.

The tug's console shows the use of the thrusters on a round dial: its needle rises with the held keys (all four axes
at their whole force is full), eases back after them; while the fighter is flown it reads the fighter's thrusters, and with any other craft it rests.

| Action | The Long Ebb | Original games |
|---|---|---|
| `flight.heave_up`, `flight.heave_down` (strafe up, down) | W, S; gamepad d-pad up, down | none |
| `flight.sway_left`, `flight.sway_right` (strafe left, right) | A, D; gamepad d-pad left, right | none |
| `flight.roll_left`, `flight.roll_right` | Q, E; gamepad West, North | none |
| `flight.surge_forward`, `flight.surge_back` | R, F | none |
| `flight.throttle_up`, `flight.throttle_down` | unchanged: `=` and `-` (they are no longer also on R and F) | `=` and `-` |
| `flight.spindrive` | J (Alt-J the emergency spindrive) | S (Alt-S) |
| `flight.jettison` | Ctrl-J | J |
| `flight.engine_room` | Tab | E |
| `flight.fighter` | H (Alt-H is still the attitude hold) | F |
| `flight.hail` | O, gamepad right shoulder button: hail by radio, free: the fleet that meets the tug in the drive, or the people of the system the tug is at (P is the probe: it spends a hail buoy and shows the system's page) | O in a game with fleets met on a journey; the original games hail with the probe key |
| `flight.kamikaze` | M | K |
| `flight.missile_return` (recall) | Ctrl-R | R |
| `flight.match_speed` | Ctrl-M | M |
| `flight.undock` (leave a docking port) | U, gamepad right stick click | no docking ports |
| `flight.board` (go aboard through the docking port that holds the ship) | B, gamepad left stick click (Alt-B is still the flight assist) | no docking ports |
| `flight.hoist` (up from the helm, to walk about the tug's bridge) | Y, or a click on the plate with the two arrows on the left pillar; on a gamepad the left stick click where there is nothing to board, and with the left shoulder button held anywhere | no hoist |
| `flight.point` (free the pointer) | the middle mouse button, held | no hoist |
| `flight.detail` | Ctrl-D (not Alt-D) | Alt-D |
| `flight.airplane` | no key: Settings, Controls, Airplane control | Alt-A |
| `flight.window_next` | V (Alt-V is still the program's sound switch) | none (the original games' ships have no windows) |
| `flight.guided_missile`, `flight.view_next` and the rest | unchanged (G, Alt-G the save dialog, Space) | |
| the Log (`mod.long-ebb.log`, an action of the game's script, listed under Mods in the Settings) | L over the cockpit and the chart; L or Escape closes it (Alt-L is still the load dialog) | none |

Where a key is shared (R, D, M, J, H) the Ctrl (`flight.ctrl`) or Alt held tells the two actions apart, and the plain one does not
act while the other's modifier is held. A game's own keys are given by its module (`action_defaults` of The Long Ebb), or by a pack in
[`[bindings]` of its `game.toml`](modding/experimental/packs.md#the-games-own-keys-bindings); the player's settings
still override them as ever.

## Actions

| Action | Default keys and buttons | What it does |
|---|---|---|
| `ui.up` | `key:up`, `pad:dpad_up` | Menus: move up |
| `ui.down` | `key:down`, `pad:dpad_down` | Menus: move down |
| `ui.left` | `key:left`, `pad:dpad_left` | Menus: move left |
| `ui.right` | `key:right`, `pad:dpad_right` | Menus: move right |
| `ui.select` | `key:return`, `key:space`, `pad:south`, `mouse:left` | Menus: choose |
| `ui.back` | `key:escape`, `pad:east`, `mouse:right` | Menus: back out |
| `chart.left` | `key:left` | Chart: turn the view to the left |
| `chart.right` | `key:right` | Chart: turn the view to the right |
| `chart.up` | `key:up` | Chart: tip the view up |
| `chart.down` | `key:down` | Chart: tip the view down |
| `chart.zoom_in` | `key:z` | Chart: move the view in |
| `chart.zoom_out` | `key:x` | Chart: move the view out |
| `chart.next` | `key:.`, `mouse:right` | Chart: choose the next system out from the ship |
| `chart.previous` | `key:,`, `mouse:left` | Chart: choose the previous system |
| `chart.mine` | `key:m` | Chart: on a planet's information, mine its deposit (a pod and the ship at that system) |
| `chart.info` | `key:i` | Chart: what is known of the chosen system (then , . or left, right, or a sideways movement of the pointer, choose its star and planets; Escape goes back) |
| `chart.home` | `key:h` | Chart: choose the home base |
| `chart.drive` | `key:s`, `key:return`, `pad:south` | Chart: spindrive to the chosen system |
| `chart.leave` | `key:escape`, `pad:east` | Chart: leave |
| `chart.alt` | `key:left_alt`, `key:right_alt` | Chart over a fight: hold with the drive key for the emergency spindrive |
| `starmap.turn_left` | `key:a`, `pad:right_stick_left` | Star map in three dimensions: turn the map, its near side to the left |
| `starmap.turn_right` | `key:d`, `pad:right_stick_right` | Star map: turn the map, its near side to the right |
| `starmap.tip_up` | `key:w`, `pad:right_stick_up` | Star map: tip the map's near side up, to see it more from the side |
| `starmap.tip_down` | `key:s`, `pad:right_stick_down` | Star map: tip the map's near side down, to see it more from above |
| `starmap.slide` | `key:left_shift`, `key:right_shift` | Star map: hold with the turning keys to move the map along instead |
| `starmap.zoom_in` | `key:z`, `pad:right_trigger` | Star map: go nearer |
| `starmap.zoom_out` | `key:x`, `pad:left_trigger` | Star map: go farther away |
| `starmap.next` | `key:right`, `key:down`, `key:.`, `pad:dpad_right`, `pad:dpad_down` | Star map: choose the next system out from the ship |
| `starmap.previous` | `key:left`, `key:up`, `key:,`, `pad:dpad_left`, `pad:dpad_up` | Star map: choose the previous system |
| `starmap.home_base` | `key:h` | Star map: choose the home base |
| `starmap.go` | `key:return`, `pad:south` | Star map: go to the chosen system (over a fight, with Alt held: the emergency spindrive) |
| `starmap.turning` | `key:space`, `pad:north` | Star map: stop the map turning by itself, or start it, until the map is left |
| `starmap.above` | `key:home` | Star map: see the map from straight above, and back |
| `starmap.leave` | `key:escape`, `pad:east` | Star map: leave |
| `trade.accept` | `key:a`, `pad:north` | Trading: settle the deal |
| `trade.cancel` | `key:c`, `pad:west` | Trading: clear the table |
| `trade.choose` | `key:return`, `pad:south` | Trading: choose the marked entry or button with the keys |
| `trade.mode` | `key:space`, `pad:left_shoulder` | Trading: move the keys between the lists and the buttons |
| `trade.category` | `key:tab`, `pad:right_shoulder` | Trading: switch component and resource lists |
| `room.next` | `key:tab`, `pad:right_shoulder` | Rooms: point at the next thing that can be pointed at (with Shift: the one before) |
| `room.previous` | `pad:left_shoulder` | Rooms: point at the thing before |
| `room.act` | `key:return`, `key:space`, `pad:south`, `mouse:left` | Rooms: act on what is pointed at (a click: on what is under the pointer); skip the words a handler waits on |
| `room.act_near` | `key:e`, `pad:west` | Rooms where the keys play the actor: act on the thing or person nearest to the actor (walking up first) |
| `room.jump` | `key:space`, `pad:north` | Rooms where the keys play the actor: jump (while words or a choice are up, the key does what the act key does) |
| `room.leave` | `key:escape`, `pad:east` | Rooms: leave the room (where the room holds the player for a time: skip what may be skipped, else the Pause menu) |
| `talk.hang_up_hold` | `key:escape`, `pad:east` | Call at full screen: held, hang up |
| `talk.hang_up` | `key:q` | Call at full screen: hang up |
| `talk.pause` | `key:p`, `pad:start` | Call at full screen: the Pause menu |
| `camera.zoom_in` | `mouse:wheel_up`, `pad:right_shoulder` | Free camera and photo mode: a longer lens (closer) |
| `camera.zoom_out` | `mouse:wheel_down`, `pad:left_shoulder` | Free camera and photo mode: a wider lens |
| `camera.save` | `key:p`, `pad:south` | Photo mode: save the picture as a PNG file |
| `camera.step` | `key:.`, `pad:right_stick` | Photo mode: move the frozen moment on by one step (held: on and on); leaving photo mode goes back to the moment it began |
| `camera.leave` | `key:escape`, `pad:east`, `pad:start` | Photo mode: leave |
| `flight.pitch_up` | `key:up`, `key:keypad_8` | Fight: nose up (the ship, or the craft or turret looked from) |
| `flight.pitch_down` | `key:down`, `key:keypad_2` | Fight: nose down |
| `flight.left` | `key:left`, `key:keypad_4` | Fight: turn left (with Shift: roll) |
| `flight.right` | `key:right`, `key:keypad_6` | Fight: turn right (with Shift: roll) |
| `flight.shift` | `key:left_shift`, `key:right_shift` | Fight: hold to roll instead of turn |
| `flight.navigate` | `key:n`, `pad:east` | Fight: the star chart over the fight (choose where to go, S there is the spindrive, Escape goes back) |
| `flight.ctrl` | `key:left_ctrl`, `key:right_ctrl` | Fight: hold with a key that a game gives two actions (The Long Ebb: the jettison, the recall, the detail and the match speed go with it) |
| `flight.alt` | `key:left_alt`, `key:right_alt` | Fight: hold with the spindrive key for the emergency spindrive |
| `flight.fire` | `key:return`, `pad:south`, `mouse:left` | Fight: fire the main gun, the turret's barrels or a fighter's blasters |
| `flight.view_next` | `key:space` | Fight: the next view: blaster turret, each craft in flight, then the ship |
| `flight.window_next` |  | Fight: the view looks out of the next window of the ship, in a game whose ship has windows (none by default, The Long Ebb has V) |
| `flight.cinematic_next` | `key:f2`, `pad:back` | Fight: the next cinematic view (a camera outside the ship), in a game that has them, and from the last of them back to the ordinary view |
| `flight.kamikaze` | `key:k` | Fight: launch a kamikaze (a missile you fly yourself) (The Long Ebb: M) |
| `flight.guided_missile` | `key:g` | Fight: launch a guided missile (it follows the chosen target); with Alt held, the save dialog (not in battle) |
| `flight.fighter` | `key:f` | Fight: launch a fighter (a small ship you fly, with blasters) (The Long Ebb: H) |
| `flight.missile_return` | `key:r` | Fight: give up the craft being flown (its chassis goes back in the store) (The Long Ebb: Ctrl-R) |
| `flight.match_speed` | `key:m` | Fight: a craft flown goes as fast as what is in its sights (The Long Ebb: Ctrl-M) |
| `flight.target_next` | `key:t` | Fight: choose the next enemy ship as the target |
| `flight.load` | `key:l` | Fight: with Alt held, the load dialog (not in battle) |
| `flight.status` | `key:c` | Fight: the cluster's status page (what has been found, treaties, species gone, time and rating) |
| `flight.probe` | `key:p` | Fight: launch the probe (it looks for a system to answer) |
| `flight.hail` | `key:o`, `pad:right_shoulder` | Fight: hail by radio, free (the fleet that is meeting the tug, in a game that has them) |
| `flight.pause` | `key:escape`, `pad:start` | Fight: the Pause menu |
| `flight.undock` | `key:u`, `pad:right_stick` | Undock |
| `flight.board` | `key:b`, `pad:left_stick` | Go aboard |
| `flight.hoist` | `key:y` | Leave the helm |
| `flight.point` | `mouse:middle` | Free the pointer (hold) |
| `flight.escape_pod` | `key:escape` | Fight: abandon the ship in the escape pod, with Shift held (it takes you home to a new one) |
| `flight.spindrive` | `key:s` | Fight: spindrive to the chosen system (not while the enemy fights); with Alt held, the emergency spindrive (at a cost in components) (The Long Ebb: J) |
| `flight.engine_room` | `key:e` | Fight: the engine room (from the ship or its turret) (The Long Ebb: Tab) |
| `flight.mouse_roll` | `mouse:right` | Fight: hold to roll with the mouse's sideways motion instead of turning |
| `flight.airplane` | `key:a` | Fight: with Alt held, turn the up and down steering round (airplane control) (The Long Ebb: no key; Settings, Controls, Airplane control) |
| `flight.attitude_hold` | `key:h` | Fight: with Alt held, switch the ship's attitude hold (its steering stopping a spin) on or off, in a game whose fights have one |
| `flight.flight_assist` | `key:b` | Fight: with Alt held, switch the ship's flight assist (the throttle sets a speed; off, it sets the engines' thrust and the ship coasts) on or off, in a game whose fights have thrust |
| `flight.detail` | `key:d` | Fight: with Alt held, the next lower graphics detail (after the least, the most) (The Long Ebb: Ctrl instead of Alt, Ctrl-D) |
| `flight.stick_roll` | `pad:left_shoulder` | Fight: hold to roll with the joystick's sideways motion instead of turning (held as the ship viewer opens: every species) |
| `flight.origin` | `key:home` | Fight: put what is flown back at the middle of space, level and standing |
| `flight.jettison` | `key:j` | Fight: give up the components an enemy demands (The Long Ebb: Ctrl-J) |
| `flight.throttle_full` | `key:+` | Fight: full throttle (also Shift with throttle up) |
| `flight.throttle_up` | `key:=`, `key:keypad_+` | Fight: throttle up |
| `flight.throttle_down` | `key:_`, `key:keypad__` | Fight: throttle down (with Shift: stop) |
| `flight.radar_out` | `key:.`, `key:x` | Fight: the radar sees twice as far |
| `flight.radar_in` | `key:,`, `key:z` | Fight: the radar sees half as far; Z with Alt held shows ten times the frames in a second (from the ship) |
| `flight.sway_left` |  | Fight: the maneuvering thrusters push the ship left, along its own axis (in a game whose fights have them; none by default, The Long Ebb has A) |
| `flight.sway_right` |  | Fight: the maneuvering thrusters push the ship right (The Long Ebb has D) |
| `flight.heave_up` |  | Fight: the maneuvering thrusters push the ship up along its own axis (The Long Ebb has W) |
| `flight.heave_down` |  | Fight: the maneuvering thrusters push the ship down (The Long Ebb has S) |
| `flight.roll_left` |  | Fight: the maneuvering thrusters roll the ship the way a roll to the left turns it, counterclockwise as the pilot sees it (The Long Ebb has Q, and the pad's West button) |
| `flight.roll_right` |  | Fight: the maneuvering thrusters roll the ship the other way (The Long Ebb has E, and the pad's North button) |
| `flight.surge_forward` |  | Fight: the maneuvering thrusters give a burst forward along the nose; it does not move the throttle (The Long Ebb has R) |
| `flight.surge_back` |  | Fight: the maneuvering thrusters give a burst astern, which the main drive cannot (The Long Ebb has F) |
