# Sprites (experimental)

A sprite is a set of frames cut from one palette picture, each frame shown for its own number of
ticks, gathered into named runs called **tags**. A talk's speaker can be a sprite: it plays its
`idle` tag while it is silent and its `talk` tag while it says a node's words, with a mouth (or any
part) drawn over it as a **layer** that moves with the frames. The flip-books of
[the conversation's layout](layouts-talk.md#the-scene-a-pack-gives) (`kind: "speaker"`) still work
as before; a sprite speaker is a second kind of scene, `kind: "sprite"`.

The example pack `packs/examples/small-flight` has one: the wardens' speaker at Ashgate
(`scenes/2d/warden.json`, `sprites/warden.json` and its mouth, `sprites/warden_mouth.json`, drawn by
`tools/sprites.py`).

A pack with sprites says `format = 3` in its `game.toml` ([pack formats](packs.md#which-starspeed-a-pack-needs)):
a starspeed from before sprites then refuses it, saying a newer one is needed, where it would
otherwise show the talks without their speakers and say nothing.

Everything here is experimental: a later version may change it.

## Time

The game's clock runs 70 ticks a second, and a sprite counts only ticks: a frame's `ticks` is a
whole number from 1 to 7000. Nothing a sprite does reads the wall clock, so it plays the same on
every machine and in a replay. (A tool that brings frames in from milliseconds converts them once,
so that their sum rounds to the same number of ticks as the whole.)

## A sprite: `sprites/<name>.json`

```json
{
  "format": 1,
  "sheet": "warden.png",
  "frames": [
    {"cut": [0, 0, 56, 72], "origin": [28, 71], "ticks": 50},
    {"cut": [56, 0, 56, 72], "origin": [28, 71], "ticks": 30}
  ],
  "tags": {
    "idle": {"from": 0, "to": 1},
    "talk": {"from": 0, "to": 1, "direction": "pingpong", "repeat": 0}
  },
  "events": {"talk": {"1": "blink"}},
  "points": {"mouth": {"at": [28, 37]}},
  "layers": {"mouth": {"sprite": "warden_mouth", "at_point": "mouth"}},
  "hit": "pixels"
}
```

| Key | What it is |
|---|---|
| `format` | 1 |
| `sheet` | a palette PNG beside the file, in `sprites/`, on [the game's palette](packs.md#the-games-palette); its colour 0 is clear. At most 4096 by 4096 |
| `frames` | 1 to 4096 frames, numbered from 0 in the order given, whose cuts come to at most 67108864 pixels (64 MPx) all told (the game cuts each frame out of the sheet once, so this bounds what a sprite holds). `cut` is the rectangle of the sheet, `[x, y, width, height]`; `origin` the point of the frame that is put where the sprite is placed (its feet, say), from the cut's top left corner (default `[0, 0]`); `ticks` how long it is shown |
| `tags` | 1 to 256 named runs of frames (see below) |
| `events` | for a tag, names fired as its frames come up: the frame's number (as text) and a name |
| `points` | up to 32 named points that move with the frames (see below) |
| `layers` | up to 8 sprites drawn over this one (see below) |
| `hit` | what of a frame a pointer hits: `"box"` (its cut, the default) or `"pixels"` (the pixels that are not clear). For the rooms to come; the talk pages do not use it |

Names of tags, events, points and layers are letters, digits, `.`, `-` and `_`, at most 32.

### Tags

| Key | What it is |
|---|---|
| `from`, `to` | the first and the last frame of the run (`from` not after `to`) |
| `direction` | `"forward"` (the default), `"reverse"` (from the last to the first), `"pingpong"` (to and fro, from the first) or `"pingpong_reverse"` (to and fro, from the last). To and fro does not show the end frames twice |
| `repeat` | how many passes it plays before it ends: 0 (the default) for ever. A pass is once from one end to the other, so to and fro is two passes |
| `next` | the tag played when this one ends: a tag of `tags`, or one a `mirror_as` makes (`"next": "walk_w"`); without it the tag holds its last frame |
| `mirror_as` | makes a second tag of this name: the same frames, drawn flipped left to right about each frame's origin, with the same events (a sprite walking east gives the one walking west) |

An event fires as its frame comes up: when the tag is started on it, and each time it is reached
again. Events, the end of a pass and the end of a tag are kept by the sprite's player for the
scripts of the rooms to come; a talk's speaker does not use them yet.

### Points and layers

A point is a place on the frames: one object `{"at": [x, y]}` for every frame, or a list of them
with `from` and `to` (frames), for a point that moves. `at` is from the frame's cut's top left
corner. A frame may not be given twice.

A layer is another sprite drawn over this one, its origin at the point `at_point` of the frame
shown (on a frame without that point the layer is not drawn). As the sprite plays a tag the layer
plays the tag `tags` names for it (`"tags": {"idle": "shut"}`), or else its own tag of the same
name, or else shows its first frame, still. Layers are drawn in the order of their names. A layer's
sprite may not have layers of its own. A flipped sprite flips its layers too.

## A speaker that is a sprite: `scenes/2d/<name>.json`

A conversation's entry in the list of conversations names its speaker's scene with `pan`
([the conversation's layout](layouts-talk.md#the-scene-a-pack-gives)). That scene may be a sprite
speaker:

```json
{"kind": "sprite", "sprite": "warden", "at": [48, 87], "space": [96, 88],
 "idle": "idle", "talk": "talk", "talk_ticks": {"least": 70, "per_letter": 3, "most": 700}}
```

| Key | What it is |
|---|---|
| `kind` | `"sprite"` |
| `sprite` | the sprite, `sprites/<name>.json` |
| `at` | where the sprite's origin is put on the scene, from its top left corner |
| `idle`, `talk` | the tags played while the speaker is silent and while it speaks (default `"idle"` and `"talk"`); the sprite must have both |
| `talk_ticks` | how long the speaker talks for a node's words: `least` ticks, and `per_letter` more for each letter that is not a space, at most `most` (defaults 70, 4 and 1400; `least` may not be above `most`, which is 1400 where only `least` is given). Words that come to 0 ticks (a `least` of 0 and no letters) are not talked: the speaker plays `idle` |
| `space` | the size of the scene: the plain talk page fits it to its frame. Without it, what the first frame reaches from the scene's corner |
| `speaker`, `species`, `terrain` | notes, not used |

The speaker talks from the moment a node's words come up (the talk's first node, and each node a
choice leads to) for the ticks `talk_ticks` gives, playing `talk` from its start, then plays `idle`
from its start. A tag the speaker ends in by `next` is followed by its layers.

**On the translator** (a pack with `layouts/talk.json`): the terrain is drawn at the layout's
`scene` corner and the sprite over it, inside the terrain (what lies outside is cut off). The
sheet's colours take the place of the flip-book's own, as far as the layout's `scene_colours` let
them.

**On the plain talk page** (a pack with no talk layout): the scene's frame shows the sprite speaker,
fitted to the frame in proportion (`space`, scaled nearest), in place of the pack's picture of the
speaker; the toolkit's colours keep entries 240 to 255.

A sprite speaker shows only in a talk: a scene of kind `sprite` named where a flip-book is wanted
(the ending, the title) is refused with that said. The trade page has no speaker of its own.

## Drawing

A frame is drawn with the renderer's sprite calls (colour 0 clear; flipped with a negative width;
stretched nearest-neighbour, by the same steps as every stretched picture), so the software and the
GPU pictures are the same. The renderer also has `draw_sprite_remapped`, which draws a frame with
each colour put through a table of 256 (a shadow, a tint, a colour swapped), colour 0 staying
clear; the talk pages do not use it yet.

## What `starspeed-pack check` says

Each sprite of `sprites/` is read as the game reads it, and each scene of kind `sprite` a
conversation names. *Errors*, each naming the file and the place:

- a key that is not one of the sprite's, a frame's, a tag's, a point's or a layer's, or a value of
  the wrong kind or out of range (`'frames' 1 'ticks' must be a whole number from 1 to 7000`);
- a frame without `ticks`, or a cut not wholly inside the sheet
  (`'frames' 7 is not wholly inside the sheet warden.png (448 by 72)`);
- frames whose cuts come to more than 64 MPx all told, named at the frame that passes it;
- a sheet that is not a palette picture;
- a tag whose `from` or `to` is not a frame of the sprite, or whose `from` is after its `to`;
- a `mirror_as` that names a tag there is already, a `next` that names no tag (neither one of
  `tags` nor one a `mirror_as` makes);
- an event on a frame that is not in its tag (`'events' idle '5' is not a frame of the tag (0 to 3)`);
- a point given twice for a frame;
- a layer whose `at_point` is not a point, whose sprite is not there, cannot be read or has layers
  of its own, or whose `tags` name a tag one of the two sprites lacks;
- a speaker whose sprite lacks its `idle` or `talk` tag (`'talk': the sprite warden has no tag 'shout'`).
- a pack with a sprite or a sprite speaker whose `game.toml` does not say `format = 3` or later.

*Warnings*: a sprite that no speaker and no layer names (the game never shows it), and a sheet on
another palette than the pack's (as for every picture).

The schemas are [sprite](../schemas/sprite.schema.json) and
[sprite speaker](../schemas/sprite_speaker.schema.json).
