# Textures and markings

Experimental. A pack may give its models surfaces: a pattern on a hull, a number painted on its side. Neither changes the
model. A pack with textures says `format = 9` in its `game.toml`.

The models keep their colours. A pattern makes a colour a little lighter here and a little darker there; where the light
falls and which colour a part has are as they were. Keep patterns weak, and the grain of one size over the whole game: a
pattern that is seen before the ship is seen is too strong.

## The textures of a pack

`textures/textures.json` ([schema](../schemas/textures.schema.json)) lists them; the picture of `plate` is
`textures/plate.png`.

```json
{"textures": {
  "plate": {"kind": "detail", "title": "Worn plate", "size": 16, "tags": ["metal", "worn"]},
  "number_7": {"kind": "mark", "title": "The number 7"}
}}
```

| Key | What it is |
| --- | --- |
| `kind` | `detail`: a grey picture; 128 changes nothing, lighter makes the colour lighter and darker darker. `colour`: a picture in place of the colour. `mark`: a marking, with clear parts, laid once |
| `title`, `tags` | its name for people, and words to find it by |
| `size` | how much of a model one repeat covers, in the units of the model's file (1 if absent) |

Each side of a picture is 16, 32, 64, 128, 256, 512 or 1024 pixels. A pack has at most 128 textures, which take at most
64 MiB with their smaller copies (a grey one takes a byte a pixel, the others four, and the copies a third more).

The game makes the smaller copies itself, and shows them as a surface goes away, so that a pattern fades and does not
flicker. It also takes away what the greys of a `detail` picture lie off 128 on the whole, so that a pattern never makes
a ship lighter or darker from afar. A picture's right edge must go on at its left one, and its bottom at its top.

A picture that cannot be used is told of once in the log, and what would wear it is drawn in its colours.

## What wears them

`content/model_looks.json` ([schema](../schemas/model_looks.schema.json)) says it, beside the
[lamps](lighting.md#lamps) and the [shine](lighting.md#shine) of the same models. A pack needs no lighting for it.

```json
{"parts": {"courier": {
   "all": {"texture": "plate"},
   "hull": {"shine": 50, "texture": "plate", "strength": 20},
   "trim": {"texture": null}}},
 "marks": {"courier": [
   {"texture": "number_7", "at": [22, 10, 4], "facing": "right", "size": [14, 14]}]},
 "same_as": {"courier_wreck": "courier"}}
```

**All lengths are in the units of the model's file**, before the `scale` of the list in `models/`: one entry then does
for a model that is listed at several scales. (The places of lamps and emitters are in the model's scaled units.) Places
are to the right, ahead and up.

A part is named by its material; `all` stands for every part that is not named itself. Lamps wear nothing. With
`texture` (null: bare) a part may give

| Key | What it is |
| --- | --- |
| `size` | how much of the model one repeat covers, in place of the texture's own |
| `strength` | how far a `detail` texture may go, in per cent: of the brightness of a plain colour (15 if absent), or of the way to the next colour of a part with a colour run (50 if absent). On a run up to 400, over up to four of its colours; a plain colour stops at 100. A pack that gives more than 100 must say `format = 10`, or `starspeed-pack check` reports it |
| `turn` | degrees |
| `shift` | repeats along and across, for example `[0.5, 0]` |
| `lay` | `faces`: on each flat face, along the length of the ship and across it, so that seams run on round the hull. `round`: by the direction from the model's middle, for a world. `sun`: the same for a body that gives light. `file`: where the model's file has them (its texture coordinates) |

A part with a colour run keeps to its colours: a pattern moves it towards the colour above or below the one it has. The
night side of such a part shows no pattern.

`areas` gives pieces of a part another texture, or none: `{"part": "hull", "min": [-9, 10, -8], "max": [9, 22, 8],
"texture": null}` is for the faces of the hull whose middles are in the box. A model has at most 64.

`same_as` has a model wear what another does; what it has of its own stays.

## Worlds and suns

A texture for a round body is six squares, one under another (256 x 1536 pixels): right, left, up, down, astern, ahead.
Such a texture is laid `round` without being asked. A world's fades towards its night side. A sun's (`"lay": "sun"`)
fades towards its edge, and nothing shades the sun. Where it is also painted from a
picture, it is lit from the eye: brightest in its middle from wherever it is looked at. A body painted from a picture (`ball` in the list of `models/`) wears
one on the part `all`.

The colours of a world's run lie close together, and a picture's usual greys reach only a part of the strength: at 100 the
pattern of a world is hardly seen. Give a world or a sun 100 to 400, and look at it from where the player does.

## Markings

A marking is a picture with clear parts, laid once. `at` is its middle, `facing` the way it looks (`left`, `right`, `up`,
`down`, `ahead`, `astern`, or three numbers), `size` its width and height, `turn` degrees clockwise. It is upright; one
that looks up or down has its top ahead. It falls on the faces that are turned to within 60 degrees of its way and near
its place, and runs on over an edge from face to face. `parts` keeps it to some parts of the model. It never falls on a
lamp, nor on a part that has a picture of the model file's own. A model has at most 16.

Markings may lie side by side on one face. Where two lie over each other on a face, even in part, that face shows only
the one that comes first in the list. Of the two sides of a flat plate that lie in the same place, the game draws the one
that comes first in the model file, so a marking on the other is not seen.

A marking is lit as its surface is, and the pattern under it shows through, as in worn paint.

## From afar

Under 40 pixels of radius on the picture a ship shows neither patterns nor markings, and from 60 all of them; a world or
a sun begins at 25.

## The player's choice

Settings, Display, **Surface detail**: On or Off (`[video] surface_detail`, or `--surface-detail`), offered in a game that
has textures. A player who never chose has it on with a graphics card and off without one, where the processor draws the
picture and patterns cost it time. A picture made without a window (`--shot`, `--video`) shows them unless told
`--surface-detail off`, and the studio always shows them. Nothing of them is read back into the game.

## What the check tells

`starspeed-pack check` reports a texture whose picture is missing or of the wrong size, a `detail` texture that has
colours or is too light or too dark on the whole, a name that is no texture, no model or no part, a texture on a lamp,
one of the wrong kind, and a marking that falls on no face. It warns of a marking hidden by another, edges that do not join, a repeat so small that it
is only noise, an area with no face in it, and a texture nothing wears.
