# Sprites (experimental)

A sprite is a set of frames cut from one picture, each frame shown for its own number of
ticks, gathered into named runs called **tags**. A talk's speaker can be a sprite: it plays its
`idle` tag while it is silent and its `talk` tag while it says a node's words, with a mouth (or any
part) drawn over it as a **layer** that moves with the frames. The flip-books of
[the conversation's layout](layouts-talk.md#the-scene-a-pack-gives) (`kind: "speaker"`) still work
as before; a sprite speaker is a second kind of scene, `kind: "sprite"`.

A sprite is given as JSON and a picture (`sprites/<name>.json`, below), or as an Aseprite
file the game reads as it is (`sprites/<name>.ase`, [below](#a-sprite-drawn-in-aseprite-spritesnamease)).
A sprite may also be [drawn from a 3D model](#sprites-from-3d-models) by a tool, and a room may show
[the model itself](rooms.md#3d-models-in-a-room) in a sprite's place.
The picture is a palette picture, whose pixels are there or not, or one
[in full colour](#a-sprite-in-full-colour), whose pixels may be half clear: a figure then has smooth
shading, soft edges and a soft shadow on the floor.

What moves in the picture behind a talk (a fire, water) is a sprite [placed on the terrain](layouts-talk.md#what-moves-in-a-terrain).
A [room](rooms.md)'s objects are sprites too, played in named states (small-trade's lamp wheel,
`sprites/lamp_wheel.json`, in full colour).

The example pack `packs/examples/small-flight` has one: the wardens' speaker at Ashgate
(`scenes/2d/warden.json`). Both its sprites are Aseprite files in full colour painted by `tools/sprites.py`: the
mouth, `sprites/warden_mouth.ase`, is read as it is; the body, `sprites/warden.ase`, is brought in
by `starspeed-pack sprite import` as `sprites/warden.json` and its sheet, to which the mouth layer
is added by hand. The two speakers of `packs/examples/small-trade` (`scenes/2d/quayfolk.json`, `wickers.json`) are
sprites in full colour too.

A pack with sprites says `format = 3` in its `game.toml` ([pack formats](packs.md#which-starspeed-a-pack-needs)):
a starspeed from before sprites then refuses it, saying a newer one is needed, where it would
otherwise show the talks without their speakers and say nothing.

Everything here is experimental: a later version may change it.

## Time

The game's clock runs 70 ticks a second, and a sprite counts only ticks: a frame's `ticks` is a
whole number from 1 to 7000. Nothing a sprite does reads the wall clock, so it plays the same on
every machine and in a replay. Frames given in milliseconds (an Aseprite file's) are converted once,
as the sprite is read: each frame ends at the tick nearest the moment it ends, counted from the
first frame's start (a half is rounded up), and lasts at least one tick. So the frames come to the
ticks the whole rounds to, and nothing drifts, unless frames shorter than a tick were each given
their one (those ticks are taken from the frames after them): 100, 14, 250, 50 and 7 ms are 7, 1,
17, 4 and 1 ticks.

## A sprite: `sprites/<name>.json`

```json
{
  "format": 1,
  "sheet": "warden.png",
  "frames": [
    {"cut": [0, 0, 320, 384], "origin": [160, 383], "ticks": 150},
    {"cut": [320, 0, 320, 384], "origin": [160, 383], "ticks": 60}
  ],
  "tags": {
    "idle": {"from": 0, "to": 1},
    "talk": {"from": 0, "to": 1, "direction": "pingpong", "repeat": 0}
  },
  "events": {"talk": {"1": "blink"}},
  "points": {"mouth": {"at": [160, 176]}},
  "layers": {"mouth": {"sprite": "warden_mouth", "at_point": "mouth"}},
  "hit": "pixels"
}
```

| Key | What it is |
|---|---|
| `format` | 1 |
| `sheet` | a PNG beside the file, in `sprites/`: a palette picture on [the game's palette](packs.md#the-games-palette), its colour 0 clear, or one [in full colour](#a-sprite-in-full-colour). At most 4096 by 4096; its name at most 64 letters, as names are below |
| `dye_mask` | for a sheet in full colour, a PNG beside it that says which of its pixels a costume's colours change (see [below](#dyes)); without it none do |
| `frames` | 1 to 4096 frames, numbered from 0 in the order given, whose cuts come to at most 67108864 pixels (64 MPx) all told (the game cuts each frame out of the sheet once, so this bounds what a sprite holds). `cut` is the rectangle of the sheet, `[x, y, width, height]`; `origin` the point of the frame that is put where the sprite is placed (its feet, say), from the cut's top left corner (default `[0, 0]`; each from -4096 to 4096); `ticks` how long it is shown |
| `tags` | 1 to 256 named runs of frames, the tags their `mirror_as` make counted (see below) |
| `events` | for a tag of `tags` (not one a `mirror_as` makes, which takes its tag's), names fired as its frames come up: the frame's number (as text, 1 to 4 digits) and a name; at most 256 a tag |
| `points` | up to 32 named points that move with the frames (see below) |
| `layers` | up to 8 sprites drawn over this one (see below) |
| `hit` | what of a frame a pointer hits: `"box"` (its cut, the default) or `"pixels"` (the pixels that are not clear; in full colour, those at least half opaque, so that a soft shadow is not pointed at). A [room](rooms.md)'s object without an `area` of its own is pointed at so; the talk pages do not use it |

Names of tags, events, points and layers are letters, digits, `.`, `-` and `_`, at most 32, not beginning with `.`.

### Tags

| Key | What it is |
|---|---|
| `from`, `to` | the first and the last frame of the run (`from` not after `to`) |
| `direction` | `"forward"` (the default), `"reverse"` (from the last to the first), `"pingpong"` (to and fro, from the first) or `"pingpong_reverse"` (to and fro, from the last). To and fro does not show the end frames twice |
| `repeat` | how many passes it plays before it ends: 0 (the default) for ever, at most 65535. A pass is once from one end to the other, so to and fro is two passes |
| `next` | the tag played when this one ends: a tag of `tags`, or one a `mirror_as` makes (`"next": "walk_w"`); without it the tag holds its last frame |
| `mirror_as` | makes a second tag of this name: the same frames, drawn flipped left to right about each frame's origin, with the same events (a sprite walking east gives the one walking west: a room's actor's costume draws `walk_e` and makes `walk_w` so, see [costumes](rooms.md#costumes-and-facings)) |

An event fires as its frame comes up: when the tag is started on it, and each time it is reached
again. A [room](rooms.md)'s object tells its script of them (`on_frame`), and of the end of a tag
(`o:wait_tag`, a state's `next`); a talk's speaker does not use them yet.

### Points and layers

A point is a place on the frames: one object `{"at": [x, y]}` for every frame, or a list of them
with `from` and `to` (frames), for a point that moves. `at` is from the frame's cut's top left
corner, each from -4096 to 4096. A frame may not be given twice.

A layer is another sprite (its name at most 64 letters) drawn over this one, its origin at the point `at_point` of the frame
shown (on a frame without that point the layer is not drawn). As the sprite plays a tag the layer
plays the tag `tags` names for it (`"tags": {"idle": "shut"}`), or else its own tag of the same
name, or else shows its first frame, still. Layers are drawn in the order of their names. A layer's
sprite may not have layers of its own. A flipped sprite flips its layers too.

## A sprite in full colour

A sheet may be an RGB or RGBA PNG in place of a palette picture. Nothing more is said in the JSON: the sheet is simply in
full colour, as [a room's backdrop](rooms.md#a-backdrop-in-full-colour) may be. Each pixel is shown in its own colour, and
as clear as its alpha says: what is behind shows through. A pack may have sprites of both kinds in one room.

- **A shadow** is part of the picture: black (or any dark colour) at a low alpha under the feet. It darkens whatever floor
  the figure stands on. A palette sprite can only have a shadow whose pixels are there or not, a dark blot.
  An actor of a room whose costume has none is [given one](rooms.md#the-light-on-people) by the game.
- **At another size** (a room's [scale line](rooms.md#walking)) the picture is scaled smoothly: each pixel drawn is the mean
  of what it covers, and the edges stay soft. A palette sprite is stretched to the nearest pixel, as before.
- **A game may say `truecolour = false`** (under `[display]` in `game.toml`). It shows such sprites in their own
  colours all the same, a pixel to a unit, and is drawn as before everywhere else. A picture made of 256 colours alone (a
  test's) shows the nearest colour of the game's palette for a pixel at least half opaque, and nothing for the others.
- **What it takes.** A pixel takes four bytes where a palette sprite's takes one. The game holds of each frame only the
  part that is not clear, so room left about a figure costs nothing while the game runs; it does take time to read, so do not
  leave more than the figure needs. A room reads the sprites it shows as it is entered, and lets them go as it is left.
- **The format.** A pack with such a sprite says `format = 11` or later in its `game.toml`.

### Dyes

The suits of [`pilot.json`](pilot.md) are drawn in the player's colours. A palette sprite is dyed by its own entries. A
sprite in full colour has no entries, so it brings a mask: `dye_mask` names a PNG of the sheet's size.

```json
{"format": 1, "sheet": "pilot_1.png", "dye_mask": "pilot_1_dyes.png", "frames": [...], "tags": {...}}
```

**A mask in plain colours.** An RGB, RGBA or grey PNG. Paint each cloth of the suit in one flat colour of its own, whatever
it looks like on the sheet: the jacket red, the trousers green; in a grey mask, two greys. All else is black or clear, and
keeps its colour. The suit's `ramps` say [which colour is which cloth](pilot.md#a-suits-colours), and what the cloth is drawn
in. A pixel is of the cloth whose colour it is nearest to, or of none where black is nearer; hard edges in the mask are the
safest. No palette is needed
anywhere: a display of 256 colours shows the dyed sprite in the nearest colours of the palette in use, found by the game.

A cloth's pixel lies on the sheet between two of the colours its ramp gives, and comes out as far between the two that
the scheme gives in their place, so smooth shading stays smooth; one a little off them stays as much off. Two colours, the
darkest and the lightest, are enough for a cloth of one hue.

**A palette mask.** A palette PNG on [the game's palette](packs.md#the-games-palette), for a suit whose ramps are runs of
its entries. Where the mask is 0 the pixel keeps its colour. Elsewhere the mask gives the entry of the suit's ramp that the
pixel is nearest to. Save a mask in plain colours as RGB or grey, not with a palette: a palette PNG's colours are taken for
the game's.

With a palette mask, draw the cloth on the sheet in the colours of its ramp, or in any colour between two neighbours of it: a pixel a third of the
way from entry 150 to entry 151 comes out a third of the way between the two entries the scheme puts there, so smooth
shading stays smooth in every colour. A scheme that gives a ramp two materials by turns (17, 33, 18, 34, ...) gives their
mixture. A pixel that is a little off its ramp stays as much off it. Without a mask a sprite in full colour cannot be
dyed: a suit that names it is refused, and says so.

## A sprite drawn in Aseprite: `sprites/<name>.ase`

Where there is no `sprites/<name>.json`, the game reads `sprites/<name>.ase`, an Aseprite file, as
it is. It is of **indexed colour** (Sprite > Color Mode > Indexed) on the game's palette, or in **full
colour** (Sprite > Color Mode > RGB Color), which [the sprite is then in](#a-sprite-in-full-colour):

| In the file | In the sprite |
|---|---|
| the frames | the frames, each the whole canvas; its pixels are the indices of its visible layers laid over each other in their order, a pixel of the transparent colour leaving what is under it. Hidden layers, reference layers and layers inside a hidden group are not drawn; layer opacity, blend modes and a cel's z-index are not used (the frame is indices, not colours). Linked cels are followed. In a file in full colour its pixels are the colours of those layers blended over each other by their alpha, the cel's opacity and the layer's (a group's opacity and a cel's z-index are not used); each drawn layer must be in the blend mode Normal |
| each frame's duration | its ticks (see [Time](#time)). A frame of 0 ms takes the file's speed (the milliseconds its header gives every frame, as Aseprite does); where that is 0 too, the frame lasts one tick |
| the tags | the tags: their frames, direction (forward, reverse, ping-pong, ping-pong reverse) and repeat (0, for ever, or how many passes, a pass being once from one end to the other, as Aseprite counts them). A tag's name is letters, digits, `.`, `-` and `_`, at most 32, not beginning with `.`. At least one tag |
| the slice `origin` | the frames' origin: from each of its keys to the next, the key's pivot, or without one the middle of its rectangle (rounded down); a key of no size gives `[0, 0]`. Frames before its first key have `[0, 0]` |
| every other slice | a point of that name, the same way; a key of no size leaves the point off the frames to the next key. At most 32 such slices, each point within 4096 of the frame's corner |
| the palette | in full colour it is not used. Of indexed colour: entry 0 is clear: the transparent colour must be entry 0 (Sprite > Properties). Where the pack's menus show a palette picture, every entry the file's palette has from 1 on must be that picture's colour ([the game's palette](packs.md#the-games-palette)): the sprite's indices are drawn on it. The picture is found as the game mounts the pack, its bundled mods over it. A pack with no such picture, or whose picture behind the menus is full colour or grey, takes the file's own palette. The entries that the pack's [`colours.json`](packs.md#the-colours-file-coloursjson) gives must be the colours given there, whatever the picture. No pixel may be of an entry the file's palette has not |

An Aseprite file holds no `events`, `layers`, `dye_mask` or `hit`: such a sprite has none (and its `hit` is
`"box"`). A sprite of an Aseprite file may be a layer of another sprite (small-flight's mouth is),
but may not have layers of its own. Aseprite's own JSON export (a sprite sheet and its `.json`) is
not read: give the `.ase`, or import it.

The file must be named `.ase`: a file Aseprite saved as `.aseprite` is the same file, renamed.

**Its sheet.** The game cuts nothing: each frame is made from the file. Its `cut` (which the import
writes, and the hit test and a layer's point measure from) is where the frame lies on the sheet the
import would write: in rows, left to right, as many to a row as fit 4096 wide. Frames that do not
fit a sheet of 4096 by 4096 are refused.

**What is refused**, naming the file and what is wrong: a file that is not an Aseprite file, is in
grey, is in full colour with a drawn layer in another blend mode than Normal, is cut short or has bytes after its end, whose chunks run out of their frame
or do not hold what they say (`frame 0, chunk 3: the cel is not the size its chunk says`), with a
tilemap layer or cel, a layer of a kind it does not know, more than 64 layers, more than 64 cels in a frame, more
than 255 tags (or its tags given twice), a tag's direction other than Aseprite's four, more than 128 keys of the
slices, a palette of more than 256 entries, a frame of more than 7000 ticks, two keys of one slice on one frame, a
file of more than 64 MiB, a cel of a layer the file has not, or linked
to a frame that is not before it or to a cel that is linked itself (Aseprite links each cel to the
one that holds the pixels); a palette entry with flags other than a name's, an old palette chunk of
more than one run of colours (an old Aseprite's; save the file again); frames more than 4096, wider or taller than 4096, or coming to
more than 64 MPx (frames times width times height), refused before anything of that size is made;
compressed pixels that come to more than their cel's size, or cels that come to more than 64 MPx
all told, refused before they are inflated; drawn cels whose parts on the canvas come to more than
256 MPx over all the frames (each frame composes each of its drawn layers' cels: frames times
layers times their size), refused before a frame is composed (only the part of a cel on the canvas
is composed, so a cel far larger than the canvas costs no more than the canvas); a transparent colour that is not entry 0; a palette
that is not the game's; two tags or two slices of one name, a name that is not plain, a tag's
frames out of the file, a slice keyed on a frame the file has not; no tags.

**`starspeed-pack sprite import sprites/<name>.ase`** writes the same sprite as
`sprites/<name>.json` and its sheet `sprites/<name>.png`, to see and to add to: it keeps the
`events`, `layers`, `dye_mask` and `hit` of a `sprites/<name>.json` there before, and the `next` and
`mirror_as` of each of its tags the file has too, so that the file can be drawn again in Aseprite
and imported again (a JSON there before that cannot be read refuses the import, which would lose
them). It holds the file to the game's palette found in the pack's own files (or the
palette `--palette` names): it does not mount the pack's bundled mods, so where a bundled mod puts
another picture behind the menus, give that picture with `--palette`. The game then reads the JSON, not the `.ase`; `starspeed-pack check` warns
where the JSON is no longer what the `.ase` imports to. See [the pack tool](pack-tool.md#sprite-import),
which also gives the ledger's entries of the two files (`generator = "starspeed-pack sprite
import"`, the `.ase` as their input).

## Sprites from 3D models

`starspeed-pack sprite render` draws a [model's clips](scenes-3d.md#models-that-move) into a sprite: the clips become
tags, and the sheet is in full colour with nothing behind the figure. The game needs no model to show it.

```
starspeed-pack sprite render models/astronaut.glb --clip Idle=stand --clip Walk=walk --once Wave=wave \
                             --ways s,e,n,w --down 12 --height 180 --feet
```

This writes `sprites/astronaut.json` and `sprites/astronaut.png`, with the tags `stand_s`, `stand_e`, `walk_s` and so
on: a costume that an [actor of a room](rooms.md#walking) can wear. [The pack tool's page](pack-tool.md#sprite-render)
tells each option, and [starspeed-studio](studio.md#sprites-from-models) does the same with a form and a moving
picture.

- **Time.** A clip that goes round has as many frames as fit its length, and they last as long as it does. One given
  with `--once` ends on the clip's last moment and stays there.
- **Shared clips.** The list of the pack's models (`models/<set>.json`) says which files of clips
  [the model shares with others](scenes-3d.md#clips-that-several-models-share), and those clips can be drawn like its own.
- **Marks.** The [marks](scenes-3d.md#marks-in-a-clip) the list gives a clip become `events` of its tags, each on the
  frame shown at that moment: a room's script hears a footstep with [`on_frame`](rooms.md#the-objects). A frame has one
  event, so two marks that come on one frame need more frames a second. `--no-marks` leaves the marks out. A mark's
  `sound` is not in the sprite: the script plays it.
- **Size.** Every frame is as large as the largest needs. The sprite's origin is the model's own, or with `--feet` the
  middle of its foot. The point `head` is above the figure, where a room puts its words.
- **The picture.** The model's own colours and pictures are painted, lit from one side, with soft edges and no
  perspective. The light stays where it is as the figure turns. No graphics card is used, so the same model and options
  give the same picture each time.
- **What you add by hand stays.** As with an import, `events`, `layers`, `dye_mask`, `hit`, points of your own and the
  `next` and `mirror_as` of tags are kept when the sprite is drawn again. Only a tag whose clip
  has marks takes its `events` from them, in the place of those it had.
- **Licence.** The sprite is made from the model, so the pack's ledger gets the model's licence for it.

The figures of [`packs/examples/small-outpost`](../../../packs/examples/small-outpost/README.md#the-sprites)'s hangar are made so. A
pack that shows one says `format = 11`, as for any sprite [in full colour](#a-sprite-in-full-colour).

## A speaker that is a sprite: `scenes/2d/<name>.json`

A conversation's entry in the list of conversations names its speaker's scene with `pan`
([the conversation's layout](layouts-talk.md#the-scene-a-pack-gives)). That scene may be a sprite
speaker:

```json
{"kind": "sprite", "sprite": "warden", "at": [160, 383], "space": [320, 384],
 "idle": "idle", "talk": "talk", "talk_ticks": {"least": 70, "per_letter": 3, "most": 700}}
```

| Key | What it is |
|---|---|
| `kind` | `"sprite"`; needed |
| `sprite` | the sprite, `sprites/<name>.json` (or `sprites/<name>.ase`); needed |
| `at` | where the sprite's origin is put on the scene, from its top left corner (each from -4096 to 4096); needed |
| `idle`, `talk` | the tags played while the speaker is silent and while it speaks (default `"idle"` and `"talk"`); the sprite must have both |
| `talk_ticks` | how long the speaker talks for a node's words: `least` ticks, and `per_letter` more for each byte of their UTF-8 that is not a space (a letter of plain ASCII is one, an accented letter two or more), at most `most` (each 0 to 70000; defaults 70, 4 and 1400; `least` may not be above `most`, which is 1400 where only `least` is given). Words that come to 0 ticks (a `least` of 0 and no letters) are not talked: the speaker plays `idle` |
| `space` | the size of the scene, each 1 to 16384: the plain talk page fits it to its frame, and the translator fits its width to the terrain's. Without it, on the plain page, what the first frame reaches from the scene's corner |
| `speaker`, `species`, `terrain` | notes, not used (`species` a whole number from 0 to 1000) |

The speaker talks from the moment a node's words come up (the talk's first node, and each node a
choice leads to) for the ticks `talk_ticks` gives, playing `talk` from its start, then plays `idle`
from its start. A tag the speaker ends in by `next` is followed by its layers.

**On the translator** (a pack with `layouts/talk.json`): the terrain is drawn at the layout's
`scene` corner and the sprite over it, inside the terrain (what lies outside is cut off). With a
`space`, the sprite and its `at` are scaled so that the space is as wide as the terrain: a sheet drawn
twice as large for a terrain 320 wide has a `space` 640 wide. Without one, a pixel of the sheet is a
unit of the page. The sheet's colours take the place of the flip-book's own, as far as the layout's
`scene_colours` let them.

**On the plain talk page** (a pack with no talk layout): the scene's frame shows the sprite speaker,
fitted to the frame in proportion (`space`, scaled nearest), in place of the pack's picture of the
speaker; the toolkit's colours keep entries 240 to 255.

### A speaker that is a 3D model

`sprite` may name a 3D model in the place of a sprite: `"ships:officer"` is the mesh `officer` of
[`models/ships.json`](ship-content.md), as [in a room](rooms.md#3d-models-in-a-room). The model is drawn anew as it
moves: it breathes and blinks as its clip has it, its mouth moves with the words, and its face
changes with what it says. It takes `format = 13` in `game.toml`.

```json
{"kind": "sprite", "sprite": "ships:officer", "turn": -12, "expression": "happy"}
```

That is all a scene needs. The model is seen from the front, with its head and its shoulders fitted to
whatever it is shown on: the frame of the plain talk page, or the terrain of the translator and of a page with
[captions](layouts-talk.md), a call's among them. The head is the part of the model with "head" in its name, or the top
quarter of the model where no part has. The other keys mean what they do for a sprite, except that `at` is not needed
then, so a pack can put the one in the place of the other by changing `sprite` alone.

A speaker that is a model may have these keys too:

| Key | What it is | Default |
|---|---|---|
| `height` | how tall all of the model is, in units of the `space`. It is then not fitted: its foot is at `at`, which is needed, as a sprite's origin is | head and shoulders |
| `origin` | with a `height`: `"feet"`, the middle of its foot is at `at`, or `"model"`, its own origin is | `"feet"` |
| `turn` | how far it is turned, in whole degrees, -360 to 360: 0 with its front to the viewer, 90 to the right of the picture | 0 |
| `expression` | the [expression](scenes-3d.md#faces) of its list, or the shape, that its face has while a state names no other | as its file leaves it |
| `camera` | `down`, how far it is looked down on, in degrees (0); `wide`, how many degrees the width of the scene takes in (0: no perspective); `zoom`, without a `height`, how large the head and shoulders are, in per cent of what fits (100); `pixels`, `"page"` for pixels as large as the page's units or `"window"` for the window's (`"page"`); `colours`, `"palette"` for the palette's colours alone, with hard edges, or `"full"` for all colours, with soft ones | as the scene is |
| `light` | `round`, `up`, `strength` and `everywhere`, as [of a room](rooms.md#the-camera-and-the-light) | -45, 35, 65, 35 |

- **Movement.** `idle` and `talk` name clips or `actions` of the model, [as in a room](rooms.md#what-a-model-plays). A
  model with no clip `talk` goes on with its `idle` while it speaks, and only its mouth and its face move. It goes from
  one clip over into the other.
- **The mouth** says the words of a page as the page comes up, over the time `talk_ticks` gives them, and is then still.
  It needs the [`mouth`](scenes-3d.md#faces) of the model's list. Where another speaks
  ([`speaker`](dialogue-graph.md#another-speaker)), it is still.
- **The face** changes with the conversation: a state's [`expression`](dialogue-graph.md#the-look-of-the-speaker).
- **Colours.** Over a terrain of 256 colours, and in a game with such a picture, the model is drawn in the
  colours of the palette that is shown, without those that turn and without 240 to 255. Over a terrain in full colour,
  and on the plain page of a game with `truecolour`, it has all colours, with soft edges.
- **How fine it is.** A pixel of the model is as large as a unit of the page, so in a page of 640 by 360 units it is
  coarse in a large window. `"pixels": "window"` has it as sharp as the window, up to 720 pixels down. That takes two to
  three times as long to draw at each tick, which a slow machine feels with a detailed model.
- The sounds of a clip's [marks](scenes-3d.md#marks-in-a-clip) are not heard in a talk, and the model holds nothing.

The example pack `packs/examples/small-outpost` has one: `scenes/2d/officer.json`, shown by
`starspeed --data packs/examples/small-outpost --talk officer`.

### Where it shows

A sprite speaker shows only in a talk: a scene of kind `sprite` named where a flip-book is wanted
(the ending, the title) is refused with that said. The trade page has no speaker of its own.

## Drawing

A frame is drawn with the renderer's sprite calls (colour 0 clear; flipped with a negative width;
stretched nearest-neighbour, by the same steps as every stretched picture; one in full colour is dyed
and scaled first, and then blended by its alpha), so the software and the GPU pictures are the same. The renderer also has `draw_sprite_remapped`, which draws a frame with
each colour put through a table of 256 (a shadow, a tint, a colour swapped), colour 0 staying
clear; the talk pages do not use it yet.

## What `starspeed-pack check` says

Each sprite of `sprites/` (`.json` and `.ase`) is read as the game reads it, and each scene of
kind `sprite` a conversation names. *Errors*, each naming the file and the place:

- a key that is not one of the sprite's, a frame's, a tag's, a point's or a layer's, or a value of
  the wrong kind or out of range (`'frames' 1 'ticks' must be a whole number from 1 to 7000`);
- a frame without `ticks`, or a cut not wholly inside the sheet
  (`'frames' 7 is not wholly inside the sheet warden.png (640 by 96)`);
- frames whose cuts come to more than 64 MPx all told, named at the frame that passes it;
- a sheet that cannot be read as a picture;
- a `dye_mask` beside a palette sheet, or one that is not of the sheet's size;
- a tag whose `from` or `to` is not a frame of the sprite, or whose `from` is after its `to`;
- a `mirror_as` that names a tag there is already, a `next` that names no tag (neither one of
  `tags` nor one a `mirror_as` makes);
- an event on a frame that is not in its tag (`'events' idle '5' is not a frame of the tag (0 to 3)`);
- a point given twice for a frame;
- a layer whose `at_point` is not a point, whose sprite is not there, cannot be read or has layers
  of its own, or whose `tags` name a tag one of the two sprites lacks;
- a speaker whose sprite lacks its `idle` or `talk` tag (`'talk': the sprite warden has no tag 'shout'`).
- an Aseprite file the game refuses, as [above](#a-sprite-drawn-in-aseprite-spritesnamease)
  (`sprites/odd.ase: its palette differs from the game's (that of pictures/title.png, behind the
  menus) in entries 1-255: ...`);
- a speaker that is a 3D model the pack's lists have not or whose file cannot be read, one whose `idle`, `talk` or
  `expression` the model has not (the message names what it has), and a key that only a 3D model takes (`height`,
  `camera` and so on) beside a sprite;
- a speaker that is a 3D model in a pack whose `game.toml` does not say `format = 13`;
- a pack with a sprite or a sprite speaker whose `game.toml` does not say `format = 3` or later, or with a sprite in full colour
  whose `game.toml` does not say `format = 11` or later.

*Warnings*: a sprite that no speaker, no terrain, no layer, no room's set file and no suit of [pilot.json](pilot.md) names (the game never shows it; a room's
script may still make an object of it), a sheet on
another palette than the pack's (as for every picture), and a `sprites/<name>.json` that is not what
the `sprites/<name>.ase` beside it imports to (`is not what sprites/warden.ase imports to (frame 0
is shown for 51 ticks, in the .ase 50)`): the game reads the JSON, so the file drawn last is not
what is shown; and a `sprites/<name>.ase` beside such a JSON that cannot be read (`cannot be
imported again (...)`): the game does not read it, so it is no fault of the game's. The check finds
the game's palette as the game does, with the pack's bundled mods over it.

The schemas are [sprite](../schemas/sprite.schema.json) and
[sprite speaker](../schemas/sprite_speaker.schema.json).
