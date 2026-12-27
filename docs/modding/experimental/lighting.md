# Lighting

Experimental. A pack asks for lighting with one file, `content/lighting.json`, and `format = 8` in its `game.toml`.
`{}` is the usual look. Without the file a pack is drawn as ever. The file's keys are in
[the lighting schema](../schemas/lighting.schema.json).

## What is lit

In a [3D scene](scenes-3d.md), drawn by a graphics card:

- **One sun.** The ships and the star system's second body (a station or a hull docked at) are lit from the way to the
  sun the system shows, and throw shadows on each other and on themselves. Where the system shows no sun, `sun_from`
  gives the way to it; without that, everything keeps the light it has.
- **Worlds and suns keep their own light** and throw no shadow. A ship behind a world is in its shade.
- **Lamps are never shaded.** A face of a [colour run](ship-content.md) in shadow takes one of its darkest colours (see Shade).

Without a graphics card the sun lights nothing and no shadows are thrown (see Lamps for their beads). The flying
views are not lit by it.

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

## Shade

`shade` in `content/lighting.json` says how dark it is where the sun does not reach, 0 to 200. At 100, the usual look,
a face in shade has about a quarter of the full light and a face of a colour run is a step or so off its darkest. 200
is darker: the darkest colour of a run, and about an eighth of the light. 0 is lighter: as light as a face turned from
the light is without lighting, and a run further up.

## Lamps

`content/model_looks.json` puts lamps on models without changing them (its keys are in
[the model looks schema](../schemas/model_looks.schema.json); the file needs `format = 8`). The models are named by
their mesh's name (`tug`), or `<set>:<mesh>` (`ships:tug`):

```json
{"lamps": {"tug": {"lights": [
  {"id": "work", "at": [0, 548, 60], "colour": [255, 236, 200], "reach": 2400, "cone": 40, "facing": [0, 1, -0.25], "halo": 9},
  {"id": "port", "at": [-240, 120, 30], "colour": [255, 50, 40], "reach": 460, "halo": 7}
]}}}
```

`at` and `facing` are in the model's own axes: right, ahead, up, in its units. A lamp lights the sides of hulls turned
to it, up to `reach`, fading smoothly to nothing there (a cone also fades from its middle to its edge). At High the two
strongest cones in the picture throw shadows, where they shine 60 degrees or less to each side; other lamps throw none.
What is nearer to a lamp than one and a half times its `halo`, or than a 200th of its `reach` where that is more (12
units for a `reach` of 2400), throws no shadow in its light, so a lamp may sit in a housing: keep the `halo` as large as
the housing, or put the lamp just in front of it. On a colour run the sun takes the run's steps and a lamp's light
blends between them, with no edge. `halo` draws a glowing bead of that radius at the lamp. A script turns a lamp down or
up with `b:light(id, level)`, and a timeline with a `light` clip (see [3D scenes](scenes-3d.md)).

In a lit 3D scene these also shine by themselves: a drive's flame, shots in flight, the flash of a blow and a blast.
One body is lit by 6 lamps at most at Medium and 8 at High, the strongest first, out of 32 in a picture. Worlds and
suns are lit by none. Without a graphics card no lamp lights a surface and nothing glints; the beads and their glow are drawn where the
player chose Medium or High.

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

## The player's choice

Settings, Display, **Lights and particles**: Off, Medium or High (`[video] lights`, or `--lights`). A player who never
chose has Medium with a graphics card. Off is the picture without lighting. Shadows have sharp edges at Medium; High has
finer shadow maps with slightly soft edges (`shadow_edge` says how soft), and the shadows of two lamps. Shots and blasts are light themselves: they
throw no shadow and none falls on them.

Nothing of the lighting is read back into the game, so a recording plays the same at every setting. A picture made
without a window by `--shot` is drawn by the processor and shows no lighting; `--video name.png` draws one picture with
the graphics card.

## Trying it

[The studio](studio.md#lighting) sets all of this by commands or with the mouse, and draws a scene at each setting.

`packs/examples/small-flight` asks for lighting. Its courier has a deck light and a hull that shines:

```
starspeed --data packs/examples/small-flight --scene3d ashgate_hail --args '{"system": 2}' --video lit.png --shot-tick 100
```
