# Lighting

Experimental. A pack asks for lighting with one file, `content/lighting.json`, and `format = 8` in its `game.toml`.
`{}` is the usual look. Without the file a pack is drawn as ever. The file's keys are in
[the lighting schema](../schemas/lighting.schema.json).

## What is lit

In a [3D scene](scenes-3d.md) and in [flight](#flight), drawn by a graphics card:

- **One sun.** The ships and the star system's second body (a station or a hull docked at) are lit from the way to the
  sun the system shows, and throw shadows on each other and on themselves. Where the system shows no sun, `sun_from`
  gives the way to it; without that, everything keeps the light it has.
- **Worlds and suns keep their own light** and throw no shadow. A ship behind a world is in its shade.
- **Lamps are never shaded.** A face of a [colour run](ship-content.md) in shadow takes one of its darkest colours (see Shade).

Without a graphics card the sun lights nothing and no shadows are thrown (see Lamps for their beads).

A model that stands for a world or a sun in a scene (a far-off world drawn as a body) is named in `own_light`, so
that the sun does not light it:

```json
{"shade": 80, "own_light": ["ships:far_world"]}
```

## One scene's own

A 3D scene's set file may have other strengths than the pack, in its `light`. What it leaves out is as the pack has it:

```json
{"format": 1, "light": {"shade": 140, "lamps": 120, "sun_from": [-600, -500, 600]}, "bodies": []}
```

It takes `sun`, `shade`, `lamps`, `shine`, `particles`, `shadow_edge` (0 to 200 per cent) and `sun_from`, and does
nothing in a pack without `content/lighting.json`.

## People in rooms

`people_shadow` in `content/lighting.json`, 0 to 200 per cent, is how strong the soft shadows under the feet of the
people of [rooms](rooms.md#the-light-on-people) are, and `people_light` how strongly the light of a room's
[lamps](rooms.md#the-light-of-lamps) falls on them. A pack without the file has both at 100, and a room or a person may
say otherwise.

## Shade

`shade` in `content/lighting.json` says how dark it is where the sun does not reach, 0 to 200. At 100, the usual look,
a face in shade has about a quarter of the full light and a face of a colour run is a step or so off its darkest. 200
is darker: the darkest colour of a run, and about an eighth of the light. 0 is lighter: as light as a face turned from
the light is without lighting, and a run further up.

## Flight

The cockpit's view, fights, the views from outside, the free camera, photo mode and the pictures of outside in a room's
windows are lit as a 3D scene is, by the same sun, lamps and shine: a pack does nothing more for it.

- **Shade is lighter there**, and a weak light from the eye keeps the form of a hull in it, so that an enemy is easy to
  see from its dark side. `flight_shade` in `content/lighting.json` says how dark it is, 0 to 200 per cent; `shade` is
  for 3D scenes alone. 0 is lighter still, 200 darker.
- Shots, blasts and the flash of a blow light the hulls near them, and so do the lamps of `content/model_looks.json`,
  those of the player's own ship among them. A system's second body has the lamps of its model's name, in the units of
  its hull boxes; a stand-in (`content/stand_ins.json`) has those of the model it stands in for. Their `halo` is not
  drawn in flight.
- A blast is not in the picture a room's window shows, and lights nothing there.
- The panel's picture of the target and the worlds and suns of the sky keep their own light.
- [Particles](#particles-in-flight) are drawn in flight too, but not in the picture a room's window shows.

```json
{"shade": 120, "flight_shade": 80}
```

## Lamps

`content/model_looks.json` puts lamps on models without changing them (its keys are in
[the model looks schema](../schemas/model_looks.schema.json); the file needs `format = 8`). The models are named by
their mesh's name (`tug`), or `<set>:<mesh>` (`ships:tug`):

```json
{"lamps": {"tug": {"lights": [
  {"id": "work", "at": [0, 526, 9], "colour": [255, 236, 200], "reach": 2400, "cone": 40, "facing": [0, 1, -0.25], "halo": 9},
  {"id": "port", "at": [-197, 370, 67], "colour": [255, 50, 40], "reach": 460, "halo": 7}
]}}}
```

`at` and `facing` are in the model's own axes: right, ahead, up, in its units. A lamp lights the sides of hulls turned
to it, up to `reach`, fading smoothly to nothing there (a cone also fades from its middle to its edge). At High the two
strongest cones in the picture throw shadows, where they shine 60 degrees or less to each side; other lamps throw none.
What is nearer to a lamp than one and a half times its `halo`, or than a 200th of its `reach` where that is more (12
units for a `reach` of 2400), throws no shadow in its light, so a lamp may sit in a housing: keep the `halo` as large as
the housing, or put the lamp just in front of it. On a colour run the sun takes the run's steps and a lamp's light
blends between them, with no edge. `halo` draws a round glowing bead of that radius at the lamp: for a lamp
the model has no part for. Where the model has a glass of its own, give its material an emissive factor, so that it glows
by itself (see [Drawing](drawing.md)), leave `halo` out and put the lamp just off the glass. A script turns a lamp down or
up with `b:light(id, level)`, and a timeline with a `light` clip (see [3D scenes](scenes-3d.md)).

The glass of a lamp goes with its level, whatever the player chose under Lights and particles: as the model has it at
100, dimmer as the lamp is turned down, dark at 0. Nothing has to be said for it: the glass of a lamp with no `halo` is the glowing piece
of the model (faces of one emissive material that meet at their corners) nearest to the lamp, where it is no farther
from the lamp than the piece is across. So put the lamp just off its own glass, and one that shines from elsewhere well
away from any lit window. A glass that several lamps share is as bright as the brightest of them.

In a lit 3D scene and in flight these also shine by themselves: shots, the flash of a blow, a blast and, in a scene, a
drive's flame.
One body is lit by 6 lamps at most at Medium and 8 at High, the strongest first, out of 32 in a picture. Worlds and
suns are lit by none. Without a graphics card no lamp lights a surface and nothing glints; the beads and their glow are drawn where the
player chose Medium or High.

## The colour of a light

Every lamp acts on what it lights by one rule: those of models, shots, blasts, blows and drives on the hulls near them, and those of
[rooms](rooms.md#the-light-of-lamps) on the people there.

- **It is as strong as it looks bright.** Of lights with the same `strength` and `reach`, a white one does the most,
  then a green, a red and a blue one. A pure green does about three quarters of what white does, a red a little under
  three fifths, a blue a little under half.
- **A strong colour is softened** toward white, by up to three tenths for a pure one. A surface keeps its own colour
  and is tinted by the light; it does not become red or green. Pale colours, as of a warm lamp, are hardly changed.

Write the colour the lamp has: its bead and its glass are drawn in that colour, and only its light on other things goes by the
rule. For more of a red or a blue light, raise its `strength`.

## Shine

`parts` in `content/model_looks.json` says which parts of a model catch the light. A part is what one material of the
model covers, and is named by the material's name in the glTF file; its `shine` is a whole number from 0 (dull, as every
part is without it) to 100:

```json
{"parts": {"tug": {"tug_cabin": {"shine": 70}, "tug_tank": {"shine": 45}}}}
```

The sun and the lamps make hard glints of two steps on it, at Medium and High, where the face would mirror the light to
the eye. The more a part shines, the brighter and the smaller its glint. No glint falls in a shadow. Good for glass (60
to 80) and bare metal (20 to 50); paint and rust are best left dull. A part with a [colour run](ship-content.md) glints
in the run's last colour, so no colour comes in that the model has not. A lamp gives light itself and cannot shine:
`starspeed-pack check` says so, and lists the parts of the model that can. Where several sets have a mesh of the name,
`tug` stands for all of them that have no entry of their own (`ships:tug`), and a part need be in one of them only. A
model painted as a ball and one named in `own_light` have no glints. The coarser forms of a model shine where their
materials have the same names.

`shine` in `content/lighting.json` turns all of it up or down, 0 to 200 per cent.

## Glass

A part may be see-through (pack format 11). `glass` in its entry of `parts` says how much of what is behind it its own
colour covers, looked at straight on: a whole number from 1 (all but clear) to 90, in per cent.

```json
{"parts": {"station": {"dome_panes": {"glass": 7, "shine": 75}}}}
```

- The tint is the material's colour in the glTF file, lighter the more a pane is turned to or from the sun. Along its
  face a pane covers more than straight on, as glass does, so a dome is seen best at its edge.
- With `shine` the sun glints on the panes that throw it at the eye; each flat triangle has one colour, so a dome of
  many panes twinkles as it turns. The glints do not need lighting.
- Glass is drawn once, after everything solid of the picture: it lies over the stars, the hulls and the lamps behind
  it, and is hidden by what is in front of it. It hides nothing and throws no shadow, and no shadow falls on it. Two
  panes one behind the other both show, the nearer over the further (each by its middle, so two that cut through each
  other are not parted along the line where they meet).
- It wears no texture and no marking, and a part with a colour run is tinted in its base colour. A lamp cannot be glass.
  A mesh drawn as a ball from a picture (`ball` in its list) is drawn solid, whatever its parts are.
- Use few, large triangles, and model the panes a little inside the frame that holds them, so that the frame's lines
  are in front. Give the coarser forms of the model panes of the same material.

The player may turn it off: Settings, Display, **See-through glass** (`[video] glass`, or `--glass`), offered in a game
that has any. The parts are then not drawn at all, so a model must look right with its panes open. A player who never
chose has it on with a graphics card and off without one. A picture made without a window (`--shot`, `--video`) shows it
unless told `--glass off`, and the studio always shows it.

## Particles

Engines leave sparks behind them, a valve blows off, a torn cable throws sparks. `content/particles.json` says what kinds
there are, by name (its keys are in [the particles schema](../schemas/particles.schema.json)), and `emitters` in
`content/model_looks.json` where on a model they leave:

```json
{"vapour": {"shape": "puff", "colours": [[205, 214, 224], [150, 160, 172]], "size": [2, 17], "life": 1.2,
            "speed": [170, 230], "spread": 8, "rate": 60, "strength": 22}}
```

```json
{"emitters": {"tug": [
  {"id": "wake", "effect": "wake", "at": [0, -490, 26], "facing": [0, -1, 0], "nozzle": 30, "drive": true},
  {"id": "valve", "effect": "vapour", "at": [-90, -200, 80], "facing": [-1, 0, 0], "from_damage": 40}
]}}
```

Particles are drawn where the pack has `content/lighting.json` too, in its [3D scenes](scenes-3d.md), in
[flight](#particles-in-flight) and in its [rooms](rooms.md#particles), whose set files have emitters of their own.

- A particle is a `dot`, a `streak` along its flight or a round `puff` in three steps. No picture files are used.
- `size` and `length` are in the model's units, `life` in seconds, `speed` in units a second.
- An emitter runs all the time, at 100 per cent. One with `drive` runs as strongly as the ship's drive burns
  (`b:glow`). One with `from_damage` waits for damage: a 3D scene turns it on with `b:emit(id, level)`, more as the hull
  gets worse. `b:emit` works on every emitter; on a timeline it is a clip of the kind `particles`.
- `nozzle` has the particles leave from anywhere on a nozzle about `at`, square to `facing`, and not all from one place.
  A number is the radius of a round one, in the model's units; `[7, 20]` is one with corners that reaches 7 to each side
  of its middle and 20 up and down. It gives off no more for being large. Give each nozzle of a ship an emitter of its
  own, a little inside its rim.
- `fade` is the first and the last part of a particle's life, in per cent, over which it comes up and thins out: `[0, 50]`
  without the key.
- `gusts` has them come in short gusts, as sparks from a cable do. `burst` is how many leave at once with `s.burst`.
- Space has no air (a room has: a kind's `fall`, `drag` and `sway` are [for rooms](rooms.md#particles) alone). A
  particle flies straight on with the speed of the ship it left and its own, and thins out: nothing slows it. A ship
  that brakes hard runs into what it has just given off, so a wake is best short and fast.
- A hull hides what is behind it, and a particle may be half clear over the stars.

At most 1000 particles are drawn in a picture at Medium, 4000 at High (where each emitter gives off twice as many), and
300 without a graphics card. Where there are more, or where they would cover too much of the picture, the steady ones
thin out before those of a burst. One emitter may have 400 alive at once (its `rate` times its `life`). `particles` in
`content/lighting.json` turns all of them up or down, 0 to 200 per cent. Few and small look best.

A scene has 128 emitters at most: those of the bodies after that give nothing off. A body that a script puts a little
farther on every tick (`b:place`) leaves a trail as one that moves does; one put more than 256 units away in a tick, or
now and then, begins a new trail where it is.

A graphics card draws particles over a finished picture of the ships. Where it has to draw the picture a piece at a
time, with some of it drawn by the processor or with smoothed edges that it cannot add up, the particles are left out:
the ships could not hide them.

### A lamp or an emitter on a part

`node` in a lamp or an emitter of `content/model_looks.json` names a part of the model that it is fixed to: a light on a
door, steam from a robot's arm. Where a [3D scene moves that part](scenes-3d.md#models-that-move), by a clip or by
itself, the lamp or the emitter goes with it. `at` and `facing` are still given on the model as its file leaves it.
So it does in flight, where the model [moves](ship-content.md#what-a-model-does-in-flight-moves). In rooms it makes no difference. It needs `format = 13` in `game.toml`.

```json
{"id": "torch", "at": [6, 8, 30], "facing": [0, 1, 0], "node": "hand_r", "colour": [255, 236, 200], "reach": 300, "cone": 30}
```

### Particles in flight

The emitters of a model work in every flight and fight, on the player's ship, the ships met, craft and missiles, and are
seen from the cockpit, from a craft, from outside, with the free camera and in photo mode:

- One with `drive` runs as strongly as the ship asks its engines for speed: the throttle's share of the top speed. It is
  off while the engines are not worked (docked, without power, or a craft just pushed out of its bay).
- One with `from_damage` begins at that much damage of the hull, in per cent, at a quarter of its strength, and grows to
  the whole as the hull goes to nothing. Give a model two or three, from different damage on. The player's ship has a
  damage where the pack gives it a [hull](packs.md).
- The body looked out of shows none of its own. The bodies of a star system give nothing off.
- However near the eye it is, a streak is no wider than about 3 pixels of a view 1080 lines high, and a dot no wider than 6.
- A flight has 256 emitters at most, counted in the order the ships came.

Blows and blasts let off bursts where `rules/fight_effects.json` names them (see
[What a blow shows](fight-world.md#what-a-blow-shows)):

```json
{"dealt": {"bolt": {"hull": {"colours": [199, 183], "size": 24, "life": 6, "sparks": 5, "reach": 90, "particles": ["sparks"]}}}}
```

They leave the hull away from the side that was struck, with the speed the hull has, and a hull hides what is behind it.
With particles drawn they take the place of the look's sparks; the flash and its picture stay. A destroyed body's
`particles` take the place of its shell, sparks and smallest pieces. So keep both: a player with "Lights and particles"
off sees the sparks as ever. At Medium and High a hull hides the flashes and the painted pieces that are behind it too,
in fights and in 3D scenes; with Off they are drawn over everything, as they always were. A 3D scene draws its blows and blasts without particles (it has `s.burst`). In photo mode the
particles stand still with the moment and fly on as it is stepped; the game goes on from where it was.

## The player's choice

Settings, Display, **Lights and particles**: Off, Medium or High (`[video] lights`, or `--lights`). A player who never
chose has Medium with a graphics card. Off is the picture without lighting. Shadows have sharp edges at Medium; High has
finer shadow maps with slightly soft edges (`shadow_edge` says how soft), and the shadows of two lamps. Shots and blasts are light themselves: they
throw no shadow and none falls on them.

Off shows no particles. Without a graphics card they are drawn, by the processor, where the player chose Medium or High.

Nothing of the lighting is read back into the game, so a recording plays the same at every setting. A picture made
without a window by `--shot` is drawn by the processor and shows no lighting; `--video name.png` draws one picture with
the graphics card.

## Trying it

[The studio](studio.md#lighting) sets all of this by commands or with the mouse, and draws a scene at each setting.

`packs/examples/small-flight` asks for lighting. Its courier has a deck light, a hull that shines and a wake of
sparks, and a valve of the warden's ship blows off (at tick 190). In its fights the raiders have wakes, leak as they are
hit, and throw sparks and pieces:

```
starspeed --data packs/examples/small-flight --scene3d ashgate_hail --args '{"system": 2}' --video lit.png --shot-tick 100
```
