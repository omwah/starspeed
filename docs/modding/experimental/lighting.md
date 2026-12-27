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
- **Lamps are never shaded.** A face of a [colour run](ship-content.md) in shadow takes its first colour.

Without a graphics card the scene is drawn as without the file. The flying views are not lit by it.

A model that stands for a world or a sun in a scene (a far-off world drawn as a body) is named in `own_light`, so
that the sun does not light it:

```json
{"shade": 80, "own_light": ["ships:far_world"]}
```

## The player's choice

Settings, Display, **Lights and particles**: Off, Medium or High (`[video] lights`, or `--lights`). A player who never
chose has Medium with a graphics card. Off is the picture without lighting. High has finer shadow maps with slightly
soft edges.

Nothing of the lighting is read back into the game, so a recording plays the same at every setting. A picture made
without a window by `--shot` is drawn by the processor and shows no lighting; `--video name.png` draws one picture with
the graphics card.

## Trying it

`packs/examples/small-flight` asks for lighting:

```
starspeed --data packs/examples/small-flight --scene3d ashgate_hail --args '{"system": 2}' --video lit.png --shot-tick 100
```
